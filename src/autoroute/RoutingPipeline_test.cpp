#include "autoroute/RoutingPipeline.h"

#include <gtest/gtest.h>

#include <fstream>
#include <string>

#include "autoroute/BatchAutorouter.h"
#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"
#include "management/HeadlessBoardManager.h"
#include "settings/RouterSettings.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::autoroute {
namespace {

void load_board(core::RoutingJob& p_job, management::HeadlessBoardManager& p_manager, const std::string& p_dsn)
{
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/" + p_dsn, std::ios::binary);
    ASSERT_TRUE(input.good());
    p_manager.load_from_specctra_dsn(input, p_dsn);
    p_job.board = p_manager.get_shared_routing_board();
    ASSERT_NE(p_job.board, nullptr);
}

TEST(RoutingPipelineTest, NormalizesAnUnsupportedRouterAlgorithm)
{
    core::RoutingJob job;
    job.router_settings.autorouter.algorithm = std::string("some-other-router");
    RoutingPipeline::normalize_router_algorithm(job);
    EXPECT_EQ(job.router_settings.autorouter.algorithm.value_or(""), settings::RouterSettings::ALGORITHM_CURRENT);

    // Java: a null algorithm is "not supported" as well.
    job.router_settings.autorouter.algorithm.reset();
    RoutingPipeline::normalize_router_algorithm(job);
    EXPECT_EQ(job.router_settings.autorouter.algorithm.value_or(""), settings::RouterSettings::ALGORITHM_CURRENT);
}

// Router disabled, fanout enabled: the batch loop runs as a fanout-only pass with max_passes
// temporarily 0, and the original value is restored afterwards (Java RoutingPipeline 108-115).
TEST(RoutingPipelineTest, FanoutOnlyRunRestoresMaxPasses)
{
    core::RoutingJob job;
    job.router_settings = settings::sources::DefaultSettings::create_settings();
    job.router_settings.autorouter.enabled = false;
    job.router_settings.autorouter.max_passes = 7;
    job.router_settings.optimizer.enabled = false;
    management::HeadlessBoardManager manager(&job);
    load_board(job, manager, "Issue143-rpi_splitter.dsn");
    const std::size_t vias_before = job.board->get_vias().size();

    std::unique_ptr<RoutingPipeline> pipeline = RoutingPipeline::create_for_headless(job);
    pipeline->run();

    EXPECT_EQ(pipeline->get_autorouter().get_settings()->autorouter.max_passes.value_or(-1), 7);
    EXPECT_EQ(job.stage, core::RoutingStage::IDLE);
    EXPECT_EQ(pipeline->get_optimizer(), nullptr);
    // The fanout pre-pass placed escape vias.
    EXPECT_GT(job.board->get_vias().size(), vias_before);
}

// Router and fanout disabled: nothing is routed and the board is left alone.
TEST(RoutingPipelineTest, NothingEnabledLeavesTheBoardAlone)
{
    core::RoutingJob job;
    job.router_settings = settings::sources::DefaultSettings::create_settings();
    job.router_settings.autorouter.enabled = false;
    job.router_settings.fanout.enabled = false;
    job.router_settings.optimizer.enabled = false;
    management::HeadlessBoardManager manager(&job);
    load_board(job, manager, "Issue143-rpi_splitter.dsn");
    board::RoutingBoard* board_before = job.board.get();
    const std::size_t traces_before = job.board->get_traces().size();

    RoutingPipeline::create_for_headless(job)->run();

    EXPECT_EQ(job.board.get(), board_before);
    EXPECT_EQ(job.board->get_traces().size(), traces_before);
    EXPECT_EQ(job.stage, core::RoutingStage::IDLE);
}

} // namespace
} // namespace freerouting::autoroute
