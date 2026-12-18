#pragma once

#include <optional>

namespace freerouting::core::scoring {

/** Mirrors Java BoardStatisticsBounds: per-net MST lower bounds for optimizer scoring. */
struct BoardStatisticsBounds
{
    std::optional<float> min_trace_length_mm;
    std::optional<int> min_via_count;
    std::optional<int> min_bend_count;
};

} // namespace freerouting::core::scoring
