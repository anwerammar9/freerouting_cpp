#include "autoroute/BatchOptimizer.h"

#include "autoroute/AutoroutePassRunner.h"
#include "autoroute/BatchAutorouter.h"
#include "board/Item.h"
#include "board/ItemSet.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "core/scoring/BoardStatistics.h"
#include "datastructures/Stoppable.h"
#include "drc/DesignRulesChecker.h"
#include "logger/FRLogger.h"
#include "settings/ProfileSettings.h"

using namespace freerouting::logger;

#include <chrono>
#include <ctime>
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

// ─── T413: opt_route_pass ─────────────────────────────────────────────────

namespace {

int64_t current_epoch_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // unnamed namespace

float BatchOptimizer::opt_route_pass(int pass_no, bool with_preferred_directions)
{
    core::scoring::BoardStatistics stats_before(board_);
    min_cumulative_trace_length_ = stats_before.total_weighted_trace_length();
    std::vector<int> candidate_item_ids = prepare_candidate_items();

    // Java parity: maxItems limit check
    if (settings_.optimizer.max_items.has_value() && settings_.optimizer.max_items.value() > 0) {
        int remaining = settings_.optimizer.max_items.value() - total_items_optimized_;
        if (remaining <= 0) {
            FRLogger::instance().info(
                "Max items limit reached (" +
                std::to_string(settings_.optimizer.max_items.value()) +
                "). Stopping optimizer.");
            return 0.0f;
        }
        if (static_cast<int>(candidate_item_ids.size()) > remaining) {
            candidate_item_ids.resize(static_cast<size_t>(remaining));
        }
    }

    if (candidate_item_ids.empty()) return 0.0f;

    // T423 will parallelize; for now run sequentially (equivalent to 1 thread).
    int max_consecutive_failures = (pass_no == 1)
        ? settings_.optimizer.max_consecutive_failures_pass1.value_or(12)
        : settings_.optimizer.max_consecutive_failures.value_or(50);

    std::string pass_id =
        "BatchOptRoute.opt_route_pass #" + std::to_string(pass_no) +
        " with " + std::to_string(candidate_item_ids.size()) + " items, " +
        std::to_string(stats_before.via_total_count()) + " vias and " +
        std::to_string(static_cast<int>(stats_before.total_trace_length())) +
        " trace length running on 1 thread(s).";

    FRLogger::instance().trace_entry(pass_id);

    // Best board across all items: Java uses a CandidateResult (WorkerBoardState);
    // T423 adds per-worker board copies. Here we apply improvements in-place
    // and track the best improvement fraction.
    int consecutive_failures = 0;
    bool stopped_or_timed_out = false;
    bool early_stop = false;
    float winning_improvement = 0.0f;
    bool any_improvement = false;

    for (int item_id : candidate_item_ids) {
        if (deadline_ms_ > 0 && current_epoch_ms() >= deadline_ms_) {
            FRLogger::instance().info("Optimizer stage timed out.");
            is_timed_out_ = true;
            stopped_or_timed_out = true;
            break;
        }
        if (thread_ != nullptr && thread_->is_stop_requested()) {
            stopped_or_timed_out = true;
            break;
        }

        // Locate the item on the current board by id
        board::Item* item = nullptr;
        for (board::Item* it : board_->get_items()) {
            if (it && it->get_id() == item_id) { item = it; break; }
        }
        if (!item) continue;

        ++total_items_optimized_;
        current_position_ = get_item_position(item);

        ItemRouteResult result = opt_route_item_on_board(
            board_, item, min_cumulative_trace_length_,
            with_preferred_directions, use_increased_ripup_costs_,
            thread_, deadline_ms_, settings_);

        result_map_.emplace(result.item_id(), result);

        if (result.improved()) {
            consecutive_failures = 0;
            // Update min_cumulative_trace_length_ from board after improvement
            min_cumulative_trace_length_ =
                core::scoring::BoardStatistics(board_).total_weighted_trace_length();
            any_improvement = true;
            winning_improvement = result.improvement_percentage();
        } else {
            ++consecutive_failures;
            if (consecutive_failures >= max_consecutive_failures) {
                FRLogger::instance().info(
                    "Stopping optimization pass #" + std::to_string(pass_no) +
                    " early after " + std::to_string(consecutive_failures) +
                    " consecutive items could not be improved.");
                early_stop = true;
                break;
            }
        }
    }

    float route_improved = any_improvement ? winning_improvement : 0.0f;

    if (use_increased_ripup_costs_ && route_improved == 0.0f) {
        use_increased_ripup_costs_ = false;
        route_improved = -1.0f; // Java parity: force loop to continue
    }

    double pass_duration = FRLogger::instance().trace_exit(pass_id);
    (void)stopped_or_timed_out;
    (void)early_stop;

    core::scoring::BoardStatistics stats_after(board_);
    FRLogger::instance().info(
        "Optimizer pass #" + std::to_string(pass_no) +
        " completed in " + std::to_string(pass_duration) + " seconds with score " +
        FRLogger::format_score(
            stats_after.get_optimizer_score(settings_),
            stats_after.incomplete_connections(),
            stats_after.clearance_violation_count()));

    return route_improved;
}

// ─── T413: opt_route_item ─────────────────────────────────────────────────

ItemRouteResult BatchOptimizer::opt_route_item(board::Item* item, bool with_preferred_directions)
{
    double baseline = min_cumulative_trace_length_ > 0
        ? min_cumulative_trace_length_
        : core::scoring::BoardStatistics(board_).total_weighted_trace_length();

    return opt_route_item_on_board(
        board_, item, baseline,
        with_preferred_directions, use_increased_ripup_costs_,
        thread_, deadline_ms_, settings_);
}

// ─── T413: opt_route_item_on_board ────────────────────────────────────────

ItemRouteResult BatchOptimizer::opt_route_item_on_board(
    board::RoutingBoard* routing_board,
    board::Item* item,
    double baseline_trace_length,
    bool with_preferred_directions,
    bool use_increased_ripup_costs,
    datastructures::Stoppable* thread,
    int64_t deadline_ms,
    const settings::RouterSettings& settings)
{
    core::scoring::BoardStatistics stats_before(routing_board);
    double baseline = baseline_trace_length > 0
        ? baseline_trace_length
        : stats_before.total_weighted_trace_length();

    int incomplete_before = calculate_incomplete_count(routing_board);

    // Build the set of items to rip up: item + its contiguous unfixed trace neighbours
    board::ItemSet ripped_items;
    ripped_items.insert(item);

    if (auto* current_trace = dynamic_cast<board::Trace*>(item)) {
        // Java: check start contacts then end contacts, each once
        board::ItemSet start_contacts = current_trace->get_start_contacts();
        std::vector<board::Item*> start_vec(start_contacts.begin(), start_contacts.end());
        if (contains_only_unfixed_traces(start_vec)) {
            for (board::Item* it : start_vec) ripped_items.insert(it);
        }
        board::ItemSet end_contacts = current_trace->get_end_contacts();
        std::vector<board::Item*> end_vec(end_contacts.begin(), end_contacts.end());
        if (contains_only_unfixed_traces(end_vec)) {
            for (board::Item* it : end_vec) ripped_items.insert(it);
        }
    }

    // Expand ripped_items to full connection sets
    board::ItemSet ripped_connections;
    for (board::Item* ripped : ripped_items) {
        auto conn = ripped->get_connection_items(board::Item::StopConnectionOption::NONE);
        ripped_connections.insert(conn.begin(), conn.end());
    }

    // If any connection item is user-fixed, bail out
    for (board::Item* it : ripped_connections) {
        if (it->is_user_fixed()) {
            return ItemRouteResult(item->get_id());
        }
    }

    // Remove ripped connections and combine dangling traces
    std::vector<board::Item*> ripped_vec(ripped_connections.begin(), ripped_connections.end());
    routing_board->remove_items(ripped_vec);
    for (int i = 0; i < item->net_count(); ++i) {
        routing_board->combine_traces(item->get_net_no(i));
    }

    // Build a temporary BatchAutorouter for re-routing
    int ripup_costs = settings.get_start_ripup_costs();
    if (use_increased_ripup_costs && settings.optimizer.additional_ripup_cost_factor_at_start.has_value()) {
        ripup_costs *= settings.optimizer.additional_ripup_cost_factor_at_start.value();
    }
    if (dynamic_cast<board::Trace*>(item) != nullptr && settings.optimizer.trace_ripup_cost_factor.has_value()) {
        ripup_costs = static_cast<int>(
            std::round(settings.optimizer.trace_ripup_cost_factor.value() *
                       static_cast<double>(ripup_costs)));
    }

    int max_autoroute_passes = settings.optimizer.max_autoroute_passes.value_or(1);

    BatchAutorouter router;
    router.set_board_ptr(routing_board);
    router.set_settings(settings);
    router.set_thread(thread);
    router.set_start_ripup_costs(ripup_costs);
    router.set_trace_pull_tight_accuracy(settings.get_trace_pull_tight_accuracy());

    AutoroutePassRunner pass_runner(&router);

    bool still_unrouted = true;
    int current_pass = 1;
    while (still_unrouted
           && (thread == nullptr || !thread->is_stop_requested())
           && current_pass <= max_autoroute_passes)
    {
        still_unrouted = pass_runner.run_single_thread(current_pass);
        ++current_pass;
    }
    router.remove_tails(board::Item::StopConnectionOption::NONE);

    core::scoring::BoardStatistics stats_after(routing_board);
    int incomplete_after = calculate_incomplete_count(routing_board);

    ItemRouteResult result(
        item->get_id(),
        stats_before.via_total_count(),
        stats_after.via_total_count(),
        baseline,
        stats_after.total_weighted_trace_length(),
        incomplete_before,
        incomplete_after);

    bool route_improved =
        (thread == nullptr || !thread->is_stop_requested()) &&
        (deadline_ms <= 0 || current_epoch_ms() < deadline_ms) &&
        result.improved();
    result.update_improved(route_improved);
    return result;
}

// ─── T413: get_item_position ──────────────────────────────────────────────

geometry::planar::FloatPoint BatchOptimizer::get_item_position(board::Item* item)
{
    if (auto* via = dynamic_cast<board::Via*>(item)) {
        return via->get_center().to_float();
    }
    if (auto* trace = dynamic_cast<board::Trace*>(item)) {
        return trace->first_corner().to_float();
    }
    return {0.0, 0.0};
}

} // namespace freerouting::autoroute
