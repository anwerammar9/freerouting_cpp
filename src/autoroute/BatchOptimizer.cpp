#include "autoroute/BatchOptimizer.h"

#include "board/Item.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "core/scoring/BoardStatistics.h"
#include "drc/DesignRulesChecker.h"
#include "logger/FRLogger.h"
#include "settings/ProfileSettings.h"

using namespace freerouting::logger;

#include <limits>
#include <queue>

namespace freerouting::autoroute {

using geometry::planar::FloatPoint;

// ─── ctor / factory ────────────────────────────────────────────────────────

BatchOptimizer::BatchOptimizer(board::RoutingBoard* p_board,
                               const settings::RouterSettings& p_settings)
    : board_(p_board), settings_(p_settings)
{
}

// Java parity: normalizeAlgorithm — if the stored algorithm id doesn't match
// our id, log a warning and reset it.
static void normalize_algorithm(settings::RouterSettings& settings,
                                 const std::string& optimizer_id)
{
    if (settings.optimizer.algorithm.value_or("") != optimizer_id) {
        std::string msg =
            "The algorithm '" + settings.optimizer.algorithm.value_or("(none)") +
            "' is not supported by the batch autorouter. The default algorithm '" +
            optimizer_id + "' will be used instead.";
        FRLogger::instance().warn(msg);
        settings.optimizer.algorithm = optimizer_id;
    }
}

std::unique_ptr<BatchOptimizer> BatchOptimizer::create_for_headless(
    board::RoutingBoard* p_board,
    const settings::RouterSettings& p_settings)
{
    auto opt = std::make_unique<BatchOptimizer>(p_board, p_settings);
    normalize_algorithm(opt->settings_, opt->get_id());
    return opt;
}

// ─── containsOnlyUnfixedTraces ─────────────────────────────────────────────

bool BatchOptimizer::contains_only_unfixed_traces(
    const std::vector<board::Item*>& item_list)
{
    for (board::Item* item : item_list) {
        if (!item) continue;
        if (item->is_user_fixed()) return false;
        if (dynamic_cast<board::Trace*>(item) == nullptr) return false;
    }
    return true;
}

// ─── evaluatePreFlightGuards ───────────────────────────────────────────────

std::string BatchOptimizer::evaluate_pre_flight_guards(
    const core::scoring::BoardStatistics& stats) const
{
    if (settings_.optimizer.enable_preflight_guards.has_value() &&
        settings_.optimizer.enable_preflight_guards.value() == false) {
        return {};
    }

    // Guard 1: incomplete connections
    if (stats.incomplete_connections() > 0) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
            "the board has %d unrouted connection(s) (optimizer only runs on completely routed boards)",
            stats.incomplete_connections());
        return buf;
    }

    float initial_score = const_cast<core::scoring::BoardStatistics&>(stats)
                              .get_optimizer_score(settings_);

    // Guard 2: zero vias + near-optimal trace length
    if (stats.via_total_count() == 0) {
        if (initial_score >= 950.0f) {
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                "the board has no vias to eliminate and initial optimizer score (%.2f) is already >= 950.00",
                initial_score);
            return buf;
        }
        // bounds check: within 5% of theoretical minimum
        // BoardStatisticsBounds stores minTraceLengthMm; access via stats.bounds_ is private,
        // so we use the public total_length_mm() and skip the bounds sub-check here —
        // the bounds are only available when BoardStatisticsBoundsCalculator has run (T421).
        // Java parity: same guard, but bounds may be null → skip when null.
    }

    // Guard 3: score at theoretical ceiling
    if (initial_score >= 995.0f) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
            "the initial optimizer score (%.2f) is already at or near theoretical maximum (995.00)",
            initial_score);
        return buf;
    }

    // Guard 4: all vias are mandatory layer transitions
    if (board_ != nullptr && are_all_vias_mandatory_layer_transitions(board_)) {
        return "all vias on the board are mandatory layer transitions between SMD pins "
               "that cannot be eliminated";
    }

    return {};
}

// ─── areAllViasMandatoryLayerTransitions ───────────────────────────────────

bool BatchOptimizer::are_all_vias_mandatory_layer_transitions(board::RoutingBoard* routing_board)
{
    auto vias = routing_board->get_vias();
    if (vias.empty()) return false;

    for (board::Via* via : vias) {
        if (via->is_user_fixed()) continue;
        if (via->net_count() == 0) return false;

        int net_no = via->get_net_no(0);
        board::ItemSet connected = via->get_connected_set(net_no, true);

        std::vector<board::Pin*> smd_pins;
        bool only_smd_pins_and_traces = true;

        for (board::Item* item : connected) {
            if (auto* pin = dynamic_cast<board::Pin*>(item)) {
                if (pin->first_layer() == pin->last_layer()) {
                    smd_pins.push_back(pin);
                } else {
                    only_smd_pins_and_traces = false;
                    break;
                }
            } else if (auto* v = dynamic_cast<board::Via*>(item)) {
                if (v != via) {
                    only_smd_pins_and_traces = false;
                    break;
                }
            } else if (dynamic_cast<board::Trace*>(item) == nullptr) {
                only_smd_pins_and_traces = false;
                break;
            }
        }

        if (!only_smd_pins_and_traces || smd_pins.size() < 2) return false;

        int first_layer = smd_pins[0]->first_layer();
        bool crosses_layers = false;
        for (board::Pin* pin : smd_pins) {
            if (pin->first_layer() != first_layer) {
                crosses_layers = true;
                break;
            }
        }
        if (!crosses_layers) return false;
    }
    return true;
}

// ─── calculateIncompleteCount ──────────────────────────────────────────────

int BatchOptimizer::calculate_incomplete_count(board::RoutingBoard* routing_board)
{
    settings::DesignRulesCheckerSettings drc_settings{};
    drc::DesignRulesChecker temp_drc(routing_board, drc_settings);
    temp_drc.calculate_all_incompletes();
    return temp_drc.get_incomplete_count();
}

// ─── ReadSortedRouteItems ──────────────────────────────────────────────────

BatchOptimizer::ReadSortedRouteItems::ReadSortedRouteItems(board::RoutingBoard* p_board)
    : board_(p_board),
      min_item_coor_(static_cast<double>(std::numeric_limits<int>::min()),
                     static_cast<double>(std::numeric_limits<int>::min())),
      min_item_layer_(-1)
{
}

board::Item* BatchOptimizer::ReadSortedRouteItems::next()
{
    board::Item* result = nullptr;
    FloatPoint current_min_coor(static_cast<double>(std::numeric_limits<int>::max()),
                                static_cast<double>(std::numeric_limits<int>::max()));
    int current_min_layer = std::numeric_limits<int>::max();

    // Pass 1: scan vias (prefer over traces at same location, Java parity)
    for (board::Item* raw_item : board_->get_items()) {
        auto* current_via = dynamic_cast<board::Via*>(raw_item);
        if (!current_via) continue;
        if (current_via->is_user_fixed()) continue;

        FloatPoint via_center = current_via->get_center().to_float();
        int via_min_layer = current_via->first_layer();

        // Must be strictly after min_item_coor_ / min_item_layer_ in scan order
        bool after_min =
            via_center.x > min_item_coor_.x ||
            (via_center.x == min_item_coor_.x &&
             (via_center.y > min_item_coor_.y ||
              (via_center.y == min_item_coor_.y && via_min_layer > min_item_layer_)));
        if (!after_min) continue;

        // Is it before the current candidate?
        bool before_current =
            via_center.x < current_min_coor.x ||
            (via_center.x == current_min_coor.x &&
             (via_center.y < current_min_coor.y ||
              (via_center.y == current_min_coor.y && via_min_layer < current_min_layer)));
        if (before_current) {
            current_min_coor = via_center;
            current_min_layer = via_min_layer;
            result = current_via;
        }
    }

    // Pass 2: scan traces — vias at the same location already win (result != nullptr)
    for (board::Item* raw_item : board_->get_items()) {
        auto* current_trace = dynamic_cast<board::Trace*>(raw_item);
        if (!current_trace) continue;
        if (current_trace->is_shove_fixed()) continue;

        FloatPoint first_fp = current_trace->first_corner().to_float();
        FloatPoint last_fp  = current_trace->last_corner().to_float();

        // Java: use the lexicographically larger corner for sorting
        FloatPoint compare_corner;
        if (first_fp.x < last_fp.x ||
            (first_fp.x == last_fp.x && first_fp.y < last_fp.y)) {
            compare_corner = last_fp;
        } else {
            compare_corner = first_fp;
        }
        int trace_layer = current_trace->get_layer();

        bool after_min =
            compare_corner.x > min_item_coor_.x ||
            (compare_corner.x == min_item_coor_.x &&
             (compare_corner.y > min_item_coor_.y ||
              (compare_corner.y == min_item_coor_.y && trace_layer > min_item_layer_)));
        if (!after_min) continue;

        bool before_current =
            compare_corner.x < current_min_coor.x ||
            (compare_corner.x == current_min_coor.x &&
             (compare_corner.y < current_min_coor.y ||
              (compare_corner.y == current_min_coor.y && trace_layer < current_min_layer)));
        if (!before_current) continue;

        // Java: skip traces that are directly connected to a non-fixed via
        // (the via is a higher-priority candidate for the same connection)
        bool connected_to_via = false;
        auto contacts = current_trace->get_normal_contacts();
        for (board::Item* contact : contacts) {
            if (dynamic_cast<board::Via*>(contact) != nullptr && !contact->is_user_fixed()) {
                connected_to_via = true;
                break;
            }
        }
        if (connected_to_via) continue;

        current_min_coor = compare_corner;
        current_min_layer = trace_layer;
        result = current_trace;
    }

    min_item_coor_  = current_min_coor;
    min_item_layer_ = current_min_layer;
    return result;
}

// ─── prepareCandidateItems ─────────────────────────────────────────────────

std::vector<int> BatchOptimizer::prepare_candidate_items()
{
    std::vector<int> item_ids;
    sorted_route_items_ = std::make_unique<ReadSortedRouteItems>(board_);

    autoroute::ItemSelectionStrategy strategy = settings_.optimizer.item_selection_strategy
        .value_or(autoroute::ItemSelectionStrategy::SEQUENTIAL);

    if (strategy == autoroute::ItemSelectionStrategy::PRIORITIZED && !result_map_.empty()) {
        // Prioritized: items with prior results first (sorted by improvement), then the rest
        std::vector<int> non_prioritized;
        // Use a min-heap that pops in ascending order (== least-improved first; Java's PQ is also min)
        std::priority_queue<ItemRouteResult,
                            std::vector<ItemRouteResult>,
                            std::greater<ItemRouteResult>> pq;

        for (board::Item* item = sorted_route_items_->next(); item != nullptr;
             item = sorted_route_items_->next()) {
            auto it = result_map_.find(item->get_id());
            if (it != result_map_.end()) {
                pq.push(it->second);
            } else {
                non_prioritized.push_back(item->get_id());
            }
        }

        while (!pq.empty()) {
            item_ids.push_back(pq.top().item_id());
            pq.pop();
        }
        item_ids.insert(item_ids.end(), non_prioritized.begin(), non_prioritized.end());
    } else {
        for (board::Item* item = sorted_route_items_->next(); item != nullptr;
             item = sorted_route_items_->next()) {
            item_ids.push_back(item->get_id());
        }
    }

    sorted_route_items_.reset();
    result_map_.clear();
    return item_ids;
}

} // namespace freerouting::autoroute
