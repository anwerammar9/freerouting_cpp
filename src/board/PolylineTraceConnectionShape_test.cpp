#include <memory>
#include <vector>

#include "board/Layer.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/SearchTreeManager.h"
#include "board/ShapeSearchTree.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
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
    return std::make_shared<RoutingBoard>(IntBox(0, 0, 10000, 10000), layer_structure,
                                          std::move(board_rules), nullptr);
}

PolylineTrace* insert_trace(RoutingBoard* p_board, const std::vector<IntPoint>& p_corners)
{
    auto polyline = std::make_shared<geometry::planar::Polyline>(
        geometry::planar::Polyline::from_corners(p_corners));
    return p_board->insert_trace_without_cleaning(polyline, 0, 50, {1}, 1, FixedState::NOT_FIXED);
}

// Java PolylineTrace.getTraceConnectionShape -> PolylineTraceGeometry.connectionShape:
// the zero-width simplex of line segment index + 1, i.e. the centre line of the
// trace, NOT the clearance-compensated tree shape (which the C++ returned as an
// interim before T611a).
TEST(PolylineTraceConnectionShapeTest, IsTheCentreLineOfEachSegment)
{
    auto board = make_routing_board();
    PolylineTrace* trace = insert_trace(
        board.get(), {IntPoint(1000, 1000), IntPoint(3000, 1000), IntPoint(5000, 3000)});
    ASSERT_NE(trace, nullptr);
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    ASSERT_NE(tree, nullptr);
    ASSERT_EQ(2, trace->tile_shape_count());

    // horizontal segment
    auto first = trace->get_trace_connection_shape(*tree, 0);
    ASSERT_NE(first, nullptr);
    ASSERT_FALSE(first->is_empty());
    EXPECT_EQ(1, first->dimension());
    EXPECT_EQ(IntBox(1000, 1000, 3000, 1000), first->bounding_box());

    // 45 degree segment
    auto second = trace->get_trace_connection_shape(*tree, 1);
    ASSERT_NE(second, nullptr);
    ASSERT_FALSE(second->is_empty());
    EXPECT_EQ(1, second->dimension());
    EXPECT_EQ(IntBox(3000, 1000, 5000, 3000), second->bounding_box());
    EXPECT_TRUE(second->contains(IntPoint(4000, 2000)));
    EXPECT_FALSE(second->contains(IntPoint(4000, 2010)));
}

TEST(PolylineTraceConnectionShapeTest, IndexOutOfRangeReturnsNull)
{
    auto board = make_routing_board();
    PolylineTrace* trace = insert_trace(board.get(), {IntPoint(1000, 1000), IntPoint(3000, 1000)});
    ASSERT_NE(trace, nullptr);
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    ASSERT_NE(tree, nullptr);
    EXPECT_EQ(nullptr, trace->get_trace_connection_shape(*tree, -1));
    EXPECT_EQ(nullptr, trace->get_trace_connection_shape(*tree, trace->tile_shape_count()));
}

} // namespace
} // namespace freerouting::board
