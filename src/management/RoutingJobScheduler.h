#pragma once

// Port of app.freerouting.management.jobs.RoutingJobScheduler: the process-wide job queue. A loop thread
// (started with the instance, as in Java) takes the READY_TO_START jobs in priority order, up to five running at
// once, loads each job's board, merges its settings (prototype, DSN, RULES file, the job's own settings on top),
// applies the RULES file and an initial session file, and runs the job on its own thread
// (RoutingJobSchedulerActionThread::thread_action).
//
// Java reads Freerouting.globalSettings; the C++ scheduler is given the settings with set_global_settings()
// (Freerouting::main does it). Without them it merges over the default settings only.

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::settings {
class GlobalSettings;
namespace sources {
class DsnFileSettings;
class RulesFileSettings;
} // namespace sources
} // namespace freerouting::settings

namespace freerouting::management {

class RoutingJobScheduler
{
public:
    /** Java MAX_QUEUED_JOBS. */
    static constexpr std::size_t MAX_QUEUED_JOBS = 5000;
    /** Java maxParallelJobs. */
    static constexpr int MAX_PARALLEL_JOBS = 5;
    /** Java: the loop sleeps 250 ms between checks of the queue. */
    static constexpr int LOOP_INTERVAL_MS = 250;

    using JobPtr = std::shared_ptr<core::RoutingJob>;

    /** Java getInstance(); the first call starts the scheduler loop thread. */
    static RoutingJobScheduler& instance();

    RoutingJobScheduler(const RoutingJobScheduler&) = delete;
    RoutingJobScheduler& operator=(const RoutingJobScheduler&) = delete;
    ~RoutingJobScheduler();

    /** C++ only: the settings Java reads from Freerouting.globalSettings (nullptr: none). */
    void set_global_settings(settings::GlobalSettings* p_settings);
    /** The settings given to set_global_settings (Java Freerouting.globalSettings); nullptr when none. */
    settings::GlobalSettings* get_global_settings() const;

    /**
     * Java enqueueJob: the job's session must exist and have a user id (else std::invalid_argument); the job
     * becomes QUEUED. A full queue first drops its finished jobs, then throws std::logic_error (Java
     * IllegalStateException). Counts the job in the statistics (jobs_started).
     */
    JobPtr enqueue_job(JobPtr p_job);

    /** Java saveJob: only with feature_flags.save_jobs; writes the job's input and output files (see .cpp). */
    void save_job(const core::RoutingJob& p_job);

    /** Java getQueuePosition: the index in the queue, -1 when not queued. */
    int get_queue_position(const core::RoutingJob& p_job) const;
    /** Java listJobs(): a snapshot of the queue. */
    std::vector<JobPtr> list_jobs() const;
    /** Java listJobs(sessionId). */
    std::vector<JobPtr> list_jobs(const std::string& p_session_id) const;
    /** Java listJobs(sessionId, userId): p_session_id std::nullopt for every session of the user. */
    std::vector<JobPtr> list_jobs(const std::optional<std::string>& p_session_id, const std::string& p_user_id) const;
    /** Java getJob(jobId): nullptr when not queued. */
    JobPtr get_job(const std::string& p_job_id) const;
    /** Java clearJobs(sessionId). */
    void clear_jobs(const std::string& p_session_id);
    /** Java cancelJob. */
    void cancel_job(const JobPtr& p_job);

    /**
     * One pass of the Java loop body: starts READY_TO_START jobs (sorted by priority) while fewer than
     * MAX_PARALLEL_JOBS run, repeating while it started any. The loop thread calls it every LOOP_INTERVAL_MS;
     * tests call it directly. Returns the number of jobs started.
     */
    int process_queue();

    /** C++ only: blocks until every job thread the scheduler started has finished (tests, shutdown). */
    void join_job_threads();

    /** Java new DsnFileSettings(input data, filename): the router settings of the DSN metadata. */
    static std::shared_ptr<settings::sources::DsnFileSettings> dsn_file_settings(const std::string& p_dsn_data,
                                                                                 const std::string& p_filename);
    /** Java new RulesFileSettings(rules data, filename). */
    static std::shared_ptr<settings::sources::RulesFileSettings> rules_file_settings(const std::string& p_rules_data,
                                                                                     const std::string& p_filename);

private:
    RoutingJobScheduler();

    void loop();
    /** The try block of Java's loop for one READY_TO_START job; false when it was not started. */
    bool start_job(const JobPtr& p_job);
    /** Java: load the board, merge the settings, apply the RULES file and the initial session. */
    void prepare_job(core::RoutingJob& p_job) const;
    int running_job_count() const;
    void reap_finished_threads();

    // One pass of the queue at a time (the loop thread and direct process_queue calls).
    std::mutex process_mutex_;
    mutable std::mutex jobs_mutex_;
    std::vector<JobPtr> jobs_;

    settings::GlobalSettings* global_settings_ = nullptr;

    struct JobThread
    {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };
    std::mutex threads_mutex_;
    std::vector<JobThread> job_threads_;

    std::mutex loop_mutex_;
    std::condition_variable loop_wake_;
    bool loop_stop_ = false;
    std::thread loop_thread_;
};

} // namespace freerouting::management
