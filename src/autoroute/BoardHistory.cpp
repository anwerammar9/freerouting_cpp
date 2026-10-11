#include "autoroute/BoardHistory.h"
#include "board/RoutingBoard.h"

#include <algorithm>
#include <limits>

namespace freerouting::autoroute {

BoardHistory::BoardHistory(ScoreFn p_score_fn, int p_max_size)
    : score_fn_(std::move(p_score_fn))
    , max_size_(p_max_size)
{
}

void BoardHistory::add(const board::RoutingBoard& p_board)
{
    if (contains(p_board))
    {
        return;
    }

    float new_score = score_fn_(p_board);

    if (static_cast<int>(entries_.size()) >= max_size_)
    {
        int worst_idx = 0;
        float worst_score = entries_[0].score;
        for (int i = 1; i < static_cast<int>(entries_.size()); ++i)
        {
            if (entries_[i].score < worst_score)
            {
                worst_score = entries_[i].score;
                worst_idx = i;
            }
        }
        if (new_score <= worst_score)
        {
            return;
        }
        entries_.erase(entries_.begin() + worst_idx);
    }

    Entry e;
    e.board = p_board.deep_copy();
    e.hash = p_board.state_hash();
    e.score = new_score;
    e.restore_count = 0;
    entries_.push_back(std::move(e));
}

bool BoardHistory::contains(const board::RoutingBoard& p_board) const
{
    uint64_t h = p_board.state_hash();
    for (const auto& e : entries_)
    {
        if (e.hash == h)
        {
            return true;
        }
    }
    return false;
}

void BoardHistory::remove(const board::RoutingBoard& p_board)
{
    uint64_t h = p_board.state_hash();
    for (auto it = entries_.begin(); it != entries_.end(); ++it)
    {
        if (it->hash == h)
        {
            entries_.erase(it);
            return;
        }
    }
}

std::unique_ptr<board::RoutingBoard> BoardHistory::restore_board(int p_max_allowed_restore_count)
{
    if (p_max_allowed_restore_count <= 0)
    {
        p_max_allowed_restore_count = std::numeric_limits<int>::max();
    }

    std::sort(entries_.begin(), entries_.end(),
              [](const Entry& a, const Entry& b) { return a.score > b.score; });

    for (auto& e : entries_)
    {
        if (e.restore_count <= p_max_allowed_restore_count)
        {
            ++e.restore_count;
            return e.board->deep_copy();
        }
    }
    return nullptr;
}

float BoardHistory::get_max_score() const
{
    float max_score = 0.0f;
    for (const auto& e : entries_)
    {
        if (e.score > max_score)
        {
            max_score = e.score;
        }
    }
    return max_score;
}

int BoardHistory::get_rank(const board::RoutingBoard& p_board) const
{
    uint64_t h = p_board.state_hash();
    for (int i = 0; i < static_cast<int>(entries_.size()); ++i)
    {
        if (entries_[i].hash == h)
        {
            return i + 1;
        }
    }
    return -1;
}

} // namespace freerouting::autoroute
