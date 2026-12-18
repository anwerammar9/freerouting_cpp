// T618b: the RoutingBoard owns its items and the items removed from it.
#include <memory>
#include <vector>

#include "board/Layer.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Polyline.h"
#include "gtest/gtest.h"
#include "rules/BoardRules.h"

namespace freerouting::board {
namespace {

using geometry::planar::IntBox;
using geometry::planar::IntPoint;
using geometry::planar::Polyline;

int g_alive_traces = 0;

/** A trace that counts its living instances. */
class CountingTrace : public PolylineTrace
{
public:
    CountingTrace(const std::shared_ptr<Polyline>& p_polyline, int p_id)
        : PolylineTrace(p_polyline, 0, 50, {1}, 1, p_id, 0, FixedState::NOT_FIXED)
    {
        ++g_alive_traces;
    }
    ~CountingTrace() override { --g_alive_traces; }
};

std::unique_ptr<RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_unique<RoutingBoard>(IntBox(0, 0, 10000, 10000), layer_structure, std::move(board_rules),
                                          nullptr);
}

std::unique_ptr<CountingTrace> make_trace(RoutingBoard& p_board, int p_y)
{
    auto polyline = std::make_shared<Polyline>(Polyline::from_corners({IntPoint(100, p_y), IntPoint(900, p_y)}));
    return std::make_unique<CountingTrace>(polyline, p_board.generate_item_id());
}

class RoutingBoardOwnershipTest : public ::testing::Test
{
protected:
    void SetUp() override { g_alive_traces = 0; }
};

TEST_F(RoutingBoardOwnershipTest, DestroyingTheBoardFreesItsItems)
{
    auto board = make_routing_board();
    Item* inserted = board->insert_item(make_trace(*board, 1000));
    board->insert_item(make_trace(*board, 2000));
    ASSERT_NE(inserted, nullptr);
    EXPECT_EQ(g_alive_traces, 2);

    board.reset();

    EXPECT_EQ(g_alive_traces, 0);
}

TEST_F(RoutingBoardOwnershipTest, InsertItemReturnsTheOwnedItem)
{
    auto board = make_routing_board();
    auto trace = make_trace(*board, 1000);
    CountingTrace* raw = trace.get();

    EXPECT_EQ(board->insert_item(std::move(trace)), raw);
    EXPECT_EQ(board->get_item(0), raw);
}

TEST_F(RoutingBoardOwnershipTest, RemovedItemStaysValidUntilReleased)
{
    auto board = make_routing_board();
    Item* trace = board->insert_item(make_trace(*board, 1000));
    const int id = trace->get_id();

    board->remove_item(trace);

    // Callers keep using a removed item (Java: the garbage collector frees it only when nothing refers to it).
    EXPECT_EQ(g_alive_traces, 1);
    EXPECT_EQ(board->removed_item_count(), 1);
    EXPECT_EQ(trace->get_id(), id);
    EXPECT_EQ(board->get_item(0), nullptr);

    board->release_removed_items();

    EXPECT_EQ(g_alive_traces, 0);
    EXPECT_EQ(board->removed_item_count(), 0);
}

TEST_F(RoutingBoardOwnershipTest, DestroyingTheBoardFreesItsRemovedItems)
{
    auto board = make_routing_board();
    board->remove_item(board->insert_item(make_trace(*board, 1000)));
    board->insert_item(make_trace(*board, 2000));

    board.reset();

    EXPECT_EQ(g_alive_traces, 0);
}

TEST_F(RoutingBoardOwnershipTest, ReleasingARemovedShoveFailingObstacleClearsIt)
{
    auto board = make_routing_board();
    Item* obstacle = board->insert_item(make_trace(*board, 1000));
    Item* kept = board->insert_item(make_trace(*board, 2000));
    board->set_shove_failing_obstacle(obstacle);
    board->remove_item(obstacle);

    board->release_removed_items();

    EXPECT_EQ(board->get_shove_failing_obstacle(), nullptr);

    board->set_shove_failing_obstacle(kept);
    board->release_removed_items();
    EXPECT_EQ(board->get_shove_failing_obstacle(), kept);
}

TEST_F(RoutingBoardOwnershipTest, DeepCopyOwnsItsCopies)
{
    auto board = make_routing_board();
    board->insert_item(make_trace(*board, 1000));

    std::unique_ptr<RoutingBoard> copy = board->deep_copy();
    ASSERT_NE(copy, nullptr);
    ASSERT_NE(copy->get_item(0), nullptr);
    EXPECT_NE(copy->get_item(0), board->get_item(0));
    EXPECT_EQ(copy->get_item(0)->get_id(), board->get_item(0)->get_id());

    // The copy is a PolylineTrace, not a CountingTrace; ASan's leak check covers its release.
    copy.reset();
    EXPECT_EQ(g_alive_traces, 1);
}

} // namespace
} // namespace freerouting::board
