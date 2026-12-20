#include "core/scoring/BoardScoreBreakdown.h"

#include <algorithm>
#include <stdexcept>

#include "core/scoring/BoardStatistics.h"
#include "datastructures/JavaFormat.h"

namespace freerouting::core::scoring {

namespace {

float maximum_score_of(const settings::RoutingCostSettings& p_weights, int p_max_connections)
{
    return static_cast<float>(p_max_connections) * *p_weights.unrouted_net_penalty;
}

} // namespace

BoardScoreBreakdown::BoardScoreBreakdown(const settings::RoutingCostSettings& p_weights, int p_max_connections,
    int p_incomplete_connections, int p_clearance_violations, int p_bend_count, float p_total_trace_length_mm,
    int p_via_count)
    : maximum_score(maximum_score_of(p_weights, p_max_connections))
    , unrouted_connections_penalty(static_cast<float>(p_incomplete_connections) * *p_weights.unrouted_net_penalty)
    , clearance_violations_penalty(static_cast<float>(p_clearance_violations) * *p_weights.clearance_violation_penalty)
    , bends_penalty(static_cast<float>(p_bend_count) * *p_weights.bend_penalty)
    , trace_length_cost(static_cast<float>(p_total_trace_length_mm * *p_weights.default_preferred_direction_trace_cost))
    , vias_cost(static_cast<float>(p_via_count * *p_weights.via_costs))
    , total_penalties(unrouted_connections_penalty + clearance_violations_penalty + bends_penalty)
    , total_costs(trace_length_cost + vias_cost)
    , raw_score(maximum_score - total_penalties - total_costs)
    , normalized_score(maximum_score > 0 ? std::max(0.0f, raw_score / maximum_score) * 1000.0f : 0.0f)
    , weights(p_weights)
    , max_connections(p_max_connections)
    , incomplete_connections(p_incomplete_connections)
    , clearance_violations(p_clearance_violations)
    , bend_count(p_bend_count)
    , total_trace_length_mm(p_total_trace_length_mm)
    , via_count(p_via_count)
{
}

BoardScoreBreakdown BoardScoreBreakdown::of(const BoardStatistics& p_stats, const settings::RoutingCostSettings& p_weights)
{
    validate_weights(p_weights);
    // Java reads the nullable Integer/Float fields with "!= null ? value : 0"; the C++ fields are 0 for null.
    return BoardScoreBreakdown(p_weights, p_stats.maximum_connections(), p_stats.incomplete_connections(),
        p_stats.clearance_violation_count(), p_stats.bend_count(), p_stats.total_trace_length(), p_stats.via_count());
}

void BoardScoreBreakdown::validate_weights(const settings::RoutingCostSettings& p_weights)
{
    if (!p_weights.unrouted_net_penalty.has_value())
    {
        throw std::invalid_argument("weights.unroutedNetPenalty must not be null");
    }
    if (!p_weights.clearance_violation_penalty.has_value())
    {
        throw std::invalid_argument("weights.clearanceViolationPenalty must not be null");
    }
    if (!p_weights.bend_penalty.has_value())
    {
        throw std::invalid_argument("weights.bendPenalty must not be null");
    }
    if (!p_weights.default_preferred_direction_trace_cost.has_value())
    {
        throw std::invalid_argument("weights.defaultPreferredDirectionTraceCost must not be null");
    }
    if (!p_weights.via_costs.has_value())
    {
        throw std::invalid_argument("weights.viaCosts must not be null");
    }
}

std::string BoardScoreBreakdown::to_summary_string() const
{
    using datastructures::java_format_fixed;
    // The Java text block keeps 4 spaces of indentation at the start of each of its 3 lines.
    return "    score=" + java_format_fixed(normalized_score, 1) + "/1000 (raw=" + java_format_fixed(raw_score, 0) + "/"
        + java_format_fixed(maximum_score, 0) + ") |     unrouted=" + std::to_string(incomplete_connections) + "\u00d7"
        + java_format_fixed(*weights.unrouted_net_penalty, 0) + "=" + java_format_fixed(unrouted_connections_penalty, 0)
        + " | violations=" + std::to_string(clearance_violations) + "\u00d7"
        + java_format_fixed(*weights.clearance_violation_penalty, 0) + "="
        + java_format_fixed(clearance_violations_penalty, 0) + " | bends=" + std::to_string(bend_count) + "\u00d7"
        + java_format_fixed(*weights.bend_penalty, 1) + "=" + java_format_fixed(bends_penalty, 0)
        + " |     length=" + java_format_fixed(total_trace_length_mm, 1) + "mm\u00d7"
        + java_format_fixed(*weights.default_preferred_direction_trace_cost, 2) + "="
        + java_format_fixed(trace_length_cost, 0) + " | vias=" + std::to_string(via_count) + "\u00d7"
        + java_format_fixed(static_cast<double>(*weights.via_costs), 0) + "=" + java_format_fixed(vias_cost, 0);
}

} // namespace freerouting::core::scoring
