#include "management/RoutingJobSchedulerActionThread.h"

#include <cstdio>
#include <ctime>
#include <string>

#include "autoroute/RoutingPipeline.h"
#include "autoroute/AutorouteRuntimeMetrics.h"
#include <pthread.h>
#include "core/RoutingJob.h"
#include "management/HeadlessBoardManager.h"

#include <memory>
#include <sstream>
#include "datastructures/Stoppable.h"
#include "datastructures/Timespan.h"
#include "logger/FRLogger.h"

namespace freerouting::management {

namespace {

using Clock = std::chrono::system_clock;

/** Java Instant.toString(): ISO-8601 UTC, the fraction in groups of 3 digits, none when zero. */
std::string instant_to_string(Clock::time_point p_time)
{
    const auto since_epoch = std::chrono::duration_cast<std::chrono::nanoseconds>(p_time.time_since_epoch());
    const std::time_t seconds = static_cast<std::time_t>(since_epoch.count() / 1000000000LL);
    long long nanos = since_epoch.count() % 1000000000LL;
    std::tm utc{};
    gmtime_r(&seconds, &utc);
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &utc);
    std::string result(buffer);
    if (nanos != 0)
    {
        char fraction[16];
        if (nanos % 1000000 == 0)
            std::snprintf(fraction, sizeof(fraction), ".%03lld", nanos / 1000000);
        else if (nanos % 1000 == 0)
            std::snprintf(fraction, sizeof(fraction), ".%06lld", nanos / 1000);
        else
            std::snprintf(fraction, sizeof(fraction), ".%09lld", nanos);
        result += fraction;
    }
    return result + "Z";
}

} // namespace

RoutingJobSchedulerActionThread::RoutingJobSchedulerActionThread(core::RoutingJob& p_job,
    datastructures::Stoppable& p_thread, std::chrono::milliseconds p_tick)
    : job_(p_job)
    , thread_(p_thread)
    , tick_(p_tick)
{
}

RoutingJobSchedulerActionThread::~RoutingJobSchedulerActionThread()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        shutdown_ = true;
    }
    wake_.notify_all();
    if (monitor_.joinable())
    {
        monitor_.join();
    }
}

void RoutingJobSchedulerActionThread::start()
{
    // Java threadAction lines 45-58.
    job_.started_at = Clock::now();
    // Java monitors job.thread: the thread running the job, which calls start().
    job_cpu_clock_valid_ = pthread_getcpuclockid(pthread_self(), &job_cpu_clock_) == 0;
    logger::FRLogger::instance().info(
        "Job '" + job_.short_name + "' started at " + instant_to_string(*job_.started_at) + ".");

    std::optional<long long> timeout =
        datastructures::parse_timespan_string(job_.router_settings.job_timeout_string.value_or(""));
    if (timeout.has_value())
    {
        if (*timeout > MAX_TIMEOUT_SECONDS)
        {
            timeout = MAX_TIMEOUT_SECONDS;
        }
        job_.timeout_at = *job_.started_at + std::chrono::seconds(*timeout);
    }
    monitor_ = std::thread(&RoutingJobSchedulerActionThread::monitor_loop, this);
}

bool RoutingJobSchedulerActionThread::wait_tick(std::unique_lock<std::mutex>& p_lock,
    std::chrono::milliseconds p_duration)
{
    return !wake_.wait_for(p_lock, p_duration, [this] { return shutdown_; });
}

void RoutingJobSchedulerActionThread::monitor_loop()
{
    // Java's monitor lambda (threadAction lines 60-90): a daemon that ticks once a second for the job's lifetime.
    std::unique_lock<std::mutex> lock(mutex_);
    while (wait_tick(lock, tick_))
    {
        const core::RoutingJobState state = job_.get_state();
        if (state != core::RoutingJobState::RUNNING && state != core::RoutingJobState::STOPPING)
        {
            continue;
        }
        // Get the CPU time and memory usage of the job thread
        monitor_cpu_and_memory_usage();
        if (!job_.timeout_at.has_value() || Clock::now() < *job_.timeout_at)
        {
            continue;
        }
        // Signal the job thread to stop, and wait gracefully for up to 30 seconds for it.
        thread_.request_stop();
        timeout_fired_ = true;
        const Clock::time_point grace_end = *job_.timeout_at + std::chrono::seconds(GRACE_PERIOD_SECONDS);
        while (job_.get_state() == core::RoutingJobState::RUNNING && Clock::now() < grace_end)
        {
            if (!wait_tick(lock, tick_))
            {
                break; // finish(): the job left RUNNING
            }
        }
        job_.set_state(core::RoutingJobState::TIMED_OUT);
    }
    // finish() ran between two ticks after the stop request: Java's daemon sets TIMED_OUT on its next tick.
    if (timeout_fired_)
    {
        job_.set_state(core::RoutingJobState::TIMED_OUT);
    }
}

void RoutingJobSchedulerActionThread::monitor_cpu_and_memory_usage()
{
    float cpu_time = -1.0F;
    if (job_cpu_clock_valid_)
    {
        timespec ts{};
        if (clock_gettime(job_cpu_clock_, &ts) == 0)
        {
            // Java getThreadCpuTime(id) / 1000.0f / 1000.0f / 1000.0f: cumulative, assigned (not accumulated).
            const long long nanos = static_cast<long long>(ts.tv_sec) * 1'000'000'000LL + ts.tv_nsec;
            cpu_time = static_cast<float>(nanos) / 1000.0F / 1000.0F / 1000.0F;
        }
    }
    // Track peak memory usage (Java: heap used, here the process resident set size).
    const float heap_used_mb = autoroute::AutorouteRuntimeMetrics::current_heap_usage_mb();
    job_.update_resource_usage([&](core::RouterJobResourceUsage& p_usage) {
        if (cpu_time >= 0.0F)
        {
            p_usage.cpu_time_used = cpu_time;
        }
        if (heap_used_mb > p_usage.peak_memory_used)
        {
            p_usage.peak_memory_used = heap_used_mb;
        }
    });
}

void RoutingJobSchedulerActionThread::finish()
{
    if (finished_)
    {
        return;
    }
    finished_ = true;
    // Java threadAction lines after pipeline.run(): finishedAt and the RUNNING/STOPPING -> COMPLETED transitions.
    job_.finished_at = Clock::now();
    const core::RoutingJobState state = job_.get_state();
    if (state == core::RoutingJobState::RUNNING)
    {
        job_.set_state(core::RoutingJobState::COMPLETED);
    }
    else if (state == core::RoutingJobState::STOPPING)
    {
        job_.set_state(job_.is_cancelled_by_user() ? core::RoutingJobState::CANCELLED
                                                   : core::RoutingJobState::COMPLETED);
    }
    // Java logs this line right after the transition, before its daemon monitor turns COMPLETED into TIMED_OUT on
    // its next tick: a timed-out job reports "COMPLETED" here and ends TIMED_OUT (seen in the Java 2.1 CLI log).
    const double elapsed_seconds = job_.started_at.has_value()
        ? std::chrono::duration<double>(*job_.finished_at - *job_.started_at).count()
        : 0.0;
    logger::FRLogger::instance().info("Job '" + job_.short_name + "' finished with state: "
        + core::to_string(job_.get_state()) + " (elapsed: " + logger::FRLogger::format_duration(elapsed_seconds)
        + ", finished at UTC: " + instant_to_string(*job_.finished_at) + ").");

    {
        std::lock_guard<std::mutex> lock(mutex_);
        shutdown_ = true;
    }
    wake_.notify_all();
    if (monitor_.joinable())
    {
        monitor_.join();
    }
}

bool RoutingJobSchedulerActionThread::timeout_fired() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return timeout_fired_;
}

void RoutingJobSchedulerActionThread::thread_action()
{
    start();
    std::unique_ptr<autoroute::RoutingPipeline> pipeline = autoroute::RoutingPipeline::create_for_headless(job_, &thread_);
    pipeline->run();
    set_job_output(job_);
    finish();
}

void RoutingJobSchedulerActionThread::set_job_output(core::RoutingJob& p_job)
{
    if (!p_job.output.has_value())
    {
        p_job.output = core::JobFile{};
        const std::string output_base_name =
            p_job.input.has_value() ? p_job.input->filename_without_extension() : p_job.get_name();
        if (p_job.input.has_value() && p_job.input->format == core::FileFormat::KICAD_DESIGN_JSON)
        {
            p_job.output->format = core::FileFormat::KICAD_SESSION_JSON;
            p_job.output->set_filename(output_base_name + ".json");
        }
        else
        {
            p_job.output->format = core::FileFormat::SES;
            p_job.output->set_filename(output_base_name + ".ses");
        }
    }

    if (p_job.output->format == core::FileFormat::SES)
    {
        HeadlessBoardManager board_manager(&p_job);
        board_manager.replace_routing_board(p_job.board);
        std::ostringstream ses_stream;
        if (board_manager.save_as_specctra_session_ses(ses_stream, p_job.get_name()))
        {
            p_job.output->set_data(ses_stream.str());
        }
    }
    else if (p_job.output->format == core::FileFormat::KICAD_SESSION_JSON)
    {
        logger::FRLogger::instance().error("Couldn't save the JSON output into the job object: the KiCad JSON writer is not ported.");
    }
    else if (p_job.output->format == core::FileFormat::SCR)
    {
        logger::FRLogger::instance().error("Couldn't save the SCR output into the job object: the Fusion script writer is not ported.");
    }
}

} // namespace freerouting::management
