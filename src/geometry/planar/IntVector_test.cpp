/**
 * @file IntVector_test.cpp
 * @brief Unit tests for Vector::get_instance and IntVector::change_length_approx
 */

#include "geometry/planar/Vector.h"

#include <gtest/gtest.h>

namespace freerouting::geometry::planar {

TEST(IntVectorTest, GetInstanceCreatesIntVector)
{
    auto vec = Vector::get_instance(3, -4);
    ASSERT_NE(vec, nullptr);
    const auto* int_vec = dynamic_cast<const IntVector*>(vec.get());
    ASSERT_NE(int_vec, nullptr);
    EXPECT_EQ(int_vec->x, 3);
    EXPECT_EQ(int_vec->y, -4);
}

TEST(IntVectorTest, ChangeLengthApprox)
{
    const IntVector v(3, 4);
    const IntVector scaled = v.change_length_approx(10.0);
    EXPECT_EQ(scaled.x, 6);
    EXPECT_EQ(scaled.y, 8);
}

TEST(IntVectorTest, ChangeLengthApproxZeroVector)
{
    const IntVector scaled = IntVector::ZERO.change_length_approx(10.0);
    EXPECT_EQ(scaled.x, 0);
    EXPECT_EQ(scaled.y, 0);
}

TEST(IntVectorTest, ChangeLengthApproxRounds)
{
    const IntVector v(1, 0);
    EXPECT_EQ(v.change_length_approx(0.4).x, 0);
    EXPECT_EQ(v.change_length_approx(0.6).x, 1);
}

// T618 (UBSan, Issue208): Java computes isX = det1 * delta2.x - det2 * delta1.x with BigInteger. Both lines pass
// through (1000, 2000) but are given by points 2^26 steps away, so isX is about 7e20 and overflowed int64; the
// exact quotient is still the integer point.
TEST(LineIntersectionTest, ExactWhenTheProductsOverflowInt64)
{
    constexpr int64_t k = int64_t{1} << 26;
    const IntPoint p(1000, 2000);
    const Line first(IntPoint(p.x - 3 * k, p.y - 7 * k), IntPoint(p.x + 3 * k, p.y + 7 * k));
    const Line second(IntPoint(p.x - 5 * k, p.y + 2 * k), IntPoint(p.x + 5 * k, p.y - 2 * k));

    const std::unique_ptr<Point> result = first.intersection(second);
    const auto* int_result = dynamic_cast<const IntPoint*>(result.get());
    ASSERT_NE(int_result, nullptr) << "exact intersection fell back to the approximation";
    EXPECT_EQ(int_result->x, 1000);
    EXPECT_EQ(int_result->y, 2000);
    const std::unique_ptr<Point> reverse = second.intersection(first);
    const auto* int_reverse = dynamic_cast<const IntPoint*>(reverse.get());
    ASSERT_NE(int_reverse, nullptr);
    EXPECT_EQ(*int_reverse, *int_result);
}

} // namespace freerouting::geometry::planar