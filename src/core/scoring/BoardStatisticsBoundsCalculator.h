#pragma once

#include "core/scoring/BoardStatisticsBounds.h"

namespace freerouting::board {
class RoutingBoard;
}

namespace freerouting::core::scoring {

/**
 * Computes board-only lower bounds for optimizer scoring.
 * Port of Java BoardStatisticsBoundsCalculator (268 lines): MST per net.
 */
class BoardStatisticsBoundsCalculator
{
public:
    BoardStatisticsBoundsCalculator() = delete;

    static BoardStatisticsBounds calculate(const board::RoutingBoard& board);
};

} // namespace freerouting::core::scoring
