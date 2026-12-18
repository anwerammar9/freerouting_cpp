// T204a: RulesReader applied to loaded boards, compared with tests/data/expected/rules_reader/<case>.txt
// written by tools/java_ref/RulesReaderOracle.java (tools/java_ref/rules_reader_oracle.sh): the Java
// jar's HeadlessBoardManager.loadFromSpecctraDsn with DefaultSettings, then RulesReader.read.

#include "designforms/specctra/RulesReader.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "board/BoardLibrary.h"
#include "board/Padstack.h"
#include "board/Padstacks.h"
#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"
#include "management/HeadlessBoardManager.h"
#include "rules/BoardRules.h"
#include "rules/ClearanceMatrix.h"
#include "rules/Net.h"
#include "rules/NetClass.h"
#include "rules/ViaInfo.h"
#include "rules/ViaRule.h"
#include "settings/RouterSettings.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::designforms::specctra {
namespace {

const std::string kDataDir = FREEROUTING_TEST_DATA_DIR;

const char* java_bool(bool p_value) { return p_value ? "true" : "false"; }

/** Java AngleRestriction.toString (the board enum the rules store in Java). */
const char* java_angle(rules::AngleRestriction p_angle)
{
    switch (p_angle)
    {
    case rules::AngleRestriction::RIGHT:
        return "NINETY_DEGREE";
    case rules::AngleRestriction::FORTY_FIVE:
        return "FORTYFIVE_DEGREE";
    default:
        return "NONE";
    }
}

std::string java_costs(double p_preferred, double p_against)
{
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), " costs %.4f %.4f", p_preferred, p_against);
    return buffer;
}

/** The text RulesReaderOracle.java prints. */
std::string dump(bool p_result, board::RoutingBoard& p_board, const settings::RouterSettings& p_settings)
{
    std::ostringstream out;
    rules::BoardRules& rules = p_board.mutable_rules();
    const int layer_count = p_board.get_layer_count();
    out << "result " << java_bool(p_result) << '\n';
    out << "angle " << java_angle(rules.get_trace_angle_restriction()) << '\n';
    out << "default_half_width";
    for (int l = 0; l < layer_count; ++l)
    {
        out << ' ' << rules.get_default_trace_half_width(l);
    }
    out << '\n';
    const rules::ClearanceMatrix& matrix = rules.get_clearance_matrix();
    for (int i = 0; i < matrix.get_class_count(); ++i)
    {
        out << "clearance_class " << i << ' ' << matrix.get_name(i) << '\n';
    }
    for (int layer = 0; layer < matrix.get_layer_count(); ++layer)
    {
        for (int i = 0; i < matrix.get_class_count(); ++i)
        {
            out << "matrix " << layer << ' ' << i << ':';
            for (int j = 0; j < matrix.get_class_count(); ++j)
            {
                out << ' ' << matrix.get_value(i, j, layer, false);
            }
            out << '\n';
        }
    }
    out << "padstacks " << p_board.library().padstacks().count() << '\n';
    const rules::ViaInfos& via_infos = rules.get_via_infos();
    for (int i = 0; i < via_infos.count(); ++i)
    {
        const std::shared_ptr<rules::ViaInfo> via = via_infos.get(i);
        out << "via_info " << via->get_name() << " | " << via->get_padstack()->get_name() << " | "
            << via->get_clearance_class() << " | " << java_bool(via->attach_smd_allowed()) << '\n';
    }
    for (const std::unique_ptr<rules::ViaRule>& via_rule : rules.get_via_rules())
    {
        out << "via_rule " << via_rule->get_name() << ':';
        for (int i = 0; i < via_rule->via_count(); ++i)
        {
            out << ' ' << via_rule->get_via(i)->get_name();
        }
        out << '\n';
    }
    for (int i = 0; i < rules.get_net_classes().count(); ++i)
    {
        const rules::NetClass* net_class = rules.get_net_classes().get(i);
        out << "net_class " << net_class->get_name() << " | clearance " << net_class->get_trace_clearance_class()
            << " | via_rule " << (net_class->get_via_rule() == nullptr ? "null" : net_class->get_via_rule()->get_name())
            << " | half_width";
        for (int l = 0; l < net_class->layer_count(); ++l)
        {
            out << ' ' << net_class->get_trace_half_width(l);
        }
        out << " | active";
        for (int l = 0; l < net_class->layer_count(); ++l)
        {
            out << ' ' << java_bool(net_class->is_active_routing_layer(l));
        }
        out << " | shove_fixed " << java_bool(net_class->is_shove_fixed()) << " | pull_tight "
            << java_bool(net_class->is_pull_tight()) << '\n';
    }
    const rules::Nets& nets = rules.get_nets();
    for (int i = 1; i <= nets.max_net_no(); ++i)
    {
        const rules::Net* net = nets.get(i);
        out << "net " << i << ' ' << net->get_name() << " | "
            << (net->get_net_class() == nullptr ? "null" : net->get_net_class()->get_name()) << '\n';
    }
    out << "settings via_costs " << p_settings.get_via_costs() << " plane_via_costs "
        << p_settings.get_plane_via_costs() << " start_ripup_costs " << p_settings.get_start_ripup_costs()
        << " vias_allowed " << java_bool(p_settings.get_vias_allowed()) << " run_router "
        << java_bool(p_settings.get_run_router()) << " run_optimizer " << java_bool(p_settings.get_run_optimizer())
        << " run_fanout " << java_bool(p_settings.get_run_fanout()) << '\n';
    for (int l = 0; l < layer_count; ++l)
    {
        out << "settings_layer " << l << " active " << java_bool(p_settings.is_layer_active(l)) << " horizontal "
            << java_bool(p_settings.get_preferred_direction_is_horizontal(l))
            << java_costs(p_settings.get_preferred_direction_trace_costs(l),
                   p_settings.get_against_preferred_direction_trace_costs(l))
            << '\n';
    }
    return out.str();
}

std::vector<std::string> lines_of(const std::string& p_text)
{
    std::vector<std::string> lines;
    std::istringstream in(p_text);
    for (std::string line; std::getline(in, line);)
    {
        lines.push_back(line);
    }
    return lines;
}

struct OracleCase
{
    std::string name;
    std::string dsn;
    std::string rules;
    std::string design_name;
};

class RulesReaderOracleTest : public ::testing::TestWithParam<OracleCase>
{
};

TEST_P(RulesReaderOracleTest, MatchesTheJavaOracle)
{
    const OracleCase& test_case = GetParam();
    core::RoutingJob job;
    job.router_settings = settings::sources::DefaultSettings::create_settings();
    management::HeadlessBoardManager manager(&job);
    std::ifstream dsn(kDataDir + "/" + test_case.dsn, std::ios::binary);
    ASSERT_TRUE(dsn.good()) << test_case.dsn;
    manager.load_from_specctra_dsn(dsn, test_case.dsn);
    board::RoutingBoard* board = manager.get_routing_board();
    ASSERT_NE(nullptr, board);

    settings::RouterSettings target = settings::sources::DefaultSettings::create_settings();
    target.set_layer_count(board->get_layer_count());
    std::ifstream rules(kDataDir + "/" + test_case.rules, std::ios::binary);
    ASSERT_TRUE(rules.good()) << test_case.rules;
    const bool result = RulesReader::read(rules, test_case.design_name, *board, &target);

    std::ifstream expected_file(kDataDir + "/expected/rules_reader/" + test_case.name + ".txt", std::ios::binary);
    ASSERT_TRUE(expected_file.good()) << test_case.name;
    std::stringstream expected_text;
    expected_text << expected_file.rdbuf();
    const std::vector<std::string> expected = lines_of(expected_text.str());
    const std::vector<std::string> actual = lines_of(dump(result, *board, target));
    for (size_t i = 0; i < std::max(expected.size(), actual.size()); ++i)
    {
        ASSERT_EQ(i < expected.size() ? expected[i] : "<missing>", i < actual.size() ? actual[i] : "<missing>")
            << "line " << i + 1;
    }
}

INSTANTIATE_TEST_SUITE_P(Boards, RulesReaderOracleTest,
    ::testing::Values(
        OracleCase{ "Issue107", "Issue107-freq_teiler_200kHz_kicad.dsn", "Issue107-freq_teiler_200kHz_kicad.rules",
            "freq_teiler_200kHz_kicad" },
        OracleCase{ "Issue107_changed", "Issue107-freq_teiler_200kHz_kicad.dsn", "rules_reader/Issue107-changed.rules",
            "freq_teiler_200kHz_kicad" },
        OracleCase{ "Issue029", "Issue029-hw48na.dsn", "Issue029-hw48na.rules", "hw48na" }),
    [](const ::testing::TestParamInfo<OracleCase>& p_info) { return p_info.param.name; });

TEST(RulesReaderTest, RouterSettingsAreReadWithoutABoard)
{
    std::istringstream input(R"((rules PCB x
  (rule (width 100))
  (layer In1.Cu (rule (width 1)))
  (autoroute_settings
    (via_costs 42)
    (layer_rule In1.Cu (active off))
  )
))");
    std::shared_ptr<settings::RouterSettings> settings = RulesReader::read_router_settings(input);
    ASSERT_NE(nullptr, settings);
    EXPECT_EQ(42, settings->get_via_costs());
    // The layers come from the layer scopes of the file: In1.Cu is layer 0.
    EXPECT_FALSE(settings->is_layer_active(0));
}

TEST(RulesReaderTest, RouterSettingsAreNullWithoutTheScopeOrTheHeader)
{
    std::istringstream no_scope("(rules PCB x (rule (width 100)))");
    EXPECT_EQ(nullptr, RulesReader::read_router_settings(no_scope));
    std::istringstream empty("");
    EXPECT_EQ(nullptr, RulesReader::read_router_settings(empty));
    std::istringstream no_header("(pcb x (autoroute_settings (via_costs 3)))");
    EXPECT_EQ(nullptr, RulesReader::read_router_settings(no_header));
}

TEST(RulesReaderTest, AMissingHeaderOrEndOfFileFails)
{
    core::RoutingJob job;
    job.router_settings = settings::sources::DefaultSettings::create_settings();
    management::HeadlessBoardManager manager(&job);
    std::ifstream dsn(kDataDir + "/Issue107-freq_teiler_200kHz_kicad.dsn", std::ios::binary);
    manager.load_from_specctra_dsn(dsn, "Issue107");
    board::RoutingBoard* board = manager.get_routing_board();
    ASSERT_NE(nullptr, board);

    std::istringstream not_rules("(pcb freq_teiler_200kHz_kicad)");
    EXPECT_FALSE(RulesReader::read(not_rules, "freq_teiler_200kHz_kicad", *board));
    std::istringstream truncated("(rules PCB freq_teiler_200kHz_kicad (rule (width 100))");
    EXPECT_FALSE(RulesReader::read(truncated, "freq_teiler_200kHz_kicad", *board));
    // The width before the end of file was applied (Java has no rollback).
    EXPECT_EQ(500, board->mutable_rules().get_default_trace_half_width(0));
}

} // namespace
} // namespace freerouting::designforms::specctra
