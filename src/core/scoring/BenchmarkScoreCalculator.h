#pragma once

#include <string>
#include <utility>
#include <vector>

namespace freerouting::core::scoring {

/**
 * Bulk score recalculator for benchmark runs. Mirrors Java core/scoring/BenchmarkScoreCalculator:
 * reads a benchmarks JSON (an object with a "runs" array, or a top-level array), computes the V2
 * router score of every run and writes the cache_key -> {router_score, is_failed} map.
 */
class BenchmarkScoreCalculator
{
public:
    BenchmarkScoreCalculator() = delete;

    /** Java BenchmarkScoreResult. */
    struct BenchmarkScoreResult
    {
        float router_score = 0.0F;
        bool is_failed = false;
    };

    /** Java LinkedHashMap<String, BenchmarkScoreResult>: insertion order, a repeated key keeps its first slot. */
    using Scores = std::vector<std::pair<std::string, BenchmarkScoreResult>>;

    /** Java run(inputPath, outputPath): 0 on success, 1 on error. An empty path stands for Java null. */
    static int run(const std::string& p_input_path, const std::string& p_output_path);

    /** Java calculateScores(inputPath); throws on I/O or parse errors. */
    static Scores calculate_scores(const std::string& p_input_path);

    /** GsonProvider.GSON.toJson(scores): pretty, two-space indent, floats through TwoDecimalFloatAdapter ("%.2f"). */
    static std::string to_json(const Scores& p_scores);
};

} // namespace freerouting::core::scoring
