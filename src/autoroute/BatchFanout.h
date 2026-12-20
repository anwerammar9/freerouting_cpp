#pragma once

// Port of Java autoroute/pipeline/BatchFanout.java: sequences the SMD fanout pre-pass of the batch
// autorouter. Components with more SMD pins come first; inside a component the pins are ordered by
// fanout.pin_sorting_order. Every pass calls RoutingBoard::fanout for each pin with growing ripup
// costs and per-pin time limits until nothing new is fanned out, the board stops changing or the
// pass count, item count or timeout limits are hit.

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/ProgressThrottler.h"
#include "core/scoring/BoardStatistics.h"
#include "geometry/planar/Point.h"

namespace freerouting::board {
class Component;
class Pin;
class RoutingBoard;
} // namespace freerouting::board

namespace freerouting::datastructures {
class Stoppable;
} // namespace freerouting::datastructures

namespace freerouting::settings {
class RouterSettings;
} // namespace freerouting::settings

namespace freerouting::autoroute {

class BatchFanout
{
public:
    /**
     * Java record EscapeStatistics: how many SMD pins are escaped (connected to a violation-free
     * trace or via, or to a via with such a trace).
     */
    struct EscapeStatistics
    {
        int total_smd_pins = 0;
        int escaped_count = 0;
        double escaped_percentage = 0.0;

        /** Java EscapeStatistics.fromBoardStatistics. */
        static EscapeStatistics from_board_statistics(const core::scoring::BoardStatistics& p_stats);
        /** Java toString: "%d/%d (%.1f%%)". */
        std::string to_string() const;
    };

    /** Java record FanoutPassStatus. p_board_statistics is only valid during the callback. */
    struct FanoutPassStatus
    {
        int pass_no = 0;
        int ripup_costs = 0;
        int total_pins = 0;
        int pins_to_go = 0;
        int routed_count = 0;
        int not_routed_count = 0;
        int insert_error_count = 0;
        int extra_vias_this_pass = 0;
        int extra_vias_total = 0;
        long long pass_duration_millis = 0;
        const core::scoring::BoardStatistics* board_statistics = nullptr;
        bool pass_completed = false;
        EscapeStatistics escape_statistics;
    };

    /** Java record FanoutRunSummary. */
    struct FanoutRunSummary
    {
        int completed_pass_count = 0;
        long long total_duration_millis = 0;
        EscapeStatistics escape_statistics;
        bool is_timed_out = false;
    };

    /** Java interface FanoutProgressListener. */
    using FanoutProgressListener = std::function<void(const FanoutPassStatus&)>;

    /** Java BatchFanout.fanoutBoard(board, settings, thread[, listener]). */
    static FanoutRunSummary fanout_board(board::RoutingBoard* p_board, settings::RouterSettings* p_settings,
                                         datastructures::Stoppable* p_thread,
                                         const FanoutProgressListener& p_progress_listener = {});

    /** Number of pins fanned out (or attempted) so far. Java public field totalItemsFanouted. */
    int total_items_fanouted = 0;

private:
    struct SortedPin;
    struct SortedComponent;

    BatchFanout(board::RoutingBoard* p_board, settings::RouterSettings* p_settings,
                datastructures::Stoppable* p_thread);

    int fanout_pass(int p_pass_no, const FanoutProgressListener& p_progress_listener);

    void maybe_publish_progress(const FanoutProgressListener& p_listener, int p_pass_no, int p_ripup_costs,
                                int p_pins_to_go, int p_routed_count, int p_not_routed_count,
                                int p_insert_error_count, int p_extra_vias_this_pass, bool p_pass_completed,
                                int64_t p_pass_start, core::scoring::BoardStatistics* p_progress_stats);

    void publish_progress(const FanoutProgressListener& p_listener, int p_pass_no, int p_ripup_costs,
                          int p_pins_to_go, int p_routed_count, int p_not_routed_count, int p_insert_error_count,
                          int p_extra_vias_this_pass, const EscapeStatistics& p_escape_statistics,
                          bool p_pass_completed, int64_t p_pass_start,
                          const core::scoring::BoardStatistics* p_board_statistics);

    datastructures::Stoppable* thread_;
    board::RoutingBoard* routing_board_;
    settings::RouterSettings* settings_;
    /** Java SortedSet<Component>: more SMD pins first, then by component id. */
    std::vector<SortedComponent> sorted_components_;
    int total_smd_pin_count_ = 0;
    int already_connected_pin_count_ = 0;
    /** Java ProgressThrottler progressThrottler = new ProgressThrottler(1000). */
    core::ProgressThrottler progress_throttler_{1000};
    int last_not_routed_count_ = 0;
    int extra_vias_total_ = 0;
    std::optional<int64_t> deadline_ms_;
    bool is_timed_out_ = false;
};

} // namespace freerouting::autoroute
