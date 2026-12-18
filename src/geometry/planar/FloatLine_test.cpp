#include <gtest/gtest.h>

#include "geometry/planar/FloatLine.h"

namespace fp = freerouting::geometry::planar;

namespace {

// Java FloatLine.segmentProjection: the guards are b.scalarProduct(a, seg.a) and
// a.scalarProduct(b, seg.b). A segment that starts before this.a but overlaps the line is
// projected onto [this.a, projection of seg.b]; values checked against the 2.1.0 jar.
TEST(FloatLineTest, SegmentProjectionKeepsThePartOverlappingTheLine)
{
    const fp::FloatLine to_segment(fp::FloatPoint(0, 0), fp::FloatPoint(10, 0));
    const fp::FloatLine from_segment(fp::FloatPoint(-3, 1), fp::FloatPoint(5, 1));
    const std::optional<fp::FloatLine> projection = to_segment.segment_projection(from_segment);
    ASSERT_TRUE(projection.has_value());
    EXPECT_DOUBLE_EQ(projection->a().x, 0.0);
    EXPECT_DOUBLE_EQ(projection->a().y, 0.0);
    EXPECT_DOUBLE_EQ(projection->b().x, 5.0);
    EXPECT_DOUBLE_EQ(projection->b().y, 0.0);
}

TEST(FloatLineTest, SegmentProjectionOfASegmentBeyondTheEndIsEmpty)
{
    const fp::FloatLine to_segment(fp::FloatPoint(0, 0), fp::FloatPoint(10, 0));
    const fp::FloatLine from_segment(fp::FloatPoint(12, 1), fp::FloatPoint(15, 1));
    EXPECT_FALSE(to_segment.segment_projection(from_segment).has_value());
}

} // namespace
