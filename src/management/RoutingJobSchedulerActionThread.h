#pragma once

#include <ctime>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace freerouting {
namespace core { class RoutingJob; }
namespace datastructures { class Stoppable; }

namespace management {

/**
 * Java `management.jobs.RoutingJobSchedulerActionThread`. thread_action() is Java's threadAction (RoutingJobScheduler
 * runs it on the job's thread); its parts:
 *
 *   start():  job.startedAt, job.timeoutAt = startedAt + parseTimespanString(routerSettings.jobTimeoutString) (at most
 *             24 h), and the monitor thread. Every second while the job is RUNNING or STOPPING the monitor checks the
 *             timeout; once it is reached it calls thread.requestStop() (a full stop: routing and optimizer), waits
 *             while the job is still RUNNING for at most 30 s past timeoutAt, then sets the job TIMED_OUT.
 *   finish(): job.finishedAt; RUNNING -> COMPLETED, STOPPING -> CANCELLED (cancelled by the user) or COMPLETED;
 *             logs "Job '<shortName>' finished with state: ..." (Java: COMPLETED even after a timeout); then stops the monitor, which sets
 *             TIMED_OUT if the timeout had fired (Java's daemon monitor does it on its next tick).
 *
 * Not ported: CPU and memory monitoring (JVM ThreadMXBean), analytics, the stage listener's log lines, the job
 * output listener during the run (thread_action stores the final output).
 */
class RoutingJobSchedulerActionThread
{
public:
    /** Java MAX_TIMEOUT: 24 hours. */
    static constexpr long long MAX_TIMEOUT_SECONDS = 24LL * 60 * 60;
    /** Java GRACE_PERIOD: 30 seconds. */
    static constexpr int GRACE_PERIOD_SECONDS = 30;

    /**
     * p_thread is the job's stoppable (Java job.thread), passed to the routing pipeline as well. p_tick is the
     * monitor interval (Java: 1 s); tests shorten it.
     */
    RoutingJobSchedulerActionThread(core::RoutingJob& p_job, datastructures::Stoppable& p_thread,
        std::chrono::milliseconds p_tick = std::chrono::seconds(1));
    ~RoutingJobSchedulerActionThread();

    RoutingJobSchedulerActionThread(const RoutingJobSchedulerActionThread&) = delete;
    RoutingJobSchedulerActionThread& operator=(const RoutingJobSchedulerActionThread&) = delete;

    /** Sets started_at / timeout_at, logs "Job '<name>' started at ..." and starts the monitor. */
    void start();
    /** Sets finished_at and the job state, logs it and stops the monitor (the job ends TIMED_OUT if it fired). */
    void finish();

    /**
     * Java threadAction(): start(), the headless RoutingPipeline (stopped through the job's stoppable), the job
     * output, finish(). RoutingJobScheduler runs it on the job's own thread. Not ported: the board-updated
     * listener that refreshes the output during the run (only the final output is read headless), analytics.
     */
    void thread_action();

    /**
     * Java setJobOutput(job): creates job.output ("<input name>.ses", or a KiCad session JSON for KiCad input)
     * when missing, then stores the SES (with job.name as the design name) for an SES output. SCR and KiCad
     * JSON outputs have no writer here (Fusion script and KiCad are out of scope): they stay without data.
     */
    static void set_job_output(core::RoutingJob& p_job);

    /** True once the monitor requested the stop because the job timeout was reached. */
    bool timeout_fired() const;

private:
    void monitor_loop();
    /**
     * Java monitorCpuAndMemoryUsage(job): the job thread's CPU seconds and the peak memory. The JVM's per-thread
     * allocated bytes (maxMemoryUsed) have no C++ counterpart and stay 0; the heap used is the process RSS here.
     */
    void monitor_cpu_and_memory_usage();
    /** Waits p_duration or until finish(); returns false when finish() was called. Requires mutex_ held. */
    bool wait_tick(std::unique_lock<std::mutex>& p_lock, std::chrono::milliseconds p_duration);

    core::RoutingJob& job_;
    datastructures::Stoppable& thread_;
    std::chrono::milliseconds tick_;
    std::thread monitor_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    bool shutdown_ = false;
    bool timeout_fired_ = false;
    bool finished_ = false;
    /** CPU-time clock of the thread that called start() (the job thread); valid when job_cpu_clock_valid_. */
    clockid_t job_cpu_clock_{};
    bool job_cpu_clock_valid_ = false;
};

} // namespace management
} // namespace freerouting
