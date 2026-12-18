#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "board/ChangedArea.h"
#include "board/Layer.h"
#include "board/PullTightAlgo.h"
#include "board/PullTightAlgo45.h"
#include "board/PullTightAlgo90.h"
#include "board/PullTightAlgoAnyAngle.h"
#include "board/RoutingBoard.h"
#include "geometry/planar/PolygonShape.h"
#include "board/SearchTreeManager.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"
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
    // Margin around the origin: check_trace_shape (like Java) rejects shapes
    // sticking out of the board bounding box, including trace half width.
    return std::make_shared<RoutingBoard>(geometry::planar::IntBox(-1000, -1000, 11000, 11000),
                                          layer_structure, std::move(board_rules), nullptr);
}

TEST(PullTightAlgoTest, GetInstanceSelects90Degree)
{
    auto board = make_routing_board();
    const_cast<rules::BoardRules&>(board->get_rules())
        .set_trace_angle_restriction(rules::AngleRestriction::RIGHT);
    auto algo = PullTightAlgo::get_instance(board.get(), {}, nullptr, 100, nullptr, -1,
                                            nullptr, -1);
    ASSERT_NE(algo, nullptr);
    EXPECT_NE(dynamic_cast<PullTightAlgo90*>(algo.get()), nullptr);
}

TEST(PullTightAlgoTest, GetInstanceSelects45DegreeByDefault)
{
    auto board = make_routing_board();
    // Default restriction is FORTY_FIVE.
    auto algo = PullTightAlgo::get_instance(board.get(), {}, nullptr, 100, nullptr, -1,
                                            nullptr, -1);
    ASSERT_NE(algo, nullptr);
    EXPECT_NE(dynamic_cast<PullTightAlgo45*>(algo.get()), nullptr);
}

TEST(PullTightAlgoTest, GetInstanceSelectsAnyAngle)
{
    auto board = make_routing_board();
    const_cast<rules::BoardRules&>(board->get_rules())
        .set_trace_angle_restriction(rules::AngleRestriction::NONE);
    auto algo = PullTightAlgo::get_instance(board.get(), {}, nullptr, 100, nullptr, -1,
                                            nullptr, -1);
    ASSERT_NE(algo, nullptr);
    EXPECT_NE(dynamic_cast<PullTightAlgoAnyAngle*>(algo.get()), nullptr);
}

TEST(PullTightAlgo90Test, StraightTraceIsUnchanged)
{
    auto board = make_routing_board();
    const_cast<rules::BoardRules&>(board->get_rules())
        .set_trace_angle_restriction(rules::AngleRestriction::RIGHT);
    auto algo = PullTightAlgo::get_instance(board.get(), {}, nullptr, 100, nullptr, -1,
                                            nullptr, -1);
    const geometry::planar::Polyline straight =
        geometry::planar::Polyline::from_corners({geometry::planar::IntPoint(0, 0),
                                                  geometry::planar::IntPoint(1000, 0)});
    const geometry::planar::Polyline result = algo->pull_tight(
        straight, 0, 50, {1}, 1, {});
    EXPECT_EQ(result.corner_count(), straight.corner_count());
    EXPECT_EQ(result.first_corner(), straight.first_corner());
    EXPECT_EQ(result.last_corner(), straight.last_corner());
}

TEST(PullTightAlgo90Test, RightAngleJogIsTightened)
{
    auto board = make_routing_board();
    const_cast<rules::BoardRules&>(board->get_rules())
        .set_trace_angle_restriction(rules::AngleRestriction::RIGHT);
    auto algo = PullTightAlgo::get_instance(board.get(), {}, nullptr, 100, nullptr, -1,
                                            nullptr, -1);
    // Right-angle jog: the second corner can be skipped when clearance allows.
    const geometry::planar::Polyline dogleg =
        geometry::planar::Polyline::from_corners({geometry::planar::IntPoint(0, 0),
                                                  geometry::planar::IntPoint(100, 0),
                                                  geometry::planar::IntPoint(100, 100),
                                                  geometry::planar::IntPoint(200, 100)});
    const geometry::planar::Polyline result = algo->pull_tight(
        dogleg, 0, 50, {1}, 1, {});
    EXPECT_LT(result.corner_count(), dogleg.corner_count());
    EXPECT_EQ(result.first_corner(), dogleg.first_corner());
    EXPECT_EQ(result.last_corner(), dogleg.last_corner());
}

TEST(PullTightAlgo45Test, ARationalCornerStopsTheCornerReduction)
{
    namespace gp = geometry::planar;
    auto board = make_routing_board();
    auto algo = PullTightAlgo::get_instance(board.get(), {}, nullptr, 100, nullptr, -1, nullptr, -1);
    ASSERT_NE(dynamic_cast<PullTightAlgo45*>(algo.get()), nullptr);
    // A jog (100,0) (200,100) whose start corner is the rational point (0.5, 0). Java
    // TraceTightener45.reduceCorners returns the polyline unchanged as soon as one of the corners
    // it looks at is not an IntPoint (T611h); the C++ rounded the corner and removed the jog.
    const gp::Polyline jog({gp::Line(gp::IntPoint(0, -1), gp::IntPoint(1, 1)), gp::Line(gp::IntPoint(0, 0), gp::IntPoint(1, 0)),
                            gp::Line(gp::IntPoint(100, 0), gp::IntPoint(200, 100)),
                            gp::Line(gp::IntPoint(200, 100), gp::IntPoint(300, 100)),
                            gp::Line(gp::IntPoint(300, 100), gp::IntPoint(300, 101))});
    ASSERT_FALSE(jog.corner_is_int_point(0));
    ASSERT_EQ(4, jog.corner_count());
    const gp::Polyline result = algo->pull_tight(jog, 0, 10, {1}, 1, {});
    ASSERT_EQ(result.arr.size(), jog.arr.size());
    for (size_t i = 0; i < jog.arr.size(); ++i)
    {
        EXPECT_TRUE(result.arr[i].is_equal_or_opposite(jog.arr[i])) << "line " << i;
    }
}

/** Exposes the protected PullTightAlgo::reposition_line. */
class RepositionLineProbe : public PullTightAlgo45
{
public:
    using PullTightAlgo45::PullTightAlgo45;

    std::optional<geometry::planar::Line> reposition(const std::vector<geometry::planar::Line>& p_lines, int p_no)
    {
        curr_layer_ = 0;
        curr_half_width_ = 50;
        curr_net_no_arr_ = {1};
        curr_cl_type_ = 1;
        contact_pins_ = std::set<Pin*>();
        return reposition_line(p_lines, p_no);
    }
};

TEST(PullTightAlgoTest, ARepositionedLineIsDefinedByTheNormalizedDirection)
{
    // Java TraceTightener.repositionLine: Line.getInstance(nearestPoint, translateLine.direction()) with
    // the normalized direction. The C++ added the raw b - a of the old line, which defines the same line
    // through other points and changed later rounding (T611i, Issue034 net 65).
    namespace gp = geometry::planar;
    auto board = make_routing_board();
    RepositionLineProbe algo(board.get(), {}, nullptr, 0, nullptr, -1);
    const std::vector<gp::Line> lines{gp::Line(gp::IntPoint(1000, 1000), gp::IntPoint(1001, 1000)),
                                      gp::Line(gp::IntPoint(1000, 1000), gp::IntPoint(1000, 2000)),
                                      gp::Line(gp::IntPoint(1000, 2000), gp::IntPoint(2000, 3000)),
                                      gp::Line(gp::IntPoint(2000, 3000), gp::IntPoint(2300, 3000)),
                                      gp::Line(gp::IntPoint(2300, 3000), gp::IntPoint(2300, 3001))};
    const std::optional<gp::Line> new_line = algo.reposition(lines, 2);
    ASSERT_TRUE(new_line.has_value());
    EXPECT_EQ(new_line->a, gp::IntPoint(2300, 3000));
    EXPECT_EQ(new_line->b, gp::IntPoint(2301, 3001));
}

TEST(PullTightAlgoAnyAngleTest, CollinearCornerIsRemoved)
{
    auto board = make_routing_board();
    const_cast<rules::BoardRules&>(board->get_rules())
        .set_trace_angle_restriction(rules::AngleRestriction::NONE);
    auto algo = PullTightAlgo::get_instance(board.get(), {}, nullptr, 100, nullptr, -1,
                                            nullptr, -1);
    ASSERT_NE(dynamic_cast<PullTightAlgoAnyAngle*>(algo.get()), nullptr);
    // Middle corner (100, 0) is collinear and redundant.
    const geometry::planar::Polyline poly =
        geometry::planar::Polyline::from_corners({geometry::planar::IntPoint(0, 0),
                                                  geometry::planar::IntPoint(100, 0),
                                                  geometry::planar::IntPoint(200, 0),
                                                  geometry::planar::IntPoint(200, 100)});
    const geometry::planar::Polyline result = algo->pull_tight(
        poly, 0, 50, {1}, 1, {});
    EXPECT_LT(result.corner_count(), poly.corner_count());
    EXPECT_EQ(result.first_corner(), poly.first_corner());
    EXPECT_EQ(result.last_corner(), poly.last_corner());
}

TEST(PolylineTest, FromCornersAddsClosingLines)
{
    const geometry::planar::Polyline poly =
        geometry::planar::Polyline::from_corners({geometry::planar::IntPoint(0, 0),
                                                  geometry::planar::IntPoint(100, 0),
                                                  geometry::planar::IntPoint(100, 100)});
    // 2 segments + 2 closing lines, 3 corners.
    EXPECT_EQ(poly.arr.size(), 4u);
    EXPECT_EQ(poly.corner_count(), 3);
    EXPECT_EQ(poly.corner(0), geometry::planar::IntPoint(0, 0));
    EXPECT_EQ(poly.corner(1), geometry::planar::IntPoint(100, 0));
    EXPECT_EQ(poly.corner(2), geometry::planar::IntPoint(100, 100));
}

TEST(ChangedAreaTest, GetAndSetEmptyRoundtrip)
{
    ChangedArea area(2);
    EXPECT_TRUE(area.get_area(0).is_empty());
    area.join(10, 20, 0);
    area.join(30, 40, 0);
    const geometry::planar::IntOctagon marked = area.get_area(0);
    EXPECT_FALSE(marked.is_empty());
    EXPECT_TRUE(marked.contains(geometry::planar::IntPoint(20, 30)));
    area.set_empty(0);
    EXPECT_TRUE(area.get_area(0).is_empty());
    // Out-of-range layers yield empty shapes without crashing.
    EXPECT_TRUE(area.get_area(-1).is_empty());
    EXPECT_TRUE(area.get_area(99).is_empty());
}

TEST(ChangedAreaTest, AStraightTraceMarksANonEmptyArea)
{
    // Java ChangedArea keeps an octagon with double coordinates; a vertical trace marks a
    // 1-dimensional area, which Java does not treat as empty (only IntOctagon.EMPTY is empty).
    ChangedArea area(1);
    area.join(geometry::planar::FloatPoint(1275650, -831250), 0);
    area.join(geometry::planar::FloatPoint(1275650, -823250), 0);
    const geometry::planar::IntOctagon marked = area.get_area(0);
    EXPECT_FALSE(marked == geometry::planar::IntOctagon::EMPTY);
    EXPECT_EQ(marked.left, 1275650);
    EXPECT_EQ(marked.right, 1275650);
    EXPECT_EQ(marked.bottom, -831250);
    EXPECT_EQ(marked.top, -823250);
    EXPECT_FALSE(area.is_empty());
}

TEST(ChangedAreaTest, TheAreaIsTheOctagonHullOfTheJoinedPoints)
{
    // The diagonals come from the points (x - y and x + y), not from the bounding box, and the
    // float coordinates are rounded outwards.
    ChangedArea area(1);
    area.join(geometry::planar::FloatPoint(0, 0), 0);
    area.join(geometry::planar::FloatPoint(100.5, 100.5), 0);
    const geometry::planar::IntOctagon marked = area.get_area(0);
    EXPECT_EQ(marked.left, 0);
    EXPECT_EQ(marked.right, 101);
    EXPECT_EQ(marked.top, 101);
    EXPECT_EQ(marked.left_top, 0);     // x - y is 0 at both points
    EXPECT_EQ(marked.right_bottom, 0);
    EXPECT_EQ(marked.left_bottom, 0);
    EXPECT_EQ(marked.right_top, 201);
    EXPECT_EQ(area.surrounding_box(), geometry::planar::IntBox(0, 0, 101, 101));
}

// Java TraceTightener keeps contactPins as a (possibly empty) set while pulling a trace tight; with a
// non-null set every overlapping pin is an obstacle (to avoid acid traps), also one of the own net.
// The C++ mapped an empty set to "no pin rule" and pulled the trace straight through the pad
// (T611f, Issue558).
TEST(PullTightAlgoTest, AnEmptyContactPinSetKeepsPinsAsObstacles)
{
    namespace fp = geometry::planar;
    auto board = make_routing_board();
    auto* pin = new Pin(7, 1, {1}, 1, board->generate_item_id(), FixedState::NOT_FIXED, board.get());
    pin->set_center(fp::IntPoint(1000, 1000));
    auto* padstack = new Padstack("p1");
    padstack->set_from_layer(0);
    padstack->set_to_layer(0);
    padstack->add_shape(0, std::make_unique<fp::PolygonShape>(std::vector<fp::IntPoint>{{-150, -150}, {150, -150}, {150, 150}, {-150, 150}}));
    pin->set_padstack(padstack);
    pin->set_bounding_box(fp::IntBox(850, 850, 1150, 1150));
    board->get_search_tree_manager()->insert(pin);
    board->add_item(std::unique_ptr<Pin>(pin));

    auto algo = PullTightAlgo::get_instance(board.get(), {1}, nullptr, 100, nullptr, -1, nullptr, -1);
    ASSERT_NE(algo, nullptr);
    const fp::Polyline polyline = fp::Polyline::from_corners({fp::IntPoint(0, 0), fp::IntPoint(2000, 0), fp::IntPoint(2000, 2000)});
    const fp::Polyline result = algo->pull_tight(polyline, 0, 50, {1}, 1, std::set<Pin*>{});

    const fp::IntBox pad(850, 850, 1150, 1150);
    for (int i = 0; i + 1 < result.corner_count(); ++i)
    {
        std::unique_ptr<fp::TileShape> segment = result.offset_shape(50, i);
        ASSERT_NE(segment, nullptr);
        EXPECT_FALSE(segment->intersects(pad)) << "segment " << i << " crosses the pin";
    }
}

// Java TraceTightener.optChangedArea calls smoothenEndCornersAtTrace, which skips traces outside
// the nets to optimize. The C++ called the inner function directly and smoothened traces of every
// net (T611f, Issue034).
TEST(PullTightAlgoTest, SmoothenEndCornersOnlyTouchesTheNetsToOptimize)
{
    namespace fp = geometry::planar;
    for (const int only_net : {2, 1})
    {
        auto board = make_routing_board();
        auto insert = [&](std::vector<fp::IntPoint> p_corners) {
            return board->insert_trace_without_cleaning(
                std::make_shared<fp::Polyline>(fp::Polyline::from_corners(p_corners)), 0, 50, {2}, 1,
                FixedState::NOT_FIXED);
        };
        PolylineTrace* first = insert({fp::IntPoint(1000, 1000), fp::IntPoint(5000, 1000)});
        PolylineTrace* second = insert({fp::IntPoint(5000, 1000), fp::IntPoint(1000, 1600)});
        ASSERT_NE(first, nullptr);
        ASSERT_NE(second, nullptr);
        auto algo = PullTightAlgo::get_instance(board.get(), {only_net}, nullptr, 100, nullptr, -1, nullptr, -1);
        const bool changed = algo->smoothen_end_corners_at_trace(second);
        if (only_net == 2)
        {
            EXPECT_TRUE(changed) << "the acute angle of the net 2 traces is smoothened";
        }
        else
        {
            EXPECT_FALSE(changed) << "net 2 traces are not optimized for net 1";
        }
    }
}

} // namespace
} // namespace freerouting::board
