#include <string>
#include "autoroute/AutorouteAirlineCalculator.h"

#include "board/BoardLibrary.h"
#include "board/Component.h"
#include "board/Layer.h"
#include "board/Package.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/Via.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/PolygonShape.h"
#include "geometry/planar/Polyline.h"
#include "rules/BoardRules.h"

#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace freerouting::autoroute {
namespace {

/**
 * A padstack that lives as long as the test program (T618b): pins and vias do not own their padstack, the board
 * library does (Java and the DSN path).
 */
freerouting::board::Padstack* new_test_padstack(const std::string& p_name)
{
    static std::vector<std::unique_ptr<freerouting::board::Padstack>> padstacks;
    return padstacks.emplace_back(std::make_unique<freerouting::board::Padstack>(p_name)).get();
}

std::shared_ptr<board::RoutingBoard> make_test_board()
{
    std::vector<std::shared_ptr<board::Layer>> layers;
    layers.push_back(std::make_shared<board::Layer>("Top", true));
    layers.push_back(std::make_shared<board::Layer>("Bottom", true));
    board::LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<board::RoutingBoard>(
        geometry::planar::IntBox(0, 0, 100000, 100000),
        layer_structure,
        std::move(board_rules),
        nullptr);
}

board::Pin* insert_pin(board::RoutingBoard* p_board,
                       const geometry::planar::IntPoint& p_center,
                       const std::vector<int>& p_nets,
                       int p_pad_half_width = 50)
{
    auto* pin = new board::Pin(0, 0, p_nets, 1, p_board->generate_item_id(),
                               board::FixedState::NOT_FIXED, p_board);
    pin->set_center(p_center);
    auto* padstack = new_test_padstack("test_pad");
    padstack->set_from_layer(0);
    padstack->set_to_layer(0);
    const int64_t half = p_pad_half_width;
    padstack->add_shape(0, std::make_unique<geometry::planar::PolygonShape>(
        std::vector<geometry::planar::IntPoint>{
            {-half, -half},
            {half, -half},
            {half, half},
            {-half, half}}));
    pin->set_padstack(padstack);
    p_board->insert_item(std::unique_ptr<board::Pin>(pin));
    return pin;
}

board::PolylineTrace* insert_trace(board::RoutingBoard* p_board,
                                   const std::vector<geometry::planar::IntPoint>& p_corners,
                                   const std::vector<int>& p_nets)
{
    auto polyline = std::make_shared<geometry::planar::Polyline>(
        geometry::planar::Polyline::from_corners(p_corners));
    return p_board->insert_trace_without_cleaning(
        polyline, 0, 50, p_nets, 1, board::FixedState::NOT_FIXED);
}

} // namespace

TEST(AutorouteAirlineCalculatorTest, TwoPinsAirlineBetweenCenters)
{
    auto board = make_test_board();
    auto* pin1 = insert_pin(board.get(), geometry::planar::IntPoint(100, 100), {1});
    auto* pin2 = insert_pin(board.get(), geometry::planar::IntPoint(400, 500), {1});
    auto* pin3 = insert_pin(board.get(), geometry::planar::IntPoint(200, 200), {1});

    // Closest pair between {pin1} and {pin2, pin3} is pin1 (100,100) and pin3 (200,200)
    std::vector<board::Item*> from_items{pin1};
    std::vector<board::Item*> to_items{pin2, pin3};

    auto airline = AutorouteAirlineCalculator::calculate_airline(from_items, to_items);
    ASSERT_TRUE(airline.has_value());
    EXPECT_NEAR(airline->a().x, 100.0, 1e-6);
    EXPECT_NEAR(airline->a().y, 100.0, 1e-6);
    EXPECT_NEAR(airline->b().x, 200.0, 1e-6);
    EXPECT_NEAR(airline->b().y, 200.0, 1e-6);

    // Empty collection returns nullopt
    std::vector<board::Item*> empty_items;
    EXPECT_FALSE(AutorouteAirlineCalculator::calculate_airline(from_items, empty_items).has_value());
    EXPECT_FALSE(AutorouteAirlineCalculator::calculate_airline(empty_items, to_items).has_value());
}

TEST(AutorouteAirlineCalculatorTest, NearestPointOnTrace)
{
    auto board = make_test_board();
    auto* trace = insert_trace(board.get(),
                               {geometry::planar::IntPoint(100, 200),
                                geometry::planar::IntPoint(500, 200)},
                               {1});
    ASSERT_NE(trace, nullptr);

    // 1. Point projecting perpendicularly onto segment
    geometry::planar::FloatPoint pt_mid(300.0, 400.0);
    auto nearest_mid = AutorouteAirlineCalculator::nearest_point_on_trace(*trace, pt_mid);
    ASSERT_TRUE(nearest_mid.has_value());
    EXPECT_NEAR(nearest_mid->x, 300.0, 1e-6);
    EXPECT_NEAR(nearest_mid->y, 200.0, 1e-6);

    // 2. Point beyond first corner
    geometry::planar::FloatPoint pt_before(50.0, 300.0);
    auto nearest_start = AutorouteAirlineCalculator::nearest_point_on_trace(*trace, pt_before);
    ASSERT_TRUE(nearest_start.has_value());
    EXPECT_NEAR(nearest_start->x, 100.0, 1e-6);
    EXPECT_NEAR(nearest_start->y, 200.0, 1e-6);

    // 3. Point beyond last corner
    geometry::planar::FloatPoint pt_after(600.0, 100.0);
    auto nearest_end = AutorouteAirlineCalculator::nearest_point_on_trace(*trace, pt_after);
    ASSERT_TRUE(nearest_end.has_value());
    EXPECT_NEAR(nearest_end->x, 500.0, 1e-6);
    EXPECT_NEAR(nearest_end->y, 200.0, 1e-6);

    // 4. L-shaped trace
    auto* trace_l = insert_trace(board.get(),
                                 {geometry::planar::IntPoint(0, 0),
                                  geometry::planar::IntPoint(0, 1000),
                                  geometry::planar::IntPoint(1000, 1000)},
                                 {1});
    ASSERT_NE(trace_l, nullptr);
    geometry::planar::FloatPoint pt_l(500.0, 1200.0);
    auto nearest_l = AutorouteAirlineCalculator::nearest_point_on_trace(*trace_l, pt_l);
    ASSERT_TRUE(nearest_l.has_value());
    EXPECT_NEAR(nearest_l->x, 500.0, 1e-6);
    EXPECT_NEAR(nearest_l->y, 1000.0, 1e-6);
}

TEST(AutorouteAirlineCalculatorTest, FindClosestPointsBetweenTraces)
{
    auto board = make_test_board();
    // Trace 1: horizontal from (0, 0) to (1000, 0)
    auto* trace1 = insert_trace(board.get(),
                                {geometry::planar::IntPoint(0, 0),
                                 geometry::planar::IntPoint(1000, 0)},
                                {1});
    // Trace 2: vertical from (500, 200) to (500, 1200)
    auto* trace2 = insert_trace(board.get(),
                                {geometry::planar::IntPoint(500, 200),
                                 geometry::planar::IntPoint(500, 1200)},
                                {1});
    ASSERT_NE(trace1, nullptr);
    ASSERT_NE(trace2, nullptr);

    auto closest = AutorouteAirlineCalculator::find_closest_points_between_traces(*trace1, *trace2);
    // Closest on trace 1 should be (500, 0), on trace 2 should be (500, 200)
    EXPECT_NEAR(closest[0].x, 500.0, 1e-6);
    EXPECT_NEAR(closest[0].y, 0.0, 1e-6);
    EXPECT_NEAR(closest[1].x, 500.0, 1e-6);
    EXPECT_NEAR(closest[1].y, 200.0, 1e-6);
    EXPECT_NEAR(closest[0].distance(closest[1]), 200.0, 1e-6);
}

TEST(AutorouteAirlineCalculatorTest, ItemReferencePoint)
{
    auto board = make_test_board();
    auto* pin = insert_pin(board.get(), geometry::planar::IntPoint(250, 450), {1});
    auto pin_ref = AutorouteAirlineCalculator::get_item_reference_point(pin);
    ASSERT_TRUE(pin_ref.has_value());
    EXPECT_NEAR(pin_ref->x, 250.0, 1e-6);
    EXPECT_NEAR(pin_ref->y, 450.0, 1e-6);

    auto* trace = insert_trace(board.get(),
                               {geometry::planar::IntPoint(100, 100),
                                geometry::planar::IntPoint(300, 500)},
                               {1});
    auto trace_ref = AutorouteAirlineCalculator::get_item_reference_point(trace);
    ASSERT_TRUE(trace_ref.has_value());
    // Midpoint between (100, 100) and (300, 500) is (200, 300)
    EXPECT_NEAR(trace_ref->x, 200.0, 1e-6);
    EXPECT_NEAR(trace_ref->y, 300.0, 1e-6);

    EXPECT_FALSE(AutorouteAirlineCalculator::get_item_reference_point(nullptr).has_value());
}

TEST(AutorouteAirlineCalculatorTest, CalculateItemDistance)
{
    auto board = make_test_board();
    // Item with no net
    auto* pin_no_net = insert_pin(board.get(), geometry::planar::IntPoint(0, 0), {});
    EXPECT_EQ(AutorouteAirlineCalculator::calculate_item_distance(pin_no_net),
              std::numeric_limits<double>::max());

    // Two pins on net 1, not connected
    auto* pin1 = insert_pin(board.get(), geometry::planar::IntPoint(100, 100), {1});
    auto* pin2 = insert_pin(board.get(), geometry::planar::IntPoint(400, 500), {1});

    // dx = 300, dy = 400 -> distance = 500
    double dist = AutorouteAirlineCalculator::calculate_item_distance(pin1);
    EXPECT_NEAR(dist, 500.0, 1e-6);
    EXPECT_NEAR(AutorouteAirlineCalculator::calculate_item_distance(pin2), 500.0, 1e-6);

    // Connect them with a trace
    auto* trace = insert_trace(board.get(),
                               {geometry::planar::IntPoint(100, 100),
                                geometry::planar::IntPoint(400, 500)},
                               {1});
    ASSERT_NE(trace, nullptr);

    // Now pin1 and pin2 are electrically connected -> unconnected set is empty -> distance = 0
    EXPECT_DOUBLE_EQ(AutorouteAirlineCalculator::calculate_item_distance(pin1), 0.0);
    EXPECT_DOUBLE_EQ(AutorouteAirlineCalculator::calculate_item_distance(pin2), 0.0);
}

} // namespace freerouting::autoroute
