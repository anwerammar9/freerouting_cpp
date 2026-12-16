#include "autoroute/BatchAutorouter.h"
#include "drc/DesignRulesChecker.h"
#include "settings/ProfileSettings.h"
#include "autoroute/AutorouteConnectionRouter.h"
#include "autoroute/AutorouteUnroutedReport.h"
#include "autoroute/AutorouteEngine.h"
#include "autoroute/AutorouteControl.h"
#include "board/ConductionArea.h"
#include "board/RoutingBoard.h"
#include "board/Item.h"
#include "board/SearchTreeManager.h"
#include "board/ShapeSearchTree.h"
#include "rules/Net.h"
#include "settings/RouterSettings.h"
#include "logger/FRLogger.h"
#include "datastructures/Stoppable.h"

#include <algorithm>
#include <optional>
#include <set>
#include <unordered_set>
#include <map>
#include <cmath>

namespace freerouting::autoroute {

BatchAutorouter::BatchAutorouter()
    : control_(std::make_unique<AutorouteControl>())
    , connection_router_(std::make_unique<AutorouteConnectionRouter>(this))
{
}

BatchAutorouter::~BatchAutorouter() = default;

void BatchAutorouter::set_board(board::RoutingBoard* p_board)
{
    board_ = p_board;
    if (p_board)
    {
        control_->set_layer_count(p_board->get_layer_count());
    }
}

void BatchAutorouter::set_settings(const settings::RouterSettings& p_settings)
{
    settings_ = std::make_unique<settings::RouterSettings>(p_settings);
}

void BatchAutorouter::init_trace_costs(bool p_with_preferred_directions)
{
    if (!settings_)
    {
        trace_costs_.clear();
        return;
    }
    if (p_with_preferred_directions)
    {
        trace_costs_ = settings_->get_trace_costs();
        return;
    }
    // Remove the preferred direction.
    const int layer_count = board_ != nullptr ? board_->get_layer_count() : 0;
    trace_costs_.clear();
    trace_costs_.reserve(static_cast<std::size_t>(layer_count));
    for (int i = 0; i < layer_count; ++i)
    {
        const double current_min_cost = settings_->get_preferred_direction_trace_costs(i);
        trace_costs_.emplace_back(current_min_cost, current_min_cost);
    }
}

void BatchAutorouter::apply_job_settings()
{
    if (!settings_)
    {
        return;
    }
    remove_unconnected_vias_ = !settings_->is_fanout_enabled();
    init_trace_costs(true);
    start_ripup_costs_ = settings_->get_start_ripup_costs();
    trace_pull_tight_accuracy_ = settings_->trace_pull_tight_accuracy.value_or(500);
}

std::vector<board::Item*> BatchAutorouter::get_autoroute_items() const
{
    if (!board_)
    {
        return {};
    }

    std::vector<board::Item*> autoroute_items;
    auto all_items = board_->get_autoroute_items();

    std::map<int, int> net_item_counts;

    for (auto* item : all_items)
    {
        if (!item || !item->is_routable())
        {
            continue;
        }

        const auto& net_nos = item->get_net_nos();
        for (int net_no : net_nos)
        {
            net_item_counts[net_no]++;
        }
    }

    for (auto* item : all_items)
    {
        if (!item || !item->is_routable())
        {
            continue;
        }

        const auto& net_nos = item->get_net_nos();
        for (int net_no : net_nos)
        {
            int item_count = (net_item_counts.count(net_no) > 0) ? net_item_counts[net_no] : 0;
            if (item_count > 1)
            {
                bool already_added = false;
                for (auto* added : autoroute_items)
                {
                    if (added == item)
                    {
                        already_added = true;
                        break;
                    }
                }
                if (!already_added)
                {
                    autoroute_items.push_back(item);
                }
            }
        }
    }

    return autoroute_items;
}

int BatchAutorouter::calculate_incomplete_count() const
{
    if (!board_)
    {
        return 0;
    }
    drc::DesignRulesChecker temp_drc(board_, settings::DesignRulesCheckerSettings{});
    temp_drc.calculate_all_incompletes();
    return temp_drc.get_incomplete_count();
}

int BatchAutorouter::count_incomplete_connections() const
{
    if (!board_)
    {
        return 0;
    }

    int incomplete = 0;
    auto items = board_->get_autoroute_items();

    std::map<int, board::ItemSet> net_connections;

    for (auto* item : items)
    {
        if (!item)
        {
            continue;
        }
        const auto& net_nos = item->get_net_nos();
        for (int net_no : net_nos)
        {
            net_connections[net_no].insert(item);
        }
    }

    for (const auto& [net_no, conn_items] : net_connections)
    {
        int endpoint_count = 0;
        int trace_count = 0;
        for (auto* item : conn_items)
        {
            if (item->is_trace())
            {
                ++trace_count;
            }
            else
            {
                ++endpoint_count;
            }
        }
        if (endpoint_count >= 2)
        {
            incomplete += std::max(0, endpoint_count - trace_count - 1);
        }
    }

    return incomplete;
}

int BatchAutorouter::count_nets_to_route() const
{
    if (!board_)
    {
        return 0;
    }

    auto items = board_->get_autoroute_items();
    std::set<int> nets_with_items;

    for (auto* item : items)
    {
        if (!item) continue;
        // Accept all items for routing (including point-like pins)
        const auto& net_nos = item->get_net_nos();
        for (int net_no : net_nos)
        {
            nets_with_items.insert(net_no);
        }
    }

    return static_cast<int>(nets_with_items.size());
}

std::string BatchAutorouter::build_unrouted_connections_report() const
{
    return AutorouteUnroutedReport::build(board_);
}

AutorouteAttemptResult BatchAutorouter::autoroute_item(
    board::Item* item,
    int route_net_no,
    board::ItemSet& ripped_item_list,
    std::map<board::Item*, int>& ripup_costs,
    int ripup_pass_no)
{
    return connection_router_->route(item, route_net_no, ripped_item_list, ripup_costs, ripup_pass_no);
}

void BatchAutorouter::remove_tails(board::Item::StopConnectionOption p_option)
{
    if (!board_) return;
    board_->start_marking_changed_area();
    board_->remove_trace_tails(-1, p_option);
    board_->opt_changed_area(
        {},
        nullptr,
        trace_pull_tight_accuracy_,
        &trace_costs_,
        thread_,
        nullptr,
        TIME_LIMIT_TO_PREVENT_ENDLESS_LOOP);
}

namespace {

/** Port of Java Item.hasIgnoredNets(). */
bool has_ignored_nets(const board::Item& p_item, const board::RoutingBoard& p_board)
{
    for (int i = 0; i < p_item.net_count(); ++i)
    {
        const rules::Net* net = p_board.get_rules().get_nets().get(p_item.get_net_no(i));
        if (net != nullptr && net->get_net_class() != nullptr && net->get_net_class()->is_ignored_by_autorouter())
        {
            return true;
        }
    }
    return false;
}

} // namespace

// Port of Java BatchAutorouter.getAutorouteItems(RoutingBoard board) (lines 347-433).
// Planes first, then signal items; skips items already handled via connected set.
std::vector<board::Item*> BatchAutorouter::get_autoroute_items_for_pass(
    board::RoutingBoard* p_board) const
{
    if (p_board == nullptr) return {};

    std::vector<board::Item*> plane_items;
    std::vector<board::Item*> signal_items;
    std::unordered_set<board::Item*> handled_items;

    for (board::Item* current_item : p_board->get_connectable_items())
    {
        if (current_item == nullptr) continue;

        // Java: !currentItem.isRoutable(): pins, conduction areas and also user fixed (protected) traces and vias.
        if (current_item->is_routable()) continue;

        if (handled_items.count(current_item)) continue;

        bool needs_routing = false;
        bool has_plane_net = false;

        for (int i = 0; i < current_item->net_count(); ++i)
        {
            int current_net_no = current_item->get_net_no(i);
            board::ItemSet connected_set = current_item->get_connected_set(current_net_no);

            for (board::Item* ci : connected_set)
            {
                if (ci->net_count() <= 1) handled_items.insert(ci);
            }

            int net_item_count =
                static_cast<int>(p_board->get_connectable_items(current_net_no).size());

            if (static_cast<int>(connected_set.size()) < net_item_count
                && !has_ignored_nets(*current_item, *p_board))
            {
                rules::Net* net = p_board->get_rules().get_nets().get(current_net_no);
                bool is_plane = net != nullptr && net->contains_plane();
                if (is_plane)
                {
                    // Skip if already connected to a plane conduction area
                    bool already_connected = false;
                    for (board::Item* ci : connected_set)
                    {
                        if (dynamic_cast<board::ConductionArea*>(ci) != nullptr)
                        {
                            already_connected = true;
                            break;
                        }
                    }
                    if (already_connected) continue;
                    has_plane_net = true;
                }
                needs_routing = true;
            }
        }

        if (needs_routing)
        {
            if (has_plane_net)
                plane_items.push_back(current_item);
            else
                signal_items.push_back(current_item);
        }
    }

    // Planes first (leaves escape corridors around pads open for signal traces)
    std::vector<board::Item*> result;
    result.reserve(plane_items.size() + signal_items.size());
    result.insert(result.end(), plane_items.begin(), plane_items.end());
    result.insert(result.end(), signal_items.begin(), signal_items.end());
    return result;
}

namespace {

/**
 * Returns true if p_item has any clearance violation with another item on the board.
 * Uses the same default-tree + overlapping_tree_entries_with_clearance approach as
 * DesignRulesChecker::calculate_clearance_violations_for_item, but without importing
 * freerouting_drc (which would create a CMake RESCAN cycle via interactive->board).
 */
bool item_has_clearance_violation(board::Item* p_item, board::RoutingBoard& p_board)
{
    // Java: !currentItem.clearanceViolations().isEmpty() (exact shapes, tie-pin and outline rules).
    return !drc::DesignRulesChecker::calculate_clearance_violations_for_item(p_item, p_board).empty();
}

} // anonymous namespace

// static
std::optional<AutorouteAttemptResult> BatchAutorouter::enforce_strict_drc(
    board::RoutingBoard* board, int route_net_no, int max_item_id_before)
{
    if (board == nullptr)
    {
        return AutorouteAttemptResult(AutorouteAttemptState::FAILED, "enforce_strict_drc: null board");
    }

    std::vector<board::Item*> new_items;
    bool has_violation = false;

    for (board::Item* current_item : board->get_connectable_items(route_net_no))
    {
        if (current_item == nullptr
            || current_item->get_id() <= max_item_id_before
            || (!current_item->is_trace() && !current_item->is_via()))
        {
            continue;
        }
        new_items.push_back(current_item);
        if (!has_violation && item_has_clearance_violation(current_item, *board))
        {
            has_violation = true;
        }
    }

    if (!has_violation)
    {
        return std::nullopt;
    }

    board->remove_items(new_items);
    return AutorouteAttemptResult(
        AutorouteAttemptState::FAILED,
        "strict_drc: connection ripped because "
            + std::to_string(new_items.size())
            + " new item(s) included clearance violations");
}

} // namespace freerouting::autoroute