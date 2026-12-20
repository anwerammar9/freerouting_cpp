#include "management/HeadlessBoardManager.h"

#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <variant>

#include "board/BoardOutline.h"
#include "board/Communication.h"
#include "board/Layer.h"
#include "board/RoutingBoard.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/PolygonShape.h"
#include "rules/BoardRules.h"
#include "rules/ClearanceMatrix.h"
#include "rules/DefaultItemClearanceClasses.h"
#include "rules/NetClass.h"
#include "core/RoutingJob.h"

namespace freerouting::management {
namespace {

std::string read_file(const std::string& p_path)
{
    std::ifstream file(p_path, std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

TEST(HeadlessBoardManagerTest, LoadsADsnAndTakesTheBoardOver)
{
    core::RoutingJob job;
    HeadlessBoardManager manager(&job);
    EXPECT_EQ(&job, manager.get_current_routing_job());
    EXPECT_EQ(nullptr, manager.get_routing_board());

    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/empty_board.dsn", std::ios::binary);
    designforms::specctra::BoardReadResult result = manager.load_from_specctra_dsn(input, "empty_board.dsn");
    EXPECT_TRUE(std::holds_alternative<designforms::specctra::board_read_result::Success>(result));
    ASSERT_NE(nullptr, manager.get_routing_board());
    EXPECT_EQ(2, manager.get_routing_board()->get_layer_count());
    // The result's board was moved into the manager.
    EXPECT_EQ(nullptr, std::get<designforms::specctra::board_read_result::Success>(result).board);
}

TEST(HeadlessBoardManagerTest, ParseErrorLeavesNoBoard)
{
    HeadlessBoardManager manager(nullptr);
    std::istringstream input("not a dsn");
    designforms::specctra::BoardReadResult result = manager.load_from_specctra_dsn(input);
    EXPECT_TRUE(std::holds_alternative<designforms::specctra::board_read_result::ParseError>(result));
    EXPECT_EQ(nullptr, manager.get_routing_board());
    std::ostringstream out;
    EXPECT_FALSE(manager.save_as_specctra_session_ses(out, "x"));
}

TEST(HeadlessBoardManagerTest, SavesTheSessionLikeJava)
{
    HeadlessBoardManager manager(nullptr);
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/empty_board.dsn", std::ios::binary);
    manager.load_from_specctra_dsn(input, "empty_board.dsn");
    std::ostringstream out;
    ASSERT_TRUE(manager.save_as_specctra_session_ses(out, "empty_board.dsn"));
    EXPECT_EQ(read_file(std::string(FREEROUTING_TEST_DATA_DIR) + "/expected/empty_board.dsn.ses"), out.str());
}

TEST(HeadlessBoardManagerTest, ReplaceRoutingBoard)
{
    HeadlessBoardManager manager(nullptr);
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/empty_board.dsn", std::ios::binary);
    manager.load_from_specctra_dsn(input);
    std::shared_ptr<board::RoutingBoard> board = manager.get_shared_routing_board();
    manager.replace_routing_board(nullptr);
    EXPECT_EQ(nullptr, manager.get_routing_board());
    manager.replace_routing_board(board);
    EXPECT_EQ(board.get(), manager.get_routing_board());
}

// Java createBoard: a new board whose first item is the outline, with the AREA clearance class of
// the default net class when no class name is given, and the named class otherwise.
TEST(HeadlessBoardManagerTest, CreateBoardInsertsTheOutlineWithItsClearanceClass)
{
    std::vector<std::shared_ptr<board::Layer>> layers;
    layers.push_back(std::make_shared<board::Layer>("Top", true));
    layers.push_back(std::make_shared<board::Layer>("Bottom", true));
    const board::LayerStructure layer_structure(layers);
    auto make_rules = [&layer_structure] {
        auto rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
        rules->get_clearance_matrix().append_class("board_edge");
        return rules;
    };
    auto outline = [] {
        std::vector<std::shared_ptr<geometry::planar::PolylineShape>> shapes;
        shapes.push_back(std::make_shared<geometry::planar::PolygonShape>(std::vector<geometry::planar::IntPoint>{
            { 0, 0 }, { 10000, 0 }, { 10000, 8000 }, { 0, 8000 } }));
        return shapes;
    };

    HeadlessBoardManager manager(nullptr);
    BoardManager& as_interface = manager;
    as_interface.create_board(geometry::planar::IntBox(0, 0, 10000, 8000), layer_structure, outline(), "",
        make_rules(), std::make_unique<board::Communication>());
    board::RoutingBoard* first = as_interface.get_routing_board();
    ASSERT_NE(nullptr, first);
    ASSERT_NE(nullptr, first->get_outline());
    const int area_class = first->mutable_rules().get_default_net_class()->get_default_item_clearance_classes().get(
        rules::ItemClass::AREA);
    EXPECT_EQ(area_class, first->get_outline()->get_clearance_class());
    EXPECT_EQ(1, first->get_outline()->get_id());

    // A second call replaces the board (Java only warns); a named class is looked up in the matrix.
    manager.create_board(geometry::planar::IntBox(0, 0, 10000, 8000), layer_structure, outline(), "board_edge",
        make_rules(), std::make_unique<board::Communication>());
    board::RoutingBoard* second = manager.get_routing_board();
    ASSERT_NE(nullptr, second);
    EXPECT_NE(first, second);
    EXPECT_EQ(second->get_rules().get_clearance_matrix().get_no("board_edge"),
        second->get_outline()->get_clearance_class());
    EXPECT_GT(second->get_outline()->get_clearance_class(), 0);
}

} // namespace
} // namespace freerouting::management
