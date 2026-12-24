#pragma once

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "autoroute/AutorouteAttemptResult.h"
#include "autoroute/AutorouteControl.h"
#include "board/Item.h"
#include "board/ItemSet.h"
#include "geometry/planar/FloatLine.h"
#include "settings/RouterSettings.h"

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::board {
class RoutingBoard;
}

namespace freerouting::datastructures {
class Stoppable;
}

namespace freerouting::autoroute {
class AutorouteConnectionRouter;
}

namespace freerouting::autoroute {

/**
 * Port of Java app.freerouting.autoroute.pipeline.BatchAutorouter.
 * Routing pass execution is driven by AutorouteBatchLoop (T408a/T408b).
 */
class BatchAutorouter {
public:
    static constexpr int TIME_LIMIT_TO_PREVENT_ENDLESS_LOOP = 1000;

    BatchAutorouter();
    ~BatchAutorouter();

    void set_board(board::RoutingBoard* p_board);
    void set_settings(const settings::RouterSettings& p_settings);

    std::vector<board::Item*> get_autoroute_items() const;
    /** Java-faithful port of getAutorouteItems(board): planes first, then signals. */
    std::vector<board::Item*> get_autoroute_items_for_pass(board::RoutingBoard* board) const;
    int count_incomplete_connections() const;
    int count_nets_to_route() const;
    /** Alias used by AutoroutePassRunner to match Java calculateIncompleteCount. */
    /**
     * Java BatchAutorouter.calculateIncompleteCount(board): the incomplete connections of the DRC
     * ratsnest (DesignRulesChecker.calculateAllIncompletes) of the router's current board.
     */
    int calculate_incomplete_count() const;

    /**
     * Delegates to connection_router_.route(). Java parity: BatchAutorouter.autorouteItem.
     * Must only be called after connection_router_ is initialized (i.e., set_board was called).
     */
    AutorouteAttemptResult autoroute_item(
        board::Item* item,
        int route_net_no,
        board::ItemSet& ripped_item_list,
        std::map<board::Item*, int>& ripup_costs,
        int ripup_pass_no);

    /**
     * Removes tail traces and pull-tights. Java parity: BatchAutorouter.removeTails.
     */
    void remove_tails(board::Item::StopConnectionOption p_option);

    void mark_net_routed(int p_net_no) { routed_nets_.insert(p_net_no); }
    int count_nets_routed() const { return static_cast<int>(routed_nets_.size()); }

    std::string to_string() const { return "BatchAutorouter"; }

    /** Java parity: BatchAutorouter.buildUnroutedConnectionsReport(). */
    std::string build_unrouted_connections_report() const;

    // --- Fields / accessors used by AutorouteConnectionRouter (Java parity) ---

    board::RoutingBoard* get_board() const { return board_; }
    /** Sets the board; does NOT take ownership. T409 will pass it via the RoutingJob. */
    void set_board_ptr(board::RoutingBoard* p_board) { board_ = p_board; }

    settings::RouterSettings* get_settings() const { return settings_.get(); }

    datastructures::Stoppable* get_thread() const { return thread_; }
    void set_thread(datastructures::Stoppable* p_thread) { thread_ = p_thread; }
    /**
     * Java this.job: the routing job whose phase metrics and current pass the stage records (RoutingResultManifest).
     * nullptr (tests, direct use): nothing is recorded. Not owned.
     */
    core::RoutingJob* get_job() const { return job_; }
    void set_job(core::RoutingJob* p_job) { job_ = p_job; }

    const std::vector<ExpansionCostFactor>& get_trace_costs() const { return trace_costs_; }
    void set_trace_costs(std::vector<ExpansionCostFactor> p_costs) { trace_costs_ = std::move(p_costs); }

    /**
     * The trace-cost part of the Java BatchAutorouter constructor: with preferred directions the
     * per-layer factors come from RouterSettings.getTraceCosts(); without them every layer gets
     * (preferred, preferred). Needs set_board/set_board_ptr and set_settings first.
     */
    void init_trace_costs(bool p_with_preferred_directions);

    /**
     * Java BatchAutorouter(RoutingJob): removeUnconnectedVias = !isFanoutEnabled(), preferred
     * directions on, startRipupCosts from the settings, pull-tight accuracy (500 when unset).
     * Needs set_board and set_settings first.
     */
    void apply_job_settings();

    int get_start_ripup_costs() const { return start_ripup_costs_; }
    void set_start_ripup_costs(int p_value) { start_ripup_costs_ = p_value; }

    int get_trace_pull_tight_accuracy() const { return trace_pull_tight_accuracy_; }
    void set_trace_pull_tight_accuracy(int p_value) { trace_pull_tight_accuracy_ = p_value; }

    bool is_remove_unconnected_vias() const { return remove_unconnected_vias_; }

    /** Java isFanoutTimedOut(): set by the fanout pre-pass of AutorouteBatchLoop. */
    bool is_fanout_timed_out() const { return fanout_timed_out_; }
    void set_fanout_timed_out(bool p_value) { fanout_timed_out_ = p_value; }
    void set_remove_unconnected_vias(bool p_value) { remove_unconnected_vias_ = p_value; }

    bool is_retain_autoroute_database() const { return retain_autoroute_database_; }

    void set_air_line(std::optional<geometry::planar::FloatLine> p_airline)
    {
        air_line_ = std::move(p_airline);
    }

    int get_total_items_routed() const { return total_items_routed_; }
    void increment_total_items_routed() { ++total_items_routed_; }

    /** Always false in production (Java system property "freerouting.benchmark.profile"). */
    static bool is_benchmark_profile_enabled() { return false; }

    /** No-op profiling stubs (benchmark mode only in Java). */
    void add_profile_maze_search_nanos(int64_t /*nanos*/) {}
    void add_profile_opt_changed_area_nanos(int64_t /*nanos*/) {}

    /**
     * Strict-DRC enforcement: removes new traces/vias (id > max_item_id_before) that carry
     * clearance violations and returns FAILED; returns nullopt when the connection is clean.
     * Port of Java BatchAutorouter.enforceStrictDrc (lines 307-332).
     */
    static std::optional<AutorouteAttemptResult> enforce_strict_drc(
        board::RoutingBoard* board, int route_net_no, int max_item_id_before);

private:
    board::RoutingBoard* board_ = nullptr;
    std::unique_ptr<AutorouteControl> control_;
    std::unique_ptr<settings::RouterSettings> settings_;
    std::set<int> routed_nets_;

    datastructures::Stoppable* thread_ = nullptr;
    core::RoutingJob* job_ = nullptr;
    std::vector<ExpansionCostFactor> trace_costs_;
    int start_ripup_costs_ = 1;
    int trace_pull_tight_accuracy_ = 500;
    bool remove_unconnected_vias_ = true;
    bool fanout_timed_out_ = false;
    bool retain_autoroute_database_ = false;
    std::optional<geometry::planar::FloatLine> air_line_;
    std::unique_ptr<AutorouteConnectionRouter> connection_router_;
    int total_items_routed_ = 0;
};

} // namespace freerouting::autoroute
