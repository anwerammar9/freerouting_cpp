#include "management/RoutingJobScheduler.h"

#include "core/RoutingJob.h"
#include "core/Session.h"
#include "management/SessionManager.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>

namespace freerouting::management {
namespace {

namespace fs = std::filesystem;
using core::RoutingJobState;

const std::string kDataDir = FREEROUTING_TEST_DATA_DIR;

class RoutingJobSchedulerTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        session_ = SessionManager::instance().create_session("3fa85f64-5717-4562-b3fc-2c963f66afa6", "test");
        temp_dir_ = fs::temp_directory_path() / ("RoutingJobSchedulerTest-" + session_->get_id());
        fs::create_directories(temp_dir_);
    }
    void TearDown() override
    {
        scheduler().join_job_threads();
        scheduler().clear_jobs(session_->get_id());
        SessionManager::instance().remove_session(session_->get_id());
        std::error_code ec;
        fs::remove_all(temp_dir_, ec);
    }
    static RoutingJobScheduler& scheduler() { return RoutingJobScheduler::instance(); }

    std::shared_ptr<core::RoutingJob> new_job() const { return core::RoutingJob::for_session(session_->get_id()); }

    static bool wait_for_state(const core::RoutingJob& p_job, RoutingJobState p_state)
    {
        for (int i = 0; i < 600 && p_job.get_state() != p_state; ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return p_job.get_state() == p_state;
    }

    std::shared_ptr<core::Session> session_;
    fs::path temp_dir_;
};

TEST_F(RoutingJobSchedulerTest, EnqueueChecksTheSession)
{
    auto no_session = std::make_shared<core::RoutingJob>();
    EXPECT_THROW(scheduler().enqueue_job(no_session), std::invalid_argument);

    auto unknown_session = core::RoutingJob::for_session("00000000-0000-4000-8000-000000000000");
    EXPECT_THROW(scheduler().enqueue_job(unknown_session), std::invalid_argument);

    auto anonymous = SessionManager::instance().create_session("", "test");
    EXPECT_THROW(scheduler().enqueue_job(core::RoutingJob::for_session(anonymous->get_id())), std::invalid_argument);
    SessionManager::instance().remove_session(anonymous->get_id());
}

TEST_F(RoutingJobSchedulerTest, QueuedJobsAreListedFoundAndCleared)
{
    auto first = scheduler().enqueue_job(new_job());
    auto second = scheduler().enqueue_job(new_job());
    EXPECT_EQ(first->get_state(), RoutingJobState::QUEUED);
    EXPECT_GE(scheduler().get_queue_position(*first), 0);
    EXPECT_LT(scheduler().get_queue_position(*first), scheduler().get_queue_position(*second));
    EXPECT_EQ(scheduler().list_jobs(session_->get_id()).size(), 2u);
    EXPECT_EQ(scheduler().list_jobs(std::nullopt, session_->get_user_id()).size(), 2u);
    EXPECT_EQ(scheduler().list_jobs(session_->get_id(), "someone-else").size(), 0u);
    EXPECT_EQ(scheduler().get_job(second->id), second);
    EXPECT_EQ(scheduler().get_job("no-such-job"), nullptr);

    scheduler().clear_jobs(session_->get_id());
    EXPECT_TRUE(scheduler().list_jobs(session_->get_id()).empty());
    EXPECT_EQ(scheduler().get_queue_position(*first), -1);
}

TEST_F(RoutingJobSchedulerTest, CancellingAQueuedJob)
{
    auto job = scheduler().enqueue_job(new_job());
    scheduler().cancel_job(job);
    EXPECT_EQ(job->get_state(), RoutingJobState::CANCELLED);
    EXPECT_TRUE(job->is_cancelled_by_user());
    scheduler().cancel_job(nullptr); // Java: ignored
}

TEST_F(RoutingJobSchedulerTest, RunsAReadyJobAndStoresTheSesOutput)
{
    auto job = new_job();
    job->set_input(kDataDir + "/empty_board.dsn");
    scheduler().enqueue_job(job);
    job->set_state(RoutingJobState::READY_TO_START);

    ASSERT_TRUE(wait_for_state(*job, RoutingJobState::COMPLETED));
    scheduler().join_job_threads();
    ASSERT_NE(job->board, nullptr);
    ASSERT_TRUE(job->output.has_value());
    EXPECT_EQ(job->output->format, core::FileFormat::SES);
    EXPECT_EQ(job->output->filename, "empty_board.ses");
    ASSERT_TRUE(job->output->data.has_value());
    EXPECT_EQ(job->output->data->rfind("(session \"empty_board\"", 0), 0u) << *job->output->data;
    EXPECT_TRUE(job->started_at.has_value());
    EXPECT_TRUE(job->finished_at.has_value());
}

TEST_F(RoutingJobSchedulerTest, AnInputWithoutKnownContentIsTerminated)
{
    const fs::path text_file = temp_dir_ / "notes.dsn";
    std::ofstream(text_file) << "hello";
    auto job = new_job();
    job->set_input(text_file.string());
    EXPECT_EQ(job->input->format, core::FileFormat::DSN); // from the extension
    // Java tryToSetInput keeps no data, but BoardFileDetails data is new byte[0], never null.
    ASSERT_TRUE(job->input->data.has_value());
    EXPECT_TRUE(job->input->data->empty());
    scheduler().enqueue_job(job);
    job->set_state(RoutingJobState::READY_TO_START);
    scheduler().process_queue();
    // Java: the DSN read fails, applyBoardSpecificOptimizations(null) throws, the job is terminated (T606).
    EXPECT_EQ(job->get_state(), RoutingJobState::TERMINATED);
}

TEST_F(RoutingJobSchedulerTest, InitialSessionIsLoadedIntoTheBoard)
{
    // Route a board, then start a second job from the same DSN with the first one's SES as its session.
    auto first = new_job();
    first->set_input(kDataDir + "/Issue143-rpi_splitter.dsn");
    first->router_settings.autorouter.max_passes = 1;
    scheduler().enqueue_job(first);
    first->set_state(RoutingJobState::READY_TO_START);
    ASSERT_TRUE(wait_for_state(*first, RoutingJobState::COMPLETED));
    scheduler().join_job_threads();
    ASSERT_TRUE(first->output.has_value() && first->output->data.has_value());

    auto second = new_job();
    second->set_input(kDataDir + "/Issue143-rpi_splitter.dsn");
    second->initial_session = core::JobFile{};
    second->initial_session->filename = "first.ses";
    second->initial_session->data = first->output->data;
    second->router_settings.set_run_router(false); // only the imported session
    scheduler().enqueue_job(second);
    second->set_state(RoutingJobState::READY_TO_START);
    ASSERT_TRUE(wait_for_state(*second, RoutingJobState::COMPLETED));
    scheduler().join_job_threads();
    ASSERT_TRUE(second->output.has_value() && second->output->data.has_value());
    EXPECT_NE(second->output->data->find("(wire"), std::string::npos);
}

} // namespace
} // namespace freerouting::management
