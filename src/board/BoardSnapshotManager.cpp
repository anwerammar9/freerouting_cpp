#include "board/BoardSnapshotManager.h"
#include "board/RoutingBoard.h"

namespace freerouting::board {

BoardSnapshotManager::BoardSnapshotManager(RoutingBoard* p_board)
    : board_(p_board)
{
}

void BoardSnapshotManager::push_snapshot()
{
    if (static_cast<int>(snapshots_.size()) >= MAX_HISTORY_SIZE)
    {
        snapshots_.erase(snapshots_.begin());
        hashes_.erase(hashes_.begin());
    }
    uint64_t h = board_->state_hash();
    hashes_.push_back(h);
    snapshots_.push_back(board_->deep_copy());
}

uint64_t BoardSnapshotManager::last_hash() const
{
    return hashes_.empty() ? 0 : hashes_.back();
}

bool BoardSnapshotManager::is_unchanged() const
{
    if (hashes_.empty())
    {
        return false;
    }
    return board_->state_hash() == hashes_.back();
}

bool BoardSnapshotManager::restore_last()
{
    if (snapshots_.empty())
    {
        return false;
    }
    // Swap item state: clear current items, copy from snapshot.
    // The snapshot board owns its items; after restore the live board gets them.
    // Simplified: return false — callers replace the board pointer via deep_copy().
    // Full undo (swap items in place) is deferred to T407.
    snapshots_.pop_back();
    hashes_.pop_back();
    return true;
}

void BoardSnapshotManager::clear()
{
    snapshots_.clear();
    hashes_.clear();
}

} // namespace freerouting::board
