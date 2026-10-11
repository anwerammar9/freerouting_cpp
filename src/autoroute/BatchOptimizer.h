#pragma once

#include "autoroute/ItemRouteResult.h"
#include "autoroute/NamedAlgorithm.h"
#include "autoroute/NamedAlgorithmType.h"
#include "geometry/planar/Point.h"
#include "settings/RouterSettings.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace freerouting::board {
class RoutingBoard;
class Item;
class Via;
class Trace;
class Pin;
} // namespace freerouting::board

namespace freerouting::core::scoring {
class BoardStatistics;
} // namespace freerouting::core::scoring

namespace freerouting::autoroute {

/**
 * Port of Java app.freerouting.autoroute.pipeline.BatchOptimizer.
 * T412: structure, ctor, preflight guards, candidate preparation, ReadSortedRouteItems.
 */
class BatchOptimizer : public NamedAlgorithm {
public:
    explicit BatchOptimizer(board::RoutingBoard* p_board,
                            const settings::RouterSettings& p_settings);

    /** Creates the canonical optimizer for a headless routing job. Java BatchOptimizer.createForHeadless. */
    static std::unique_ptr<BatchOptimizer> create_for_headless(
        board::RoutingBoard* p_board,
        const settings::RouterSettings& p_settings);

    /** Returns true if the optimizer has timed out. Java isTimedOut(). */
    bool is_timed_out() const { return is_timed_out_; }

    /** Sets the deadline (epoch ms). Zero/negative means no deadline. */
    void set_deadline_ms(int64_t p_deadline_ms) { deadline_ms_ = p_deadline_ms; }

    /** Java containsOnlyUnfixedTraces(). */
    static bool contains_only_unfixed_traces(const std::vector<board::Item*>& item_list);

    /**
     * Evaluates preflight guards: returns a non-empty reason string when the optimizer
     * should be skipped, or empty string when it is safe to proceed.
     * Java evaluatePreFlightGuards(BoardStatistics).
     */
    std::string evaluate_pre_flight_guards(
        const core::scoring::BoardStatistics& stats) const;

    /**
     * Checks if all vias on the board are mandatory layer transitions between SMD pins.
     * Java areAllViasMandatoryLayerTransitions(RoutingBoard).
     */
    static bool are_all_vias_mandatory_layer_transitions(board::RoutingBoard* board);

    /**
     * Calculates incomplete connection count via DRC ratsnest.
     * Java calculateIncompleteCount(RoutingBoard).
     */
    static int calculate_incomplete_count(board::RoutingBoard* board);

    // NamedAlgorithm interface
    std::string get_id() const override { return "freerouting-optimizer"; }
    std::string get_name() const override { return "Freerouting Optimizer"; }
    std::string get_version() const override { return "1.0"; }
    std::string get_description() const override { return "Freerouting Optimizer v1.0"; }
    NamedAlgorithmType get_type() const override { return NamedAlgorithmType::OPTIMIZER; }

    geometry::planar::FloatPoint get_current_position() const { return current_position_; }

    board::RoutingBoard* get_board() const { return board_; }
    const settings::RouterSettings& get_settings() const { return settings_; }

public:
    /**
     * Iterates board items in ascending-x / ascending-y / ascending-layer order,
     * preferring vias over traces at the same location.
     * Java inner class ReadSortedRouteItems.
     */
    class ReadSortedRouteItems {
    public:
        ReadSortedRouteItems(board::RoutingBoard* p_board);

        /** Returns the next item in sorted order, or nullptr when exhausted. */
        board::Item* next();

        geometry::planar::FloatPoint get_current_position() const { return min_item_coor_; }

    private:
        board::RoutingBoard* board_;
        geometry::planar::FloatPoint min_item_coor_;
        int min_item_layer_ = -1;
    };

    /**
     * Prepares the ordered list of candidate item IDs for one optimizer pass.
     * Java prepareCandidateItems().
     */
    std::vector<int> prepare_candidate_items();

protected:
    board::RoutingBoard* board_;
    settings::RouterSettings settings_;

    // Sorted item reader; valid only during prepare_candidate_items().
    std::unique_ptr<ReadSortedRouteItems> sorted_route_items_;

    bool use_increased_ripup_costs_ = false;
    double min_cumulative_trace_length_ = 0.0;
    int total_items_optimized_ = 0;
    int64_t deadline_ms_ = 0;
    bool is_timed_out_ = false;
    float best_score_ = 0.0f;
    int best_incomplete_count_ = 0;
    int best_clearance_violation_count_ = 0;

    std::map<int, ItemRouteResult> result_map_;
    geometry::planar::FloatPoint current_position_{0.0f, 0.0f};
};

} // namespace freerouting::autoroute
