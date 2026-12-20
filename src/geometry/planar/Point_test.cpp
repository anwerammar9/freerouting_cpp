#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <optional>
#include <vector>

#include "geometry/planar/Point.h"
#include "geometry/planar/Rational.h"
#include "geometry/planar/Vector.h"

namespace freerouting {
namespace geometry {
namespace planar {
namespace {

constexpr double kTolerance = 1e-6;

TEST(PointTangentialTest, TangentialPointsAreOnTheCircleAroundTheTarget)
{
    const FloatPoint pole(0, 0);
    const FloatPoint circle_center(200, 0);
    const double radius = 50;

    std::vector<FloatPoint> points = pole.tangential_points(circle_center, radius);

    ASSERT_EQ(points.size(), 2u);
    for (const FloatPoint& point : points)
    {
        EXPECT_NEAR(radius, point.distance(circle_center), kTolerance);
    }
}

TEST(PointTangentialTest, TangentialPointsLieOnTheCircleAndOnTheTangentLine)
{
    const FloatPoint pole(0, 0);
    const FloatPoint circle_center(200, 50);
    const double radius = 30;

    std::vector<FloatPoint> points = pole.tangential_points(circle_center, radius);

    ASSERT_EQ(points.size(), 2u);
    for (const FloatPoint& point : points)
    {
        // The radius to a tangential point is perpendicular to the tangent line.
        const double radius_x = point.x - circle_center.x;
        const double radius_y = point.y - circle_center.y;
        const double line_x = point.x - pole.x;
        const double line_y = point.y - pole.y;
        EXPECT_NEAR(0.0, radius_x * line_x + radius_y * line_y, kTolerance);
    }
}

TEST(PointTangentialTest, TangentialPointsAreEmptyForAnInsidePole)
{
    const FloatPoint pole(0, 0);
    const FloatPoint circle_center(10, 0);

    // The pole lies inside the circle, so no tangent line exists.
    EXPECT_TRUE(pole.tangential_points(circle_center, 50).empty());
    EXPECT_FALSE(pole.right_tangential_point(circle_center, 50).has_value());
    EXPECT_FALSE(pole.left_tangential_point(circle_center, 50).has_value());
}

TEST(PointTangentialTest, LeftAndRightTangentialPointsAreOnDifferentSides)
{
    const FloatPoint pole(0, 0);
    const FloatPoint circle_center(200, 0);
    const double radius = 50;

    std::optional<FloatPoint> left = pole.left_tangential_point(circle_center, radius);
    std::optional<FloatPoint> right = pole.right_tangential_point(circle_center, radius);

    ASSERT_TRUE(left.has_value());
    ASSERT_TRUE(right.has_value());
    // The line from the pole to the circle center runs along the x axis, so the
    // left tangential point is above and the right tangential point below it.
    EXPECT_GT(left->y, 0.0);
    EXPECT_LT(right->y, 0.0);
    EXPECT_NEAR(left->x, right->x, kTolerance);
}

TEST(PointTangentialTest, TangentialPointsWorkForAVerticallyDominatingDifference)
{
    // dy > dx, so the implementation turns the situation by 90 degrees.
    const FloatPoint pole(0, 0);
    const FloatPoint circle_center(50, 200);
    const double radius = 40;

    std::vector<FloatPoint> points = pole.tangential_points(circle_center, radius);

    ASSERT_EQ(points.size(), 2u);
    for (const FloatPoint& point : points)
    {
        EXPECT_NEAR(radius, point.distance(circle_center), kTolerance);
    }
    std::optional<FloatPoint> left = pole.left_tangential_point(circle_center, radius);
    std::optional<FloatPoint> right = pole.right_tangential_point(circle_center, radius);
    ASSERT_TRUE(left.has_value());
    ASSERT_TRUE(right.has_value());
    EXPECT_LT(left->x, right->x);
}

TEST(PointTangentialTest, TangentialPointSidesAreMirrored)
{
    // The same situation seen from the other side must not exchange the sides.
    const FloatPoint pole(200, 0);
    const FloatPoint circle_center(0, 0);
    const double radius = 50;

    std::optional<FloatPoint> left = pole.left_tangential_point(circle_center, radius);
    std::optional<FloatPoint> right = pole.right_tangential_point(circle_center, radius);

    ASSERT_TRUE(left.has_value());
    ASSERT_TRUE(right.has_value());
    EXPECT_LT(left->y, 0.0);
    EXPECT_GT(right->y, 0.0);
}

// Java has two opposite sideOfs: Point.sideOf(Line) is the side of the point
// relative to the line, Line.sideOf(Point) is its negation. Both forms must
// agree for every point type, also when called through a Point& (01_MEMORY
// gotcha 43). FloatPoint::side_of(Line) once had the line form's sign and
// Line::side_of(Point&) returned the point form for a RationalPoint.
TEST(PointSideOfTest, PointAndLineFormsAreNegationsForEveryPointType)
{
    const Line line(IntPoint(0, 0), IntPoint(2, 0)); // pointing to +x
    const IntPoint int_above(1, 1);
    const FloatPoint float_above(1.0, 1.0);
    const RationalPoint rational_above(datastructures::BigInt(3), datastructures::BigInt(2),
                                       datastructures::BigInt(2)); // (1.5, 1)
    const std::vector<const Point*> above = {&int_above, &float_above, &rational_above};
    for (const Point* p : above)
    {
        SCOPED_TRACE(p->to_string());
        // a point above a line pointing to +x lies on its left
        EXPECT_EQ(Side::ON_THE_LEFT, p->side_of(line));
        EXPECT_EQ(Side::ON_THE_RIGHT, line.side_of(*p));
    }
    const IntPoint int_below(1, -1);
    const FloatPoint float_below(1.0, -1.0);
    const RationalPoint rational_below(datastructures::BigInt(3), datastructures::BigInt(-2),
                                       datastructures::BigInt(2));
    const std::vector<const Point*> below = {&int_below, &float_below, &rational_below};
    for (const Point* p : below)
    {
        SCOPED_TRACE(p->to_string());
        EXPECT_EQ(Side::ON_THE_RIGHT, p->side_of(line));
        EXPECT_EQ(Side::ON_THE_LEFT, line.side_of(*p));
    }
    // the typed Line overloads agree with the Point& one
    EXPECT_EQ(Side::ON_THE_RIGHT, line.side_of(int_above));
    EXPECT_EQ(Side::ON_THE_RIGHT, line.side_of(float_above));
}

// Java IntPoint.perpendicularProjection is exact: an IntPoint when the foot is
// integral, else a RationalPoint ON the line. The C++ once truncated with int64
// division, so the foot lay beside the line.
TEST(PointProjectionTest, NonIntegralProjectionIsAnExactRationalPointOnTheLine)
{
    const Line line(IntPoint(0, 0), IntPoint(2, 1));
    const std::unique_ptr<Point> foot = IntPoint(1, 0).perpendicular_projection(line);
    ASSERT_NE(nullptr, dynamic_cast<const RationalPoint*>(foot.get()));
    EXPECT_EQ(Side::COLLINEAR, line.side_of(*foot));
    EXPECT_NEAR(0.8, foot->to_float().x, kTolerance);
    EXPECT_NEAR(0.4, foot->to_float().y, kTolerance);
}

TEST(PointProjectionTest, IntegralProjectionIsAnIntPoint)
{
    const Line line(IntPoint(0, 0), IntPoint(2, 1));
    const std::unique_ptr<Point> foot = IntPoint(0, 5).perpendicular_projection(line);
    const auto* int_foot = dynamic_cast<const IntPoint*>(foot.get());
    ASSERT_NE(nullptr, int_foot);
    EXPECT_EQ(IntPoint(2, 1), *int_foot);
}

TEST(PointProjectionTest, BoardSizedCoordinatesDoNotOverflow)
{
    // the int64 products of the old port overflowed here (|v|^2 * x > 2^63)
    const Line line(IntPoint(-2000000000, -1999999999), IntPoint(2000000000, 2000000000));
    const IntPoint point(1500000000, -1500000000);
    const std::unique_ptr<Point> foot = point.perpendicular_projection(line);
    EXPECT_EQ(Side::COLLINEAR, line.side_of(*foot));
    const FloatPoint f = foot->to_float();
    EXPECT_NEAR(0.0, f.x, 1.0);
    EXPECT_NEAR(0.0, f.y, 1.0);
}

TEST(JavaDoubleToIntTest, SaturatesLikeAJavaIntCast)
{
    EXPECT_EQ(java_double_to_int(12.9), 12);
    EXPECT_EQ(java_double_to_int(-12.9), -12);
    EXPECT_EQ(java_double_to_int(2.5e9), 2147483647);
    EXPECT_EQ(java_double_to_int(-2.5e9), -2147483647 - 1);
    EXPECT_EQ(java_double_to_int(INFINITY), 2147483647);
    EXPECT_EQ(java_double_to_int(-INFINITY), -2147483647 - 1);
    EXPECT_EQ(java_double_to_int(NAN), 0);
}

// Java FloatPoint.toString() / toString(Locale, fractionDigits, padding) (T625c oracle, 2.1 jar).
TEST(FloatPointTest, ToStringMatchesJava)
{
    EXPECT_EQ(FloatPoint(1234.56789, -0.5).to_string(), "(1,234.5679 , -0.5)");
    EXPECT_EQ(FloatPoint(0, 0).to_string(), "(0 , 0)");
    EXPECT_EQ(FloatPoint(1234.5, -7).to_string(2, 10), "X   1,234.50   Y       7.00");
}

} // namespace
} // namespace planar
} // namespace geometry
} // namespace freerouting