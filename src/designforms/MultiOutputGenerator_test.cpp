#include "designforms/MultiOutputGenerator.h"

#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"
#include "designforms/specctra/SessionWriter.h"
#include "management/HeadlessBoardManager.h"

#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

namespace freerouting::designforms {
namespace {

class MultiOutputGeneratorTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/empty_board.dsn", std::ios::binary);
        manager_.load_from_specctra_dsn(input, "empty_board.dsn");
        board_ = manager_.get_shared_routing_board();
        ASSERT_NE(board_, nullptr);
    }

    core::RoutingJob job_{"MultiOutputGeneratorTest"};
    management::HeadlessBoardManager manager_{&job_};
    std::shared_ptr<board::RoutingBoard> board_;
};

TEST_F(MultiOutputGeneratorTest, SesIsTheSessionWriterOutput)
{
    const auto result = MultiOutputGenerator::generate_outputs(board_.get(), "my_board", {core::FileFormat::SES});
    std::ostringstream expected;
    specctra::SessionWriter::write(*board_, expected, "my_board");

    ASSERT_EQ(result.get_files().size(), 1u);
    EXPECT_EQ(result.get_files()[0].first, core::FileFormat::SES);
    ASSERT_TRUE(result.get_file_as_text(core::FileFormat::SES).has_value());
    EXPECT_EQ(*result.get_file_as_text(core::FileFormat::SES), expected.str());
}

TEST_F(MultiOutputGeneratorTest, BlankDesignNameBecomesDesign)
{
    const auto result = MultiOutputGenerator::generate_outputs(board_.get(), "  ", {core::FileFormat::SES});
    std::ostringstream expected;
    specctra::SessionWriter::write(*board_, expected, "design");
    EXPECT_EQ(result.get_file_as_text(core::FileFormat::SES).value_or(""), expected.str());
}

TEST_F(MultiOutputGeneratorTest, OtherFormatsAreNotProduced)
{
    const auto result = MultiOutputGenerator::generate_outputs(
        board_.get(), "my_board", {core::FileFormat::SCR, core::FileFormat::DRC_JSON, core::FileFormat::DSN});
    EXPECT_TRUE(result.get_files().empty());
    EXPECT_FALSE(result.get_file(core::FileFormat::SCR).has_value());
}

TEST(MultiOutputGeneratorNullTest, NullBoardGivesAnEmptyResult)
{
    const auto result = MultiOutputGenerator::generate_outputs(nullptr, "x", {core::FileFormat::SES});
    EXPECT_TRUE(result.get_files().empty());
}

TEST(MultiOutputResultTest, PutFileKeepsTheFirstPosition)
{
    MultiOutputGenerator::MultiOutputResult result;
    result.put_file(core::FileFormat::SES, {'a'});
    result.put_file(core::FileFormat::SCR, {'b'});
    result.put_file(core::FileFormat::SES, {'c'});
    ASSERT_EQ(result.get_files().size(), 2u);
    EXPECT_EQ(result.get_files()[0].first, core::FileFormat::SES);
    EXPECT_EQ(result.get_file_as_text(core::FileFormat::SES).value(), "c");
}

} // namespace
} // namespace freerouting::designforms
