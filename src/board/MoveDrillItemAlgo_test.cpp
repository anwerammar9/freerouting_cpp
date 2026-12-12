#include <memory>
#include <vector>

#include "board/Layer.h"
#include "board/MoveDrillItemAlgo.h"
#include "board/Padstack.h"
#include "board/RoutingBoard.h"
#include "board/SearchTreeManager.h"
#include "board/Via.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/PolygonShape.h"
#include "gtest/gtest.h"
#include "rules/BoardRules.h"

namespace freerouting::board {
namespace {

using geometry::planar::IntBox;
using geometry::planar::IntPoint;

std::shared_ptr<RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    board_rules->get_nets().add("net1", 1, false);
    board_rules->set_trace_angle_restriction(rules::AngleRestriction::RIGHT);
    return std::make_shared<RoutingBoard>(IntBox(0, 0, 10000, 10000), layer_structure,
                                          std::move(board_rules), nullptr);
}

Via* insert_via(RoutingBoard* p_board, IntPoint p_center, int p_half)
{
    auto* padstack = new Padstack("v1");
    padstack->set_from_layer(0);
    padstack->set_to_layer(1);
    padstack->add_shape(0, std::make_unique<geometry::planar::PolygonShape>(std::vector<IntPoint>{
        {-p_half, -p_half}, {p_half, -p_half}, {p_half, p_half}, {-p_half, p_half}}));
    auto* via = new Via(padstack, p_center, {1}, 1, p_board->generate_item_id(), 0,
                        FixedState::NOT_FIXED, true, p_board);
    via->set_bounding_box(IntBox(p_center.x - p_half, p_center.y - p_half,
                                 p_center.x + p_half, p_center.y + p_half));
    p_board->get_search_tree_manager()->insert(via);
    p_board->add_item(std::unique_ptr<Via>(via));
    return via;
}

// Java DrillItemMover.tryShoveViaPoints (90 degree): the via centre is projected on the
// obstacle bounding box offset by half the via width + clearance + 2.
TEST(MoveDrillItemAlgoTest, TryShoveViaPointsProjectsOnOffsetBox)
{
    auto board = make_routing_board();
    Via* via = insert_via(board.get(), IntPoint(5000, 5000), 50);
    geometry::planar::IntBox obstacle(4800, 4800, 5000, 5200);
    auto pts = MoveDrillItemAlgo::try_shove_via_points(obstacle, 0, via, 0, false, board.get());
    ASSERT_EQ(1u, pts.size());
    EXPECT_EQ(5000, pts[0].y);
    EXPECT_GE(pts[0].x, 5000 + 52);
    EXPECT_LE(pts[0].x, 5000 + 50 + 10 + 2 + 50);
    auto ext = MoveDrillItemAlgo::try_shove_via_points(obstacle, 0, via, 0, true, board.get());
    EXPECT_EQ(2u, ext.size());
    EXPECT_EQ(pts[0].x, ext[0].x);
}

TEST(MoveDrillItemAlgoTest, CheckAndInsertMoveAViaOnAnEmptyBoard)
{
    auto board = make_routing_board();
    Via* via = insert_via(board.get(), IntPoint(5000, 5000), 50);
    geometry::planar::IntVector v(500, 0);
    EXPECT_TRUE(MoveDrillItemAlgo::check(via, v, 3, 3, {}, board.get(), nullptr));
    EXPECT_TRUE(MoveDrillItemAlgo::insert(via, v, 3, 3, nullptr, board.get()));
    EXPECT_EQ(IntPoint(5500, 5000), via->get_center());
}

} // namespace
} // namespace freerouting::board
