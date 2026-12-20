#pragma once

#include <string>

#include "settings/RoutingCostSettings.h"

namespace freerouting::core::scoring {

class BoardStatistics;

/**
 * An immutable, per-component breakdown of a single board-score calculation. Port of Java
 * core.scoring.BoardScoreBreakdown.
 *
 * rawScore = maximumScore - unroutedConnectionsPenalty - clearanceViolationsPenalty - bendsPenalty
 *            - traceLengthCost - viasCost; normalizedScore = max(0, rawScore / maximumScore) * 1000.
 */
class BoardScoreBreakdown
{
public:
    /**
     * Computes the breakdown of p_stats with p_weights. Throws std::invalid_argument when a scoring weight
     * is unset (Java IllegalArgumentException). Java BoardScoreBreakdown.of.
     */
    static BoardScoreBreakdown of(const BoardStatistics& p_stats, const settings::RoutingCostSettings& p_weights);

    /** A concise human-readable summary. Java toSummaryString. */
    std::string to_summary_string() const;

    /** The theoretical maximum score: maximumConnections x unroutedNetPenalty. */
    const float maximum_score;
    const float unrouted_connections_penalty;
    const float clearance_violations_penalty;
    const float bends_penalty;
    const float trace_length_cost;
    const float vias_cost;
    const float total_penalties;
    const float total_costs;
    const float raw_score;
    const float normalized_score;
    /** The weight configuration used to compute this breakdown. */
    const settings::RoutingCostSettings weights;

    // Statistics used as input.
    const int max_connections;
    const int incomplete_connections;
    const int clearance_violations;
    const int bend_count;
    const float total_trace_length_mm;
    const int via_count;

private:
    BoardScoreBreakdown(const settings::RoutingCostSettings& p_weights, int p_max_connections,
        int p_incomplete_connections, int p_clearance_violations, int p_bend_count, float p_total_trace_length_mm,
        int p_via_count);

    static void validate_weights(const settings::RoutingCostSettings& p_weights);
};

} // namespace freerouting::core::scoring
