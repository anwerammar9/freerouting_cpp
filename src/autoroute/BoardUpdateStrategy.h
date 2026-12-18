#pragma once

#include <string>

namespace freerouting {
namespace autoroute {

/**
 * Strategy for updating the board during autorouting.
 * Java autoroute/BoardUpdateStrategy.java — only GLOBAL_OPTIMAL exists in Java;
 * the C++ GREEDY/HYBRID constants were invented and have been removed (T707).
 */
enum class BoardUpdateStrategy {
    GLOBAL_OPTIMAL
};

std::string to_string(BoardUpdateStrategy strategy);

} // namespace autoroute
} // namespace freerouting
