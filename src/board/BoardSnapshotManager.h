#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace freerouting::board {

class RoutingBoard;

/**
 * Manages a rolling history of board snapshots for the autoroute undo stack.
 * Port of Java BoardSnapshotManager / RoutingBoardUndoFacade.
 */
class BoardSnapshotManager
{
public:
    static constexpr int MAX_HISTORY_SIZE = 30;

    explicit BoardSnapshotManager(RoutingBoard* p_board);

    /** Save a deep copy of the current board state. */
    void push_snapshot();

    /** Returns the most recent saved hash, or 0 if history is empty. */
    uint64_t last_hash() const;

    /** True if the current board state matches the most recently saved snapshot. */
    bool is_unchanged() const;

    /** Restore the board to the most recently saved snapshot. Returns false if history is empty. */
    bool restore_last();

    /** Discard all saved snapshots. */
    void clear();

    int size() const { return static_cast<int>(snapshots_.size()); }

private:
    RoutingBoard* board_;
    std::vector<std::unique_ptr<RoutingBoard>> snapshots_;
    std::vector<uint64_t> hashes_;
};

} // namespace freerouting::board
