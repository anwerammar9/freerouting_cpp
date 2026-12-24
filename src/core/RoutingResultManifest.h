#pragma once

#include <chrono>
#include <optional>
#include <string>

#include "core/RouterJobResourceUsage.h"
#include "core/scoring/BoardStatistics.h"
#include "core/scoring/BoardStatisticsBounds.h"
#include "settings/RouterSettings.h"

namespace freerouting {
namespace settings {
class Json;
}
namespace core {

class RoutingJob;

/** Java RoutingResultManifest.PhaseSnapshot: board metrics and calculated scores at a phase boundary. */
struct ManifestPhaseSnapshot
{
    std::optional<scoring::BoardStatistics> board_statistics;
    std::optional<float> score;
    std::optional<float> router_score;
    std::optional<float> optimizer_score;
    std::optional<std::string> score_source;
    std::optional<float> current_router_score;
    std::optional<float> current_optimizer_score;
    std::optional<std::string> current_score_source;

    /** Java fromBoardStatistics(statistics, settings, scoreSource); null statistics/settings leave the scores null. */
    static ManifestPhaseSnapshot from_board_statistics(const scoring::BoardStatistics* p_statistics,
                                                       const settings::RouterSettings* p_settings,
                                                       std::optional<std::string> p_score_source);
};

/** Java RoutingResultManifest.PhaseDetail: duration and pass count for one routing stage. */
struct ManifestPhaseDetail
{
    std::optional<ManifestPhaseSnapshot> before;
    std::optional<ManifestPhaseSnapshot> after;
    std::optional<float> duration_seconds;
    std::optional<float> cpu_seconds;
    std::optional<int> passes_completed;
    std::optional<float> total_allocated_gb;
    std::optional<float> peak_heap_mb;
};

/** Java RoutingResultManifest.PhaseMetrics: per-stage duration and pass counts. */
struct ManifestPhaseMetrics
{
    ManifestPhaseDetail fanout;
    ManifestPhaseDetail autorouter;
    ManifestPhaseDetail optimizer;
};

/**
 * Java job.resultPhaseMetrics: the job's phase metrics, created empty (Java's initial new PhaseMetrics()) on first
 * use. Only the job thread writes them.
 */
ManifestPhaseMetrics& result_phase_metrics(RoutingJob& p_job);

/**
 * Machine-readable summary of a headless CLI routing run for benchmark and autopilot harnesses. Mirrors Java
 * core/results/RoutingResultManifest; optional members are Java's nullable fields (Gson leaves nulls out).
 */
class RoutingResultManifest
{
public:
    /** Java FixtureInfo: input fixture identity for the run. */
    struct FixtureInfo
    {
        std::optional<std::string> filename;
        std::optional<std::string> sha256;
    };
    using PhaseSnapshot = ManifestPhaseSnapshot;
    using PhaseDetail = ManifestPhaseDetail;
    using PhaseMetrics = ManifestPhaseMetrics;

    static constexpr int SCHEMA_VERSION = 1;

    int schema_version = SCHEMA_VERSION;
    std::optional<std::string> generated_at;
    std::optional<std::string> app_version;
    std::optional<std::string> git_sha;
    std::optional<FixtureInfo> fixture;
    std::optional<settings::RouterSettings> settings_snapshot;
    PhaseMetrics phases;
    std::optional<scoring::BoardStatistics> board_statistics;
    std::optional<scoring::BoardStatisticsBounds> bounds;
    std::optional<float> normalized_score;
    std::optional<float> optimizer_score;
    std::optional<RouterJobResourceUsage> resource_usage;
    std::optional<std::string> final_state;
    int exit_code = 0;
    bool output_written = false;
    std::optional<int> cpu_score;

    /**
     * Java fromJob(job, inputFilePath, outputWritten, exitCode, cpuScore). An empty input path stands for Java
     * null.
     */
    static RoutingResultManifest from_job(const RoutingJob& p_job, const std::string& p_input_file_path,
                                          bool p_output_written, int p_exit_code,
                                          std::optional<int> p_cpu_score = std::nullopt);

    /** Java write(targetPath, manifest): UTF-8 Gson JSON; throws std::runtime_error on I/O errors. */
    static void write(const std::string& p_target_path, const RoutingResultManifest& p_manifest);

    /** GsonProvider.GSON.toJson(manifest). */
    std::string to_json() const;

    /** Java resolveGitSha: FREEROUTING_GIT_SHA from the environment, else "unknown" (no Java system properties). */
    static std::string resolve_git_sha();

    /** Java Instant.toString() of a system_clock time (ISO-8601 UTC, 0/3/6/9 fraction digits). */
    static std::string instant_to_string(std::chrono::system_clock::time_point p_time);

    /** Java sha256Hex(path): lower-case hex SHA-256 of the file, or nullopt when it cannot be read. */
    static std::optional<std::string> sha256_hex(const std::string& p_path);
};

} // namespace core
} // namespace freerouting
