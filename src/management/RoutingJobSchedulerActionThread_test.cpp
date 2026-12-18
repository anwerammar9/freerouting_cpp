#include "management/RoutingJobSchedulerActionThread.h"

#include <chrono>
#include <thread>

#include "core/RoutingJob.h"
#include "datastructures/Stoppable.h"
#include "gtest/gtest.h"

namespace freerouting::management {
namespace {

using namespace std::chrono_literals;

constexpr std::chrono::milliseconds kTick = 10ms;

/** A RUNNING job with p_timeout as --router.job_timeout (the job holds an atomic state: not copyable). */
void make_running(core::RoutingJob& p_job, const std::string& p_timeout)
{
    p_job.router_settings.job_timeout_string = p_timeout;
    p_job.set_state(core::RoutingJobState::RUNNING);
}

/** Waits up to p_limit for p_condition. */
template <typename Condition>
bool wait_for(Condition p_condition, std::chrono::milliseconds p_limit)
{
    const auto end = std::chrono::steady_clock::now() + p_limit;
    while (std::chrono::steady_clock::now() < end)
    {
        if (p_condition())
        {
            return true;
        }
        std::this_thread::sleep_for(5ms);
    }
    return p_condition();
}

TEST(RoutingJobSchedulerActionThreadTest, TimeoutRequestsAFullStopAndTheJobEndsTimedOut)
{
    core::RoutingJob job("J-TEST");
    make_running(job, "1");
    datastructures::Stoppable thread;
    RoutingJobSchedulerActionThread action(job, thread, kTick);
    action.start();

    // The routing stage would see the full stop (Java requestStop: the optimizer as well).
    ASSERT_TRUE(wait_for([&] { return thread.is_stop_requested(); }, 5000ms));
    EXPECT_TRUE(action.timeout_fired());
    EXPECT_EQ(job.get_state(), core::RoutingJobState::RUNNING); // the grace period: the job is still winding down

    action.finish();
    EXPECT_EQ(job.get_state(), core::RoutingJobState::TIMED_OUT);
    ASSERT_TRUE(job.finished_at.has_value());
}

TEST(RoutingJobSchedulerActionThreadTest, JobFinishedBeforeTheTimeoutIsCompleted)
{
    core::RoutingJob job("J-TEST");
    make_running(job, "12:00:00");
    datastructures::Stoppable thread;
    RoutingJobSchedulerActionThread action(job, thread, kTick);
    action.start();
    std::this_thread::sleep_for(3 * kTick);

    action.finish();

    EXPECT_EQ(job.get_state(), core::RoutingJobState::COMPLETED);
    EXPECT_FALSE(thread.is_stop_requested());
    EXPECT_FALSE(thread.is_stop_auto_router_requested());
    EXPECT_FALSE(action.timeout_fired());
}

TEST(RoutingJobSchedulerActionThreadTest, TimeoutAtIsStartPlusTheTimespan)
{
    core::RoutingJob job("J-TEST");
    make_running(job, "00:01:30");
    datastructures::Stoppable thread;
    RoutingJobSchedulerActionThread action(job, thread, kTick);
    action.start();

    ASSERT_TRUE(job.started_at.has_value());
    ASSERT_TRUE(job.timeout_at.has_value());
    EXPECT_EQ(*job.timeout_at - *job.started_at, std::chrono::seconds(90));
    action.finish();
}

TEST(RoutingJobSchedulerActionThreadTest, TimeoutIsAtMost24Hours)
{
    core::RoutingJob job("J-TEST");
    make_running(job, "48:00:00");
    datastructures::Stoppable thread;
    RoutingJobSchedulerActionThread action(job, thread, kTick);
    action.start();

    ASSERT_TRUE(job.timeout_at.has_value());
    EXPECT_EQ(*job.timeout_at - *job.started_at, std::chrono::hours(24));
    action.finish();
}

TEST(RoutingJobSchedulerActionThreadTest, UnparsableTimeoutMeansNoTimeout)
{
    core::RoutingJob job("J-TEST");
    make_running(job, "soon");
    datastructures::Stoppable thread;
    RoutingJobSchedulerActionThread action(job, thread, kTick);
    action.start();

    EXPECT_FALSE(job.timeout_at.has_value());
    action.finish();
    EXPECT_EQ(job.get_state(), core::RoutingJobState::COMPLETED);
}

TEST(RoutingJobSchedulerActionThreadTest, MonitorIgnoresAJobThatIsNotRunning)
{
    // Java checks the timeout only while the job is RUNNING or STOPPING.
    core::RoutingJob job("J-TEST");
    make_running(job, "1");
    job.set_state(core::RoutingJobState::READY_TO_START);
    datastructures::Stoppable thread;
    RoutingJobSchedulerActionThread action(job, thread, kTick);
    action.start();
    std::this_thread::sleep_for(1200ms);

    EXPECT_FALSE(thread.is_stop_requested());
    action.finish();
    EXPECT_EQ(job.get_state(), core::RoutingJobState::READY_TO_START);
}

TEST(RoutingJobSchedulerActionThreadTest, DestructorStopsTheMonitorWithoutFinish)
{
    core::RoutingJob job("J-TEST");
    make_running(job, "12:00:00");
    datastructures::Stoppable thread;
    {
        RoutingJobSchedulerActionThread action(job, thread, kTick);
        action.start();
    }
    EXPECT_EQ(job.get_state(), core::RoutingJobState::RUNNING);
}

} // namespace
} // namespace freerouting::management
