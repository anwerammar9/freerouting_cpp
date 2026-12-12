#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "board/Layer.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/SearchTreeManager.h"
#include "board/Via.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/Vector.h"
#include "rules/BoardRules.h"

namespace freerouting::board {
namespace {

namespace fp = geometry::planar;

std::shared_ptr<RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<RoutingBoard>(fp::IntBox(0, 0, 10000, 10000), layer_structure,
                                          std::move(board_rules), nullptr);
}

/** A through via padstack with a 100 x 100 box pad on both layers (leaked like the board's). */
Padstack* make_via_padstack()
{
    std::vector<std::unique_ptr<fp::Shape>> shapes;
    for (int layer = 0; layer < 2; ++layer)
    {
        shapes.push_back(std::make_unique<fp::ConvexTileShape>(std::make_unique<fp::IntBox>(-50, -50, 50, 50)));
    }
    return new Padstack("via", 1, std::move(shapes), true, false);
}

Via* insert_via(RoutingBoard* p_board, const fp::IntPoint& p_center)
{
    auto* via = new Via(make_via_padstack(), p_center, {1}, 1, p_board->generate_item_id(), 0,
                        FixedState::NOT_FIXED, true, p_board);
    p_board->get_search_tree_manager()->insert(via);
    p_board->add_item(std::unique_ptr<Via>(via));
    return via;
}

// Java DrillItem.boundingBox() is computed from the shapes, so it follows the via when it moves.
TEST(DrillItemTest, BoundingBoxFollowsTheCenter)
{
    auto board = make_routing_board();
    Via* via = insert_via(board.get(), fp::IntPoint(1000, 1000));
    EXPECT_EQ(via->get_bounding_box(), fp::IntBox(950, 950, 1050, 1050));
    via->move_by(fp::IntVector(300, 0));
    EXPECT_EQ(via->get_center(), fp::IntPoint(1300, 1000));
    EXPECT_EQ(via->get_bounding_box(), fp::IntBox(1250, 950, 1350, 1050));
}

// Java DrillItem.moveBy inserts a trace from the old to the new center on every layer where a
// trace was connected, so the connection survives the move.
TEST(DrillItemTest, MoveByReconnectsTheContactTrace)
{
    auto board = make_routing_board();
    Via* via = insert_via(board.get(), fp::IntPoint(1000, 1000));
    auto polyline = std::make_shared<fp::Polyline>(
        fp::Polyline::from_corners({fp::IntPoint(1000, 1000), fp::IntPoint(3000, 1000)}));
    board->insert_trace_without_cleaning(polyline, 0, 20, {1}, 1, FixedState::NOT_FIXED);
    ASSERT_EQ(via->get_normal_contacts().size(), 1u);

    via->move_by(fp::IntVector(500, 0));
    bool new_center_has_trace = false;
    for (Item* contact : via->get_normal_contacts())
    {
        new_center_has_trace = new_center_has_trace || dynamic_cast<PolylineTrace*>(contact) != nullptr;
    }
    EXPECT_TRUE(new_center_has_trace);
}

// Java Pin.toString(): "pin #<pinIndex> of component #<componentId>"; the fanout uses it as the
// start pin name when the component has no name.
TEST(PinTest, ToStringMatchesJava)
{
    auto board = make_routing_board();
    Pin pin(7, 3, {1}, 1, board->generate_item_id(), FixedState::NOT_FIXED, board.get());
    EXPECT_EQ(pin.to_string(), "pin #3 of component #7");
}

// Java Item.toString() (no override in Via/Trace/areas): the lower-case simple class name, plus
// " of component #<n>" for a component item. The autoroute failure details print it.
TEST(ItemTest, ToStringMatchesJava)
{
    auto board = make_routing_board();
    Via* via = insert_via(board.get(), fp::IntPoint(1000, 1000));
    EXPECT_EQ(via->simple_class_name(), "Via");
    EXPECT_EQ(via->to_string(), "via");
    Via component_via(make_via_padstack(), fp::IntPoint(3000, 3000), {1}, 1, board->generate_item_id(), 4,
                      FixedState::NOT_FIXED, true, board.get());
    EXPECT_EQ(component_via.to_string(), "via of component #4");
    auto polyline = std::make_shared<fp::Polyline>(
        fp::Polyline::from_corners({fp::IntPoint(1000, 2000), fp::IntPoint(2000, 2000)}));
    PolylineTrace* trace =
        board->insert_trace_without_cleaning(polyline, 0, 50, {1}, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, trace);
    EXPECT_EQ(trace->simple_class_name(), "PolylineTrace");
    EXPECT_EQ(trace->to_string(), "polylinetrace");
    Pin pin(7, 3, {1}, 1, board->generate_item_id(), FixedState::NOT_FIXED, board.get());
    EXPECT_EQ(pin.simple_class_name(), "Pin");
}

} // namespace
} // namespace freerouting::board
