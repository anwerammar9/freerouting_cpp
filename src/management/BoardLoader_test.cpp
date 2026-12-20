#include "management/BoardLoader.h"

#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>

namespace freerouting::management {
namespace {

const std::string kDataDir = FREEROUTING_TEST_DATA_DIR;

TEST(BoardLoaderTest, LoadsTheDsnInputOfTheJob)
{
    core::RoutingJob job("BoardLoaderTest");
    job.set_input(kDataDir + "/empty_board.dsn");
    ASSERT_TRUE(BoardLoader::load_board_if_needed(job));
    ASSERT_NE(job.board, nullptr);

    // Java: a job that already has a board keeps it.
    const auto first_board = job.board;
    EXPECT_TRUE(BoardLoader::load_board_if_needed(job));
    EXPECT_EQ(job.board, first_board);
}

TEST(BoardLoaderTest, RejectsAJobWithoutInput)
{
    core::RoutingJob job("BoardLoaderTest");
    EXPECT_FALSE(BoardLoader::load_board_if_needed(job));
    EXPECT_EQ(job.board, nullptr);
}

TEST(BoardLoaderTest, RejectsInputThatIsNotADesign)
{
    core::RoutingJob job("BoardLoaderTest");
    job.set_input(kDataDir + "/expected/parity/Issue508-DAC2020_bm11.java21.ses");
    EXPECT_FALSE(BoardLoader::load_board_if_needed(job));
    EXPECT_EQ(job.board, nullptr);
}

} // namespace
} // namespace freerouting::management
