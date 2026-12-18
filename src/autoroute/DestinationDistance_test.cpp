#include <gtest/gtest.h>

#include <vector>

#include "autoroute/DestinationDistance.h"
#include "geometry/planar/IntBox.h"

namespace fr = freerouting;
namespace fp = fr::geometry::planar;

namespace {

// Expected values from the Java 2.1.0 jar: DestinationDistance({(1,2), (2,1)}, {true, true},
// 50, 10) with a single component side box (1000,1000)-(1100,1100).
fr::autoroute::DestinationDistance make_two_layer_distance()
{
    std::vector<fr::autoroute::ExpansionCostFactor> costs = {
        fr::autoroute::ExpansionCostFactor(1, 2), fr::autoroute::ExpansionCostFactor(2, 1)};
    fr::autoroute::DestinationDistance distance(costs, {true, true}, 50, 10);
    distance.join(fp::IntBox(1000, 1000, 1100, 1100), 0);
    return distance;
}

// The solder side box is still Java's IntBox.EMPTY: the deltas to it are huge, so the via
// shortcut through it must not win (it did when an unjoined box counted as distance 0).
TEST(DestinationDistanceTest, UnjoinedBoxesAreFarAwayLikeJavaEmpty)
{
    fr::autoroute::DestinationDistance distance = make_two_layer_distance();
    EXPECT_DOUBLE_EQ(distance.calculate(fp::IntBox(0, 0, 10, 10), 0), 2080.0);
    EXPECT_DOUBLE_EQ(distance.calculate(fp::IntBox(0, 0, 10, 10), 1), 2030.0);
}

TEST(DestinationDistanceTest, InsideTheDestinationBoxIsZero)
{
    fr::autoroute::DestinationDistance distance = make_two_layer_distance();
    EXPECT_DOUBLE_EQ(distance.calculate(fp::IntBox(1050, 1050, 1060, 1060), 0), 0.0);
}

} // namespace
