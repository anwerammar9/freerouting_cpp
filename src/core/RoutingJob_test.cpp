#include "core/RoutingJob.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <ios>
#include <regex>

namespace freerouting::core {
namespace {

namespace fs = std::filesystem;
const std::string kDataDir = FREEROUTING_TEST_DATA_DIR;

TEST(RoutingJobTest, NewJobsHaveJavaIdsAndNames)
{
    const RoutingJob job;
    EXPECT_TRUE(std::regex_match(job.id, std::regex("[0-9a-f-]{36}")));
    EXPECT_EQ(job.get_name(), "J-" + job.short_name);
    EXPECT_EQ(job.short_name.size(), 6u);

    const auto session_job = RoutingJob::for_session("3fa85f64-5717-4562-b3fc-2c963f66afa6");
    EXPECT_EQ(session_job->session_id, "3fa85f64-5717-4562-b3fc-2c963f66afa6");
    EXPECT_EQ(session_job->short_name.substr(0, 7), "3FA85F\\");
}

TEST(RoutingJobTest, SetInputReadsTheDesign)
{
    RoutingJob job;
    job.set_input(kDataDir + "/empty_board.dsn");
    ASSERT_TRUE(job.input.has_value());
    EXPECT_EQ(job.input->format, FileFormat::DSN);
    EXPECT_EQ(job.input->filename, "empty_board.dsn");
    EXPECT_EQ(job.input->directory_path, fs::absolute(kDataDir).lexically_normal().string());
    ASSERT_TRUE(job.input->data.has_value());
    EXPECT_EQ(job.input->data->substr(0, 4), "(pcb");
    EXPECT_EQ(job.get_name(), "empty_board");
    // Java setInputFromFile prepares "<input>.ses" next to the input.
    ASSERT_TRUE(job.output.has_value());
    EXPECT_EQ(job.output->filename, "empty_board.ses");
    EXPECT_EQ(job.output->format, FileFormat::SES);
}

TEST(RoutingJobTest, SetInputThrowsForAMissingFile)
{
    RoutingJob job;
    EXPECT_THROW(job.set_input(kDataDir + "/no_such_board.dsn"), std::ios_base::failure);
    EXPECT_FALSE(job.input.has_value());
}

TEST(RoutingJobTest, OutputFileFormats)
{
    RoutingJob job;
    EXPECT_TRUE(job.try_to_set_output_file("/tmp/out.ses"));
    EXPECT_EQ(job.output->format, FileFormat::SES);
    EXPECT_TRUE(job.try_to_set_output_file("/tmp/out.json"));
    EXPECT_EQ(job.output->format, FileFormat::KICAD_SESSION_JSON);
    EXPECT_TRUE(job.try_to_set_output_file("/tmp/out.dsn"));
    EXPECT_EQ(job.output->format, FileFormat::DSN);
    EXPECT_FALSE(job.try_to_set_output_file("/tmp/out.rules"));
    EXPECT_EQ(job.output->format, FileFormat::DSN); // unchanged
}

TEST(RoutingJobTest, SetRulesReadsAnExistingFileOnly)
{
    const fs::path rules = fs::temp_directory_path() / "RoutingJobTest_board.rules";
    std::ofstream(rules) << "(rules PCB board)";
    RoutingJob job;
    job.set_rules((fs::temp_directory_path() / "RoutingJobTest_missing.rules").string());
    EXPECT_FALSE(job.rules.has_value());
    job.set_rules(rules.string());
    ASSERT_TRUE(job.rules.has_value());
    EXPECT_EQ(job.rules->format, FileFormat::RULES);
    EXPECT_EQ(job.rules->filename, "RoutingJobTest_board.rules");
    EXPECT_EQ(job.rules->data.value_or(""), "(rules PCB board)");
    fs::remove(rules);
}

TEST(RoutingJobTest, PrioritiesSortByJavaOrdinal)
{
    RoutingJob low;
    RoutingJob high;
    low.set_priority(RoutingJobPriority::LOWEST);
    high.set_priority(RoutingJobPriority::HIGHEST);
    EXPECT_TRUE(low < high);
    EXPECT_FALSE(high < low);
    EXPECT_EQ(to_string(RoutingJobPriority::BELOWNORMAL), "BELOWNORMAL");
    EXPECT_EQ(to_string(RoutingJobPriority::ABOVENORMAL), "ABOVENORMAL");
}

} // namespace
} // namespace freerouting::core
