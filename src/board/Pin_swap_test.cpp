// Tests for Pin.rotateApprox / changePlacementSide / getSwappablePins / swap.

#include "board/Pin.h"

#include "board/BoardLibrary.h"
#include "board/Component.h"
#include "board/Layer.h"
#include "board/LogicalPart.h"
#include "board/Package.h"
#include "board/RoutingBoard.h"
#include "geometry/planar/IntBox.h"
#include "rules/BoardRules.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

namespace freerouting::board {

namespace {

std::shared_ptr<RoutingBoard> make_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    LayerStructure ls(layers);
    auto rules = std::make_unique<rules::BoardRules>(ls, 10);
    rules->get_nets().add("n1", 1, false);
    rules->get_nets().add("n2", 1, false);
    rules->get_nets().add("n3", 1, false);
    return std::make_shared<RoutingBoard>(geometry::planar::IntBox(0, 0, 100000, 100000), ls, std::move(rules), nullptr);
}

} // namespace

TEST(PinSwapTest, SwappablePinsAndSwap)
{
    auto board = make_board();
    std::vector<Package::Pin> pins;
    for (int i = 0; i < 3; i++)
    {
        pins.push_back(Package::Pin{ std::to_string(i + 1), 0, geometry::planar::IntVector(i * 100, 0), 0.0 });
    }
    Package* pkg = board->library().packages().add("P", std::move(pins));
    Component* comp = board->components()->add("U1", geometry::planar::IntPoint(0, 0), 0.0, true, pkg, pkg, false);
    std::vector<LogicalPart::PartPin> pp(3);
    for (int i = 0; i < 3; i++)
    {
        pp[i].pin_index = i;
        pp[i].gate_name = "G";
        pp[i].gate_pin_swap_code = i < 2 ? 1 : 2;
    }
    LogicalPart part("L", 1, pp);
    comp->set_logical_part(&part);

    Pin* p0 = new Pin(comp->get_id(), 0, { 1 }, 1, board->generate_item_id(), FixedState::NOT_FIXED, board.get());
    Pin* p1 = new Pin(comp->get_id(), 1, { 2 }, 1, board->generate_item_id(), FixedState::NOT_FIXED, board.get());
    Pin* p2 = new Pin(comp->get_id(), 2, { 3 }, 1, board->generate_item_id(), FixedState::NOT_FIXED, board.get());
    board->add_item(std::unique_ptr<Pin>(p0));
    board->add_item(std::unique_ptr<Pin>(p1));
    board->add_item(std::unique_ptr<Pin>(p2));

    auto sw = p0->get_swappable_pins();
    ASSERT_EQ(sw.size(), 1u);
    EXPECT_EQ(sw[0], p1);
    EXPECT_TRUE(p2->get_swappable_pins().empty());

    EXPECT_TRUE(p0->swap(p1));
    EXPECT_EQ(p0->get_net_no(0), 2);
    EXPECT_EQ(p1->get_net_no(0), 1);

    p0->get_center();
    p0->rotate_approx(90.0, geometry::planar::FloatPoint(0, 0));
    EXPECT_FALSE(p0->center_is_set());
    p0->get_center();
    p0->change_placement_side(geometry::planar::IntPoint(0, 0));
    EXPECT_FALSE(p0->center_is_set());
}

} // namespace freerouting::board
