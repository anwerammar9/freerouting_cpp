#include "autoroute/Connection.h"

#include "autoroute/ItemAutorouteInfo.h"
#include "board/BasicBoard.h"
#include "board/Layer.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "rules/BoardRules.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

namespace freerouting {
namespace autoroute {

namespace {

std::shared_ptr<board::RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<board::Layer>> layers;
    layers.push_back(std::make_shared<board::Layer>("Top", true));
    board::LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<board::RoutingBoard>(geometry::planar::IntBox(0, 0, 10000, 10000), layer_structure,
        std::move(board_rules), nullptr);
}

board::PolylineTrace* insert_trace(board::RoutingBoard* p_board, const geometry::planar::IntPoint& p_from,
                                   const geometry::planar::IntPoint& p_to)
{
    auto polyline = std::make_shared<geometry::planar::Polyline>(
        geometry::planar::Polyline::from_corners({p_from, p_to}));
    return p_board->insert_trace_without_cleaning(polyline, 0, 50, {1}, 1, board::FixedState::NOT_FIXED);
}

} // namespace

TEST(ConnectionTest, AnIsolatedTraceHasNoEndPointsAndAnInfiniteDetour)
{
    auto board = make_routing_board();
    board::PolylineTrace* trace = insert_trace(board.get(), geometry::planar::IntPoint(1000, 1000),
        geometry::planar::IntPoint(2000, 1000));
    ASSERT_NE(trace, nullptr);

    Connection* connection = Connection::get(trace);

    ASSERT_NE(connection, nullptr);
    EXPECT_EQ(connection->start_point, nullptr);
    EXPECT_EQ(connection->end_point, nullptr);
    EXPECT_EQ(connection->item_list.size(), 1u);
    EXPECT_EQ(connection->get_detour(), 2147483647.0);
}

TEST(ConnectionTest, TheConnectionEndsAtAFork)
{
    auto board = make_routing_board();
    board::PolylineTrace* trace = insert_trace(board.get(), geometry::planar::IntPoint(1000, 1000),
        geometry::planar::IntPoint(2000, 1000));
    // two stubs at each end make a fork there
    insert_trace(board.get(), geometry::planar::IntPoint(1000, 1000), geometry::planar::IntPoint(700, 1300));
    insert_trace(board.get(), geometry::planar::IntPoint(1000, 1000), geometry::planar::IntPoint(700, 700));
    insert_trace(board.get(), geometry::planar::IntPoint(2000, 1000), geometry::planar::IntPoint(2300, 1300));
    insert_trace(board.get(), geometry::planar::IntPoint(2000, 1000), geometry::planar::IntPoint(2300, 700));
    ASSERT_NE(trace, nullptr);

    Connection* connection = Connection::get(trace);

    ASSERT_NE(connection, nullptr);
    ASSERT_NE(connection->start_point, nullptr);
    ASSERT_NE(connection->end_point, nullptr);
    EXPECT_EQ(connection->item_list.size(), 1u);
    EXPECT_NEAR(connection->trace_length(), 1000.0, 1e-6);
    // (1000 + 100) / (1000 + 100) + 0.1 * (1 - 1)
    EXPECT_NEAR(connection->get_detour(), 1.0, 1e-9);
}

TEST(ConnectionTest, TheConnectionIsCachedInTheAutorouteInfoOfItsItems)
{
    auto board = make_routing_board();
    board::PolylineTrace* trace = insert_trace(board.get(), geometry::planar::IntPoint(1000, 1000),
        geometry::planar::IntPoint(2000, 1000));
    ASSERT_NE(trace, nullptr);

    Connection* first = Connection::get(trace);

    EXPECT_EQ(trace->get_autoroute_info()->get_precalculated_connection(), first);
    EXPECT_EQ(Connection::get(trace), first);
}

} // namespace autoroute
} // namespace freerouting
