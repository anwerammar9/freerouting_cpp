#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "board/Padstack.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/Direction.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/PolygonShape.h"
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

// A pad shape that counts its destruction (T618b ownership test).
class CountingPolygonShape : public fp::PolygonShape
{
public:
    CountingPolygonShape(int p_half_width, int& p_destroyed)
        : fp::PolygonShape(std::vector<fp::IntPoint>{{-p_half_width, -p_half_width}, {p_half_width, -p_half_width},
                                                     {p_half_width, p_half_width}, {-p_half_width, p_half_width}})
        , destroyed_(p_destroyed)
    {
    }
    ~CountingPolygonShape() override { ++destroyed_; }

private:
    int& destroyed_;
};

// T618b: add_shape used to store a raw pointer nobody owned; the padstack owns the shape now, frees a replaced
// one and the rest with itself.
TEST(PadstackTest, AddShapeOwnsTheShape)
{
    int destroyed = 0;
    {
        freerouting::board::Padstack padstack("pad");
        auto first = std::make_unique<CountingPolygonShape>(100, destroyed);
        const fp::Shape* first_shape = first.get();
        padstack.add_shape(1, std::move(first));
        EXPECT_EQ(padstack.get_shape(1), first_shape);
        EXPECT_EQ(padstack.get_shape(0), nullptr);
        EXPECT_EQ(padstack.board_layer_count(), 2);

        auto second = std::make_unique<CountingPolygonShape>(50, destroyed);
        const fp::Shape* second_shape = second.get();
        padstack.add_shape(1, std::move(second));
        EXPECT_EQ(destroyed, 1); // the replaced shape
        EXPECT_EQ(padstack.get_shape(1), second_shape);
        padstack.add_shape(0, std::make_unique<CountingPolygonShape>(70, destroyed));
        EXPECT_EQ(destroyed, 1);
    }
    EXPECT_EQ(destroyed, 3);
}

} // namespace
