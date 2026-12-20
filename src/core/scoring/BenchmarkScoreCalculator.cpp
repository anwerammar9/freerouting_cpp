#include "core/scoring/BenchmarkScoreCalculator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>

#include "core/scoring/BoardStatistics.h"
#include "datastructures/JavaFormat.h"
#include "logger/FRLogger.h"
#include "settings/Json.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::core::scoring {

namespace {

using settings::Json;

/** Java JsonObject.has(key) && !get(key).isJsonNull(). */
const Json* non_null(const Json& p_object, std::string_view p_key)
{
    const Json* value = p_object.find(p_key);
    return (value != nullptr && !value->is_null()) ? value : nullptr;
}

/** Java getAsJsonObject: a ClassCastException when the member is not an object. */
const Json& as_object(const Json& p_value)
{
    if (!p_value.is_object())
    {
        throw std::runtime_error("Not a JSON Object: " + p_value.compact());
    }
    return p_value;
}

/** Java JsonElement.getAsString (numbers and booleans as their text). */
std::string as_string(const Json& p_value)
{
    if (p_value.is_string())
    {
        return p_value.as_string();
    }
    if (p_value.is_number())
    {
        return p_value.number_text();
    }
    if (p_value.is_boolean())
    {
        return p_value.as_bool() ? "true" : "false";
    }
    throw std::runtime_error("Not a JSON primitive: " + p_value.compact());
}

/** Java JsonElement.getAsBoolean: a string is Boolean.parseBoolean. */
bool as_boolean(const Json& p_value)
{
    if (p_value.is_boolean())
    {
        return p_value.as_bool();
    }
    std::string text = as_string(p_value);
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text == "true";
}

bool is_blank(const std::string& p_text)
{
    return std::all_of(p_text.begin(), p_text.end(), [](unsigned char c) { return std::isspace(c) != 0; });
}

bool equals_ignore_case(const std::string& p_a, const std::string& p_b)
{
    return p_a.size() == p_b.size() && std::equal(p_a.begin(), p_a.end(), p_b.begin(), [](unsigned char a, unsigned char b) {
               return std::tolower(a) == std::tolower(b);
           });
}

std::optional<std::string> extract_cache_key(const Json& p_run)
{
    if (const Json* key = non_null(p_run, "cache_key"))
    {
        return as_string(*key);
    }
    return std::nullopt;
}

bool is_run_failed(const Json& p_run)
{
    const Json* exit_value = non_null(p_run, "exit");
    if (exit_value == nullptr)
    {
        return false;
    }
    const Json& exit = as_object(*exit_value);
    if (const Json* crashed = non_null(exit, "crashed"); crashed != nullptr && as_boolean(*crashed))
    {
        return true;
    }
    if (const Json* code = non_null(exit, "code"))
    {
        long long value = code->is_number() ? code->as_long() : std::stoll(as_string(*code));
        if (static_cast<int>(value) != 0)
        {
            return true;
        }
    }
    if (const Json* state = non_null(exit, "state"); state != nullptr && equals_ignore_case(as_string(*state), "FAILED"))
    {
        return true;
    }
    return false;
}

std::optional<BoardStatistics> stats_from_phase(const Json& p_phases, const char* p_phase_name, const char* p_stage)
{
    const Json* phase = non_null(p_phases, p_phase_name);
    if (phase == nullptr)
    {
        return std::nullopt;
    }
    const Json* stage = non_null(as_object(*phase), p_stage);
    if (stage == nullptr)
    {
        return std::nullopt;
    }
    const Json* stats = non_null(as_object(*stage), "board_statistics");
    if (stats == nullptr)
    {
        return std::nullopt;
    }
    try
    {
        return BoardStatistics::from_json(as_object(*stats));
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().warn(std::string("Failed to deserialize board_statistics for phase ") + p_phase_name
                                          + ": " + e.what());
        return std::nullopt;
    }
}

std::optional<BoardStatistics> extract_board_statistics(const Json& p_run)
{
    const Json* phases_value = non_null(p_run, "phases");
    if (phases_value == nullptr)
    {
        return std::nullopt;
    }
    const Json& phases = as_object(*phases_value);
    // autorouter.after is the primary authority for router score
    if (auto stats = stats_from_phase(phases, "autorouter", "after"))
    {
        return stats;
    }
    // fallback to optimizer.after or fanout.after if autorouter is absent
    if (auto stats = stats_from_phase(phases, "optimizer", "after"))
    {
        return stats;
    }
    return stats_from_phase(phases, "fanout", "after");
}

/** Java Math.round(float): floor(x + 0.5f) as an int, saturating; NaN gives 0. */
int java_math_round_float(float p_value)
{
    if (std::isnan(p_value))
    {
        return 0;
    }
    double rounded = std::floor(static_cast<double>(p_value) + 0.5);
    if (rounded >= 2147483647.0)
    {
        return 2147483647;
    }
    if (rounded <= -2147483648.0)
    {
        return -2147483647 - 1;
    }
    return static_cast<int>(rounded);
}

void put(BenchmarkScoreCalculator::Scores& p_results, const std::string& p_key, BenchmarkScoreCalculator::BenchmarkScoreResult p_value)
{
    for (auto& entry : p_results)
    {
        if (entry.first == p_key)
        {
            entry.second = p_value;
            return;
        }
    }
    p_results.emplace_back(p_key, p_value);
}

/** Gson fromJson(jsonReader, JsonObject.class) on a run that is not an object: a JsonSyntaxException. */
std::string not_an_object_message(const Json& p_value, const std::string& p_path)
{
    const char* kind = p_value.is_null() ? "JsonNull" : p_value.is_array() ? "JsonArray" : "JsonPrimitive";
    return std::string("Expected a com.google.gson.JsonObject but was com.google.gson.") + kind + "; at path " + p_path;
}

void process_runs_array(const Json& p_runs, const std::string& p_path, const settings::RouterSettings& p_default_settings,
                        BenchmarkScoreCalculator::Scores& p_results)
{
    const auto& runs = p_runs.as_array();
    for (std::size_t i = 0; i < runs.size(); ++i)
    {
        const Json& run = runs[i];
        if (!run.is_object())
        {
            throw std::runtime_error(not_an_object_message(run, p_path + "[" + std::to_string(i) + "]"));
        }
        const Json& run_object = run;
        std::optional<std::string> cache_key = extract_cache_key(run_object);
        if (!cache_key || is_blank(*cache_key))
        {
            continue;
        }

        bool is_failed = is_run_failed(run_object);
        float router_score = 0.0F;
        if (!is_failed)
        {
            std::optional<BoardStatistics> stats = extract_board_statistics(run_object);
            if (stats)
            {
                stats->ensure_difficulty();
                router_score = stats->get_router_score(p_default_settings);
            }
            else
            {
                is_failed = true;
                router_score = 0.0F;
            }
        }

        // Normalise to 2 decimal places and ensure non-negative bounds
        float rounded_score =
            std::max(0.0F, static_cast<float>(java_math_round_float(router_score * 100.0F)) / 100.0F);
        put(p_results, *cache_key, {rounded_score, is_failed});
    }
}

} // namespace

BenchmarkScoreCalculator::Scores BenchmarkScoreCalculator::calculate_scores(const std::string& p_input_path)
{
    Scores results;
    std::shared_ptr<settings::RouterSettings> default_settings = settings::sources::DefaultSettings().get_settings();

    Json root = Json::parse_file(p_input_path);
    if (root.is_object())
    {
        if (const Json* runs = root.find("runs"); runs != nullptr && runs->is_array())
        {
            process_runs_array(*runs, "$.runs", *default_settings, results);
        }
    }
    else if (root.is_array())
    {
        process_runs_array(root, "$", *default_settings, results);
    }
    return results;
}

std::string BenchmarkScoreCalculator::to_json(const Scores& p_scores)
{
    Json root = Json::object();
    for (const auto& [key, result] : p_scores)
    {
        Json entry = Json::object();
        // GsonProvider.TwoDecimalFloatAdapter: new BigDecimal(String.format(Locale.ROOT, "%.2f", v)); null when not finite.
        entry["router_score"] = std::isfinite(result.router_score)
                                    ? Json::number(datastructures::java_format_fixed(result.router_score, 2))
                                    : Json(nullptr);
        entry["is_failed"] = Json(result.is_failed);
        root[key] = std::move(entry);
    }
    return root.dump();
}

int BenchmarkScoreCalculator::run(const std::string& p_input_path, const std::string& p_output_path)
{
    namespace fs = std::filesystem;
    auto& log = logger::FRLogger::instance();
    std::error_code exists_error;
    if (p_input_path.empty() || !fs::exists(p_input_path, exists_error))
    {
        log.error("Benchmark input file does not exist: " + (p_input_path.empty() ? std::string("null") : p_input_path));
        return 1;
    }
    if (p_output_path.empty())
    {
        log.error("Benchmark output path must not be null");
        return 1;
    }

    try
    {
        auto start_time = std::chrono::steady_clock::now();
        Scores scores = calculate_scores(p_input_path);

        fs::path output_path(p_output_path);
        fs::path parent = output_path.parent_path();
        if (!parent.empty())
        {
            fs::create_directories(parent);
        }

        // Java Files.createTempFile(dir, "scores-", ".tmp") then an atomic move.
        std::mt19937_64 random(std::random_device{}());
        fs::path temp_file = (parent.empty() ? fs::path(".") : parent) / ("scores-" + std::to_string(random()) + ".tmp");
        {
            std::ofstream writer(temp_file, std::ios::binary);
            if (!writer)
            {
                throw std::runtime_error(temp_file.string());
            }
            writer << to_json(scores);
            if (!writer)
            {
                throw std::runtime_error(temp_file.string());
            }
        }
        fs::rename(temp_file, output_path);

        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start_time).count();
        log.info("Successfully recalculated V2 scores for " + std::to_string(scores.size()) + " benchmark runs in "
                 + std::to_string(elapsed) + " ms -> " + p_output_path);
        return 0;
    }
    catch (const std::exception& e)
    {
        log.error(std::string("Failed to calculate benchmark scores: ") + e.what());
        return 1;
    }
}

} // namespace freerouting::core::scoring
