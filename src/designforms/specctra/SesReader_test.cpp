#include "designforms/specctra/SesReader.h"

#include <gtest/gtest.h>

#include <cctype>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

#include "board/RoutingBoard.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "designforms/specctra/DsnReader.h"
#include "designforms/specctra/SessionWriter.h"

namespace freerouting::designforms::specctra {
namespace {

std::string read_file(const std::string& p_path)
{
    std::ifstream in(p_path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::unique_ptr<board::RoutingBoard> load_board(const std::string& p_dsn)
{
    std::istringstream input(read_file(std::string(FREEROUTING_TEST_DATA_DIR) + "/" + p_dsn));
    BoardReadResult result = DsnReader::read_board(input);
    if (auto* success = std::get_if<board_read_result::Success>(&result))
    {
        return std::move(success->board);
    }
    if (auto* outline_missing = std::get_if<board_read_result::OutlineMissing>(&result))
    {
        return std::move(outline_missing->board);
    }
    return nullptr;
}

/** The numbers the throwaway Java harness prints for a board (see the oracle comment below). */
struct BoardStats
{
    int traces = 0;
    int vias = 0;
    long long corners = 0;
    long long half_width_sum = 0;
    long long via_checksum = 0;
};

BoardStats stats_of(const board::RoutingBoard& p_board)
{
    BoardStats result;
    for (const board::Trace* trace : p_board.get_traces())
    {
        ++result.traces;
        result.corners += trace->corner_count();
        result.half_width_sum += trace->get_half_width();
    }
    for (const board::Via* via : p_board.get_vias())
    {
        ++result.vias;
        result.via_checksum += via->get_center().x + 3LL * via->get_center().y;
    }
    return result;
}

struct SesOracle
{
    const char* dsn;
    const char* ses;
    int traces_before;
    SesImportSummary summary;
    BoardStats after;
};

class SesReaderOracleTest : public ::testing::TestWithParam<SesOracle>
{
};

// Expected values come from the shipped Freerouting 2.1.0 jar: DsnReader.readBoard(dsn), then
// SesReader.read(ses, board), then the trace/via count, the sum of PolylineTrace.cornerCount(),
// the sum of Trace.getHalfWidth() and sum(x + 3 y) of the rounded via centres. Every board has
// dsnToBoard(1) / resolution == 1.0.
TEST_P(SesReaderOracleTest, ImportMatchesJava)
{
    const SesOracle& oracle = GetParam();
    std::unique_ptr<board::RoutingBoard> board = load_board(oracle.dsn);
    ASSERT_NE(nullptr, board);
    ASSERT_EQ(oracle.traces_before, stats_of(*board).traces);

    std::istringstream ses(read_file(std::string(FREEROUTING_TEST_DATA_DIR) + "/" + oracle.ses));
    const SesImportSummary summary = SesReader::read(ses, *board);
    EXPECT_EQ(oracle.summary.wires_imported, summary.wires_imported);
    EXPECT_EQ(oracle.summary.vias_imported, summary.vias_imported);
    EXPECT_EQ(oracle.summary.errors_encountered, summary.errors_encountered);

    const BoardStats after = stats_of(*board);
    EXPECT_EQ(oracle.after.traces, after.traces);
    EXPECT_EQ(oracle.after.vias, after.vias);
    EXPECT_EQ(oracle.after.corners, after.corners);
    EXPECT_EQ(oracle.after.half_width_sum, after.half_width_sum);
    EXPECT_EQ(oracle.after.via_checksum, after.via_checksum);
}

INSTANTIATE_TEST_SUITE_P(
    JavaOracle, SesReaderOracleTest,
    ::testing::Values(
        SesOracle{ "Issue026-J2_reference.dsn", "Issue026-J2_reference.ses", 0, { 89, 10, 0 },
                   { 89, 10, 238, 111250, -13563411 } },
        SesOracle{ "Issue269-NoViasOnPowerPlanes/Issue269-NoViasOnPowerPlanes.dsn",
                   "Issue269-NoViasOnPowerPlanes/Issue269-NoViasOnPowerPlanes.ses", 0, { 16, 3, 0 },
                   { 16, 3, 44, 15500, -4877426 } },
        SesOracle{ "Issue508-DAC2020_bm01.dsn", "Issue508-DAC2020_bm01.ses", 0, { 310, 36, 0 },
                   { 310, 36, 939, 310000, -59843713 } },
        SesOracle{ "Issue593-BBD_Mars-64.dsn", "Issue593-BBD_Mars-64.ses", 0, { 215, 51, 0 },
                   { 215, 51, 679, 268750, -110947928 } },
        SesOracle{ "Issue283-UnconnectedTracesUnderPads/Natural_Tone_Preamp.dsn",
                   "Issue283-UnconnectedTracesUnderPads/Natural_Tone_Preamp.ses", 56, { 403, 94, 0 },
                   { 459, 94, 1803, 369062, -153366900 } }),
    [](const ::testing::TestParamInfo<SesOracle>& p_info) {
        std::string name = p_info.param.ses;
        name = name.substr(name.find_last_of('/') + 1);
        name = name.substr(0, name.find('.'));
        for (char& c : name)
        {
            if (!std::isalnum(static_cast<unsigned char>(c)))
            {
                c = '_';
            }
        }
        return name;
    });

// T203 round trip: the SES the C++ SessionWriter writes for a routed board imports back into a
// fresh copy of the same DSN with the same traces and vias.
TEST(SesReaderTest, RoundTripThroughTheSessionWriter)
{
    std::unique_ptr<board::RoutingBoard> routed = load_board("Issue026-J2_reference.dsn");
    ASSERT_NE(nullptr, routed);
    std::istringstream original_ses(read_file(std::string(FREEROUTING_TEST_DATA_DIR) + "/Issue026-J2_reference.ses"));
    SesReader::read(original_ses, *routed);
    const BoardStats expected = stats_of(*routed);
    ASSERT_GT(expected.traces, 0);

    std::ostringstream written;
    SessionWriter::write(*routed, written, "Issue026-J2_reference.dsn");

    std::unique_ptr<board::RoutingBoard> fresh = load_board("Issue026-J2_reference.dsn");
    ASSERT_NE(nullptr, fresh);
    std::istringstream written_ses(written.str());
    const SesImportSummary summary = SesReader::read(written_ses, *fresh);
    EXPECT_EQ(0, summary.errors_encountered);
    EXPECT_EQ(expected.vias, summary.vias_imported);

    const BoardStats actual = stats_of(*fresh);
    EXPECT_EQ(expected.traces, actual.traces);
    EXPECT_EQ(expected.vias, actual.vias);
    EXPECT_EQ(expected.corners, actual.corners);
    EXPECT_EQ(expected.half_width_sum, actual.half_width_sum);
    EXPECT_EQ(expected.via_checksum, actual.via_checksum);
}

TEST(SesReaderTest, RejectsAStreamWithoutASessionHeader)
{
    std::unique_ptr<board::RoutingBoard> board = load_board("Issue026-J2_reference.dsn");
    ASSERT_NE(nullptr, board);
    std::istringstream not_a_session("(pcb foo)");
    EXPECT_THROW(SesReader::read(not_a_session, *board), std::runtime_error);
}

TEST(SesReaderTest, UnknownNetIsCountedAsAnErrorAndSkipped)
{
    std::unique_ptr<board::RoutingBoard> board = load_board("Issue026-J2_reference.dsn");
    ASSERT_NE(nullptr, board);
    std::istringstream ses(
        "(session x (routes (network_out (net NoSuchNet (wire (path F.Cu 250 0 0 1000 0))))))");
    const SesImportSummary summary = SesReader::read(ses, *board);
    EXPECT_EQ(0, summary.wires_imported);
    EXPECT_EQ(1, summary.errors_encountered);
    EXPECT_TRUE(board->get_traces().empty());
}

} // namespace
} // namespace freerouting::designforms::specctra
