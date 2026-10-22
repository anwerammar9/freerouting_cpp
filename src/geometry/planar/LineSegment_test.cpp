#include "geometry/planar/LineSegment.h"

#include "geometry/planar/IntBox.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/Simplex.h"

#include <gtest/gtest.h>

namespace freerouting::geometry::planar {
namespace {

// The diagonal x == y, cut by the anti-diagonal x + y == 1 at the rational point (0.5, 0.5).
const Line kDiagonal(IntPoint(0, 0), IntPoint(10, 10));
const Line kAntiDiagonal(IntPoint(0, 1), IntPoint(1, 0));
const Line kVerticalAtMinus10(IntPoint(-10, 0), IntPoint(-10, 10));
const Line kVerticalAt1(IntPoint(1, 0), IntPoint(1, 10));

TEST(LineSegmentTest, RationalEndPointIsKeptExact)
{
    const LineSegment segment(kVerticalAtMinus10, kDiagonal, kAntiDiagonal);
    const Point& end = segment.end_point_exact();
    // Java returns a RationalPoint; the C++ Line::intersection returns an exact FloatPoint here.
    EXPECT_EQ(nullptr, dynamic_cast<const IntPoint*>(&end));
    EXPECT_DOUBLE_EQ(0.5, end.to_float().x);
    EXPECT_DOUBLE_EQ(0.5, end.to_float().y);
    EXPECT_DOUBLE_EQ(0.5, segment.end_point_approx().x);
    // The rounded accessor uses Java Math.round (floor(x + 0.5)).
    EXPECT_EQ(IntPoint(1, 1), segment.end_point());
    EXPECT_EQ(IntPoint(-10, -10), segment.start_point());
}

TEST(LineSegmentTest, CollinearSegmentsTouchingAtARationalPointIntersectInOnePoint)
{
    // A ends and B starts at (0.5, 0.5); B ends at (1, 1), which is where A's end point would be
    // if it were rounded. Java compares the exact points and reports a single touching point.
    const LineSegment a(kVerticalAtMinus10, kDiagonal, kAntiDiagonal);
    const LineSegment b(kAntiDiagonal, kDiagonal, kVerticalAt1);
    const std::vector<Line> touching = a.intersection(b);
    ASSERT_EQ(1u, touching.size());
    EXPECT_EQ(kAntiDiagonal.a, touching[0].a);
    EXPECT_EQ(kAntiDiagonal.b, touching[0].b);
    EXPECT_FALSE(a.overlaps(b));
}

TEST(LineSegmentTest, CollinearOverlapReturnsBothBoundaryLines)
{
    const LineSegment a(kVerticalAtMinus10, kDiagonal, kVerticalAt1);
    const LineSegment b(kAntiDiagonal, kDiagonal, Line(IntPoint(5, 0), IntPoint(5, 10)));
    EXPECT_EQ(2u, a.intersection(b).size());
    EXPECT_TRUE(a.overlaps(b));
}

TEST(LineSegmentTest, BorderIntersectionsUseTheExactEndPoints)
{
    // The quadrilateral (0,0) (8,2) (8,10) (0,10); its bottom edge is the slanted line y == x / 4.
    const Simplex shape = Simplex::get_instance({Line(IntPoint(0, 0), IntPoint(8, 2)), Line(IntPoint(8, 2), IntPoint(8, 10)),
                                                 Line(IntPoint(8, 10), IntPoint(0, 10)), Line(IntPoint(0, 10), IntPoint(0, 0))});
    // The segment on y == 6 - 2x runs from (1, 4) to the exact end (2.7, 0.6), just below the bottom
    // edge. Its rounded end (3, 1) lies inside the shape, so with the rounded end points the
    // segment does not cross the border at all. Java uses the exact end point (T611h).
    const LineSegment segment(Line(IntPoint(0, 4), IntPoint(1, 4)), Line(IntPoint(0, 6), IntPoint(1, 4)),
                              Line(IntPoint(0, -3), IntPoint(3, 1)));
    ASSERT_DOUBLE_EQ(2.7, segment.end_point_exact().to_float().x);
    ASSERT_EQ(IntPoint(3, 1), segment.end_point());
    const std::vector<int> intersections = segment.border_intersections(shape);
    ASSERT_EQ(1u, intersections.size());
    const Line edge = shape.border_line(intersections[0]);
    EXPECT_TRUE(edge.is_equal_or_opposite(Line(IntPoint(0, 0), IntPoint(8, 2))));
}

TEST(LineSegmentTest, SortEndpointsKeepsExactPoints)
{
    const LineSegment reversed(kAntiDiagonal, Line(IntPoint(10, 10), IntPoint(0, 0)), kVerticalAtMinus10);
    const LineSegment sorted = reversed.sort_endpoints_in_x_y();
    EXPECT_DOUBLE_EQ(-10.0, sorted.start_point_exact().to_float().x);
    EXPECT_DOUBLE_EQ(0.5, sorted.end_point_exact().to_float().x);
}


// Java LineSegment.toSimplex picks the end lines with `endPoint().sideOf(start)`,
// the side of the point relative to the line. The C++ once called the line form
// (Line::side_of(point) is Java Line.sideOf(Point), its negation), which turned
// both end lines around, so the simplex of every segment came out empty.
struct ToSimplexCase
{
    IntPoint from;
    IntPoint to;
};

class LineSegmentToSimplexTest : public ::testing::TestWithParam<ToSimplexCase>
{
};

TEST_P(LineSegmentToSimplexTest, IsTheZeroWidthSegmentBetweenTheCorners)
{
    const ToSimplexCase& c = GetParam();
    const Polyline polyline = Polyline::from_corners({c.from, c.to});
    ASSERT_EQ(3u, polyline.arr.size());
    const std::unique_ptr<Simplex> simplex = LineSegment(polyline, 1).to_simplex();
    ASSERT_FALSE(simplex->is_empty());
    EXPECT_EQ(1, simplex->dimension());
    EXPECT_TRUE(simplex->contains(c.from));
    EXPECT_TRUE(simplex->contains(c.to));
    const IntBox box = simplex->bounding_box();
    EXPECT_EQ(std::min(c.from.x, c.to.x), box.ll.x);
    EXPECT_EQ(std::max(c.from.x, c.to.x), box.ur.x);
    EXPECT_EQ(std::min(c.from.y, c.to.y), box.ll.y);
    EXPECT_EQ(std::max(c.from.y, c.to.y), box.ur.y);
    // nothing beyond the end points
    EXPECT_FALSE(simplex->contains(IntPoint(2 * c.to.x - c.from.x, 2 * c.to.y - c.from.y)));
}

INSTANTIATE_TEST_SUITE_P(AllDirections, LineSegmentToSimplexTest,
                         ::testing::Values(ToSimplexCase{IntPoint(50, 500), IntPoint(350, 500)},
                                           ToSimplexCase{IntPoint(350, 500), IntPoint(50, 500)},
                                           ToSimplexCase{IntPoint(100, 50), IntPoint(100, 400)},
                                           ToSimplexCase{IntPoint(100, 400), IntPoint(100, 50)},
                                           ToSimplexCase{IntPoint(50, 450), IntPoint(350, 750)},
                                           ToSimplexCase{IntPoint(350, 450), IntPoint(50, 750)},
                                           ToSimplexCase{IntPoint(50, 500), IntPoint(350, 620)},
                                           ToSimplexCase{IntPoint(350, 620), IntPoint(50, 500)}));

} // namespace
} // namespace freerouting::geometry::planar
