#include <memory>
#include <set>
#include <vector>

#include "board/Layer.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/ShapeSearchTree.h"
#include "autoroute/RoutingFailureLog.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/TileShape.h"
#include "geometry/planar/Simplex.h"
#include "gtest/gtest.h"
#include "rules/BoardRules.h"

namespace freerouting::board {
namespace {

using geometry::planar::IntPoint;
using geometry::planar::IntVector;
using geometry::planar::Polyline;

std::shared_ptr<RoutingBoard> make_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<RoutingBoard>(geometry::planar::IntBox(0, 0, 10000, 10000), layer_structure,
                                          std::move(rules), nullptr);
}

PolylineTrace* add_trace(RoutingBoard* b, IntPoint a, IntPoint c, int net)
{
    auto pl = std::make_shared<Polyline>(Polyline::from_corners({a, c}));
    return b->insert_trace_without_cleaning(pl, 0, 50, {net}, 1, FixedState::NOT_FIXED);
}

// Java parity: RoutingBoard.deepCopy serializes the rules too. The optimizer routes candidates on
// several copies at once and FoundConnectionInserter switches pinEdgeToTurnDist off while it
// inserts, so a shared rules object let one worker see (and keep) another worker's -1.
TEST(RoutingBoardFacadeTest, DeepCopyHasItsOwnRules)
{
    auto board = make_board();
    board->mutable_rules().set_pin_edge_to_turn_dist(300.0);
    add_trace(board.get(), IntPoint(1000, 1000), IntPoint(2000, 1000), 1);
    std::unique_ptr<RoutingBoard> copy = board->deep_copy();
    ASSERT_NE(nullptr, copy);
    EXPECT_NE(&board->get_rules(), &copy->get_rules());
    EXPECT_EQ(300.0, copy->get_rules().get_pin_edge_to_turn_dist());
    copy->mutable_rules().set_pin_edge_to_turn_dist(-1);
    EXPECT_EQ(300.0, board->get_rules().get_pin_edge_to_turn_dist());
    EXPECT_EQ(board->get_traces().size(), copy->get_traces().size());
}

// Java RoutingBoard.failureLog is created with the board and serialized by deepCopy: the copy keeps the
// failure counts (the optimizer candidates route on copies) and refers to its own items.
TEST(RoutingBoardFacadeTest, DeepCopyCopiesTheFailureLog)
{
    auto board = make_board();
    PolylineTrace* trace = add_trace(board.get(), IntPoint(1000, 1000), IntPoint(2000, 1000), 1);
    board->failure_log().record_failure(trace, 1, autoroute::AutorouteAttemptState::FAILED, "first");
    board->failure_log().record_failure(trace, 2, autoroute::AutorouteAttemptState::FAILED, "second");
    std::unique_ptr<RoutingBoard> copy = board->deep_copy();
    ASSERT_NE(nullptr, copy);
    ASSERT_EQ(1u, copy->get_traces().size());
    Trace* copied_trace = copy->get_traces().front();
    EXPECT_NE(trace, copied_trace);
    EXPECT_EQ(2, copy->failure_log().get_failure_count(copied_trace));
    copy->failure_log().record_failure(copied_trace, 3, autoroute::AutorouteAttemptState::FAILED, "third");
    EXPECT_EQ(3, copy->failure_log().get_failure_count(copied_trace));
    EXPECT_EQ(2, board->failure_log().get_failure_count(trace));
}

// Java serializes BasicBoard.minTraceHalfWidth / maxTraceHalfWidth with the board; the copy keeps
// them (they are not recomputed from the copied items).
TEST(RoutingBoardFacadeTest, DeepCopyKeepsTheTraceHalfWidthBounds)
{
    auto board = make_board();
    add_trace(board.get(), IntPoint(1000, 1000), IntPoint(2000, 1000), 1);
    ASSERT_EQ(50, board->get_min_trace_half_width());
    std::unique_ptr<RoutingBoard> copy = board->deep_copy();
    ASSERT_NE(nullptr, copy);
    EXPECT_EQ(board->get_min_trace_half_width(), copy->get_min_trace_half_width());
    EXPECT_EQ(board->get_max_trace_half_width(), copy->get_max_trace_half_width());
}

// Java Shape.intersects is exact for a Simplex: a trace inside the 45 degree bounding octagon of a
// triangle but outside the triangle is no clearance obstacle (the C++ compared bounding octagons).
TEST(ShapeSearchTreeClearanceTest, SimplexShapeIsIntersectedExactly)
{
    auto board = make_board();
    // Above the hypotenuse (1000,3000)-(7000,1000), but inside its bounding octagon.
    PolylineTrace* outside = add_trace(board.get(), IntPoint(4000, 2800), IntPoint(4100, 2800), 2);
    PolylineTrace* inside = add_trace(board.get(), IntPoint(2000, 1500), IntPoint(2100, 1500), 2);
    std::unique_ptr<geometry::planar::TileShape> triangle = geometry::planar::TileShape::get_instance(
        std::vector<IntPoint>{IntPoint(1000, 1000), IntPoint(7000, 1000), IntPoint(1000, 3000)});
    ASSERT_NE(nullptr, dynamic_cast<const geometry::planar::Simplex*>(triangle.get()));
    auto overlaps = board->search_tree_manager().get_default_tree()->overlapping_items_with_clearance(
        *triangle, 0, {}, 1);
    EXPECT_EQ(0u, overlaps.count(outside));
    EXPECT_EQ(1u, overlaps.count(inside));
}

TEST(RoutingBoardFacadeTest, ConnectivityQueriesAndSets)
{
    auto board = make_board();
    add_trace(board.get(), IntPoint(1000, 1000), IntPoint(2000, 1000), 1);
    add_trace(board.get(), IntPoint(2000, 1000), IntPoint(3000, 1000), 1);
    add_trace(board.get(), IntPoint(1000, 5000), IntPoint(2000, 5000), 1);
    EXPECT_EQ(board->connectable_item_count(1), 3);
    EXPECT_EQ(board->connectable_item_count(2), 0);
    auto sets = board->get_connected_sets(1);
    ASSERT_EQ(sets.size(), 2u);
    EXPECT_EQ(sets[0].size() + sets[1].size(), 3u);
    EXPECT_TRUE(board->get_connected_sets(0).empty());
    EXPECT_NEAR(board->cumulative_trace_length(), 3000.0, 1e-6);
    EXPECT_EQ(board->get_pin(1, 0), nullptr);
    EXPECT_TRUE(board->get_component_pins(1).empty());
    EXPECT_EQ(board->get_component_items(0).size(), 3u);
    board->delete_all_tracks_and_vias();
    EXPECT_TRUE(board->get_traces().empty());
}

TEST(RoutingBoardFacadeTest, MoveChangeNetAndPick)
{
    auto board = make_board();
    PolylineTrace* a = add_trace(board.get(), IntPoint(1000, 1000), IntPoint(2000, 1000), 1);
    PolylineTrace* b = add_trace(board.get(), IntPoint(1000, 1500), IntPoint(2000, 1500), 2);
    std::set<Item*> ignore;
    EXPECT_TRUE(board->check_move_item(a, IntVector(0, -200), &ignore));
    EXPECT_EQ(ignore.count(a), 1u);
    EXPECT_FALSE(board->check_move_item(a, IntVector(0, 500), nullptr));   // onto b
    EXPECT_FALSE(board->check_move_item(a, IntVector(0, -5000), nullptr)); // off board
    EXPECT_EQ(board->pick_nearest_routing_item(IntPoint(1500, 1010), 0, nullptr), a);
    EXPECT_EQ(board->pick_nearest_routing_item(IntPoint(1500, 1010), 0, a), nullptr);
    EXPECT_EQ(board->pick_nearest_routing_item(IntPoint(1500, 3000), 0, nullptr), nullptr);
}

TEST(RoutingBoardFacadeTest, MarkAllChangedArea)
{
    auto board = make_board();
    EXPECT_EQ(board->changed_area(), nullptr);
    board->mark_all_changed_area();
    ASSERT_NE(board->changed_area(), nullptr);
}

} // namespace
} // namespace freerouting::board
