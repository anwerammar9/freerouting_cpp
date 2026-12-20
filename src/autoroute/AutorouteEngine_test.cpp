#include <gtest/gtest.h>

#include <memory>
#include <set>
#include <vector>

#include "autoroute/AutorouteEngine.h"
#include "autoroute/ExpansionRoom.h"
#include "autoroute/ItemAutorouteInfo.h"
#include "board/FixedState.h"
#include "board/Layer.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/ShapeSearchTree.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/Simplex.h"
#include "geometry/planar/TileShape.h"
#include "rules/BoardRules.h"

namespace fr = freerouting;
namespace fp = fr::geometry::planar;

namespace {

std::shared_ptr<fr::board::RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<fr::board::Layer>> layers;
    layers.push_back(std::make_shared<fr::board::Layer>("Top", true));
    layers.push_back(std::make_shared<fr::board::Layer>("Bottom", true));
    fr::board::LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<fr::rules::BoardRules>(layer_structure, 10);
    // These fixtures exercise the engine bookkeeping on the generic search tree; the Java
    // 45 degree tree (ShapeSearchTree45Degree, T506a) has its own tests.
    board_rules->set_trace_angle_restriction(fr::rules::AngleRestriction::NONE);
    return std::make_shared<fr::board::RoutingBoard>(fp::IntBox(0, 0, 10000, 10000), layer_structure,
        std::move(board_rules), nullptr);
}

fr::board::PolylineTrace* insert_trace(fr::board::RoutingBoard* p_board,
    const std::vector<fp::IntPoint>& p_corners, const std::vector<int>& p_nets,
    fr::board::ShapeSearchTree* p_tree = nullptr)
{
    auto polyline = std::make_shared<fp::Polyline>(fp::Polyline::from_corners(p_corners));
    fr::board::PolylineTrace* trace = p_board->insert_trace_without_cleaning(polyline, 0, 50, p_nets, 1,
        fr::board::FixedState::NOT_FIXED);
    // The board inserts the trace into all its search trees, including the
    // autoroute tree of the engine (Java SearchTreeManager.insert).
    (void)p_tree;
    return trace;
}

/**
 * ExpansionDoor::other_room() must be called with an ExpansionRoom pointer, as
 * in Java: the CompleteExpansionRoom overload returns nullptr for a door to an
 * incomplete room.
 */
fr::autoroute::ExpansionRoom* other_room(fr::autoroute::ExpansionDoor* p_door, fr::autoroute::ExpansionRoom* p_room)
{
    return p_door->other_room(p_room);
}

/** Completes a single room on layer 0 through the engine room database. */
fr::autoroute::CompleteFreeSpaceExpansionRoom* complete_room(fr::autoroute::AutorouteEngine& p_engine,
    const fp::IntBox& p_shape)
{
    fr::autoroute::IncompleteFreeSpaceExpansionRoom incomplete(nullptr, 0, p_shape);
    std::vector<fr::autoroute::CompleteFreeSpaceExpansionRoom*> rooms =
        p_engine.complete_expansion_room(&incomplete);
    if (rooms.size() != 1u)
    {
        return nullptr;
    }
    return rooms[0];
}

} // namespace

// ==========================================================================
// AutorouteEngine.getFirstIncompleteExpansionRoom
// ==========================================================================

TEST(AutorouteEngineTest, FirstIncompleteExpansionRoomIsNullWhenDatabaseIsEmpty)
{
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);

    EXPECT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);

    std::vector<fp::Line> half_plane{fp::Line(fp::IntPoint(100, 0), fp::IntPoint(100, 100))};
    fr::autoroute::IncompleteFreeSpaceExpansionRoom* added =
        engine.add_incomplete_expansion_room(fp::Simplex::get_instance(half_plane), 0,
            fp::IntBox(0, 0, 10, 10).to_Simplex());
    ASSERT_NE(added, nullptr);
    EXPECT_EQ(engine.get_first_incomplete_expansion_room(), added);

    engine.clear();
    EXPECT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);
}

// ==========================================================================
// AutorouteEngine.removeCompleteExpansionRoom
// ==========================================================================

TEST(AutorouteEngineTest, RemoveCompleteExpansionRoomCreatesIncompleteNeighbourRoom)
{
    // Java AutorouteEngine.removeCompleteExpansionRoom(): a neighbour room
    // touching the removed room along a 1-dimensional door gets a new
    // incomplete expansion room behind its border line, so the free space of
    // the removed room stays reachable.
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);
    engine.set_net_no(1);
    fr::board::ShapeSearchTree* tree = engine.get_autoroute_search_tree();
    ASSERT_NE(tree, nullptr);
    ASSERT_EQ(tree->size(), 0);

    fr::autoroute::CompleteFreeSpaceExpansionRoom* room = complete_room(engine, fp::IntBox(1000, 1000, 2000, 2000));
    ASSERT_NE(room, nullptr);
    // The shape is needed after the removal, because the room object itself is
    // owned (and destroyed) by the engine.
    const fp::Simplex removed_room_shape = room->get_shape_tile().to_Simplex();
    ASSERT_EQ(tree->size(), 1);
    ASSERT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);

    // A neighbour room sharing the right border line of the removed room.
    fr::autoroute::CompleteFreeSpaceExpansionRoom neighbour(0, 999, fp::IntBox(2000, 1000, 3000, 2000));
    fr::autoroute::ExpansionDoor* door =
        engine.own_door(std::make_unique<fr::autoroute::ExpansionDoor>(room, &neighbour, 1));
    room->add_door(door);
    neighbour.add_door(door);
    ASSERT_EQ(room->get_doors().size(), 1u);
    ASSERT_EQ(neighbour.get_doors().size(), 1u);

    engine.remove_complete_expansion_room(room);

    // The removed room is gone from the search tree and from the room database.
    EXPECT_EQ(tree->size(), 0);
    EXPECT_TRUE(tree->overlapping_objects(removed_room_shape.bounding_box(), -1).empty());

    // The neighbour keeps exactly one door, the new 1-dimensional door to the
    // new incomplete room.
    ASSERT_EQ(neighbour.get_doors().size(), 1u);
    fr::autoroute::ExpansionDoor* new_door = neighbour.get_doors().front();
    EXPECT_EQ(new_door->get_dimension(), 1);

    fr::autoroute::IncompleteFreeSpaceExpansionRoom* new_room = engine.get_first_incomplete_expansion_room();
    ASSERT_NE(new_room, nullptr);
    EXPECT_EQ(new_room->get_layer(), 0);
    EXPECT_EQ(other_room(new_door, &neighbour), static_cast<fr::autoroute::ExpansionRoom*>(new_room));
    ASSERT_EQ(new_room->get_doors().size(), 1u);
    EXPECT_EQ(new_room->get_doors().front(), new_door);

    // The new incomplete room is a half plane covering the whole removed room,
    // and it overlaps the neighbour only on the common border line.
    const fp::Simplex new_room_shape = new_room->get_shape_tile().to_Simplex();
    EXPECT_EQ(new_room_shape.dimension(), 2);
    EXPECT_EQ(fp::TileShape::intersection_of(new_room_shape, removed_room_shape)->dimension(), 2);
    EXPECT_EQ(fp::TileShape::intersection_of(new_room_shape, neighbour.get_shape_tile())->dimension(), 1);
    EXPECT_EQ(new_room->get_contained_shape_tile().dimension(), 1);
}

TEST(AutorouteEngineTest, RemoveCompleteExpansionRoomSkipsOverlappingNeighbour)
{
    // A neighbour overlapping the removed room with a 2-dimensional door gets
    // no new incomplete room: the free space it lost is already covered by the
    // overlapping room itself.
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);
    engine.set_net_no(1);
    fr::board::ShapeSearchTree* tree = engine.get_autoroute_search_tree();
    ASSERT_NE(tree, nullptr);

    fr::autoroute::CompleteFreeSpaceExpansionRoom* room = complete_room(engine, fp::IntBox(1000, 1000, 2000, 2000));
    ASSERT_NE(room, nullptr);
    const fp::Simplex removed_room_shape = room->get_shape_tile().to_Simplex();

    fr::autoroute::CompleteFreeSpaceExpansionRoom neighbour(0, 999, fp::IntBox(1500, 1000, 3000, 2000));
    fr::autoroute::ExpansionDoor* door =
        engine.own_door(std::make_unique<fr::autoroute::ExpansionDoor>(room, &neighbour, 2));
    room->add_door(door);
    neighbour.add_door(door);

    engine.remove_complete_expansion_room(room);

    // No incomplete room is created and the door of the removed room is gone
    // from the neighbour as well.
    EXPECT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);
    EXPECT_TRUE(neighbour.get_doors().empty());
    EXPECT_EQ(tree->size(), 0);
    EXPECT_TRUE(tree->overlapping_objects(removed_room_shape.bounding_box(), -1).empty());
}

TEST(AutorouteEngineTest, RemoveCompleteExpansionRoomIgnoresNullRoom)
{
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);
    engine.set_net_no(1);
    fr::board::ShapeSearchTree* tree = engine.get_autoroute_search_tree();
    ASSERT_NE(tree, nullptr);

    fr::autoroute::CompleteFreeSpaceExpansionRoom* room = complete_room(engine, fp::IntBox(1000, 1000, 2000, 2000));
    ASSERT_NE(room, nullptr);
    ASSERT_EQ(tree->size(), 1);

    engine.remove_complete_expansion_room(nullptr);

    // The database is untouched.
    EXPECT_EQ(tree->size(), 1);
    EXPECT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);
}

TEST(AutorouteEngineTest, RemoveCompleteExpansionRoomHandlesUnregisteredRoom)
{
    // Java logs a warning when the room is not part of the complete room
    // database; the C++ port must not crash and must still clear the room.
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);
    engine.set_net_no(1);
    fr::board::ShapeSearchTree* tree = engine.get_autoroute_search_tree();
    ASSERT_NE(tree, nullptr);

    // The room lives on the stack and was never registered in the engine.
    fr::autoroute::CompleteFreeSpaceExpansionRoom room(0, 42, fp::IntBox(1000, 1000, 2000, 2000));
    tree->insert(room);
    ASSERT_EQ(tree->size(), 1);

    engine.remove_complete_expansion_room(&room);

    EXPECT_EQ(tree->size(), 0);
    EXPECT_TRUE(room.get_doors().empty());
    EXPECT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);
}

// ==========================================================================
// AutorouteEngine.completeNeighbourRooms
// ==========================================================================

TEST(AutorouteEngineTest, CompleteNeighbourRoomsCompletesIncompleteFreeSpaceNeighbour)
{
    // Java AutorouteEngine.completeNeighbourRooms(): an incomplete free space
    // neighbour is completed, so it disappears from the incomplete room
    // database and the completed room is stored in the search tree.
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);
    engine.set_net_no(1);
    fr::board::ShapeSearchTree* tree = engine.get_autoroute_search_tree();
    ASSERT_NE(tree, nullptr);

    fr::autoroute::CompleteFreeSpaceExpansionRoom* room = complete_room(engine, fp::IntBox(1000, 1000, 2000, 2000));
    ASSERT_NE(room, nullptr);
    ASSERT_EQ(tree->size(), 1);

    // An unregistered incomplete free space room touching the completed room
    // along its right border line.
    fr::autoroute::IncompleteFreeSpaceExpansionRoom neighbour_incomplete(nullptr, 0,
        fp::IntBox(2000, 1000, 3000, 2000));
    fr::autoroute::ExpansionDoor* door =
        engine.own_door(std::make_unique<fr::autoroute::ExpansionDoor>(room, &neighbour_incomplete, 1));
    room->add_door(door);
    neighbour_incomplete.add_door(door);
    ASSERT_EQ(room->get_doors().size(), 1u);
    ASSERT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);

    engine.complete_neighbour_rooms(room);

    // The incomplete neighbour was completed and registered in the search tree.
    EXPECT_EQ(tree->size(), 2);
    EXPECT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);

    // The door of the removed incomplete room is gone and the completed
    // neighbour room is reachable through a new 1-dimensional door.
    ASSERT_EQ(room->get_doors().size(), 1u);
    fr::autoroute::ExpansionDoor* new_door = room->get_doors().front();
    EXPECT_NE(new_door, door);
    EXPECT_EQ(new_door->get_dimension(), 1);
    auto* completed_neighbour = dynamic_cast<fr::autoroute::CompleteFreeSpaceExpansionRoom*>(
        other_room(new_door, room));
    ASSERT_NE(completed_neighbour, nullptr);
    EXPECT_EQ(completed_neighbour->get_shape(), fp::IntBox(2000, 1000, 3000, 2000));
}

TEST(AutorouteEngineTest, CompleteNeighbourRoomsCalculatesObstacleNeighbourDoors)
{
    // Java AutorouteEngine.completeNeighbourRooms(): an obstacle room neighbour
    // gets its doors calculated only once.
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);
    engine.set_net_no(1);
    fr::board::ShapeSearchTree* tree = engine.get_autoroute_search_tree();
    ASSERT_NE(tree, nullptr);

    fr::autoroute::CompleteFreeSpaceExpansionRoom* room = complete_room(engine, fp::IntBox(1000, 1000, 2000, 2000));
    ASSERT_NE(room, nullptr);

    // A net-1 trace obstacle providing the tree shape of the obstacle room.
    fr::board::PolylineTrace* trace =
        insert_trace(board.get(), {fp::IntPoint(3000, 500), fp::IntPoint(3000, 2500)}, {1}, tree);
    ASSERT_NE(trace, nullptr);

    fr::autoroute::ObstacleExpansionRoom obstacle_room(trace, 0, 0, fp::IntBox(2950, 500, 3050, 2500));
    ASSERT_FALSE(obstacle_room.all_doors_calculated());
    fr::autoroute::ExpansionDoor* door =
        engine.own_door(std::make_unique<fr::autoroute::ExpansionDoor>(room, &obstacle_room, 1));
    room->add_door(door);
    obstacle_room.add_door(door);

    engine.complete_neighbour_rooms(room);

    EXPECT_TRUE(obstacle_room.all_doors_calculated());
    // The door of the obstacle room is kept.
    ASSERT_EQ(room->get_doors().size(), 1u);
    EXPECT_EQ(room->get_doors().front(), door);

    // A second call is a no-op for the already calculated obstacle room.
    const size_t obstacle_door_count = obstacle_room.get_doors().size();
    engine.complete_neighbour_rooms(room);
    EXPECT_EQ(obstacle_room.get_doors().size(), obstacle_door_count);

    // The engine rooms live in the board search tree; remove them while the
    // fixture objects linked into the tree still exist (Java calls clear() too).
    engine.clear();
}

TEST(AutorouteEngineTest, CompleteNeighbourRoomsIgnoresNullRoom)
{
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);
    engine.set_net_no(1);
    engine.complete_neighbour_rooms(nullptr);
    EXPECT_EQ(engine.get_first_incomplete_expansion_room(), nullptr);
}

// Java AutorouteEngine.describeConnection: Item.toString of each set in set order (descending item
// id, Java TreeSet / Item.compareTo), ", " inside a set, " and " between the sets.
TEST(AutorouteEngineTest, DescribeConnectionJoinsTheItemsLikeJava)
{
    auto board = make_routing_board();
    fr::board::PolylineTrace* trace = insert_trace(board.get(), {fp::IntPoint(1000, 1000), fp::IntPoint(2000, 1000)}, {1});
    ASSERT_NE(nullptr, trace);
    // Created after the trace, so it has the larger id and comes first.
    fr::board::Pin pin(7, 3, {1}, 1, board->generate_item_id(), fr::board::FixedState::NOT_FIXED, board.get());
    fr::board::Pin other_pin(9, 1, {1}, 1, board->generate_item_id(), fr::board::FixedState::NOT_FIXED, board.get());
    fr::board::ItemSet start_set{trace, &pin};
    fr::board::ItemSet dest_set{&other_pin};
    EXPECT_EQ("pin #3 of component #7, polylinetrace and pin #1 of component #9",
        fr::autoroute::AutorouteEngine::describe_connection(start_set, dest_set));
    EXPECT_EQ(" and pin #1 of component #9", fr::autoroute::AutorouteEngine::describe_connection({}, dest_set));
}

// ==========================================================================
// Ownership of the rooms and doors (T618a; Java relies on the garbage collector)
// ==========================================================================

namespace {

/** A door that counts its destructions. */
class CountingDoor : public fr::autoroute::ExpansionDoor
{
public:
    CountingDoor(fr::autoroute::ExpansionRoom* p_first, fr::autoroute::ExpansionRoom* p_second, int* p_destroyed)
        : ExpansionDoor(p_first, p_second, 1)
        , destroyed_(p_destroyed)
    {
    }
    ~CountingDoor() override { ++*destroyed_; }

private:
    int* destroyed_;
};

} // namespace

TEST(AutorouteEngineTest, OwnedDoorsLiveUntilTheEngineIsDestroyed)
{
    // A door removed from its rooms (remove_all_doors) or dropped with them (clear) may still be referenced by
    // the maze list, a backtrack pointer or a cached drill, so the engine frees its doors only when it dies.
    auto board = make_routing_board();
    int destroyed = 0;
    {
        fr::autoroute::AutorouteEngine engine(board.get(), 1, false);
        fr::autoroute::CompleteFreeSpaceExpansionRoom room(0, 1, fp::IntBox(0, 0, 100, 100));
        fr::autoroute::IncompleteFreeSpaceExpansionRoom neighbour(nullptr, 0, fp::IntBox(100, 0, 200, 100));
        fr::autoroute::ExpansionDoor* door =
            engine.own_door(std::make_unique<CountingDoor>(&room, &neighbour, &destroyed));
        ASSERT_NE(door, nullptr);
        room.add_door(door);
        neighbour.add_door(door);
        EXPECT_EQ(engine.owned_door_count(), 1u);
        EXPECT_EQ(engine.own_door(nullptr), nullptr);
        EXPECT_EQ(engine.owned_door_count(), 1u);

        engine.remove_all_doors(&room);
        EXPECT_TRUE(room.get_doors().empty());
        EXPECT_TRUE(neighbour.get_doors().empty());
        engine.clear();
        EXPECT_EQ(destroyed, 0);
        EXPECT_EQ(engine.owned_door_count(), 1u);
    }
    EXPECT_EQ(destroyed, 1);
}

TEST(AutorouteEngineTest, RoomCalculationDoorsAreOwnedByTheEngine)
{
    // Every door created while completing rooms (doors between rooms, target doors) is owned by the engine.
    auto board = make_routing_board();
    // A net 1 trace crossing the second room gives that room a target door.
    fr::board::PolylineTrace* trace =
        insert_trace(board.get(), {fp::IntPoint(2500, 500), fp::IntPoint(2500, 2500)}, {1});
    ASSERT_NE(trace, nullptr);
    fr::autoroute::AutorouteEngine engine(board.get(), 1, false);
    engine.set_net_no(1);

    fr::autoroute::CompleteFreeSpaceExpansionRoom* room = complete_room(engine, fp::IntBox(1000, 1000, 2000, 2000));
    ASSERT_NE(room, nullptr);
    fr::autoroute::CompleteFreeSpaceExpansionRoom* neighbour =
        complete_room(engine, fp::IntBox(2000, 1000, 3000, 2000));
    ASSERT_NE(neighbour, nullptr);
    EXPECT_FALSE(neighbour->target_doors().empty());
    ASSERT_FALSE(neighbour->get_doors().empty());

    std::vector<fr::autoroute::ExpansionDoor*> doors;
    for (fr::autoroute::CompleteFreeSpaceExpansionRoom* current_room : {room, neighbour})
    {
        for (fr::autoroute::ExpansionDoor* door : current_room->get_doors())
        {
            doors.push_back(door);
        }
        for (fr::autoroute::ExpansionDoor* door : current_room->target_doors())
        {
            doors.push_back(door);
        }
    }
    for (fr::autoroute::ExpansionDoor* door : doors)
    {
        EXPECT_TRUE(engine.owns_door(door));
    }
    EXPECT_GE(engine.owned_door_count(), std::set<fr::autoroute::ExpansionDoor*>(doors.begin(), doors.end()).size());
    engine.clear();
}

TEST(AutorouteEngineTest, ClearKeepsTheObstacleRoomsOfTheItemsUntilTheEngineIsDestroyed)
{
    // Java clear() drops the autoroute infos of the items, but the doors and the drills of the kept drill pages
    // may still reference their obstacle rooms, so the engine keeps those rooms like its own dropped rooms.
    auto board = make_routing_board();
    fr::board::PolylineTrace* trace = insert_trace(board.get(),
        {fp::IntPoint(1000, 1000), fp::IntPoint(2000, 1000), fp::IntPoint(2000, 2000)}, {1});
    ASSERT_NE(trace, nullptr);
    fr::autoroute::AutorouteEngine engine(board.get(), 1, false);
    fr::board::ShapeSearchTree* tree = engine.get_autoroute_search_tree();
    ASSERT_NE(tree, nullptr);
    const int shape_count = trace->tree_shape_count(*tree);
    ASSERT_GE(shape_count, 2);
    std::vector<fr::autoroute::ObstacleExpansionRoom*> rooms;
    for (int i = 0; i < shape_count; ++i)
    {
        rooms.push_back(trace->get_autoroute_info()->get_expansion_room(i, tree));
        ASSERT_NE(rooms.back(), nullptr);
    }
    const std::size_t buried_before = engine.buried_room_count();

    engine.clear();

    EXPECT_EQ(trace->get_autoroute_info_pur(), nullptr);
    EXPECT_EQ(engine.buried_room_count(), buried_before + static_cast<std::size_t>(shape_count));
    // The rooms are still alive (ASan reports a heap-use-after-free otherwise).
    for (int i = 0; i < shape_count; ++i)
    {
        EXPECT_EQ(rooms[static_cast<std::size_t>(i)]->get_item(), trace);
        EXPECT_EQ(rooms[static_cast<std::size_t>(i)]->get_index_in_item(), i);
    }
}

// room_cast<T> and as_free_space_room (C++ only) give the dynamic_cast result for each room class.
TEST(AutorouteEngineTest, RoomCastMatchesDynamicCast)
{
    auto board = make_routing_board();
    fr::autoroute::AutorouteEngine engine(board.get(), 1, true);
    engine.set_net_no(1);
    fr::board::ShapeSearchTree* tree = engine.get_autoroute_search_tree();
    ASSERT_NE(tree, nullptr);
    fr::board::PolylineTrace* trace =
        insert_trace(board.get(), {fp::IntPoint(3000, 500), fp::IntPoint(3000, 2500)}, {1}, tree);
    ASSERT_NE(trace, nullptr);

    fr::autoroute::CompleteFreeSpaceExpansionRoom complete_room(0, 1, fp::IntBox(0, 0, 100, 100));
    fr::autoroute::IncompleteFreeSpaceExpansionRoom incomplete_room(&complete_room, 0, fp::IntBox(0, 0, 50, 50));
    fr::autoroute::ObstacleExpansionRoom obstacle_room(trace, 0, 0, fp::IntBox(2950, 500, 3050, 2500));
    using fr::autoroute::room_cast;
    for (fr::autoroute::ExpansionRoom* room :
        std::vector<fr::autoroute::ExpansionRoom*>{&complete_room, &incomplete_room, &obstacle_room})
    {
        EXPECT_EQ(dynamic_cast<fr::autoroute::CompleteFreeSpaceExpansionRoom*>(room),
            room_cast<fr::autoroute::CompleteFreeSpaceExpansionRoom>(room));
        EXPECT_EQ(dynamic_cast<fr::autoroute::IncompleteFreeSpaceExpansionRoom*>(room),
            room_cast<fr::autoroute::IncompleteFreeSpaceExpansionRoom>(room));
        EXPECT_EQ(dynamic_cast<fr::autoroute::ObstacleExpansionRoom*>(room),
            room_cast<fr::autoroute::ObstacleExpansionRoom>(room));
        const fr::autoroute::ExpansionRoom* const_room = room;
        EXPECT_EQ(dynamic_cast<const fr::autoroute::ObstacleExpansionRoom*>(const_room),
            room_cast<fr::autoroute::ObstacleExpansionRoom>(const_room));
    }
    EXPECT_EQ(nullptr, room_cast<fr::autoroute::ObstacleExpansionRoom>(static_cast<fr::autoroute::ExpansionRoom*>(nullptr)));
    fr::board::SearchTreeObject* tree_object = &complete_room;
    EXPECT_EQ(&complete_room, fr::autoroute::as_free_space_room(tree_object));
    EXPECT_EQ(nullptr, fr::autoroute::as_free_space_room(trace));
    EXPECT_EQ(nullptr, fr::autoroute::as_free_space_room(nullptr));
}
