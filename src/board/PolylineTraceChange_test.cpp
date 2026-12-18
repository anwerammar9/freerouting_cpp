#include <algorithm>
#include <memory>
#include <tuple>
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

/** The bounding boxes of the leaves of p_tree in tree order (the order of every tree search). */
std::vector<geometry::planar::IntBox> leaf_order(const ShapeSearchTree& p_tree)
{
    std::vector<geometry::planar::IntBox> result;
    for (datastructures::ShapeTree::Leaf* leaf : p_tree.to_array())
    {
        result.push_back(leaf->bounding_shape->bounding_box());
    }
    return result;
}

/** p_order restricted to the boxes in p_subset, keeping the order. */
std::vector<geometry::planar::IntBox> restricted(const std::vector<geometry::planar::IntBox>& p_order,
                                                 const std::vector<geometry::planar::IntBox>& p_subset)
{
    std::vector<geometry::planar::IntBox> result;
    for (const geometry::planar::IntBox& box : p_order)
    {
        if (std::find(p_subset.begin(), p_subset.end(), box) != p_subset.end())
        {
            result.push_back(box);
        }
    }
    return result;
}

/** The bounding boxes of the tree entries of p_trace in p_tree. */
std::vector<geometry::planar::IntBox> entry_boxes(const PolylineTrace& p_trace, const ShapeSearchTree& p_tree)
{
    std::vector<geometry::planar::IntBox> result;
    for (datastructures::ShapeTree::Leaf* leaf : p_trace.get_search_tree_entries(p_tree))
    {
        result.push_back(leaf->bounding_shape->bounding_box());
    }
    return result;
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

// Java ShapeSearchTree.changeEntries reuses the leaves of the unchanged start and end segments, so
// they keep their tree positions. The positions decide the visiting order of every tree search
// (ShapeSearchTree45Degree.completeShape restrains its rooms in that order), so a full
// remove / reinsert changed the routing (T611f, Issue026).
TEST(PolylineTraceChangeTest, ChangeKeepsTheTreePositionsOfUnchangedSegments)
{
    namespace fp = geometry::planar;
    auto board = make_routing_board();
    PolylineTrace* trace = insert_trace(board.get(), {fp::IntPoint(1000, 1000), fp::IntPoint(2000, 1000),
                                                      fp::IntPoint(3000, 2000), fp::IntPoint(3000, 3000),
                                                      fp::IntPoint(4000, 4000)});
    ASSERT_NE(trace, nullptr);
    for (int i = 0; i < 4; ++i)
    {
        ASSERT_NE(insert_trace(board.get(), {fp::IntPoint(500 + 1500 * i, 6000), fp::IntPoint(1500 + 1500 * i, 6000)}),
                  nullptr);
    }
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    const std::vector<fp::IntBox> order_before = leaf_order(*tree);
    const std::vector<fp::IntBox> trace_boxes = entry_boxes(*trace, *tree);
    ASSERT_EQ(trace_boxes.size(), 4u);

    // only the last segment changes. Like the Java tighteners, the new polyline reuses the Line objects
    // of the unchanged segments: Java compares the lines by reference (T611i).
    const fp::Polyline tail = fp::Polyline::from_corners({fp::IntPoint(3000, 3000), fp::IntPoint(3500, 3000)});
    std::vector<fp::Line> new_lines(trace->polyline().arr.begin(), trace->polyline().arr.begin() + 4);
    new_lines.push_back(tail.arr[1]);
    new_lines.push_back(tail.arr[2]);
    trace->change(std::make_shared<fp::Polyline>(new_lines));

    // Java keeps max(first different line - 2, 0) = 2 leading shapes: the shape of segment 2 ends at
    // the changed line, so it is recalculated together with segment 3.
    std::vector<fp::IntBox> unchanged = order_before;
    for (const fp::IntBox& box : {trace_boxes[2], trace_boxes[3]})
    {
        unchanged.erase(std::remove(unchanged.begin(), unchanged.end(), box), unchanged.end());
    }
    EXPECT_EQ(restricted(leaf_order(*tree), unchanged), unchanged);
}

// Java PolylineTrace.change compares the lines by reference: a polyline of new Line objects (e.g. the
// result of Polyline.reverse()) differs in every line even if the geometry is equal, so all tree entries
// are rebuilt and move to new tree positions. A value comparison kept them (T611i, Issue034).
TEST(PolylineTraceChangeTest, ChangeToNewLinesOfTheSameGeometryRebuildsTheEntries)
{
    namespace fp = geometry::planar;
    const std::vector<fp::IntPoint> corners{fp::IntPoint(1000, 1000), fp::IntPoint(2000, 1000),
                                            fp::IntPoint(3000, 2000), fp::IntPoint(3000, 3000),
                                            fp::IntPoint(4000, 4000)};
    auto board = make_routing_board();
    PolylineTrace* trace = insert_trace(board.get(), corners);
    ASSERT_NE(trace, nullptr);
    for (int i = 0; i < 4; ++i)
    {
        ASSERT_NE(insert_trace(board.get(), {fp::IntPoint(500 + 1500 * i, 6000), fp::IntPoint(1500 + 1500 * i, 6000)}),
                  nullptr);
    }
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    const std::vector<fp::IntBox> order_before = leaf_order(*tree);

    // the same Line objects: nothing changes
    trace->change(std::make_shared<fp::Polyline>(trace->polyline()));
    EXPECT_EQ(leaf_order(*tree), order_before);

    // new Line objects with the same geometry
    trace->change(std::make_shared<fp::Polyline>(fp::Polyline::from_corners(corners)));
    std::vector<fp::IntBox> order_after = leaf_order(*tree);
    EXPECT_NE(order_after, order_before);
    std::vector<fp::IntBox> sorted_before = order_before;
    auto by_corners = [](const fp::IntBox& p_a, const fp::IntBox& p_b)
    {
        return std::tie(p_a.ll.x, p_a.ll.y, p_a.ur.x, p_a.ur.y) < std::tie(p_b.ll.x, p_b.ll.y, p_b.ur.x, p_b.ur.y);
    };
    std::sort(sorted_before.begin(), sorted_before.end(), by_corners);
    std::sort(order_after.begin(), order_after.end(), by_corners);
    EXPECT_EQ(order_after, sorted_before);
}

// Java PolylineTrace.combineAtStart moves the tree entries of the other trace to this trace
// (ShapeSearchTree.mergeEntriesInFront) instead of reinserting all entries (T611f).
TEST(PolylineTraceChangeTest, CombineKeepsTheTreePositionsOfTheMergedEntries)
{
    namespace fp = geometry::planar;
    auto board = make_routing_board();
    PolylineTrace* first = insert_trace(board.get(), {fp::IntPoint(1000, 1000), fp::IntPoint(2000, 1000),
                                                      fp::IntPoint(3000, 2000), fp::IntPoint(4000, 2000)});
    ASSERT_NE(first, nullptr);
    for (int i = 0; i < 4; ++i)
    {
        ASSERT_NE(insert_trace(board.get(), {fp::IntPoint(500 + 1500 * i, 6000), fp::IntPoint(1500 + 1500 * i, 6000)}),
                  nullptr);
    }
    PolylineTrace* second = insert_trace(board.get(), {fp::IntPoint(4000, 2000), fp::IntPoint(5000, 3000),
                                                       fp::IntPoint(5000, 4000), fp::IntPoint(6000, 4000)});
    ASSERT_NE(second, nullptr);
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    const std::vector<fp::IntBox> order_before = leaf_order(*tree);
    const std::vector<fp::IntBox> first_boxes = entry_boxes(*first, *tree);
    const std::vector<fp::IntBox> second_boxes = entry_boxes(*second, *tree);

    ASSERT_TRUE(second->combine());
    ASSERT_EQ(second->polyline().first_corner(), fp::IntPoint(1000, 1000));

    // The segments at the join are replaced by link entries; all other leaves stay in place.
    std::vector<fp::IntBox> unchanged = order_before;
    for (const fp::IntBox& box : {first_boxes.back(), second_boxes.front()})
    {
        unchanged.erase(std::remove(unchanged.begin(), unchanged.end(), box), unchanged.end());
    }
    EXPECT_EQ(restricted(leaf_order(*tree), unchanged), unchanged);
}

namespace fp = geometry::planar;

PolylineTrace* insert_lines(RoutingBoard* p_board, const std::vector<fp::Line>& p_lines)
{
    return p_board->insert_trace_without_cleaning(std::make_shared<fp::Polyline>(p_lines), 0, 50, {1}, 1,
                                                  FixedState::NOT_FIXED);
}

// Horizontal on y == 1000 from x == 500 to the rational corner (999.5, 1000).
const std::vector<fp::Line> kToRationalEnd{fp::Line(fp::IntPoint(500, 0), fp::IntPoint(500, 1)),
                                           fp::Line(fp::IntPoint(500, 1000), fp::IntPoint(501, 1000)),
                                           fp::Line(fp::IntPoint(1000, 1001), fp::IntPoint(1001, 1003))};

TEST(PolylineTraceExactCornerTest, EndCornersAreTheExactPolylineCorners)
{
    // Java PolylineTrace.lastCorner() is Polyline.lastCorner(), the exact intersection of the last
    // two lines, here a RationalPoint (T611h).
    auto board = make_routing_board();
    PolylineTrace* trace = insert_lines(board.get(), kToRationalEnd);
    ASSERT_NE(trace, nullptr);
    EXPECT_NE(dynamic_cast<const fp::IntPoint*>(&trace->first_corner()), nullptr);
    EXPECT_EQ(dynamic_cast<const fp::IntPoint*>(&trace->last_corner()), nullptr);
    EXPECT_DOUBLE_EQ(trace->last_corner().to_float().x, 999.5);
    EXPECT_DOUBLE_EQ(trace->last_corner().to_float().y, 1000.0);
}

TEST(PolylineTraceExactCornerTest, TracesMeetingAtAnExactRationalCornerCombine)
{
    auto board = make_routing_board();
    PolylineTrace* first = insert_lines(board.get(), kToRationalEnd);
    PolylineTrace* second = insert_lines(board.get(), {kToRationalEnd.back(),
                                                       fp::Line(fp::IntPoint(0, 1000), fp::IntPoint(1, 1000)),
                                                       fp::Line(fp::IntPoint(2000, 0), fp::IntPoint(2000, 1))});
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ASSERT_TRUE(second->combine());
    EXPECT_EQ(second->polyline().first_corner(), fp::IntPoint(500, 1000));
    EXPECT_EQ(second->polyline().last_corner(), fp::IntPoint(2000, 1000));
}

TEST(PolylineTraceExactCornerTest, TracesWhoseEndsOnlyRoundToTheSameCornerDoNotCombine)
{
    // The second trace starts at (999.75, 1000), the first ends at (999.5, 1000); both round to
    // (1000, 1000). Java compares the exact corners, so the traces do not touch.
    auto board = make_routing_board();
    PolylineTrace* first = insert_lines(board.get(), kToRationalEnd);
    PolylineTrace* second = insert_lines(board.get(), {fp::Line(fp::IntPoint(999, 997), fp::IntPoint(1000, 1001)),
                                                       fp::Line(fp::IntPoint(0, 1000), fp::IntPoint(1, 1000)),
                                                       fp::Line(fp::IntPoint(2000, 0), fp::IntPoint(2000, 1))});
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ASSERT_DOUBLE_EQ(second->first_corner().to_float().x, 999.75);
    EXPECT_FALSE(second->combine());
    EXPECT_FALSE(first->combine());
    EXPECT_TRUE(first->is_on_board());
    EXPECT_TRUE(second->is_on_board());
}

std::vector<PolylineTrace*> board_traces(RoutingBoard* p_board)
{
    std::vector<PolylineTrace*> result;
    for (Item* item : p_board->get_items())
    {
        if (auto* trace = dynamic_cast<PolylineTrace*>(item))
        {
            result.push_back(trace);
        }
    }
    return result;
}

TEST(PolylineTraceSplitTest, StaleTreeEntriesOfASplitTraceAreVisitedAgainLikeJava)
{
    // Issue508 net 27: a wide trace runs down and then diagonally to (5000, 6000); a narrow trace
    // starts at the bend and runs along the diagonal past it. Splitting the narrow trace first
    // splits the wide one at the bend. Java then re-reads the overlapping tree entries into the
    // same list and restarts, so the stale entry of the removed wide trace splits the narrow
    // trace at (5000, 6000); the overlapping narrow piece is removed as a cycle and the wide
    // diagonal survives.
    auto board = make_routing_board();
    PolylineTrace* wide = board->insert_trace_without_cleaning(
        std::make_shared<fp::Polyline>(fp::Polyline::from_corners(
            {fp::IntPoint(2000, 1000), fp::IntPoint(2000, 3000), fp::IntPoint(5000, 6000)})),
        0, 50, {1}, 1, FixedState::NOT_FIXED);
    PolylineTrace* narrow = board->insert_trace_without_cleaning(
        std::make_shared<fp::Polyline>(fp::Polyline::from_corners({fp::IntPoint(2000, 3000), fp::IntPoint(6000, 7000)})),
        0, 30, {1}, 1, FixedState::NOT_FIXED);
    ASSERT_NE(wide, nullptr);
    ASSERT_NE(narrow, nullptr);

    narrow->split(nullptr);

    std::vector<std::pair<int, std::vector<fp::IntPoint>>> traces;
    for (PolylineTrace* trace : board_traces(board.get()))
    {
        std::vector<fp::IntPoint> corners;
        for (int i = 0; i < trace->polyline().corner_count(); ++i)
        {
            corners.push_back(trace->polyline().corner(i));
        }
        traces.emplace_back(trace->get_half_width(), corners);
    }
    std::sort(traces.begin(), traces.end(), [](const auto& p_a, const auto& p_b) {
        if (p_a.first != p_b.first)
        {
            return p_a.first < p_b.first;
        }
        return p_a.second.front().y < p_b.second.front().y;
    });
    const std::vector<std::pair<int, std::vector<fp::IntPoint>>> expected{
        {30, {fp::IntPoint(5000, 6000), fp::IntPoint(6000, 7000)}},
        {50, {fp::IntPoint(2000, 1000), fp::IntPoint(2000, 3000)}},
        {50, {fp::IntPoint(2000, 3000), fp::IntPoint(5000, 6000)}}};
    EXPECT_EQ(traces, expected);
}

} // namespace
} // namespace freerouting::board
