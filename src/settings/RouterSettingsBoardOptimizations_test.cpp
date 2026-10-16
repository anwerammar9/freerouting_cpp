// T307: RouterSettings::apply_board_specific_optimizations on real boards, compared value by value
// with tests/data/expected/router_settings/<board>.json written by tools/java_ref/RouterSettingsOracle.java
// (the Java 2.1.0 jar running DefaultSettings -> setLayerCount -> applyBoardSpecificOptimizations).

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <string>
#include <variant>
#include <vector>

#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"
#include "management/HeadlessBoardManager.h"
#include "settings/Json.h"
#include "settings/RouterSettings.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::settings {
namespace {

struct OracleCase
{
    std::string dsn;
    std::string expected;
};

std::vector<OracleCase> oracle_cases()
{
    return {
        {"empty_board.dsn", "empty_board.json"},
        {"Issue034-Green14SegLED.dsn", "Issue034-Green14SegLED.json"},
        {"Issue269-min_fr_test/min_fr_test.dsn", "min_fr_test.json"},
        {"Issue269-NoViasOnPowerPlanes/Issue269-NoViasOnPowerPlanes.dsn", "Issue269-NoViasOnPowerPlanes.json"},
        {"Issue508-DAC2020_bm11.dsn", "Issue508-DAC2020_bm11.json"},
        {"Issue289-Autorouter_PCB_FHT-8086_2024-03-08.dsn", "Issue289-Autorouter_PCB_FHT-8086_2024-03-08.json"},
        {"Issue508-DAC2020_bm09.dsn", "Issue508-DAC2020_bm09.json"},
        {"Issue508-DAC2020_bm04.dsn", "Issue508-DAC2020_bm04.json"},
    };
}

/** Java Double.toString text -> the same double (strtod rounds correctly). */
double java_double(const Json& p_value)
{
    return std::strtod(p_value.number_text().c_str(), nullptr);
}

void expect_state(const Json& p_expected, const RouterSettings& p_settings, const std::string& p_context)
{
    ASSERT_TRUE(p_settings.layers.has_value()) << p_context;
    const auto& layers = *p_settings.layers;
    const auto& preferred = p_settings.scoring.preferred_direction_trace_cost.value();
    const auto& undesired = p_settings.scoring.undesired_direction_trace_cost.value();
    const std::size_t count = p_expected.find("routable")->size();
    ASSERT_EQ(count, layers.size()) << p_context;
    ASSERT_EQ(count, preferred.size()) << p_context;
    ASSERT_EQ(count, undesired.size()) << p_context;

    EXPECT_EQ(p_expected.find("applied")->as_bool(), p_settings.are_board_specific_trace_costs_applied())
        << p_context;
    for (std::size_t i = 0; i < count; ++i)
    {
        const std::string where = p_context + " layer " + std::to_string(i);
        EXPECT_EQ((*p_expected.find("routable"))[i].as_bool(), layers[i].routable.value()) << where;
        EXPECT_EQ((*p_expected.find("horizontal"))[i].as_bool(), layers[i].preferred_direction_horizontal.value())
            << where;
        // Exact comparisons: the Java text round-trips to the identical double.
        EXPECT_EQ(java_double((*p_expected.find("bend"))[i]), layers[i].bend_cost.value()) << where;
        EXPECT_EQ(java_double((*p_expected.find("preferred"))[i]), preferred[i]) << where;
        EXPECT_EQ(java_double((*p_expected.find("undesired"))[i]), undesired[i]) << where;
    }
}

class RouterSettingsBoardOptimizationsTest : public ::testing::TestWithParam<OracleCase>
{
};

TEST_P(RouterSettingsBoardOptimizationsTest, MatchesTheJavaOracle)
{
    const OracleCase& test_case = GetParam();
    const std::string data_dir = FREEROUTING_TEST_DATA_DIR;
    const Json expected = Json::parse_file(data_dir + "/expected/router_settings/" + test_case.expected);

    core::RoutingJob job;
    management::HeadlessBoardManager manager(&job);
    std::ifstream input(data_dir + "/" + test_case.dsn, std::ios::binary);
    ASSERT_TRUE(input.good()) << test_case.dsn;
    manager.load_from_specctra_dsn(input, test_case.dsn);
    const board::RoutingBoard* board = manager.get_routing_board();
    ASSERT_NE(nullptr, board) << test_case.dsn;

    // The board facts the Java method reads.
    EXPECT_EQ(expected.find("width")->as_long(), board->get_bounding_box().width());
    EXPECT_EQ(expected.find("height")->as_long(), board->get_bounding_box().height());
    const Json& signal = *expected.find("signal");
    ASSERT_EQ(signal.size(), static_cast<std::size_t>(board->get_layer_count()));
    for (int i = 0; i < board->get_layer_count(); ++i)
    {
        EXPECT_EQ(signal[static_cast<std::size_t>(i)].as_bool(),
                  board->get_layer_structure().get_layer(i)->is_signal);
    }

    // Java HeadlessBoardManager.applyRouterSettingsForLoadedBoard on DefaultSettings.
    RouterSettings settings = sources::DefaultSettings::create_settings();
    if (settings.get_layer_count() != board->get_layer_count())
    {
        settings.set_layer_count(board->get_layer_count());
    }
    settings.apply_board_specific_optimizations(*board);
    expect_state(*expected.find("first"), settings, test_case.dsn + " first");

    // A second call must keep the (now bumped) trace costs: they are applied only once.
    (*settings.scoring.preferred_direction_trace_cost)[0] += 0.5;
    settings.apply_board_specific_optimizations(*board);
    expect_state(*expected.find("second_after_bump"), settings, test_case.dsn + " second");
}

INSTANTIATE_TEST_SUITE_P(JavaOracle, RouterSettingsBoardOptimizationsTest, ::testing::ValuesIn(oracle_cases()),
                         [](const ::testing::TestParamInfo<OracleCase>& p_info) {
                             std::string name = p_info.param.expected.substr(0, p_info.param.expected.size() - 5);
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
} // namespace freerouting::settings
