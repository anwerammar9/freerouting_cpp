// Tests for ShapeSearchTree90Degree (Java board.searchtree.ShapeSearchTree90Degree, T506b).

#include "board/ShapeSearchTree.h"

#include <gtest/gtest.h>

#include <vector>

#include "geometry/planar/IntBox.h"

namespace freerouting::board {
namespace {

namespace fp = geometry::planar;

using Piece = ShapeSearchTree::CompleteShapePiece;

Piece make_piece(const fp::IntBox& p_shape, const fp::IntBox& p_contained)
{
    Piece piece;
    piece.shape = std::make_unique<fp::IntBox>(p_shape);
    piece.contained_shape = std::make_unique<fp::IntBox>(p_contained);
    return piece;
}

TEST(ShapeSearchTree90DegreeTest, RestrainCutsRoomAtTheFurthestObstacleEdge)
{
    // Contained shape right of the obstacle: the room is cut at the obstacle's right edge.
    std::vector<Piece> result;
    ShapeSearchTree90Degree::restrain_shape_90(
        make_piece(fp::IntBox(0, 0, 100, 100), fp::IntBox(70, 40, 80, 60)), fp::IntBox(40, 40, 60, 60), result);
    ASSERT_EQ(1u, result.size());
    EXPECT_EQ(fp::IntBox(60, 0, 100, 100), result[0].shape->bounding_box());
    EXPECT_EQ(fp::IntBox(70, 40, 80, 60), result[0].contained_shape->bounding_box());
}

TEST(ShapeSearchTree90DegreeTest, RestrainSplitsTheRoomIfTheContainedShapeTouchesTheObstacle)
{
    // Contained shape overlaps the obstacle: the room is divided in two at the obstacle's left edge.
    std::vector<Piece> result;
    ShapeSearchTree90Degree::restrain_shape_90(
        make_piece(fp::IntBox(0, 0, 100, 100), fp::IntBox(30, 45, 50, 55)), fp::IntBox(40, 40, 60, 60), result);
    ASSERT_FALSE(result.empty());
    EXPECT_EQ(fp::IntBox(0, 0, 40, 100), result[0].shape->bounding_box());
    EXPECT_EQ(fp::IntBox(30, 45, 40, 55), result[0].contained_shape->bounding_box());
}

TEST(ShapeSearchTree90DegreeTest, RestrainReturnsNothingForEmptyContainedShape)
{
    std::vector<Piece> result;
    ShapeSearchTree90Degree::restrain_shape_90(
        make_piece(fp::IntBox(0, 0, 100, 100), fp::IntBox::EMPTY), fp::IntBox(40, 40, 60, 60), result);
    EXPECT_TRUE(result.empty());
}

} // namespace
} // namespace freerouting::board
