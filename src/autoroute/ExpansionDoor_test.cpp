#include <gtest/gtest.h>

#include <vector>

#include "autoroute/ExpansionRoom.h"
#include "geometry/planar/FloatLine.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/Simplex.h"

namespace fr = freerouting;
namespace fp = fr::geometry::planar;

namespace {

// Java ExpansionDoor.getSectionSegments for a 1-dimensional door: the diagonal corner segment of
// the door shape, shrunk by offset + TRACE_WIDTH_TOLERANCE at both ends.
TEST(ExpansionDoorTest, OneDimensionalDoorSectionIsShrunkAtBothEnds)
{
    fr::autoroute::CompleteFreeSpaceExpansionRoom left(0, 1, fp::IntBox(0, 0, 100, 100));
    fr::autoroute::CompleteFreeSpaceExpansionRoom right(0, 2, fp::IntBox(100, 0, 200, 100));
    fr::autoroute::ExpansionDoor door(&left, &right);
    EXPECT_EQ(door.get_dimension(), 1);

    const std::vector<fp::FloatLine> sections = door.get_section_segments(10);
    ASSERT_EQ(sections.size(), 1u);
    EXPECT_DOUBLE_EQ(sections[0].a().x, 100.0);
    EXPECT_DOUBLE_EQ(sections[0].a().y, 12.0);
    EXPECT_DOUBLE_EQ(sections[0].b().x, 100.0);
    EXPECT_DOUBLE_EQ(sections[0].b().y, 88.0);
    EXPECT_EQ(door.maze_search_element_count(), 1);
}

// A 2-dimensional overlap door between 2 free space rooms is expanded along the diagonal of the
// overlap whose corners lie on the border of both rooms (Java calcDoorLineSegment), not at the
// centre of gravity.
TEST(ExpansionDoorTest, TwoDimensionalFreeSpaceDoorUsesTheRestraintDiagonal)
{
    fr::autoroute::CompleteFreeSpaceExpansionRoom first(0, 1, fp::IntBox(0, 0, 100, 100));
    fr::autoroute::CompleteFreeSpaceExpansionRoom second(0, 2, fp::IntBox(50, 50, 200, 200));
    fr::autoroute::ExpansionDoor door(&first, &second);
    EXPECT_EQ(door.get_dimension(), 2);

    const std::vector<fp::FloatLine> sections = door.get_section_segments(10);
    ASSERT_EQ(sections.size(), 1u);
    const double shrink = 12.0 / std::sqrt(2.0);
    EXPECT_NEAR(sections[0].a().x, 100.0 - shrink, 1e-9);
    EXPECT_NEAR(sections[0].a().y, 50.0 + shrink, 1e-9);
    EXPECT_NEAR(sections[0].b().x, 50.0 + shrink, 1e-9);
    EXPECT_NEAR(sections[0].b().y, 100.0 - shrink, 1e-9);
}

// Java ExpansionDoor.getShape() intersects the exact room shapes: for octagon rooms the door is
// smaller than the intersection of their bounding boxes.
TEST(ExpansionDoorTest, DoorShapeIsTheIntersectionOfTheExactRoomShapes)
{
    // A square with the upper right corner cut off, next to a square on its right.
    const fp::IntOctagon cut_square(0, 0, 100, 100, -100, 100, 0, 150);
    fr::autoroute::CompleteFreeSpaceExpansionRoom left(0, 1, cut_square);
    fr::autoroute::CompleteFreeSpaceExpansionRoom right(0, 2, fp::IntBox(100, 0, 200, 100));
    fr::autoroute::ExpansionDoor door(&left, &right);
    EXPECT_EQ(door.get_dimension(), 1);
    EXPECT_EQ(door.get_shape(), fp::IntBox(100, 0, 100, 50));
}

// The right edge of the first room cuts y == 50 at x == 100 + 1/3. Rounded to (100, 50) the corner lies
// inside the first room and the diagonal was lost; Java tests the exact corner.
TEST(ExpansionDoorTest, RestraintDiagonalUsesTheExactDoorCorners)
{
    const fp::Simplex slanted = fp::Simplex::get_instance(
        {fp::Line(fp::IntPoint(0, 0), fp::IntPoint(100, 0)), fp::Line(fp::IntPoint(100, 0), fp::IntPoint(101, 150)),
         fp::Line(fp::IntPoint(101, 100), fp::IntPoint(0, 100)), fp::Line(fp::IntPoint(0, 100), fp::IntPoint(0, 0))});
    fr::autoroute::CompleteFreeSpaceExpansionRoom first(0, 1, slanted);
    fr::autoroute::CompleteFreeSpaceExpansionRoom second(0, 2, fp::IntBox(50, 50, 200, 200));
    fr::autoroute::ExpansionDoor door(&first, &second);
    ASSERT_EQ(door.get_dimension(), 2);

    const std::vector<fp::FloatLine> sections = door.get_section_segments(10);
    ASSERT_EQ(sections.size(), 1u);
    // both ends lie on the line from (100 1/3, 50) to (50, 100)
    for (const fp::FloatPoint& end : {sections[0].a(), sections[0].b()})
    {
        EXPECT_NEAR((end.x - 50.0) / (50.0 + 1.0 / 3.0) + (end.y - 50.0) / 50.0, 1.0, 1e-9);
    }
    EXPECT_GT(sections[0].a().distance(sections[0].b()), 40.0);
}

} // namespace
