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

std::shared_ptr<RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<RoutingBoard>(geometry::planar::IntBox(0, 0, 10000, 10000),
                                          layer_structure, std::move(board_rules), nullptr);
}

PolylineTrace* insert_trace(RoutingBoard* p_board,
                            const std::vector<geometry::planar::IntPoint>& p_corners)
{
    auto polyline = std::make_shared<geometry::planar::Polyline>(
        geometry::planar::Polyline::from_corners(p_corners));
    return p_board->insert_trace_without_cleaning(polyline, 0, 50, {1}, 1,
                                                  FixedState::NOT_FIXED);
}

// Java PolylineTrace.change hands the new polyline to
// ShapeSearchTree.changeEntries, which rebuilds both the leaves and the
// precalculated tree shapes. The C++ port once only reassigned the polyline, so
// a shortened trace kept the tree shapes of its old polyline and every
// TreeEntry.shape_index_in_object pointed past its last line segment.
TEST(PolylineTraceChangeTest, ChangeRebuildsTheSearchTreeShapes)
{
    auto board = make_routing_board();
    PolylineTrace* trace = insert_trace(board.get(),
                                        {geometry::planar::IntPoint(1000, 1000),
                                         geometry::planar::IntPoint(3000, 1000),
                                         geometry::planar::IntPoint(5000, 3000)});
    ASSERT_NE(trace, nullptr);
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    ASSERT_NE(tree, nullptr);
    const int shapes_before = trace->tile_shape_count();
    ASSERT_EQ(trace->tree_shape_count(*tree), shapes_before);

    auto shorter = std::make_shared<geometry::planar::Polyline>(
        geometry::planar::Polyline::from_corners({geometry::planar::IntPoint(1000, 1000),
                                                  geometry::planar::IntPoint(3000, 1000)}));
    ASSERT_LT(shorter->arr.size(), trace->polyline().arr.size());
    trace->change(shorter);

    ASSERT_TRUE(trace->is_on_board());
    EXPECT_LT(trace->tile_shape_count(), shapes_before);
    EXPECT_EQ(trace->tree_shape_count(*tree), trace->tile_shape_count());
    for (datastructures::ShapeTree::Leaf* leaf : trace->get_search_tree_entries(*tree))
    {
        ASSERT_NE(leaf, nullptr);
        EXPECT_LT(leaf->shape_index_in_object, trace->tile_shape_count());
        EXPECT_NE(trace->get_tree_shape(*tree, leaf->shape_index_in_object), nullptr);
    }
    EXPECT_EQ(trace->get_tree_shape(*tree, trace->tile_shape_count()), nullptr);
}

// Java parity: change() returns before touching the search tree when the two
// polylines have no differing line ("both polylines are equal, no change
// necessary").
TEST(PolylineTraceChangeTest, ChangeToAnEqualPolylineKeepsTheTrace)
{
    auto board = make_routing_board();
    PolylineTrace* trace = insert_trace(board.get(),
                                        {geometry::planar::IntPoint(1000, 1000),
                                         geometry::planar::IntPoint(3000, 1000),
                                         geometry::planar::IntPoint(5000, 3000)});
    ASSERT_NE(trace, nullptr);
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    const int shapes_before = trace->tree_shape_count(*tree);

    auto same = std::make_shared<geometry::planar::Polyline>(trace->polyline());
    trace->change(same);

    EXPECT_TRUE(trace->is_on_board());
    EXPECT_EQ(trace->tree_shape_count(*tree), shapes_before);
    EXPECT_EQ(trace->tile_shape_count(), shapes_before);
}

} // namespace
} // namespace freerouting::board
