#include "autoroute/AutorouteBatchLoop.h"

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

AutorouteBatchLoop::AutorouteBatchLoop(BatchAutorouter* router)
    : router_(router)
{
}

bool AutorouteBatchLoop::is_stop_requested() const
{
    auto* thread = router_->get_thread();
    return thread != nullptr && thread->is_stop_requested();
}

void AutorouteBatchLoop::request_stop()
{
    auto* thread = router_->get_thread();
    if (thread != nullptr)
        thread->request_stop();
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

    // --- SMD fanout pre-pass (Java lines 110–257) ---
    // T411: BatchFanout::fanout_board() — implement in T411.
    // The pin counting, EscapeStatistics, and phase metrics sections that wrap the
    // fanout call are also elided until T411; only the enabled/disabled guard is kept.
    if (settings->is_fanout_enabled())
    {
        // T411: call BatchFanout::fanout_board(board, settings, thread, progress_cb)
    }
    // T411: fanout phase-metrics recording (job.resultPhaseMetrics.fanout) skipped.

    // --- Unrouted count and router-enabled check (Java lines 259–285) ---
    const bool is_router_enabled =
        settings->get_run_router()
        && (!settings->autorouter.max_passes.has_value()
            || *settings->autorouter.max_passes >= 0);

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

        // Snapshot board into history (Java line 331).
        bh.add(*board);

        // Run one routing pass (Java line 340).
        continue_autorouting = autoroute_pass(current_pass);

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

    // Phase metrics (RoutingResultManifest not yet ported — skipped).
    // TaskStateChangedEvent (events wiring deferred to T409).
    (void)incomplete_count_at_best_score; // used in Java stagnation log message (not yet ported)

    bh.clear();

    PerformanceProfiler::print_results();
    PerformanceProfiler::reset();

    return !is_stop_requested();
}

} // namespace freerouting::autoroute
