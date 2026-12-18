#pragma once

#include <memory>
#include <string>

namespace freerouting::board {
class RoutingBoard;
}

namespace freerouting::autoroute {

class BatchAutorouter;

/**
 * Owns fanout, autoroute-pass, stagnation, and final-board lifecycle decisions.
 * Port of Java app.freerouting.autoroute.pipeline.AutorouteBatchLoop.
 */
class AutorouteBatchLoop
{
public:
    // Constants imported from Java BatchAutorouter (static final fields).
    static constexpr int STOP_AT_PASS_MINIMUM            = 8;
    static constexpr int STOP_AT_PASS_MODULO             = 4;
    static constexpr int MAXIMUM_TRIES_ON_THE_SAME_BOARD = 3;
    static constexpr int BOARD_RANK_LIMIT                = 30; // BoardHistory::MAX_HISTORY_SIZE
    static constexpr int STAGNATION_PASS_LIMIT           = 10;
    static constexpr int FANOUT_RECOVERY_STAGNATION_PASSES = 3;
    static constexpr float STAGNATION_SCORE_THRESHOLD    = 0.5f;

    explicit AutorouteBatchLoop(BatchAutorouter* router);

    /**
     * Runs the full autoroute session: fanout pre-pass, pass loop, restore cycle,
     * stagnation detection, and final best-board restore.
     * Port of Java AutorouteBatchLoop.run().
     * Returns true if the router finished without being cancelled or timed out.
     */
    bool run();

    /**
     * Java `job.board = router.board` (AutorouteBatchLoop 598): the board the router ended on.
     * When the loop restored a board from the history it owns that board; this hands the
     * ownership to the caller (nullptr when the router still works on the board it was given).
     */
    std::unique_ptr<board::RoutingBoard> release_restored_board() { return std::move(restored_board_); }

private:
    BatchAutorouter* router_;
    // Keeps ownership of a board that was restored from BoardHistory mid-loop.
    std::unique_ptr<board::RoutingBoard> restored_board_;

    bool is_stop_requested() const;
    void request_stop();

    int calculate_incomplete_count() const;
    void remove_tails();
    bool autoroute_pass(int pass_no);
    std::string build_unrouted_connections_report() const;
};

} // namespace freerouting::autoroute
