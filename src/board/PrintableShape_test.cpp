// Expected strings: Java 2.1 jar PrintableShape.toString with Locale.ENGLISH (T625c oracle). The
// jar ships no resource bundles, so TextManager returns the keys.

#include "board/PrintableShape.h"

#include <gtest/gtest.h>

namespace freerouting::board {
namespace {

using geometry::planar::FloatPoint;

TEST(PrintableShapeTest, CircleWithCenter)
{
    const PrintableShape::Circle circle(FloatPoint(1.5, 2), 0.1, std::locale::classic());
    EXPECT_EQ(circle.to_string(), "circle: center =(1.5 , 2)radius = 0.1");
}

TEST(PrintableShapeTest, CircleAtTheOriginRoundsTheFloatRadius)
{
    const PrintableShape::Circle circle(FloatPoint(0, 0), 2500.123456, std::locale::classic());
    EXPECT_EQ(circle.to_string(), "circle: radius = 2,500.1235");
}

TEST(PrintableShapeTest, Rectangle)
{
    const PrintableShape::Rectangle rectangle(FloatPoint(0, 0), FloatPoint(10.25, 20), std::locale::classic());
    EXPECT_EQ(rectangle.to_string(), "rectangle: lowerLeft = (0 , 0), upperRight = (10.25 , 20)");
}

TEST(PrintableShapeTest, Polygon)
{
    const PrintableShape::Polygon polygon({FloatPoint(0, 0), FloatPoint(1, 0), FloatPoint(0.5, 1.33333)},
                                          std::locale::classic());
    EXPECT_EQ(polygon.to_string(), "polygon: (0 , 0), (1 , 0), (0.5 , 1.3333)");
}

} // namespace
} // namespace freerouting::board
