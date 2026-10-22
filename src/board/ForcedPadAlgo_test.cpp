#include <memory>
#include <vector>

#include "board/CalcFromSide.h"
#include "board/ForcedPadAlgo.h"
#include "board/Layer.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/SearchTreeManager.h"
#include "board/ShapeSearchTree.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "gtest/gtest.h"
#include "rules/BoardRules.h"

namespace freerouting::board {
namespace {

using geometry::planar::IntBox;
using geometry::planar::IntPoint;

std::shared_ptr<RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<RoutingBoard>(IntBox(0, 0, 10000, 10000), layer_structure,
                                          std::move(board_rules), nullptr);
}

// The pad (4900,4900)-(5100,5100) with its centre (5000,5000), offset by 100.
const IntBox kPad(4900, 4900, 5100, 5100);
const IntPoint kCenter(5000, 5000);
constexpr int kOffset = 100;

TEST(ForcedPadAlgoTest, CalcFromSideOnAnEmptyBoardTakesTheFirstSide)
{
    auto board = make_routing_board();
    ForcedPadAlgo algo(board.get());
    const CalcFromSide result = algo.calc_from_side(kPad, kCenter, 0, kOffset, 0);
    EXPECT_EQ(0, result.no);
}

PolylineTrace* insert_foreign_trace(RoutingBoard* p_board, IntPoint p_from, IntPoint p_to)
{
    auto polyline = std::make_shared<geometry::planar::Polyline>(
        geometry::planar::Polyline::from_corners({p_from, p_to}));
    return p_board->insert_trace_without_cleaning(polyline, 0, 5, {2}, 0, FixedState::NOT_FIXED);
}

// Java ForcedPadRouter.calcCheckShapeForFromSide checks the THIN offset shape of
// the segment from the pad centre to its projection on each offset border line.
// The C++ once ended the third line of the check polyline at center + dir (Java:
// offset + dir) and returned the orthogonal bounding octagon of the result. For
// an axis-parallel border line both are the same thin box, but for a diagonal
// one the box covers the whole square spanned by the segment, so an obstacle
// well off the diagonal blocked that side.
TEST(ForcedPadAlgoTest, CalcFromSideChecksTheThinSegmentOfADiagonalSide)
{
    auto board = make_routing_board();
    ForcedPadAlgo algo(board.get());
    // the pad box with 40 unit corner cuts
    const geometry::planar::IntOctagon pad =
        geometry::planar::IntOctagon(4900, 4900, 5100, 5100, 4900 - 5040, 5100 - 4960, 4900 + 4960, 5100 + 5040)
            .normalize();
    ASSERT_EQ(8, pad.border_line_count());
    // the same TileShape::offset that calc_from_side uses
    std::unique_ptr<geometry::planar::TileShape> offset_shape =
        static_cast<const geometry::planar::TileShape&>(pad).offset(kOffset);
    ASSERT_EQ(8, offset_shape->border_line_count());
    // side 0 is the bottom line, side 1 the lower right diagonal (foot ~ (5141, 4860))
    ASSERT_EQ(0, offset_shape->border_line(0).direction().y);
    const geometry::planar::IntVector diagonal = offset_shape->border_line(1).direction();
    ASSERT_EQ(diagonal.x, diagonal.y);

    // block the check segment of side 0 (centre straight down to y = 4800)
    ASSERT_NE(nullptr, insert_foreign_trace(board.get(), IntPoint(4970, 4900), IntPoint(5030, 4900)));
    // inside the square spanned by the side 1 segment, ~85 units off its diagonal
    ASSERT_NE(nullptr, insert_foreign_trace(board.get(), IntPoint(5125, 4990), IntPoint(5135, 4990)));

    const CalcFromSide result = algo.calc_from_side(pad, kCenter, 0, kOffset, 0);
    EXPECT_EQ(1, result.no);
}

// Java ForcedPadRouter.forcedPad inserts the substitute trace piece with board.insertItem, i.e. into
// the item list and the search trees. The C++ only added it to the item list, so later tree searches
// (room completion, overlap checks) never saw the shoved trace (T611f, Issue026).
TEST(ForcedPadAlgoTest, ShovedTracePiecesAreInTheSearchTree)
{
    auto board = make_routing_board();
    ASSERT_NE(insert_foreign_trace(board.get(), IntPoint(5000, 3000), IntPoint(5000, 7000)), nullptr);
    ForcedPadAlgo algo(board.get());
    const CalcFromSide from_side = algo.calc_from_side(kPad, kCenter, 0, kOffset, 0);

    ASSERT_TRUE(algo.forced_pad(kPad, &from_side, 0, {1}, 0, false, {}, 10, 0));

    ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    int foreign_traces = 0;
    for (Item* item : board->get_items())
    {
        auto* trace = dynamic_cast<PolylineTrace*>(item);
        if (trace == nullptr || !trace->contains_net(2))
        {
            continue;
        }
        ++foreign_traces;
        // the trace was shoved around the pad
        EXPECT_GT(trace->corner_count(), 2);
        EXPECT_EQ(static_cast<int>(trace->get_search_tree_entries(*tree).size()), trace->tile_shape_count())
            << "trace " << trace->get_id();
    }
    EXPECT_GE(foreign_traces, 1);
}

} // namespace
} // namespace freerouting::board
