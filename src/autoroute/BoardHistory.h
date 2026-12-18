#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace freerouting::board {
class RoutingBoard;
} // namespace freerouting::board

namespace freerouting::autoroute {

/**
 * Records, manages, and ranks board snapshots generated during routing.
 * Port of Java autoroute/BoardHistory.java.
 *
 * Each entry stores a deep copy of the board (instead of Java's serialised bytes).
 * Scoring is provided via a callback to avoid a circular dep on freerouting_scoring.
 */
class BoardHistory
{
public:
    static constexpr int MAX_HISTORY_SIZE = 30;

    using ScoreFn = std::function<float(const board::RoutingBoard&)>;

    /**
     * p_score_fn computes the score for a board snapshot.
     * Callers must pass `[&settings](const RoutingBoard& b){ return
     *   BoardStatistics(&b).calculateScore(settings.scoring); }` or similar.
     */
    explicit BoardHistory(ScoreFn p_score_fn, int p_max_size = MAX_HISTORY_SIZE);

    /**
     * Add a board to history if it is not a duplicate and if it scores better than the current
     * worst entry when the history is full. Port of Java BoardHistory.add(RoutingBoard).
     */
    void add(const board::RoutingBoard& p_board);

    /** True if a board with the same hash is already in history. */
    bool contains(const board::RoutingBoard& p_board) const;

    /** Remove the entry matching p_board's hash. */
    void remove(const board::RoutingBoard& p_board);

    /**
     * Returns a deep copy of the best board whose restore count is <= p_max_allowed.
     * Pass 0 to allow any restore count (Java: restoreBestBoard calls restoreBoard(0)).
     * Returns nullptr if no qualifying entry exists.
     * Port of Java BoardHistory.restoreBoard(int).
     */
    std::unique_ptr<board::RoutingBoard> restore_board(int p_max_allowed_restore_count);

    /** Restore the highest-scoring board regardless of restore count. */
    std::unique_ptr<board::RoutingBoard> restore_best_board() { return restore_board(0); }

    /** Highest score of all entries, 0 if empty. Port of Java BoardHistory.getMaxScore(). */
    float get_max_score() const;

    /** 1-based rank of p_board in the current history, or -1 if not found. */
    int get_rank(const board::RoutingBoard& p_board) const;

    /** Number of entries in history. */
    int size() const { return static_cast<int>(entries_.size()); }

    /** Discard all saved snapshots. */
    void clear() { entries_.clear(); }

private:
    struct Entry
    {
        std::unique_ptr<board::RoutingBoard> board;
        uint64_t hash;
        float score;
        int restore_count = 0;
    };

    ScoreFn score_fn_;
    int max_size_;
    std::vector<Entry> entries_;
};

} // namespace freerouting::autoroute
