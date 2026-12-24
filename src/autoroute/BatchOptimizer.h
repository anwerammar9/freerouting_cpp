#pragma once

#include <atomic>

#include "drc/DesignRulesChecker.h"

#include "autoroute/ItemRouteResult.h"
#include "autoroute/NamedAlgorithm.h"
#include "autoroute/NamedAlgorithmType.h"
#include "geometry/planar/Point.h"
#include "settings/RouterSettings.h"

#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::board {
class RoutingBoard;
class Item;
class Via;
class Trace;
class Pin;
} // namespace freerouting::board

namespace freerouting::datastructures {
class Stoppable;
} // namespace freerouting::datastructures

namespace freerouting::core::scoring {
class BoardStatistics;
} // namespace freerouting::core::scoring

namespace freerouting::autoroute {

/**
 * Port of Java app.freerouting.autoroute.pipeline.BatchOptimizer.
 * T412: structure, ctor, preflight guards, candidate preparation, ReadSortedRouteItems.
 * T413: opt_route_pass, opt_route_item, opt_route_item_on_board, get_item_position.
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

    /** The job thread (Java BatchOptimizer(job): super(job.thread, ...)); nullptr: never stopped. */
    void set_thread(datastructures::Stoppable* p_thread) { thread_ = p_thread; }
    /**
     * Java this.job: the routing job whose phase metrics and current pass the stage records (RoutingResultManifest).
     * nullptr (tests, direct use): nothing is recorded. Not owned.
     */
    core::RoutingJob* get_job() const { return job_; }
    void set_job(core::RoutingJob* p_job) { job_ = p_job; }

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

    /**
     * Main optimizer entry point: runs passes until max_passes, max_items, timeout, or threshold.
     * Java runBatchLoop().
     */
    void run_batch_loop();

    /**
     * Java `this.job.board = this.board` (BatchOptimizer 561/796): the incumbent board when the
     * optimizer switched to a board copy it owns; nullptr when it still works on the input board.
     */
    std::unique_ptr<board::RoutingBoard> release_owned_board() { return std::move(owned_board_); }

    /**
     * Returns non-empty rejection reason when the candidate board should be discarded,
     * or empty string when it is accepted (score improved, no DRC/connectivity regression).
     * Java optimizerCandidateRejectionReason().
     */
    static std::string optimizer_candidate_rejection_reason(
        int incumbent_incomplete_count,
        int incumbent_clearance_violation_count,
        float incumbent_optimizer_score,
        const core::scoring::BoardStatistics& candidate,
        float candidate_optimizer_score);

    /**
     * Runs one optimization pass over all candidate items.
     * Returns improvement fraction [0,1] or -1 to force the loop to continue.
     * Java optRoutePass(int, boolean).
     */
    float opt_route_pass(int pass_no, bool with_preferred_directions);

    /**
     * Tries to re-route connections containing item on the optimizer's board.
     * Java optRouteItem(Item, boolean).
     */
    ItemRouteResult opt_route_item(board::Item* item, bool with_preferred_directions);

    /**
     * Static core: rips item's connection, re-routes it, returns a scored result.
     * Java optRouteItemOnBoard(RoutingJob, RoutingBoard, Item, double, bool, bool,
     *                          StoppableThread, Long).
     */
    /**
     * The values opt_route_item_on_board measures on the board before it rips the item. Every
     * candidate of a pass starts from a copy of the same baseline board, so the pass measures
     * them once on the baseline (C++ only; result-neutral, checked with FREEROUTING_VERIFY_CACHES=1).
     */
    struct BaselineMetrics
    {
        int via_total_count = 0;
        float total_weighted_trace_length = 0.0f;
        int incomplete_count = 0;
        /** Per-net incomplete counts of the baseline: a candidate recounts only the nets it changed. */
        drc::DesignRulesChecker::IncompleteSnapshot incompletes;
    };

    static BaselineMetrics measure_baseline(board::RoutingBoard* routing_board);

    static ItemRouteResult opt_route_item_on_board(
        board::RoutingBoard* routing_board,
        board::Item* item,
        double baseline_trace_length,
        bool with_preferred_directions,
        bool use_increased_ripup_costs,
        datastructures::Stoppable* thread,
        int64_t deadline_ms,
        const settings::RouterSettings& settings,
        const BaselineMetrics* p_baseline_metrics = nullptr);

    /**
     * Returns the representative FloatPoint of an item for progress display.
     * Java getItemPosition(Item).
     */
    static geometry::planar::FloatPoint get_item_position(board::Item* item);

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
    /** Restores board_ from best_board_ (Java restoreIncumbentBoard). */
    void restore_incumbent_board();

    board::RoutingBoard* board_;          // non-owning (points at owned_board_ after first restore)
    settings::RouterSettings settings_;
    datastructures::Stoppable* thread_ = nullptr;
    core::RoutingJob* job_ = nullptr;

    std::unique_ptr<board::RoutingBoard> best_board_;
    // Holds ownership of restored board copies so board_ stays valid.
    std::unique_ptr<board::RoutingBoard> owned_board_;

    // Sorted item reader; valid only during prepare_candidate_items().
    std::unique_ptr<ReadSortedRouteItems> sorted_route_items_;

    bool use_increased_ripup_costs_ = false;
    double min_cumulative_trace_length_ = 0.0;
    int total_items_optimized_ = 0;
    int64_t deadline_ms_ = 0;
    bool is_timed_out_ = false;
    /** Java workerCpuNanos: the CPU time of the candidate workers in the current session. */
    std::atomic<long long> worker_cpu_nanos_{0};
    float best_score_ = 0.0f;
    int best_incomplete_count_ = 0;
    int best_clearance_violation_count_ = 0;

    std::map<int, ItemRouteResult> result_map_;
    geometry::planar::FloatPoint current_position_{0.0f, 0.0f};
};

} // namespace freerouting::autoroute
