#pragma once

#include "core/RouterJobResourceUsage.h"

#include <atomic>
#include <mutex>
#include <memory>
#include <string>
#include <vector>
#include <chrono>
#include <optional>

#include "settings/RouterSettings.h"
#include "settings/ProfileSettings.h"
#include "core/RoutingStage.h"
#include "core/FileFormat.h"

namespace freerouting {
namespace board { class RoutingBoard; }
namespace core { struct ManifestPhaseMetrics; }
namespace datastructures { class Stoppable; }

namespace core {

enum class RoutingJobState
{
    INVALID,
    QUEUED,
    READY_TO_START,
    RUNNING,
    PAUSED,
    COMPLETED,
    TIMED_OUT,
    STOPPING,
    CANCELLED,
    TERMINATED
};

/** Java core/RoutingJobPriority, in declaration order (the scheduler sorts by the ordinal). */
enum class RoutingJobPriority
{
    LOWEST,
    LOW,
    BELOWNORMAL,
    NORMAL,
    ABOVENORMAL,
    HIGH,
    HIGHEST
};

/**
 * The part of Java core/BoardFileDetails that the job's input, rules, initial session and output use:
 * the file name and directory, the format and the data (std::nullopt for Java's null data). The full
 * class (size, CRC32, statistics, listeners) is core::BoardFileDetails (scoring library); moving the
 * job onto it is T709.
 */
struct JobFile
{
    std::string filename;
    std::string directory_path;
    FileFormat format = FileFormat::UNKNOWN;
    std::optional<std::string> data;

    /**
     * Java setFilename: the directory (absolute) only when p_filename contains a path separator, the file name,
     * the format from the extension when still unknown, and the format's default extension when the name has
     * none.
     */
    void set_filename(const std::string& p_filename);
    /** Java getFilenameWithoutExtension. */
    std::string filename_without_extension() const;
    /** Java getAbsolutePath: directory + filename. */
    std::string absolute_path() const;
};

std::string to_string(RoutingJobState p_state);
std::string to_string(RoutingJobPriority p_priority);

class RoutingJob
{
public:
    static const std::string DSN_FILE_EXTENSION;
    static const std::string BINARY_FILE_EXTENSION;

    /**
     * Detects the file format from file content (DSN/SES/RULES text markers,
     * Java-serialised FRB magic bytes or plain-text script keywords).
     * Mirrors Java RoutingJob.getFileFormat(byte[]).
     */
    static FileFormat get_file_format(const std::string& p_content);

    /**
     * Detects the file format from a file path's extension.
     * Mirrors Java RoutingJob.getFileFormat(Path).
     */
    static FileFormat get_file_format_from_path(const std::string& p_path);

    /** Java RoutingJob(): a random id, name "J-<ID6>", shortName "<ID6>". */
    RoutingJob();
    /** C++ test helper: a job with the given name (no session). */
    explicit RoutingJob(const std::string& p_name);
    /** Java RoutingJob(UUID sessionId): shortName "<SESSION6>\<ID6>". */
    static std::shared_ptr<RoutingJob> for_session(const std::string& p_session_id);
    RoutingJob(const std::string& p_name, const std::string& p_input_file,
             const std::string& p_output_file);

    const std::string& get_name() const { return name_; }
    void set_name(const std::string& p_name) { name_ = p_name; }

    const std::string& get_input_file() const { return input_file_; }
    void set_input_file(const std::string& p_file) { input_file_ = p_file; }

    const std::string& get_output_file() const { return output_file_; }
    void set_output_file(const std::string& p_file) { output_file_ = p_file; }

    /** Atomic: the job timeout monitor (RoutingJobSchedulerActionThread) sets TIMED_OUT from its own thread. */
    RoutingJobState get_state() const { return state_; }
    void set_state(RoutingJobState p_state) { state_ = p_state; }

    RoutingJobPriority get_priority() const { return priority_; }
    void set_priority(RoutingJobPriority p_priority) { priority_ = p_priority; }

    const std::chrono::time_point<std::chrono::system_clock>& get_created_at() const { return created_at_; }

    /**
     * Java setInput(String) / setInputFromFile: reads the file into input (format from the content; the data
     * stays unset when the content is not recognised, as in Java tryToSetInput), falls back to the extension
     * for the format, prepares the output file name for DSN/FRB/KiCad input and names the job after the
     * input file. Throws std::ios_base::failure when the file cannot be read (Java IOException).
     */
    void set_input(const std::string& p_file_path);
    /** Java tryToSetOutputFile(File): DSN/FRB/SES/SCR/KiCad JSON (as KICAD_SESSION_JSON) only. */
    bool try_to_set_output_file(const std::string& p_file_path);
    /** Java setRules(String): the file content when the file exists. */
    void set_rules(const std::string& p_file_path);

    /** Java compareTo: by priority ordinal (the scheduler sorts ascending). */
    bool operator<(const RoutingJob& p_other) const { return priority_ < p_other.priority_; }

    bool is_cancelled_by_user() const { return cancelled_by_user_.load(); }
    void set_cancelled_by_user(bool p_value) { cancelled_by_user_.store(p_value); }

    std::string to_string() const;

    // Public fields matching Java RoutingJob
    /** Java id (UUID). */
    std::string id;
    /** Java shortName. */
    std::string short_name = "N/A";
    std::string session_id;
    /** Java input / rules / initialSession / output (BoardFileDetails, see JobFile). */
    std::optional<JobFile> input;
    std::optional<JobFile> rules;
    std::optional<JobFile> initial_session;
    std::optional<JobFile> output;
    /** Java thread: the job's stoppable while it runs (RoutingJobScheduler sets it). */
    std::shared_ptr<datastructures::Stoppable> thread;
    RoutingStage stage = RoutingStage::IDLE;
    settings::RouterSettings router_settings;
    settings::DesignRulesCheckerSettings drc_settings;
    std::string drc_report_file;
    /** The board of this job (Java RoutingJob.board); shared with the HeadlessBoardManager. */
    std::shared_ptr<board::RoutingBoard> board;
    /** Java startedAt / finishedAt / timeoutAt (RoutingJobSchedulerActionThread sets them). */
    std::optional<std::chrono::system_clock::time_point> started_at;
    std::optional<std::chrono::system_clock::time_point> finished_at;
    std::optional<std::chrono::system_clock::time_point> timeout_at;
    /**
     * Java resourceUsage. The scheduler's monitor thread writes it while the job thread reads it (the stage
     * snapshots): use get_resource_usage / update_resource_usage while the job runs.
     */
    RouterJobResourceUsage resource_usage;
    /** A consistent copy of resource_usage. */
    RouterJobResourceUsage get_resource_usage() const
    {
        std::lock_guard<std::mutex> lock(resource_usage_mutex_);
        return resource_usage;
    }
    /** Applies p_update to resource_usage under its lock. */
    template <class F>
    void update_resource_usage(F&& p_update)
    {
        std::lock_guard<std::mutex> lock(resource_usage_mutex_);
        p_update(resource_usage);
    }
    /**
     * Java transient resultPhaseMetrics (RoutingResultManifest.PhaseMetrics), filled by the fanout, autorouter and
     * optimizer stages. Java starts it as an empty PhaseMetrics; null here means the same (RoutingResultManifest
     * creates the empty one), so this core header does not need the scoring types.
     */
    std::shared_ptr<ManifestPhaseMetrics> result_phase_metrics;

    /** Java getCurrentPass / setCurrentPass. */
    int get_current_pass() const { return current_pass_.load(); }
    void set_current_pass(int p_current_pass) { current_pass_.store(p_current_pass); }

private:
    std::string name_;
    std::string input_file_;
    std::string output_file_;
    std::atomic<RoutingJobState> state_{RoutingJobState::INVALID};
    std::atomic<bool> cancelled_by_user_{false};
    std::atomic<int> current_pass_{0};
    mutable std::mutex resource_usage_mutex_;
    RoutingJobPriority priority_ = RoutingJobPriority::NORMAL;
    std::chrono::time_point<std::chrono::system_clock> created_at_;
};

} // namespace core
} // namespace freerouting