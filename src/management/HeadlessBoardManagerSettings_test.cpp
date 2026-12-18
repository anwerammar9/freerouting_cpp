// T124b: HeadlessBoardManager::apply_router_settings_for_loaded_board on real boards, compared with
// tests/data/expected/board_settings/<case>.json written by tools/java_ref/BoardSettingsOracle.java
// (the Java jar's HeadlessBoardManager.loadFromSpecctraDsn with DefaultSettings + the same overrides).

#include <gtest/gtest.h>

#include <fstream>
#include <functional>
#include <string>
#include <typeinfo>
#include <vector>

#include "board/BoardOutline.h"
#include "board/Layer.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/SearchTreeManager.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/PolygonShape.h"
#include "board/ConductionArea.h"
#include "board/ObstacleArea.h"
#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"
#include "management/HeadlessBoardManager.h"
#include "rules/BoardRules.h"
#include "rules/ClearanceMatrix.h"
#include "rules/Net.h"
#include "settings/Json.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::management {
namespace {

using settings::Json;

struct OracleCase
{
    std::string name;
    std::string dsn;
    std::function<void(settings::RouterSettings&)> configure;
};

std::vector<OracleCase> oracle_cases()
{
    return {
        {"empty_board_default", "empty_board.dsn", [](settings::RouterSettings&) {}},
        {"Issue026_default", "Issue026-J2_reference.dsn", [](settings::RouterSettings&) {}},
        {"Issue026_hole200", "Issue026-J2_reference.dsn",
         [](settings::RouterSettings& s) { s.hole_clearance_um = 200.0; }},
        {"Issue558_hole200_edge500", "Issue558-dev-board.dsn",
         [](settings::RouterSettings& s) {
             s.hole_clearance_um = 200.0;
             s.copper_to_edge_clearance_um = 500.0;
         }},
        {"Issue054_default", "Issue054-tairakb.dsn", [](settings::RouterSettings&) {}},
        {"Issue054_plane_obstacle", "Issue054-tairakb.dsn",
         [](settings::RouterSettings& s) { s.plane_as_obstacle = true; }},
        {"min_fr_test_plane_nets", "Issue269-min_fr_test/min_fr_test.dsn",
         [](settings::RouterSettings& s) {
             s.plane_nets = std::vector<std::string>{"/C0", " GND ", "nosuch"};
         }},
        {"Issue143_default", "Issue143-rpi_splitter_mod.dsn", [](settings::RouterSettings&) {}},
        {"Issue034_noedge", "Issue034-Green14SegLED.dsn",
         [](settings::RouterSettings& s) { s.copper_to_edge_clearance_um = 0.0; }},
    };
}

class HeadlessBoardManagerSettingsTest : public ::testing::TestWithParam<OracleCase>
{
};

TEST_P(HeadlessBoardManagerSettingsTest, MatchesTheJavaOracle)
{
    const OracleCase& test_case = GetParam();
    const std::string data_dir = FREEROUTING_TEST_DATA_DIR;
    const Json expected = Json::parse_file(data_dir + "/expected/board_settings/" + test_case.name + ".json");

    core::RoutingJob job;
    job.router_settings = settings::sources::DefaultSettings::create_settings();
    test_case.configure(job.router_settings);
    HeadlessBoardManager manager(&job);
    std::ifstream input(data_dir + "/" + test_case.dsn, std::ios::binary);
    ASSERT_TRUE(input.good()) << test_case.dsn;
    manager.load_from_specctra_dsn(input, test_case.dsn);
    board::RoutingBoard* board = manager.get_routing_board();
    ASSERT_NE(nullptr, board);
    const rules::BoardRules& board_rules = board->get_rules();
    const rules::ClearanceMatrix& matrix = board_rules.get_clearance_matrix();

    EXPECT_EQ(expected.find("hole_clearance")->as_long(), board_rules.get_hole_clearance());
    EXPECT_EQ(expected.find("ignore_conduction")->as_bool(), board_rules.is_ignore_conduction());

    const Json& classes = *expected.find("classes");
    ASSERT_EQ(classes.size(), static_cast<std::size_t>(matrix.get_class_count()));
    for (int i = 0; i < matrix.get_class_count(); ++i)
    {
        EXPECT_EQ(classes[static_cast<std::size_t>(i)].as_string(), matrix.get_name(i)) << "class " << i;
    }
    const Json& expected_matrix = *expected.find("matrix");
    ASSERT_EQ(expected_matrix.size(), static_cast<std::size_t>(matrix.get_layer_count()));
    for (int layer = 0; layer < matrix.get_layer_count(); ++layer)
    {
        for (int i = 0; i < matrix.get_class_count(); ++i)
        {
            for (int j = 0; j < matrix.get_class_count(); ++j)
            {
                EXPECT_EQ(expected_matrix[static_cast<std::size_t>(layer)][static_cast<std::size_t>(i)]
                              [static_cast<std::size_t>(j)].as_long(),
                          matrix.get_value(i, j, layer, false))
                    << "layer " << layer << " classes " << i << "/" << j;
            }
        }
    }

    int outline_class = -1;
    std::vector<int> keepout_classes;
    std::vector<bool> conduction_is_obstacle;
    for (board::Item* item : board->get_items())
    {
        if (outline_class < 0 && dynamic_cast<board::BoardOutline*>(item) != nullptr)
        {
            outline_class = item->get_clearance_class();
        }
        if (typeid(*item) == typeid(board::ObstacleArea))
        {
            keepout_classes.push_back(item->get_clearance_class());
        }
        if (auto* conduction = dynamic_cast<board::ConductionArea*>(item))
        {
            conduction_is_obstacle.push_back(conduction->get_is_obstacle());
        }
    }
    EXPECT_EQ(expected.find("outline_class")->as_long(), outline_class);
    const Json& expected_keepouts = *expected.find("keepout_classes");
    ASSERT_EQ(expected_keepouts.size(), keepout_classes.size());
    for (std::size_t i = 0; i < keepout_classes.size(); ++i)
    {
        EXPECT_EQ(expected_keepouts[i].as_long(), keepout_classes[i]) << "keepout " << i;
    }
    const Json& expected_conduction = *expected.find("conduction_is_obstacle");
    ASSERT_EQ(expected_conduction.size(), conduction_is_obstacle.size());
    for (std::size_t i = 0; i < conduction_is_obstacle.size(); ++i)
    {
        EXPECT_EQ(expected_conduction[i].as_bool(), conduction_is_obstacle[i]) << "conduction area " << i;
    }

    std::vector<std::string> plane_nets;
    for (const rules::Net* net : board_rules.get_nets().get_nets())
    {
        if (net != nullptr && net->contains_plane())
        {
            plane_nets.push_back(net->get_name());
        }
    }
    const Json& expected_planes = *expected.find("plane_nets");
    ASSERT_EQ(expected_planes.size(), plane_nets.size());
    for (std::size_t i = 0; i < plane_nets.size(); ++i)
    {
        EXPECT_EQ(expected_planes[i].as_string(), plane_nets[i]);
    }
}

INSTANTIATE_TEST_SUITE_P(JavaOracle, HeadlessBoardManagerSettingsTest, ::testing::ValuesIn(oracle_cases()),
                         [](const ::testing::TestParamInfo<OracleCase>& p_info) { return p_info.param.name; });

// The layer arrays and board-specific costs are applied during the load (moved from the CLI).
TEST(HeadlessBoardManagerSettingsTest, LoadSizesTheRouterSettingsToTheBoard)
{
    core::RoutingJob job;
    HeadlessBoardManager manager(&job);
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/empty_board.dsn", std::ios::binary);
    manager.load_from_specctra_dsn(input, "empty_board.dsn");
    EXPECT_EQ(2, job.router_settings.get_layer_count());
    EXPECT_TRUE(job.router_settings.are_board_specific_trace_costs_applied());
}

// All four overrides are null on a default-constructed RoutingJob: the board rules stay as read.
TEST(HeadlessBoardManagerSettingsTest, NullOverridesLeaveTheRulesUntouched)
{
    core::RoutingJob job;
    HeadlessBoardManager manager(&job);
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/Issue026-J2_reference.dsn", std::ios::binary);
    manager.load_from_specctra_dsn(input, "Issue026-J2_reference.dsn");
    const rules::ClearanceMatrix& matrix = manager.get_routing_board()->get_rules().get_clearance_matrix();
    EXPECT_LT(matrix.get_no(HeadlessBoardManager::BOARD_EDGE_CLEARANCE_CLASS_NAME), 0);
    EXPECT_LT(matrix.get_no(HeadlessBoardManager::HOLE_EDGE_CLEARANCE_CLASS_NAME), 0);
}

// Java ignores a negative clearance with a warning.
TEST(HeadlessBoardManagerSettingsTest, NegativeClearancesAreIgnored)
{
    core::RoutingJob job;
    job.router_settings.hole_clearance_um = -1.0;
    job.router_settings.copper_to_edge_clearance_um = -1.0;
    HeadlessBoardManager manager(&job);
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/Issue026-J2_reference.dsn", std::ios::binary);
    manager.load_from_specctra_dsn(input, "Issue026-J2_reference.dsn");
    const board::RoutingBoard* board = manager.get_routing_board();
    EXPECT_EQ(0, board->get_rules().get_hole_clearance());
    EXPECT_LT(board->get_rules().get_clearance_matrix().get_no(HeadlessBoardManager::BOARD_EDGE_CLEARANCE_CLASS_NAME),
              0);
}

// ---- T124c: post-load processing ----

TEST(HeadlessBoardManagerPostLoadTest, PowerPlaneWarningMatchesJava)
{
    core::RoutingJob job;
    HeadlessBoardManager manager(&job);
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/Issue269-NoViasOnPowerPlanes/Issue269-NoViasOnPowerPlanes.dsn",
                        std::ios::binary);
    manager.load_from_specctra_dsn(input, "Issue269-NoViasOnPowerPlanes.dsn");
    const std::string warning = manager.validate_power_planes();
    // The violation lines the Java 2.1.0 jar prints for this board.
    EXPECT_EQ(0u, warning.find("Power-plane validation failed:\n"
                               "- Dedicated power layer 'GND' has no conduction areas defined.\n"
                               "- Dedicated power layer 'PWR' has no conduction areas defined.\n"
                               "\nProper Definition and Best Practices for Power Planes:\n"));
}

TEST(HeadlessBoardManagerPostLoadTest, CleanBoardHasNoDesignWarnings)
{
    core::RoutingJob job;
    HeadlessBoardManager manager(&job);
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/Issue026-J2_reference.dsn", std::ios::binary);
    manager.load_from_specctra_dsn(input, "Issue026-J2_reference.dsn");
    EXPECT_TRUE(manager.validate_power_planes().empty());
    EXPECT_TRUE(manager.validate_board_design_errors().empty());
    // Java: no pre-existing clearance violations on this board either.
    EXPECT_EQ(0, manager.get_routing_board()->pre_existing_clearance_violations_count);
}

// Java RoutingBoard.reduceNetsOfRouteItems: a trace with nets {1, 2} starting on a pin of net 1
// keeps net 1 only.
TEST(HeadlessBoardManagerPostLoadTest, ReduceNetsOfRouteItemsDropsTheNetOfNoContact)
{
    std::vector<std::shared_ptr<board::Layer>> layers = {std::make_shared<board::Layer>("Top", true),
                                                         std::make_shared<board::Layer>("Bottom", true)};
    board::LayerStructure layer_structure(layers);
    auto rules = std::make_unique<rules::BoardRules>(layer_structure, 1);
    rules->get_nets().add("net1", 1, false);
    rules->get_nets().add("net2", 1, false);
    auto board = std::make_shared<board::RoutingBoard>(geometry::planar::IntBox(0, 0, 10000, 10000), layer_structure,
                                                       std::move(rules), nullptr);
    auto* pin = new board::Pin(7, 1, {1}, 1, board->generate_item_id(), board::FixedState::NOT_FIXED, board.get());
    pin->set_center(geometry::planar::IntPoint(200, 200));
    auto* padstack = new board::Padstack("p1");
    padstack->set_from_layer(0);
    padstack->set_to_layer(0);
    padstack->add_shape(0, std::make_unique<geometry::planar::PolygonShape>(std::vector<geometry::planar::IntPoint>{
                               {-50, -50}, {50, -50}, {50, 50}, {-50, 50}}));
    pin->set_padstack(padstack);
    pin->set_bounding_box(geometry::planar::IntBox(150, 150, 250, 250));
    board->get_search_tree_manager()->insert(pin);
    board->add_item(std::unique_ptr<board::Pin>(pin));
    auto polyline = std::make_shared<geometry::planar::Polyline>(geometry::planar::Polyline::from_corners(
        {geometry::planar::IntPoint(200, 200), geometry::planar::IntPoint(4000, 200)}));
    board::PolylineTrace* trace =
        board->insert_trace_without_cleaning(polyline, 0, 50, {1, 2}, 1, board::FixedState::NOT_FIXED);
    ASSERT_NE(trace, nullptr);

    // Java parity: the method always reports false.
    EXPECT_FALSE(board->reduce_nets_of_route_items());
    ASSERT_EQ(trace->get_net_nos().size(), 1u);
    EXPECT_EQ(trace->get_net_no(0), 1);
}

} // namespace
} // namespace freerouting::management
