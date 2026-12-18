#pragma once

#include <string>

namespace freerouting {
namespace autoroute {

/**
 * Strategy for selecting items during route optimization.
 * Java autoroute/ItemSelectionStrategy.java — SEQUENTIAL and PRIORITIZED only;
 * C++ RANDOM had no Java counterpart and has been removed (T707).
 */
enum class ItemSelectionStrategy {
    SEQUENTIAL,   ///< Process items in ascending-x/y/layer scan order
    PRIORITIZED   ///< Process items via a priority queue (score-driven)
};

std::string to_string(ItemSelectionStrategy strategy);

constexpr bool uses_priority_selection(ItemSelectionStrategy strategy)
{
    return strategy == ItemSelectionStrategy::PRIORITIZED;
}

} // namespace autoroute
} // namespace freerouting
