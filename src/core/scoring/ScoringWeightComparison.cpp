#include "core/scoring/ScoringWeightComparison.h"

#include <cmath>

#include "core/scoring/BoardStatistics.h"
#include "datastructures/JavaFormat.h"

namespace freerouting::core::scoring {

namespace {

using datastructures::java_format_fixed;
using datastructures::java_pad;

/** Java "%<p_width>.<p_digits>f", with "+" for p_plus ("%+10.1f"). */
std::string fmt(double p_value, int p_digits, int p_width, bool p_plus = false)
{
    std::string text = java_format_fixed(p_value, p_digits);
    if (p_plus && text[0] != '-')
    {
        text = "+" + text;
    }
    return java_pad(text, p_width);
}

/** One "%n║ %-34s %12.1f  %12.1f  %+10.1f" row (with the 4 spaces the Java text block keeps before %n). */
std::string row(const std::string& p_label, float p_a, float p_b, float p_delta)
{
    return "    \n\u2551 " + java_pad(p_label, 34, true) + " " + fmt(p_a, 1, 12) + "  " + fmt(p_b, 1, 12) + "  "
        + fmt(p_delta, 1, 10, true);
}

/** A row with the weights "   (w: %.<d>f → %.<d>f)". */
std::string weight_row(const std::string& p_label, float p_a, float p_b, float p_delta, double p_weight_a,
    double p_weight_b, int p_weight_digits)
{
    return row(p_label, p_a, p_b, p_delta) + "   (w: " + java_format_fixed(p_weight_a, p_weight_digits) + " \u2192 "
        + java_format_fixed(p_weight_b, p_weight_digits) + ")";
}

} // namespace

ScoringWeightComparison::Result ScoringWeightComparison::compare(const BoardStatistics& p_stats,
    const settings::RoutingCostSettings& p_weights_a, const settings::RoutingCostSettings& p_weights_b)
{
    BoardScoreBreakdown breakdown_a = BoardScoreBreakdown::of(p_stats, p_weights_a);
    BoardScoreBreakdown breakdown_b = BoardScoreBreakdown::of(p_stats, p_weights_b);
    return Result(breakdown_a, breakdown_b);
}

ScoringWeightComparison::Result::Result(BoardScoreBreakdown p_a, BoardScoreBreakdown p_b)
    : score_a(p_a)
    , score_b(p_b)
    , raw_score_delta(p_b.raw_score - p_a.raw_score)
    , normalized_score_delta(p_b.normalized_score - p_a.normalized_score)
    , unrouted_penalty_delta(p_b.unrouted_connections_penalty - p_a.unrouted_connections_penalty)
    , clearance_penalty_delta(p_b.clearance_violations_penalty - p_a.clearance_violations_penalty)
    , bends_penalty_delta(p_b.bends_penalty - p_a.bends_penalty)
    , trace_length_cost_delta(p_b.trace_length_cost - p_a.trace_length_cost)
    , vias_cost_delta(p_b.vias_cost - p_a.vias_cost)
{
}

std::string ScoringWeightComparison::Result::to_report_string() const
{
    const BoardScoreBreakdown& a = score_a;
    const BoardScoreBreakdown& b = score_b;
    // Each line of the Java text blocks keeps 4 spaces of indentation in front of its "%n".
    const std::string header =
        "    \n\u2554\u2550\u2550 Scoring Weight Comparison "
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2557"
        "    \n\u2551 Board:  " + std::to_string(a.max_connections) + " connections, "
        + std::to_string(a.incomplete_connections) + " unrouted, " + std::to_string(a.clearance_violations)
        + " violations, " + std::to_string(a.bend_count) + " bends" + "    \n\u2551         total trace "
        + java_format_fixed(a.total_trace_length_mm, 1) + " mm, " + std::to_string(a.via_count) + " vias";
    const std::string table_header =
        "    \n\u2560\u2550\u2550 Component breakdown "
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550"
        "\u2563"
        "    \n\u2551 " + java_pad("", 34, true) + " " + java_pad("A (baseline)", 12) + "  "
        + java_pad("B (candidate)", 12) + "  " + java_pad("Delta", 10);
    const std::string rows = row("Maximum score", a.maximum_score, b.maximum_score, b.maximum_score - a.maximum_score)
        + weight_row("Unrouted penalty", a.unrouted_connections_penalty, b.unrouted_connections_penalty,
            unrouted_penalty_delta, *a.weights.unrouted_net_penalty, *b.weights.unrouted_net_penalty, 0)
        + weight_row("Clearance penalty", a.clearance_violations_penalty, b.clearance_violations_penalty,
            clearance_penalty_delta, *a.weights.clearance_violation_penalty, *b.weights.clearance_violation_penalty, 0)
        + weight_row("Bend penalty", a.bends_penalty, b.bends_penalty, bends_penalty_delta, *a.weights.bend_penalty,
            *b.weights.bend_penalty, 1)
        + weight_row("Trace length cost", a.trace_length_cost, b.trace_length_cost, trace_length_cost_delta,
            *a.weights.default_preferred_direction_trace_cost, *b.weights.default_preferred_direction_trace_cost, 2)
        + weight_row("Via cost", a.vias_cost, b.vias_cost, vias_cost_delta, static_cast<double>(*a.weights.via_costs),
            static_cast<double>(*b.weights.via_costs), 0);
    const std::string totals_and_scores =
        "    \n\u2560"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2563"
        + row("Raw score", a.raw_score, b.raw_score, raw_score_delta)
        + row("Normalised score (0\u20131000)", a.normalized_score, b.normalized_score, normalized_score_delta);
    const std::string footer =
        "\n\u255a"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u2550\u2550\u2550\u2550\u2550\u2550\u2550"
        "\u255d";
    std::string verdict;
    if (std::fabs(normalized_score_delta) < 0.01f)
    {
        verdict = "Verdict: A and B produce identical scores for this board.";
    }
    else if (is_candidate_better())
    {
        verdict = "Verdict: B (candidate) is better by " + java_format_fixed(normalized_score_delta, 1)
            + " normalised points.";
    }
    else
    {
        verdict = "Verdict: A (baseline) is better by " + java_format_fixed(-normalized_score_delta, 1)
            + " normalised points.";
    }
    return header + table_header + rows + totals_and_scores + footer + "\n" + verdict;
}

} // namespace freerouting::core::scoring
