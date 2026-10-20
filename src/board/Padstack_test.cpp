#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "board/Padstack.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/Direction.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Shape.h"

namespace fp = freerouting::geometry::planar;

namespace {

freerouting::board::Padstack make_single_layer_padstack(const fp::IntBox& p_pad)
{
    std::vector<std::unique_ptr<fp::Shape>> shapes;
    shapes.push_back(std::make_unique<fp::ConvexTileShape>(std::make_unique<fp::IntBox>(p_pad)));
    return freerouting::board::Padstack("pad", 1, std::move(shapes), false, false);
}

// Java Padstack.getTraceExitDirections accepts IntBox and IntOctagon pads. The C++ padstack keeps
// tile shapes in a ConvexTileShape adapter, which has to be looked through (an IntBox is not a
// Shape in the C++ port), otherwise no pin ever gets exit restrictions.
TEST(PadstackTest, WideBoxPadExitsToTheLeftAndRight)
{
    const freerouting::board::Padstack padstack = make_single_layer_padstack(fp::IntBox(-100, -50, 100, 50));
    const auto directions = padstack.get_trace_exit_directions(0, 1.5);
    ASSERT_EQ(directions.size(), 2u);
}

TEST(PadstackTest, AlmostSquarePadExitsInAllFourDirections)
{
    const freerouting::board::Padstack padstack = make_single_layer_padstack(fp::IntBox(-60, -50, 60, 50));
    EXPECT_EQ(padstack.get_trace_exit_directions(0, 1.5).size(), 4u);
}

} // namespace
