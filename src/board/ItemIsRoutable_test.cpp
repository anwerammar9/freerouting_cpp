// Tests for Java Item.isRoutable() / Trace.isRoutable() / Via.isRoutable() and
// for the padstack of a copied Pin (Java Pin.getPadstack() resolves it from the
// component package on every call, the C++ DrillItem caches it).

#include "board/BoardLibrary.h"
#include "board/ConductionArea.h"
#include "board/Component.h"
#include "board/Layer.h"
#include "board/ObstacleArea.h"
#include "board/Package.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/Via.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/IntBox.h"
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

/** A through padstack with a 200 x 200 square on both layers. */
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

/** Inserts a one-pin component at p_location and returns its pin. */
Pin* insert_pin(RoutingBoard& p_board, Padstack* p_padstack, const IntPoint& p_location)
{
    std::vector<Package::Pin> pins;
    pins.push_back(Package::Pin{ "1", p_padstack->get_id(), IntVector(0, 0), 0.0 });
    Package* pkg = p_board.library().packages().add("PKG", std::move(pins));
    Component* component = p_board.components()->add("U1", p_location, 0.0, true, pkg, pkg, false);
    return p_board.insert_pin(component->get_id(), 0, { 1 }, 1, FixedState::NOT_FIXED);
}

Trace* insert_trace(RoutingBoard& p_board, const IntPoint& p_from, const IntPoint& p_to,
    const std::vector<int>& p_net_nos, FixedState p_fixed_state)
{
    auto polyline = std::make_shared<Polyline>(Polyline::from_corners({ p_from, p_to }));
    return p_board.insert_trace_without_cleaning(polyline, 0, 50, p_net_nos, 1, p_fixed_state);
}

// Java Item.isRoutable() returns false in the base class; only Trace and Via
// override it. A pin is therefore never routable, and the maze search must not
// build an ObstacleExpansionRoom for it.
TEST(ItemIsRoutableTest, APinIsNotRoutable)
{
    auto board = make_board();
    Pin* pin = insert_pin(*board, add_padstack(*board, "smd"), IntPoint(1000, 1000));
    ASSERT_NE(nullptr, pin);
    EXPECT_FALSE(pin->is_routable());
}

TEST(ItemIsRoutableTest, AnObstacleAreaIsNotRoutable)
{
    auto board = make_board();
    std::shared_ptr<geometry::planar::Area> area = std::make_shared<geometry::planar::PolygonArea>(
        std::vector<IntPoint>{ IntPoint(0, 0), IntPoint(1000, 0), IntPoint(1000, 1000), IntPoint(0, 1000) });
    ObstacleArea* obstacle = board->insert_obstacle(area, 0, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, obstacle);
    EXPECT_FALSE(obstacle->is_routable());
}

// Java Trace.isRoutable(): !isUserFixed() && netCount() > 0.
TEST(ItemIsRoutableTest, ATraceIsRoutableUnlessUserFixedOrNetless)
{
    auto board = make_board();
    Trace* free_trace = insert_trace(*board, IntPoint(0, 0), IntPoint(1000, 0), { 1 }, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, free_trace);
    EXPECT_TRUE(free_trace->is_routable());

    Trace* user_fixed = insert_trace(*board, IntPoint(0, 2000), IntPoint(1000, 2000), { 1 },
        FixedState::USER_FIXED);
    ASSERT_NE(nullptr, user_fixed);
    EXPECT_FALSE(user_fixed->is_routable());

    // Java isUserFixed() is fixedState.ordinal() >= USER_FIXED, so a system
    // fixed trace is not routable either.
    Trace* system_fixed = insert_trace(*board, IntPoint(0, 4000), IntPoint(1000, 4000), { 1 },
        FixedState::SYSTEM_FIXED);
    ASSERT_NE(nullptr, system_fixed);
    EXPECT_FALSE(system_fixed->is_routable());

    Trace* netless = insert_trace(*board, IntPoint(0, 6000), IntPoint(1000, 6000), {}, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, netless);
    EXPECT_FALSE(netless->is_routable());
}

// Java Via.isRoutable(): !isUserFixed() && netCount() > 0.
TEST(ItemIsRoutableTest, AViaIsRoutableUnlessUserFixedOrNetless)
{
    auto board = make_board();
    Padstack* padstack = add_padstack(*board, "via");
    Via* free_via = board->insert_via(padstack, IntPoint(3000, 3000), { 1 }, 1, FixedState::NOT_FIXED, true);
    ASSERT_NE(nullptr, free_via);
    EXPECT_TRUE(free_via->is_routable());

    Via* fixed_via = board->insert_via(padstack, IntPoint(5000, 5000), { 1 }, 1, FixedState::USER_FIXED, true);
    ASSERT_NE(nullptr, fixed_via);
    EXPECT_FALSE(fixed_via->is_routable());

    Via* netless_via = board->insert_via(padstack, IntPoint(7000, 7000), {}, 1, FixedState::NOT_FIXED, true);
    ASSERT_NE(nullptr, netless_via);
    EXPECT_FALSE(netless_via->is_routable());
}

// Java Pin.copy() does not pass a padstack either, because Pin.getPadstack()
// looks it up in the component package. A copied C++ pin must resolve it in its
// constructor, or its tree shapes stay empty and no search tree sees the pin.
TEST(ItemIsRoutableTest, ACopiedPinKeepsItsPadstack)
{
    auto board = make_board();
    Padstack* padstack = add_padstack(*board, "smd");
    Pin* pin = insert_pin(*board, padstack, IntPoint(1000, 1000));
    ASSERT_NE(nullptr, pin);
    ASSERT_EQ(padstack, pin->get_padstack());

    std::unique_ptr<Item> copied = pin->copy(pin->get_id());
    ASSERT_NE(nullptr, copied);
    auto* copied_pin = dynamic_cast<Pin*>(copied.get());
    ASSERT_NE(nullptr, copied_pin);
    EXPECT_EQ(padstack, copied_pin->get_padstack());
    EXPECT_EQ(pin->tile_shape_count(), copied_pin->tile_shape_count());
}

TEST(ItemIsRoutableTest, ADeepCopiedBoardKeepsThePinTreeShapes)
{
    auto board = make_board();
    Pin* pin = insert_pin(*board, add_padstack(*board, "smd"), IntPoint(1000, 1000));
    ASSERT_NE(nullptr, pin);

    std::unique_ptr<RoutingBoard> copy = board->deep_copy();
    ASSERT_NE(nullptr, copy);
    Pin* copied_pin = nullptr;
    for (Item* item : copy->get_items())
    {
        if (auto* candidate = dynamic_cast<Pin*>(item))
        {
            copied_pin = candidate;
            break;
        }
    }
    ASSERT_NE(nullptr, copied_pin);
    ASSERT_NE(nullptr, copied_pin->get_padstack());
    ASSERT_EQ(pin->tile_shape_count(), copied_pin->tile_shape_count());
    const geometry::planar::TileShape* tree_shape =
        copied_pin->get_tree_shape(*copy->search_tree_manager().get_default_tree(), 0);
    ASSERT_NE(nullptr, tree_shape);
    EXPECT_FALSE(tree_shape->is_empty());
}

// item_cast<T> and as_board_item (C++ only) give the dynamic_cast result for each item class.
template <class T>
void expect_item_cast_matches_dynamic_cast(Item* p_item)
{
    EXPECT_EQ(dynamic_cast<T*>(p_item), item_cast<T>(p_item));
    const Item* const_item = p_item;
    EXPECT_EQ(dynamic_cast<const T*>(const_item), item_cast<T>(const_item));
    datastructures::ShapeTree::Storable* storable = p_item;
    EXPECT_EQ(dynamic_cast<T*>(storable), item_cast<T>(storable));
}

void expect_item_casts_match_dynamic_cast(Item* p_item)
{
    expect_item_cast_matches_dynamic_cast<Trace>(p_item);
    expect_item_cast_matches_dynamic_cast<PolylineTrace>(p_item);
    expect_item_cast_matches_dynamic_cast<DrillItem>(p_item);
    expect_item_cast_matches_dynamic_cast<Via>(p_item);
    expect_item_cast_matches_dynamic_cast<Pin>(p_item);
    expect_item_cast_matches_dynamic_cast<ConductionArea>(p_item);
    datastructures::ShapeTree::Storable* storable = p_item;
    EXPECT_EQ(p_item, as_board_item(storable));
}

TEST(ItemCastTest, ItemCastMatchesDynamicCast)
{
    auto board = make_board();
    Padstack* padstack = add_padstack(*board, "via");
    Via* via = board->insert_via(padstack, IntPoint(3000, 3000), { 1 }, 1, FixedState::NOT_FIXED, true);
    Pin* pin = insert_pin(*board, add_padstack(*board, "smd"), IntPoint(1000, 1000));
    Trace* trace = insert_trace(*board, IntPoint(5000, 5000), IntPoint(8000, 5000), { 1 }, FixedState::NOT_FIXED);
    std::shared_ptr<geometry::planar::Area> area = std::make_shared<geometry::planar::PolygonArea>(
        std::vector<IntPoint>{ IntPoint(0, 0), IntPoint(1000, 0), IntPoint(1000, 1000), IntPoint(0, 1000) });
    ObstacleArea* obstacle = board->insert_obstacle(area, 0, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, via);
    ASSERT_NE(nullptr, pin);
    ASSERT_NE(nullptr, trace);
    ASSERT_NE(nullptr, obstacle);

    EXPECT_EQ(via, item_cast<Via>(static_cast<Item*>(via)));
    EXPECT_EQ(pin, item_cast<Pin>(static_cast<Item*>(pin)));
    EXPECT_NE(nullptr, item_cast<PolylineTrace>(static_cast<Item*>(trace)));
    EXPECT_EQ(nullptr, item_cast<Trace>(static_cast<Item*>(obstacle)));
    for (Item* item : std::vector<Item*>{ via, pin, trace, obstacle })
    {
        expect_item_casts_match_dynamic_cast(item);
    }
    EXPECT_EQ(nullptr, item_cast<Via>(static_cast<Item*>(nullptr)));
    EXPECT_EQ(nullptr, as_board_item(static_cast<datastructures::ShapeTree::Storable*>(nullptr)));
}

} // namespace
} // namespace freerouting::board
