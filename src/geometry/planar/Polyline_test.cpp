#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <optional>
#include <vector>

#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/LineSegment.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/TileShape.h"
#include "geometry/planar/Vector.h"

namespace freerouting {
namespace geometry {
namespace planar {
namespace {

using testing::Test;

class PolylineTest : public Test
{
};

static Polyline orthogonal_polyline()
{
    const std::vector<IntPoint> corners{
        IntPoint(0, 0), IntPoint(100, 0), IntPoint(100, 100),
        IntPoint(150, 100), IntPoint(150, 200)};
    return Polyline(corners);
}

TEST_F(PolylineTest, ConstructorRemovesConsecutiveParallelLines)
{
    // Similar to a non-cleanable polyline except that lines 1 and 2 are parallel.
    const std::vector<Line> lines{
        Line(IntPoint(0, 0), IntPoint(100, 0)),
        Line(IntPoint(100, 0), IntPoint(150, 50)),
        Line(IntPoint(150, 50), IntPoint(200, 100)),
        Line(IntPoint(200, 100), IntPoint(300, 100))};
    const Polyline polyline(lines);
    EXPECT_EQ(2, polyline.corner_count());
    EXPECT_EQ(IntPoint(100, 0), polyline.corner(0));
    EXPECT_EQ(IntPoint(200, 100), polyline.corner(1));
}

TEST_F(PolylineTest, ConstructorReturnsEmptyForTwoParallelLines)
{
    const std::vector<Line> lines{
        Line(IntPoint(0, 0), IntPoint(100, 0)),
        Line(IntPoint(100, 0), IntPoint(200, 0)),
        Line(IntPoint(200, 0), IntPoint(300, 0))};
    const Polyline polyline(lines);
    EXPECT_TRUE(polyline.is_empty());
}

TEST_F(PolylineTest, ConstructorKeepsCleanOrthogonalPolyline)
{
    const Polyline polyline = orthogonal_polyline();
    EXPECT_EQ(3, polyline.corner_count());
    EXPECT_EQ(IntPoint(100, 0), polyline.corner(0));
    EXPECT_EQ(IntPoint(100, 100), polyline.corner(1));
    EXPECT_EQ(IntPoint(150, 100), polyline.corner(2));
}

// Java new Polyline(Point[]) runs the points through new Polygon(points), which
// removes duplicates and points collinear with their neighbours. Without that,
// two consecutive lines of the polyline are parallel and the corner between them
// (their intersection) is not a point: corner_approx() is NaN and every derived
// value - bounding box, bounding octagon, offset shapes, LineSegment end points -
// degenerates silently.
TEST_F(PolylineTest, FromCornersRemovesCollinearAndDuplicateCorners)
{
    const std::vector<IntPoint> corners{
        IntPoint(0, 0), IntPoint(325091, 0), IntPoint(1095301, -770210),
        IntPoint(1095303, -770212),   // collinear with its neighbours
        IntPoint(1109195, -784104)};
    const Polyline polyline = Polyline::from_corners(corners);
    // The last three corners all sit on the same 45 degree line, so the whole run
    // collapses into one segment: 3 corners left -> 2 segment lines + 2 closing
    // lines, i.e. 3 polyline corners.
    EXPECT_EQ(3, polyline.corner_count());
    EXPECT_EQ(IntPoint(0, 0), polyline.corner(0));
    EXPECT_EQ(IntPoint(325091, 0), polyline.corner(1));
    EXPECT_EQ(IntPoint(1109195, -784104), polyline.corner(2));
    for (int i = 0; i < polyline.corner_count(); ++i)
    {
        const FloatPoint corner = polyline.corner_approx(i);
        EXPECT_FALSE(std::isnan(corner.x)) << "corner " << i;
        EXPECT_FALSE(std::isnan(corner.y)) << "corner " << i;
    }
    EXPECT_FALSE(polyline.bounding_box().is_empty());
}

TEST_F(PolylineTest, FromCornersWithDuplicateCornersOnlyIsEmpty)
{
    const std::vector<IntPoint> corners{IntPoint(7, 9), IntPoint(7, 9), IntPoint(7, 9)};
    const Polyline polyline = Polyline::from_corners(corners);
    EXPECT_TRUE(polyline.is_empty());
}

// A straight run of collinear corners collapses to a single segment, which still
// gives a valid 3 line polyline (Java: 2 points -> 3 lines).
TEST_F(PolylineTest, FromCornersKeepsASingleSegmentForACollinearRun)
{
    const std::vector<IntPoint> corners{
        IntPoint(0, 0), IntPoint(50, 0), IntPoint(100, 0), IntPoint(200, 0)};
    const Polyline polyline = Polyline::from_corners(corners);
    EXPECT_FALSE(polyline.is_empty());
    EXPECT_EQ(2, polyline.corner_count());
    EXPECT_EQ(IntPoint(0, 0), polyline.corner(0));
    EXPECT_EQ(IntPoint(200, 0), polyline.corner(1));
}

// Java Polyline(Polygon) builds the start line from the direction first -> second corner and the
// end line from the direction last -> previous corner, both turned by 90 degree. The line
// directions decide the sides of the offset shapes, so the end line has to point the Java way
// (found by the Issue034 trace diff, T611h).
TEST_F(PolylineTest, FromCornersEndLinesPointLikeJava)
{
    const Polyline polyline = Polyline::from_corners({IntPoint(0, 0), IntPoint(10, 0)});
    ASSERT_EQ(3u, polyline.arr.size());
    EXPECT_EQ(IntPoint(0, 0), polyline.arr[0].a);
    EXPECT_EQ(IntPoint(0, 1), polyline.arr[0].b);
    EXPECT_EQ(IntPoint(10, 0), polyline.arr[2].a);
    EXPECT_EQ(IntPoint(10, -1), polyline.arr[2].b);
}

// Java Polyline(Line[]) ends with a loop that turns the direction of the lines so
// that they always point from the previous corner to the next corner.
// offset_shapes() translates every line to its right hand side, so an unturned
// line puts its offset half plane on the wrong side and the four half planes of
// the segment no longer bound a shape. Geometry taken from Issue107, where this
// produced "offset_shapes: shape is empty" 1458 times per run.
TEST_F(PolylineTest, ConstructorTurnsLinesTowardsTheNextCorner)
{
    const std::vector<Line> lines{
        Line(IntPoint(784113, -676163), IntPoint(955387, -676163)),
        Line(IntPoint(981734, -676163), IntPoint(981734, -676162)),
        Line(IntPoint(984464, -705240), IntPoint(981735, -702511))};
    const Polyline polyline(lines);
    ASSERT_EQ(3u, polyline.arr.size());
    // The middle line now runs from corner 0 towards corner 1.
    const FloatPoint corner_0 = polyline.corner_approx(0);
    const FloatPoint corner_1 = polyline.corner_approx(1);
    const IntVector middle_direction = polyline.arr[1].direction();
    EXPECT_GT(static_cast<double>(middle_direction.x) * (corner_1.x - corner_0.x)
            + static_cast<double>(middle_direction.y) * (corner_1.y - corner_0.y),
        0.0);
    const std::unique_ptr<TileShape> offset_shape = polyline.offset_shape(200, 0);
    ASSERT_NE(nullptr, offset_shape);
    EXPECT_FALSE(offset_shape->is_empty());
}

TEST_F(PolylineTest, ShortenCreatesRequestedLineCountAndLength)
{
    const Polyline polyline = orthogonal_polyline();
    const Polyline shortened = polyline.shorten(3, 50);
    EXPECT_EQ(2, shortened.corner_count());
    EXPECT_EQ(IntPoint(100, 0), shortened.corner(0));
    EXPECT_EQ(IntPoint(100, 50), shortened.corner(1));
    EXPECT_DOUBLE_EQ(50.0, shortened.length_approx(0, 1));
}

TEST_F(PolylineTest, ShortenWithTooLargeLineCountReturnsUnchanged)
{
    const Polyline polyline = orthogonal_polyline();
    const Polyline shortened = polyline.shorten(5, 50);
    EXPECT_EQ(polyline.corner_count(), shortened.corner_count());
}

// Java Polyline.shorten() may shorten a polyline to its full line count: it copies
// newLineCount - 2 lines and appends two closing lines. The C++ guard used to compare
// against cornerCount() (= lines - 1), so a single-segment polyline from
// Polyline.from_corners() (2 corners, 3 lines) was never shortened at all. That
// prevented RoutingBoard.insertForcedTracePolyline from shortening a failed shove to
// a sampleWidth shorter substitute (Issue508 net 42, FoundConnectionInserter neckdown).
TEST_F(PolylineTest, ShortenAcceptsTheFullLineCount)
{
    const Polyline polyline =
        Polyline::from_corners({IntPoint(0, 0), IntPoint(100, 0)});
    ASSERT_EQ(2, polyline.corner_count());
    ASSERT_EQ(3u, polyline.arr.size());
    const Polyline shortened = polyline.shorten(3, 50);
    EXPECT_EQ(2, shortened.corner_count());
    EXPECT_EQ(IntPoint(0, 0), shortened.corner(0));
    EXPECT_EQ(IntPoint(50, 0), shortened.corner(1));
    EXPECT_DOUBLE_EQ(50.0, shortened.length_approx(0, 1));
}

TEST_F(PolylineTest, ProjectionLineFindsNearestSegment)
{
    const Polyline polyline = orthogonal_polyline();
    const std::optional<LineSegment> seg = polyline.projection_line(IntPoint(50, 50));
    ASSERT_TRUE(seg.has_value());
    EXPECT_TRUE(seg->get_end_closing_line().fast_equals(Line(IntPoint(100, 0), IntPoint(100, 100))));
    EXPECT_TRUE(seg->get_start_closing_line().fast_equals(Line(IntPoint(50, 50), IntPoint(50, 150))));
    EXPECT_TRUE(seg->get_line().side_of(IntPoint(50, 50)) == Side::COLLINEAR);
    EXPECT_EQ(seg->get_line().a.y, seg->get_line().b.y);
}

TEST_F(PolylineTest, ProjectionLinePerpendicularToMiddleSegment)
{
    const Polyline polyline = orthogonal_polyline();
    const std::optional<LineSegment> seg = polyline.projection_line(IntPoint(120, 110));
    ASSERT_TRUE(seg.has_value());
    EXPECT_TRUE(seg->get_end_closing_line().fast_equals(Line(IntPoint(100, 100), IntPoint(150, 100))));
    EXPECT_TRUE(seg->get_start_closing_line().fast_equals(Line(IntPoint(120, 110), IntPoint(170, 110))));
    EXPECT_TRUE(seg->get_line().side_of(IntPoint(120, 110)) == Side::COLLINEAR);
    EXPECT_EQ(seg->get_line().a.x, seg->get_line().b.x);
}

TEST_F(PolylineTest, ProjectionLineReturnsNulloptWhenProjectionOutside)
{
    const Polyline polyline = orthogonal_polyline();
    EXPECT_FALSE(polyline.projection_line(IntPoint(0, 300)).has_value());
    EXPECT_FALSE(polyline.projection_line(IntPoint(250, 110)).has_value());
}

// Java Polyline.offsetShapes ends with boundingShape.intersectionWithSimplify(s1), so the
// offset shape of a 45 degree segment is an IntOctagon (2.1.0 jar: IntOctagon(-50, -50, 1050,
// 1050, ul=-71, lr=71, ll=-71, ur=2071)).
TEST(PolylineOffsetShapeTest, FortyFiveDegreeSegmentGivesAnIntOctagon)
{
    const Polyline diagonal = Polyline::from_corners({IntPoint(0, 0), IntPoint(1000, 1000)});
    const std::unique_ptr<TileShape> shape = diagonal.offset_shape(50, 0);
    const auto* oct = dynamic_cast<const IntOctagon*>(shape.get());
    ASSERT_NE(oct, nullptr);
    EXPECT_EQ(oct->left, -50);
    EXPECT_EQ(oct->bottom, -50);
    EXPECT_EQ(oct->right, 1050);
    EXPECT_EQ(oct->top, 1050);
    EXPECT_EQ(oct->left_top, -71);
    EXPECT_EQ(oct->right_bottom, 71);
    EXPECT_EQ(oct->left_bottom, -71);
    EXPECT_EQ(oct->right_top, 2071);
}

TEST_F(PolylineTest, CornerRoundsHalvesTowardsPositiveInfinityLikeJavaMathRound)
{
    // y = x meets y = -x - 1 at (-0.5, -0.5): Java Math.round gives (0, 0), std::llround (-1, -1).
    const Polyline polyline(std::vector<Line>{Line(IntPoint(0, 10), IntPoint(1, 10)),
                                              Line(IntPoint(0, 0), IntPoint(1, 1)),
                                              Line(IntPoint(0, -1), IntPoint(1, -2))});
    EXPECT_EQ(polyline.corner(1), IntPoint(0, 0));
}

TEST_F(PolylineTest, LineTranslateUsesTheGcdNormalizedDirectionLikeJava)
{
    // Java Line.direction() is normalized by the gcd: the 45 degree line is translated with the
    // vector (1, -1) and 5768.93... * sqrt(2) = 8158.500000000001 rounds to 8159. The raw
    // difference (6794, -6794) gives exactly 8158.5, which rounds to 8158.
    const Line line(IntPoint(1427550, -1060544), IntPoint(1434344, -1067338));
    const Line translated = line.translate(5768.930674310448);
    EXPECT_EQ(translated.a, IntPoint(1427550 + 8159, -1060544));
}

// Line::identity() stands in for the Java object identity that PolylineTrace.change compares (T611i).
TEST_F(PolylineTest, LineCopiesKeepTheIdentityAndConstructedLinesGetANewOne)
{
    const Line line(IntPoint(0, 0), IntPoint(10, 10));
    const Line copy = line;
    const Line same_points(IntPoint(0, 0), IntPoint(10, 10));
    EXPECT_EQ(copy.identity(), line.identity());
    EXPECT_TRUE(same_points.equals(line));
    EXPECT_NE(same_points.identity(), line.identity());
    EXPECT_NE(line.opposite().opposite().identity(), line.identity());
    const Polyline polyline(std::vector<Line>{Line(IntPoint(0, 0), IntPoint(0, 1)), line,
                                              Line(IntPoint(10, 10), IntPoint(11, 10))});
    EXPECT_EQ(Polyline(polyline).arr[1].identity(), line.identity());
}

TEST_F(PolylineTest, LineTranslateByZeroIsANewLineWithTheNormalizedDirectionLikeJava)
{
    // Java Line.translate has no shortcut for 0: it returns Line.getInstance(a, direction()).
    const Line line(IntPoint(0, 0), IntPoint(10, 10));
    const Line translated = line.translate(0.0);
    EXPECT_TRUE(translated.equals(line) || translated.is_equal_or_opposite(line));
    EXPECT_NE(translated.identity(), line.identity());
    EXPECT_EQ(translated.a, IntPoint(0, 0));
    EXPECT_EQ(translated.b, IntPoint(1, 1));
}

TEST_F(PolylineTest, ShortenEndsWithAStubOfTheNormalizedDirectionLikeJava)
{
    // Java: Line.getInstance(newLastCorner, newPrevLastLine.direction().turn45Degree(6)); the C++
    // turned the raw vector (0, 50) and ended the stub at (150, 50) instead of (101, 50).
    const Polyline shortened = orthogonal_polyline().shorten(3, 50);
    ASSERT_EQ(3u, shortened.arr.size());
    EXPECT_EQ(IntPoint(100, 50), shortened.arr.back().a);
    EXPECT_EQ(IntPoint(101, 50), shortened.arr.back().b);
}


// T610a, Issue209-split10: the end of a trace at a pin rotated by -5 degrees. The last segment is 0.24 units long and
// its end corner (-77624.2375, 62194) is a Java RationalPoint, which rounds to the previous corner.
namespace {

Polyline rational_stub_polyline()
{
    return Polyline(std::vector<Line>{
        Line(IntPoint(-54526, 80107), IntPoint(-59507, 80543)), Line(IntPoint(-65636, 73231), IntPoint(-65636, 73230)),
        Line(IntPoint(-77609, 62209), IntPoint(-77610, 62208)), Line(IntPoint(0, 62194), IntPoint(-1, 62194)),
        Line(IntPoint(-78731, 49550), IntPoint(-79167, 44569))});
}

} // namespace

TEST_F(PolylineTest, CornerEqualsIsExactForRationalCorners)
{
    const Polyline polyline = rational_stub_polyline();
    ASSERT_EQ(polyline.corner_count(), 4);
    EXPECT_EQ(polyline.corner(2), polyline.corner(3)); // rounded
    EXPECT_FALSE(polyline.corner_equals(2, polyline, 3));
    EXPECT_TRUE(polyline.corner_equals(3, polyline, 3));

    // The same corner from other lines: the exit line of the pin, through the pin center (-79167, 44569).
    const Polyline exit_line(std::vector<Line>{Line(IntPoint(-79167, 44569), IntPoint(-74186, 44133)),
                                               Line(IntPoint(-79167, 44569), IntPoint(-78731, 49550)),
                                               Line(IntPoint(5000, 62194), IntPoint(4999, 62194))});
    EXPECT_TRUE(polyline.corner_equals(3, exit_line, 1));
    EXPECT_FALSE(polyline.corner_equals(2, exit_line, 1));
}

TEST_F(PolylineTest, CombineJoinsAtTheExactCornerOfARationalStub)
{
    // border polyline: pin exit ray, border line, trace line; cut polyline: border line, trace line, rest of the trace.
    const std::vector<Line> lines = rational_stub_polyline().arr;
    const Polyline border(std::vector<Line>{lines[4], lines[3], lines[2]});
    const Polyline cut(std::vector<Line>{lines[3], lines[2], lines[1], lines[0]});
    ASSERT_EQ(border.corner(0), border.corner(1)); // rounded: both ends of the border polyline look the same
    EXPECT_FALSE(border.is_point());
    const std::unique_ptr<Polyline> combined = border.combine(cut);
    ASSERT_EQ(combined->arr.size(), 5u);
    EXPECT_TRUE(combined->corner_equals(0, border, 0));
    EXPECT_TRUE(combined->corner_equals(3, cut, 2));
}

// Java Polyline.contains tests the segments of the exact lines. The last corner here is the
// rational point (0.5, 0.5), whose rounded corner is (1, 1): the C++ tested the segment between the
// rounded corners and found (1, 1) on the polyline (Issue214 net 15, T610e), so connect_to_trace
// inserted no connection line where Java does.
TEST(PolylineContainsTest, RationalEndCornerIsNotRoundedOntoTheSegment)
{
    const Polyline polyline(std::vector<Line>{
        Line(IntPoint(-10, -10), IntPoint(-11, -9)), // x + y = -20, perpendicular at the start
        Line(IntPoint(0, 0), IntPoint(1, 1)),        // y = x
        Line(IntPoint(1, 0), IntPoint(0, 1)),        // x + y = 1, meets y = x at (0.5, 0.5)
    });
    ASSERT_EQ(polyline.corner_count(), 2);
    ASSERT_FALSE(polyline.corner_is_int_point(1));
    EXPECT_EQ(polyline.corner(1), IntPoint(1, 1));
    EXPECT_TRUE(polyline.contains(IntPoint(0, 0)));
    EXPECT_TRUE(polyline.contains(IntPoint(-10, -10)));
    EXPECT_FALSE(polyline.contains(IntPoint(1, 1)));
}

} // namespace
} // namespace planar
} // namespace geometry
} // namespace freerouting
