/**
 * @file IntOctagon_test.cpp
 * @brief Unit tests for IntOctagon::nearest_border_projections
 */

#include "geometry/planar/IntOctagon.h"

#include <gtest/gtest.h>

#include <cmath>

namespace freerouting::geometry::planar {

TEST(IntOctagonTest, NearestBorderProjectionsSquare)
{
    // square box (0,0)-(100,100) expressed as octagon
    const IntOctagon oct(0, 0, 100, 100, -100, 100, 0, 200);
    const std::vector<IntPoint> projections =
        oct.nearest_border_projections(IntPoint(50, 50), 2);
    ASSERT_EQ(projections.size(), 2u);
    const FloatPoint center(50.0, 50.0);
    EXPECT_NEAR(center.distance_square(projections[0].to_float()), 2500.0, 1e-6);
    EXPECT_NEAR(center.distance_square(projections[1].to_float()), 2500.0, 1e-6);
}

TEST(IntOctagonTest, NearestBorderProjectionsCorner)
{
    const IntOctagon oct(0, 0, 100, 100, -100, 100, 0, 200);
    const std::vector<IntPoint> projections =
        oct.nearest_border_projections(IntPoint(5, 5), 2);
    ASSERT_EQ(projections.size(), 2u);
    const bool p0_is_left = (projections[0] == IntPoint(0, 5));
    const bool p0_is_down = (projections[0] == IntPoint(5, 0));
    const bool p1_is_down = (projections[1] == IntPoint(5, 0));
    const bool p1_is_left = (projections[1] == IntPoint(0, 5));
    EXPECT_TRUE((p0_is_left && p1_is_down) || (p0_is_down && p1_is_left));
}

TEST(IntOctagonTest, NearestBorderProjectionsChamferedOctagon)
{
    // octagon chamfered along the 45-degree borders so the diagonal
    // directions are strictly nearer than the flat sides
    const IntOctagon oct(0, 0, 100, 100, -30, 30, 70, 130);
    const std::vector<IntPoint> projections =
        oct.nearest_border_projections(IntPoint(50, 50), 2);
    ASSERT_EQ(projections.size(), 2u);
    EXPECT_EQ(projections[0], IntPoint(65, 65));
    EXPECT_EQ(projections[1], IntPoint(35, 65));
}

TEST(IntOctagonTest, NearestBorderProjectionsOutside)
{
    const IntOctagon oct(0, 0, 100, 100, -100, 100, 0, 100);
    EXPECT_TRUE(oct.nearest_border_projections(IntPoint(500, 500), 2).empty());
}

TEST(IntOctagonTest, NearestBorderProjectionsMaxPointsZeroOrNegative)
{
    const IntOctagon oct(0, 0, 100, 100, -100, 100, 0, 100);
    EXPECT_TRUE(oct.nearest_border_projections(IntPoint(50, 50), 0).empty());
    EXPECT_TRUE(oct.nearest_border_projections(IntPoint(50, 50), -1).empty());
}

TEST(IntOctagonTest, CutoutFromOctagonUsesJavaEmptinessForSwitches)
{
    // Issue143 net 1 drill page (T611f): the piece right of x=1060440 minus the
    // tree shape of a pad. The cut leaves degenerate (segment) octagons next to
    // the 2-dimensional pieces; Java only treats IntOctagon.EMPTY as empty, so
    // the "vertical lower left divide line" switch is not taken and the free
    // space stays split into a triangle and a rectangle. With the C++
    // is_empty() (every degenerate octagon) the switch fired and merged both
    // into one pentagon, which moved the drill location of the page.
    const IntOctagon divide(1060440, 2793672, 1063001, 3111639, -2051199, -1730671, 3854112, 4172079);
    const IntOctagon hole(1058180, 3105882, 1063001, 3143006, -2083853, -2042881, 4168883, 4206007);

    const std::vector<IntOctagon> pieces = hole.cutout_from(divide);

    ASSERT_EQ(pieces.size(), 8u);
    std::vector<IntOctagon> area_pieces;
    for (const IntOctagon& piece : pieces)
    {
        if (piece.dimension() == 2)
        {
            area_pieces.push_back(piece);
        }
    }
    ASSERT_EQ(area_pieces.size(), 2u);
    // Java result[1]: the triangle below the diagonal of the pad
    EXPECT_EQ(pieces[1].bounding_box(), IntBox(1060440, 3105882, 1063001, 3108443));
    EXPECT_EQ(pieces[1].dimension(), 2);
    // Java result[2]: the rectangle below the pad
    EXPECT_EQ(pieces[2].bounding_box(), IntBox(1060440, 2793672, 1063001, 3105882));
    EXPECT_EQ(pieces[2].dimension(), 2);
}

TEST(IntOctagonTest, EmptyIsTheNeutralElementOfUnion)
{
    // Java IntOctagon.EMPTY spans the inverted critical range. ShapeSearchTree45Degree.completeShape
    // starts its pruning bounding shape as EMPTY and unions the rooms into it (T611f).
    const IntOctagon room(1318041, -928299, 1528751, -905245, -2246340, 2434000, 389742, 623506);
    EXPECT_EQ(IntOctagon::EMPTY.union_with(room), room);
    EXPECT_EQ(room.union_with(IntOctagon::EMPTY), room);
    EXPECT_EQ(IntOctagon::EMPTY.dimension(), -1);
    EXPECT_TRUE(IntOctagon::EMPTY.is_empty());
}

TEST(IntOctagonTest, JavaEmptinessAndDimensionOfDegenerateOctagons)
{
    EXPECT_TRUE(java_is_empty(IntOctagon::EMPTY));
    EXPECT_EQ(java_dimension(IntOctagon::EMPTY), -1);
    const IntOctagon segment = IntBox(0, 5, 10, 5).to_IntOctagon();
    EXPECT_FALSE(java_is_empty(segment));
    EXPECT_EQ(java_dimension(segment), 1);
    const IntOctagon point = IntBox(3, 4, 3, 4).to_IntOctagon();
    EXPECT_EQ(java_dimension(point), 0);
    EXPECT_EQ(java_dimension(IntBox(0, 0, 10, 10).to_IntOctagon()), 2);
    // The intersection of disjoint octagons normalizes to EMPTY (T611f: the 45 degree neighbour
    // calculation created doors for such intersections, Issue034).
    EXPECT_EQ(java_dimension(IntBox(0, 0, 10, 10).to_IntOctagon().intersection(IntBox(20, 20, 30, 30).to_IntOctagon())), -1);
}

TEST(IntOctagonTest, JavaEmptinessOfATileShape)
{
    // Java TileShape.isEmpty(): an octagon only as EMPTY, other shapes by their own isEmpty().
    const IntOctagon line = IntBox(0, 0, 100, 0).to_IntOctagon();
    ASSERT_FALSE(line.is_empty()); // T611e: the member now has Java semantics (only EMPTY is empty)
    EXPECT_FALSE(java_is_empty(static_cast<const TileShape&>(line)));
    EXPECT_TRUE(java_is_empty(static_cast<const TileShape&>(IntOctagon::EMPTY)));
    EXPECT_FALSE(java_is_empty(static_cast<const TileShape&>(IntBox(0, 0, 100, 0))));
    EXPECT_TRUE(java_is_empty(static_cast<const TileShape&>(IntBox(0, 0, -1, 0))));
}

} // namespace freerouting::geometry::planar
