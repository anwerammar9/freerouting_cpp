// BatchFanout on real boards, compared with tests/data/expected/fanout/<board>.json written by
// tools/java_ref/FanoutOracle.java (the Java jar: HeadlessBoardManager load with DefaultSettings,
// fanout.max_milliseconds_per_pin raised so the result does not depend on machine speed, then
// BatchFanout.fanoutBoard).

#include "autoroute/BatchFanout.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/Via.h"
#include "core/RoutingJob.h"
#include "management/HeadlessBoardManager.h"
#include "settings/Json.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::autoroute {
namespace {

using settings::Json;

class BatchFanoutOracleTest : public ::testing::TestWithParam<std::string>
{
protected:
    struct Run
    {
        Json expected;
        core::RoutingJob job;
        std::unique_ptr<management::HeadlessBoardManager> manager;
        board::RoutingBoard* board = nullptr;
    };

    /** Loads the board like the Java oracle: DefaultSettings, per-pin time limit raised. */
    static void load(Run& p_run, const std::string& p_board_name)
    {
        const std::string data_dir = FREEROUTING_TEST_DATA_DIR;
        p_run.expected = Json::parse_file(data_dir + "/expected/fanout/" + p_board_name + ".json");
        p_run.job.router_settings = settings::sources::DefaultSettings::create_settings();
        p_run.job.router_settings.fanout.max_milliseconds_per_pin = 100000000LL;
        p_run.manager = std::make_unique<management::HeadlessBoardManager>(&p_run.job);
        std::ifstream input(data_dir + "/" + p_board_name + ".dsn", std::ios::binary);
        ASSERT_TRUE(input.good());
        p_run.manager->load_from_specctra_dsn(input, p_board_name + ".dsn");
        p_run.board = p_run.manager->get_routing_board();
        ASSERT_NE(nullptr, p_run.board);
    }
};

// The fanout sees exactly Java's inputs, runs to completion and produces a sane result.
TEST_P(BatchFanoutOracleTest, RunsOnJavasInputs)
{
    Run run;
    load(run, GetParam());
    const Json& expected = run.expected;
    board::RoutingBoard* board = run.board;

    EXPECT_EQ(expected.find("smd_pins")->as_long(), static_cast<long long>(board->get_smd_pins().size()));
    EXPECT_EQ(expected.find("vias_before")->as_long(), static_cast<long long>(board->get_vias().size()));
    EXPECT_EQ(expected.find("traces_before")->as_long(), static_cast<long long>(board->get_traces().size()));

    const BatchFanout::FanoutRunSummary summary =
        BatchFanout::fanout_board(board, &run.job.router_settings, nullptr);
    EXPECT_EQ(expected.find("total_smd_pins")->as_long(), summary.escape_statistics.total_smd_pins);
    EXPECT_GE(summary.completed_pass_count, 1);
    EXPECT_LE(summary.completed_pass_count, run.job.router_settings.fanout.max_passes.value_or(20));
    EXPECT_GT(summary.escape_statistics.escaped_count, 0);
    EXPECT_LE(summary.escape_statistics.escaped_count, summary.escape_statistics.total_smd_pins);
    EXPECT_GT(board->get_vias().size(), static_cast<std::size_t>(expected.find("vias_before")->as_long()));

    // The C++ outcome next to Java's, for the parity work (see the exact test below).
    RecordProperty("java_escaped", static_cast<int>(expected.find("escaped")->as_long()));
    RecordProperty("cpp_escaped", summary.escape_statistics.escaped_count);
    RecordProperty("java_vias_after", static_cast<int>(expected.find("vias_after")->as_long()));
    RecordProperty("cpp_vias_after", static_cast<int>(board->get_vias().size()));
}

// Exact parity of the outcome (T611f): passes, escaped pins, vias and traces equal Java's on all boards.
TEST_P(BatchFanoutOracleTest, MatchesTheJavaOutcomeExactly)
{
    Run run;
    load(run, GetParam());
    const BatchFanout::FanoutRunSummary summary =
        BatchFanout::fanout_board(run.board, &run.job.router_settings, nullptr);
    // FANOUT_DUMP=<file>: write the sorted vias/traces in the format of tools/java_ref/FanoutDump.java.
    if (const char* dump_path = std::getenv("FANOUT_DUMP"))
    {
        std::vector<std::string> lines;
        char buf[256];
        for (board::Via* via : run.board->get_vias())
        {
            const geometry::planar::FloatPoint c = via->get_center().to_float();
            std::snprintf(buf, sizeof buf, "VIA net=%d %.2f %.2f", via->get_net_no(0), c.x, c.y);
            lines.emplace_back(buf);
        }
        for (board::Trace* trace : run.board->get_traces())
        {
            std::snprintf(buf, sizeof buf, "TRACE net=%d L=%d hw=%d", trace->get_net_no(0), trace->get_layer(),
                          trace->get_half_width());
            std::string line = buf;
            for (int i = 0; i < trace->corner_count(); ++i)
            {
                const geometry::planar::FloatPoint c = trace->corner(i).to_float();
                std::snprintf(buf, sizeof buf, " (%.2f,%.2f)", c.x, c.y);
                line += buf;
            }
            lines.push_back(line);
        }
        std::sort(lines.begin(), lines.end());
        std::ofstream out(dump_path);
        for (const std::string& l : lines)
        {
            out << l << "\n";
        }
    }
    EXPECT_EQ(run.expected.find("completed_passes")->as_long(), summary.completed_pass_count);
    EXPECT_EQ(run.expected.find("escaped")->as_long(), summary.escape_statistics.escaped_count);
    EXPECT_EQ(run.expected.find("vias_after")->as_long(), static_cast<long long>(run.board->get_vias().size()));
    EXPECT_EQ(run.expected.find("traces_after")->as_long(), static_cast<long long>(run.board->get_traces().size()));
}

INSTANTIATE_TEST_SUITE_P(JavaOracle, BatchFanoutOracleTest,
                         ::testing::Values("Issue143-rpi_splitter", "Issue026-J2_reference", "Issue558-dev-board",
                                           "Issue508-DAC2020_bm05", "Issue034-Green14SegLED"),
                         [](const ::testing::TestParamInfo<std::string>& p_info) {
                             std::string name = p_info.param;
                             for (char& c : name)
                             {
                                 if (!std::isalnum(static_cast<unsigned char>(c)))
                                 {
                                     c = '_';
                                 }
                             }
                             return name;
                         });

} // namespace
} // namespace freerouting::autoroute
