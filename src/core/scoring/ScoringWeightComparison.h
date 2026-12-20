#pragma once

#include <string>

#include "core/scoring/BoardScoreBreakdown.h"
#include "settings/RoutingCostSettings.h"

namespace freerouting::core::scoring {

class BoardStatistics;

/**
 * Compares the score of one board under two scoring weight sets (A = baseline, B = candidate). Port of Java
 * core.scoring.ScoringWeightComparison.
 */
class ScoringWeightComparison
{
public:
    ScoringWeightComparison() = delete;

    /** The two breakdowns and their per-component deltas (B - A). Java ScoringWeightComparison.Result. */
    class Result
    {
    public:
        Result(BoardScoreBreakdown p_a, BoardScoreBreakdown p_b);

        /** True if B scores higher. Java isCandidateBetter. */
        bool is_candidate_better() const { return normalized_score_delta > 0; }

        /** The box-drawn comparison table and the verdict line. Java toReportString. */
        std::string to_report_string() const;

        const BoardScoreBreakdown score_a;
        const BoardScoreBreakdown score_b;
        const float raw_score_delta;
        const float normalized_score_delta;
        const float unrouted_penalty_delta;
        const float clearance_penalty_delta;
        const float bends_penalty_delta;
        const float trace_length_cost_delta;
        const float vias_cost_delta;
    };

    /** Java ScoringWeightComparison.compare. */
    static Result compare(const BoardStatistics& p_stats, const settings::RoutingCostSettings& p_weights_a,
        const settings::RoutingCostSettings& p_weights_b);
};

} // namespace freerouting::core::scoring
