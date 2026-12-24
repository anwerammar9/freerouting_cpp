#pragma once

#include <string>

namespace freerouting::board {

class RoutingBoard;

/**
 * Compares two routing boards for parity (units, bounding box, layers, components, pins, net classes, nets,
 * traces, vias, areas, padstacks, packages, trace lengths). Mirrors Java board/state/BoardComparator; the report
 * text and its line order (Java HashMap / case-insensitive TreeMap iteration) are reproduced.
 */
class BoardComparator
{
public:
    BoardComparator() = delete;

    /** Java ComparisonResult. */
    struct ComparisonResult
    {
        bool are_equal = false;
        std::string report;
    };

    /** Java compare(board1, board2, epsilonMm). */
    static ComparisonResult compare(const RoutingBoard& p_board1, const RoutingBoard& p_board2, double p_epsilon_mm);
};

} // namespace freerouting::board
