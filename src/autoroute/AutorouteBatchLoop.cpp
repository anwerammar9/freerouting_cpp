#include "autoroute/AutorouteBatchLoop.h"

#include <cstdio>

#include "autoroute/BatchFanout.h"
#include "autoroute/AutorouteRuntimeMetrics.h"
#include "core/RoutingJob.h"
#include "core/RoutingResultManifest.h"
#include <algorithm>
#include <chrono>
#include <optional>
#include "board/Pin.h"

#include <limits>

#include "autoroute/AutoroutePassRunner.h"
#include "autoroute/BatchAutorouter.h"
#include "autoroute/BoardHistory.h"
#include "autoroute/PerformanceProfiler.h"
#include "board/Item.h"
#include "board/Layer.h"
#include "board/RoutingBoard.h"
#include "core/scoring/BoardStatistics.h"
#include "datastructures/Stoppable.h"
#include "settings/RouterSettings.h"

namespace freerouting::autoroute {

namespace {

/** Java (float) (Duration.between(start, Instant.now()).toMillis() / 1000.0). */
float elapsed_seconds_since(std::chrono::system_clock::time_point p_start)
{
    const auto millis =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now() - p_start).count();
    return static_cast<float>(static_cast<double>(millis) / 1000.0);
}

} // namespace

AutorouteBatchLoop::AutorouteBatchLoop(BatchAutorouter* router)
    : router_(router)
{
}

// Java checks and requests the auto-router stop level here (isStopAutoRouterRequested / requestStopAutoRouter):
// a pass limit or stagnation stops the routing stage only, the optimization stage still runs. Java's
// `job.state == TIMED_OUT -> requestStopAutoRouter()` at the top of the pass loop is covered by the job timeout
// monitor, which requests a full stop (RoutingJobSchedulerActionThread).
bool AutorouteBatchLoop::is_stop_requested() const
{
    auto* thread = router_->get_thread();
    return thread != nullptr && thread->is_stop_auto_router_requested();
}

void AutorouteBatchLoop::request_stop()
{
    auto* thread = router_->get_thread();
    if (thread != nullptr)
        thread->request_stop_auto_router();
}

int AutorouteBatchLoop::calculate_incomplete_count() const
{
    return router_->calculate_incomplete_count();
}

void AutorouteBatchLoop::remove_tails()
{
    router_->remove_tails(board::Item::StopConnectionOption::NONE);
}

bool AutorouteBatchLoop::autoroute_pass(int pass_no)
{
    return AutoroutePassRunner(router_).run_single_thread(pass_no);
}

std::string AutorouteBatchLoop::build_unrouted_connections_report() const
{
    return router_->build_unrouted_connections_report();
}

bool AutorouteBatchLoop::run()
{
    auto* board    = router_->get_board();
    auto* settings = router_->get_settings();

    // --- anyRoutable check (Java lines 47–59) ---
    bool any_routable = false;
    for (int i = 0; i < settings->get_layer_count(); ++i)
    {
        if (settings->get_layer_active(i)
            && board->get_layer_structure().get_layer(i)->is_signal)
        {
            any_routable = true;
            break;
        }
    }
    if (!any_routable)
        return false;

    // --- BoardHistory (Java line 79) ---
    // ScoreFn lambda captures settings by pointer (stable lifetime; settings outlives the lambda).
    BoardHistory bh(
        [settings](const board::RoutingBoard& b) {
            return core::scoring::BoardStatistics(
                const_cast<board::RoutingBoard*>(&b)).get_router_score(*settings);
        });

    // --- SMD fanout pre-pass (Java lines 95–257) ---
    logger::FRLogger::instance().debug(
        std::string("Checking fanout pre-pass. settings.fanout.enabled=")
        + (settings->is_fanout_enabled() ? "true" : "false")
        + ", smdPins=" + std::to_string(board->get_smd_pins().size()));
    // Java fanoutStageStart / fanoutStageCpuStart / fanoutBeforeStats (only recorded with a job in C++).
    core::RoutingJob* job = router_->get_job();
    std::chrono::system_clock::time_point fanout_stage_start{};
    float fanout_stage_cpu_start = -1.0f;
    std::optional<core::scoring::BoardStatistics> fanout_before_stats;
    if (settings->is_fanout_enabled() && job != nullptr)
    {
        fanout_stage_start = std::chrono::system_clock::now();
        fanout_stage_cpu_start = AutorouteRuntimeMetrics::current_thread_cpu_seconds();
        fanout_before_stats.emplace(board);
    }
    if (settings->is_fanout_enabled())
    {
        const std::vector<board::Pin*> smd_pins = board->get_smd_pins();
        if (smd_pins.empty())
        {
            logger::FRLogger::instance().info(
                "Fanout stage is enabled but skipped because the board has no SMD pins.");
        }
        else
        {
            // Count the pins that actually need fanout: BatchFanout only processes SMD pins that
            // belong to a net; among those, the already connected ones need nothing.
            int net_connected_smd_pins = 0;
            int already_connected_at_start = 0;
            for (board::Pin* pin : smd_pins)
            {
                if (pin->net_count() > 0)
                {
                    ++net_connected_smd_pins;
                    if (pin->get_unconnected_set(pin->get_net_no(0)).empty())
                    {
                        ++already_connected_at_start;
                    }
                }
            }
            const float fanout_cpu_seconds_start = AutorouteRuntimeMetrics::current_thread_cpu_seconds();
            const float fanout_allocated_mb_start = AutorouteRuntimeMetrics::current_thread_allocated_mb();
            float fanout_peak_heap_mb_observed = AutorouteRuntimeMetrics::current_heap_usage_mb();
            const int pins_to_fanout = net_connected_smd_pins - already_connected_at_start;
            logger::FRLogger::instance().info(
                "Fanout stage started on board '" + std::to_string(board->state_hash()) + "' with "
                + std::to_string(pins_to_fanout) + " of " + std::to_string(smd_pins.size())
                + " SMD pins needing fanout (" + std::to_string(already_connected_at_start)
                + " already connected, " + std::to_string(smd_pins.size() - net_connected_smd_pins)
                + " netless).");
            const BatchFanout::FanoutRunSummary fanout_summary = BatchFanout::fanout_board(
                board, settings, router_->get_thread(),
                [board, &fanout_peak_heap_mb_observed](const BatchFanout::FanoutPassStatus& p_status) {
                    fanout_peak_heap_mb_observed =
                        std::max(fanout_peak_heap_mb_observed, AutorouteRuntimeMetrics::current_heap_usage_mb());
                    if (!p_status.pass_completed)
                    {
                        return;
                    }
                    char message[512];
                    std::snprintf(
                        message, sizeof(message),
                        "Fanout pass #%d on board '%llu' completed in %.2f seconds with %d SMD pin%s fanouted, "
                        "%d not routed, %d insert error%s, +%d extra via%s (%d SMD pin%s still to check in pass, "
                        "ripup costs=%d).",
                        p_status.pass_no, static_cast<unsigned long long>(board->state_hash()),
                        p_status.pass_duration_millis / 1000.0, p_status.routed_count,
                        p_status.routed_count == 1 ? "" : "s", p_status.not_routed_count,
                        p_status.insert_error_count, p_status.insert_error_count == 1 ? "" : "s",
                        p_status.extra_vias_this_pass, p_status.extra_vias_this_pass == 1 ? "" : "s",
                        p_status.pins_to_go, p_status.pins_to_go == 1 ? "" : "s", p_status.ripup_costs);
                    logger::FRLogger::instance().info(message);
                });
            router_->set_fanout_timed_out(fanout_summary.is_timed_out);
            // T618b: free the items the fanout stage removed (see the release after each routing pass).
            board->release_removed_items();

            const BatchFanout::EscapeStatistics& final_escape = fanout_summary.escape_statistics;
            const std::string completion_status = fanout_summary.is_timed_out
                ? "completed with timeout:"
                : (is_stop_requested() ? "interrupted:" : "completed:");
            // Java fanoutCpuSecondsUsed / fanoutAllocatedMb / fanoutPeakHeapMb. C++ has no per-thread allocation
            // counter: the allocation falls back to the job snapshot like Java's unavailable case; the heap is
            // the process RSS.
            const float fanout_cpu_seconds_end = AutorouteRuntimeMetrics::current_thread_cpu_seconds();
            const float fanout_allocated_mb_end = AutorouteRuntimeMetrics::current_thread_allocated_mb();
            const float fanout_cpu_seconds_used =
                (fanout_cpu_seconds_start >= 0.0f && fanout_cpu_seconds_end >= fanout_cpu_seconds_start)
                ? fanout_cpu_seconds_end - fanout_cpu_seconds_start
                : std::max(0.0f, AutorouteRuntimeMetrics::cpu_seconds_snapshot(job));
            const float fanout_allocated_mb =
                (fanout_allocated_mb_start >= 0.0f && fanout_allocated_mb_end >= fanout_allocated_mb_start)
                ? fanout_allocated_mb_end - fanout_allocated_mb_start
                : std::max(0.0f, AutorouteRuntimeMetrics::allocated_memory_mb_snapshot(job));
            float fanout_peak_heap_mb =
                std::max(fanout_peak_heap_mb_observed, AutorouteRuntimeMetrics::current_heap_usage_mb());
            fanout_peak_heap_mb = std::max(fanout_peak_heap_mb, AutorouteRuntimeMetrics::peak_heap_mb_snapshot(job));
            char summary_message[512];
            std::snprintf(summary_message, sizeof(summary_message),
                          "Fanout stage %s started with %d total SMD pins, completed in %.2f seconds, "
                          "escaped pins: %d/%d (%.1f%%), using %.2f total CPU seconds, "
                          "%.2f GB total allocated, and %.1f MB peak heap usage.",
                          completion_status.c_str(), final_escape.total_smd_pins,
                          fanout_summary.total_duration_millis / 1000.0, final_escape.escaped_count,
                          final_escape.total_smd_pins, final_escape.escaped_percentage, fanout_cpu_seconds_used,
                          fanout_allocated_mb / 1024.0f, fanout_peak_heap_mb);
            logger::FRLogger::instance().info(summary_message);
        }
    }
    if (fanout_before_stats)
    {
        core::ManifestPhaseDetail& phase = core::result_phase_metrics(*job).fanout;
        phase.before = core::ManifestPhaseSnapshot{};
        phase.before->board_statistics = std::move(*fanout_before_stats);
        phase.before->score_source = "not_applicable";
        phase.after = core::ManifestPhaseSnapshot{};
        phase.after->board_statistics.emplace(router_->get_board());
        phase.after->score_source = "not_applicable";
        phase.duration_seconds = elapsed_seconds_since(fanout_stage_start);
        const float fanout_stage_cpu_end = AutorouteRuntimeMetrics::current_thread_cpu_seconds();
        if (fanout_stage_cpu_start >= 0.0f && fanout_stage_cpu_end >= fanout_stage_cpu_start)
        {
            phase.cpu_seconds = fanout_stage_cpu_end - fanout_stage_cpu_start;
        }
    }

    // --- Unrouted count and router-enabled check (Java lines 259–285) ---
    const bool is_router_enabled =
        settings->get_run_router()
        && (!settings->autorouter.max_passes.has_value()
            || *settings->autorouter.max_passes >= 0);

    // Java autorouterStageStart / autorouterCpuStart / autorouterAllocatedStart / autorouterBeforeStats and the
    // "Auto-routing stage started" line (recorded with a job in C++).
    std::chrono::system_clock::time_point autorouter_stage_start{};
    float autorouter_cpu_start = -1.0f;
    float autorouter_allocated_start = -1.0f;
    std::optional<core::scoring::BoardStatistics> autorouter_before_stats;
    if (is_router_enabled && job != nullptr)
    {
        const int current_unrouted = calculate_incomplete_count();
        autorouter_stage_start = std::chrono::system_clock::now();
        autorouter_cpu_start = AutorouteRuntimeMetrics::current_thread_cpu_seconds();
        autorouter_allocated_start = AutorouteRuntimeMetrics::current_thread_allocated_mb();
        autorouter_before_stats.emplace(board);
        const float router_score_before =
            core::scoring::BoardStatistics(*autorouter_before_stats).get_router_score(job->router_settings);
        char message[512];
        std::snprintf(message, sizeof(message),
                      "Auto-routing stage started on board '%llu' with baseline score %.2f for %d unrouted item%s.",
                      static_cast<unsigned long long>(board->state_hash()), router_score_before, current_unrouted,
                      current_unrouted == 1 ? "" : "s");
        logger::FRLogger::instance().info(message);
    }

    bool continue_autorouting = is_router_enabled;

    int current_pass                    = 1;
    int consecutive_no_improvement_passes = 0;
    bool fanout_recovery_applied        = false;
    float last_best_score               = -std::numeric_limits<float>::infinity();
    float global_best_score             = -std::numeric_limits<float>::infinity();
    int pass_of_best_score              = 0;
    int incomplete_count_at_best_score  = 0;

    // --- Main while loop (Java lines 301–570) ---
    while (continue_autorouting && !is_stop_requested())
    {
        // TIMED_OUT maps to job.state check; without a RoutingJob reference we skip it.

        // Max-passes guard (Java lines 319–324).
        if (settings->autorouter.max_passes.has_value()
            && *settings->autorouter.max_passes > 0
            && current_pass > *settings->autorouter.max_passes)
        {
            request_stop();
            break;
        }

        if (job != nullptr)
        {
            job->set_current_pass(current_pass);
        }

        // Snapshot board into history (Java line 331).
        bh.add(*board);

        // Run one routing pass (Java line 340).
        continue_autorouting = autoroute_pass(current_pass);
        // T618b: Java's garbage collector frees the items the pass removed; here the board owns them until this
        // point, where no AutorouteEngine is alive and no ripped item list survives the pass.
        board->release_removed_items();

        // Compute score after this pass (Java lines 342–343).
        core::scoring::BoardStatistics stats_after(board);
        float score_after = stats_after.get_router_score(*settings);
        int incomplete_after = stats_after.incomplete_connections();

        // --- Restore cycle (Java lines 345–391) ---
        if (bh.size() >= STOP_AT_PASS_MINIMUM || is_stop_requested())
        {
            if ((current_pass % STOP_AT_PASS_MODULO == 0
                 && current_pass >= STOP_AT_PASS_MINIMUM)
                || is_stop_requested())
            {
                // Strict > so equally-scored boards do NOT trigger a restore.
                if (bh.get_max_score() > score_after)
                {
                    auto board_to_restore =
                        bh.restore_board(MAXIMUM_TRIES_ON_THE_SAME_BOARD);
                    if (board_to_restore == nullptr)
                    {
                        request_stop();
                        break;
                    }

                    int restore_rank = bh.get_rank(*board_to_restore);
                    if (restore_rank > BOARD_RANK_LIMIT)
                    {
                        request_stop();
                        break;
                    }

                    // Replace active board with the restored snapshot.
                    restored_board_ = std::move(board_to_restore);
                    router_->set_board_ptr(restored_board_.get());
                    board = router_->get_board();

                    consecutive_no_improvement_passes = 0;
                    core::scoring::BoardStatistics restored_stats(board);
                    score_after    = restored_stats.get_router_score(*settings);
                    incomplete_after = restored_stats.incomplete_connections();
                    last_best_score = score_after;
                }
            }
        }

        // --- Stagnation detection (Java lines 459–564) ---
        if (current_pass >= STOP_AT_PASS_MINIMUM && continue_autorouting)
        {
            // Pass-local counter: resets after board restores (Java lines 471–524).
            if (score_after > last_best_score + STAGNATION_SCORE_THRESHOLD)
            {
                consecutive_no_improvement_passes = 0;
                last_best_score = score_after;
            }
            else
            {
                ++consecutive_no_improvement_passes;

                // One-time fanout recovery: remove tails when score plateaus with remaining
                // incompletes, giving the router a chance to escape pre-fanout dead-ends.
                if (settings->is_fanout_enabled()
                    && !fanout_recovery_applied
                    && incomplete_after > 0
                    && consecutive_no_improvement_passes >= FANOUT_RECOVERY_STAGNATION_PASSES)
                {
                    remove_tails();
                    core::scoring::BoardStatistics recovery_stats(board);
                    score_after      = recovery_stats.get_router_score(*settings);
                    incomplete_after = recovery_stats.incomplete_connections();
                    last_best_score  = score_after;
                    consecutive_no_improvement_passes = 0;
                    fanout_recovery_applied = true;
                }

                if (consecutive_no_improvement_passes >= STAGNATION_PASS_LIMIT)
                {
                    request_stop();
                    break;
                }
            }

            // Global best tracker: not reset by board restores (Java lines 526–554).
            if (score_after > global_best_score + STAGNATION_SCORE_THRESHOLD)
            {
                global_best_score              = score_after;
                pass_of_best_score             = current_pass;
                incomplete_count_at_best_score = incomplete_after;
            }
            else if ((current_pass - pass_of_best_score) >= STAGNATION_PASS_LIMIT)
            {
                request_stop();
                break;
            }
        }
        else if (incomplete_after == 0 && score_after > STAGNATION_SCORE_THRESHOLD)
        {
            // Board fully routed with a positive score — reset pass-local stagnation counter
            // so we don't stagnate on a board that is genuinely done (Java lines 556–563).
            consecutive_no_improvement_passes = 0;
            last_best_score = score_after;
        }

        // Increment pass counter (Java lines 567–569).
        if (continue_autorouting && !is_stop_requested())
            ++current_pass;
    }

    // --- Final best-board restore (Java lines 572–596) ---
    // Ensure we finish with the best board seen during this routing session.
    {
        float final_score = core::scoring::BoardStatistics(board).get_router_score(*settings);
        float best_score  = bh.get_max_score();
        if (best_score > final_score)
        {
            auto best_board = bh.restore_best_board();
            if (best_board != nullptr)
            {
                restored_board_ = std::move(best_board);
                router_->set_board_ptr(restored_board_.get());
                board = router_->get_board();
            }
        }
    }

    // --- Tail cleanup when routing finished cleanly and fanout was used (Java lines 604–610) ---
    // Java: wasRouterRun && !(router.removeUnconnectedVias || continueAutorouting || stop)
    const bool was_router_run =
        settings->get_run_router()
        && (!settings->autorouter.max_passes.has_value()
            || *settings->autorouter.max_passes >= 0);
    if (was_router_run
        && !router_->is_remove_unconnected_vias()
        && !continue_autorouting
        && !is_stop_requested())
    {
        remove_tails();
    }

    if (is_router_enabled && autorouter_before_stats)
    {
        core::scoring::BoardStatistics autorouter_after_stats(router_->get_board());
        core::ManifestPhaseDetail& phase = core::result_phase_metrics(*job).autorouter;
        phase.before = core::ManifestPhaseSnapshot::from_board_statistics(&*autorouter_before_stats,
                                                                          &job->router_settings, "current");
        phase.before->score = phase.before->router_score;
        phase.after = core::ManifestPhaseSnapshot::from_board_statistics(&autorouter_after_stats,
                                                                         &job->router_settings, "current");
        phase.after->score = phase.after->router_score;
        phase.passes_completed = std::max(0, current_pass);
        phase.duration_seconds = elapsed_seconds_since(autorouter_stage_start);
        const float autorouter_cpu_end = AutorouteRuntimeMetrics::current_thread_cpu_seconds();
        if (autorouter_cpu_start >= 0.0f && autorouter_cpu_end >= autorouter_cpu_start)
        {
            phase.cpu_seconds = autorouter_cpu_end - autorouter_cpu_start;
        }
        const float autorouter_allocated_end = AutorouteRuntimeMetrics::current_thread_allocated_mb();
        if (autorouter_allocated_start >= 0.0f && autorouter_allocated_end >= autorouter_allocated_start)
        {
            phase.total_allocated_gb = (autorouter_allocated_end - autorouter_allocated_start) / 1024.0f;
        }
        phase.peak_heap_mb = AutorouteRuntimeMetrics::peak_heap_mb_snapshot(job);
    }
    // TaskStateChangedEvent (events wiring deferred to T409).
    (void)incomplete_count_at_best_score; // used in Java stagnation log message (not yet ported)

    bh.clear();

    PerformanceProfiler::print_results();
    PerformanceProfiler::reset();

    return !is_stop_requested();
}

} // namespace freerouting::autoroute
