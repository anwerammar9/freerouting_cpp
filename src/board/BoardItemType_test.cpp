// Java Item.getBoardItemType(): the semantic category of each board item class, tested in
// Java's instanceof order (a ConductionArea, ViaObstacleArea or ComponentObstacleArea is also an
// ObstacleArea and must not come out as OBSTACLE_AREA).

#include "board/BoardItemType.h"

#include "board/BoardLibrary.h"
#include "board/BoardOutline.h"
#include "board/Component.h"
#include "board/ComponentObstacleArea.h"
#include "board/ComponentOutline.h"
#include "board/ConductionArea.h"
#include "board/Layer.h"
#include "board/ObstacleArea.h"
#include "board/Package.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/Via.h"
#include "board/ViaObstacleArea.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/PolygonShape.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/Shape.h"
#include "rules/BoardRules.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

namespace freerouting::board {
namespace {

using geometry::planar::ConvexTileShape;
using geometry::planar::IntBox;
using geometry::planar::IntPoint;
using geometry::planar::IntVector;
using geometry::planar::Polyline;

std::unique_ptr<RoutingBoard> make_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("L0", true));
    layers.push_back(std::make_shared<Layer>("L1", true));
    LayerStructure layer_structure(layers);
    auto rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_unique<RoutingBoard>(IntBox(-100000, -100000, 100000, 100000), layer_structure,
        std::move(rules));
}

Padstack* add_padstack(RoutingBoard& p_board, const std::string& p_name)
{
    std::vector<std::unique_ptr<geometry::planar::Shape>> shapes(p_board.get_layer_count());
    for (int i = 0; i < p_board.get_layer_count(); ++i)
    {
        shapes[static_cast<size_t>(i)] =
            std::make_unique<ConvexTileShape>(std::make_unique<IntBox>(-100, -100, 100, 100));
    }
    return p_board.library().padstacks().add(p_name, std::move(shapes), false, false);
}

std::shared_ptr<geometry::planar::Area> square(int p_left, int p_bottom)
{
    return std::make_shared<geometry::planar::PolygonArea>(std::vector<IntPoint>{ IntPoint(p_left, p_bottom),
        IntPoint(p_left + 1000, p_bottom), IntPoint(p_left + 1000, p_bottom + 1000), IntPoint(p_left, p_bottom + 1000) });
}

TEST(BoardItemTypeTest, EachItemClassHasItsJavaCategory)
{
    auto board = make_board();
    Padstack* padstack = add_padstack(*board, "pad");

    std::vector<Package::Pin> pins;
    pins.push_back(Package::Pin{ "1", padstack->get_id(), IntVector(0, 0), 0.0 });
    Package* pkg = board->library().packages().add("PKG", std::move(pins));
    Component* component = board->components()->add("U1", IntPoint(1000, 1000), 0.0, true, pkg, pkg, false);
    Pin* pin = board->insert_pin(component->get_id(), 0, { 1 }, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, pin);
    EXPECT_EQ(BoardItemType::PIN, pin->get_board_item_type());

    Via* via = board->insert_via(padstack, IntPoint(3000, 3000), { 1 }, 1, FixedState::NOT_FIXED, true);
    ASSERT_NE(nullptr, via);
    EXPECT_EQ(BoardItemType::VIA, via->get_board_item_type());

    auto polyline = std::make_shared<Polyline>(Polyline::from_corners({ IntPoint(0, 5000), IntPoint(2000, 5000) }));
    Trace* trace = board->insert_trace_without_cleaning(polyline, 0, 50, { 1 }, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, trace);
    EXPECT_EQ(BoardItemType::TRACE, trace->get_board_item_type());

    ConductionArea* conduction = board->insert_conduction_area(square(10000, 0), 0, { 1 }, 1, false, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, conduction);
    EXPECT_EQ(BoardItemType::CONDUCTION_AREA, conduction->get_board_item_type());

    ViaObstacleArea* via_obstacle = board->insert_via_obstacle(square(12000, 0), 0, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, via_obstacle);
    EXPECT_EQ(BoardItemType::VIA_OBSTACLE_AREA, via_obstacle->get_board_item_type());

    ComponentObstacleArea* component_obstacle =
        board->insert_component_obstacle(square(14000, 0), 0, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, component_obstacle);
    EXPECT_EQ(BoardItemType::COMPONENT_OBSTACLE_AREA, component_obstacle->get_board_item_type());

    ObstacleArea* obstacle = board->insert_obstacle(square(16000, 0), 0, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, obstacle);
    EXPECT_EQ(BoardItemType::OBSTACLE_AREA, obstacle->get_board_item_type());

    ComponentOutline* outline = board->insert_component_outline(square(18000, 0), true, IntVector(0, 0), 0.0,
        component->get_id(), false, false, true, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, outline);
    EXPECT_EQ(BoardItemType::COMPONENT_OUTLINE, outline->get_board_item_type());

    std::vector<std::shared_ptr<geometry::planar::PolylineShape>> outline_shapes;
    outline_shapes.push_back(std::make_shared<geometry::planar::PolygonShape>(std::vector<IntPoint>{
        { -50000, -50000 }, { 50000, -50000 }, { 50000, 50000 }, { -50000, 50000 } }));
    BoardOutline* board_outline = board->insert_outline(std::move(outline_shapes), 1);
    ASSERT_NE(nullptr, board_outline);
    EXPECT_EQ(BoardItemType::BOARD_OUTLINE, board_outline->get_board_item_type());
}

} // namespace
} // namespace freerouting::board
