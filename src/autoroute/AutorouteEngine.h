#ifndef AUTOROUTE_AUTOROUTE_ENGINE_H
#define AUTOROUTE_AUTOROUTE_ENGINE_H

#include <memory>
#include <vector>
#include <string>
#include <map>
#include <set>

#include "autoroute/AutorouteControl.h"
#include "autoroute/AutorouteAttemptResult.h"
#include "board/AngleRestriction.h"
#include "board/Item.h"
#include "board/ShapeSearchTree.h"

namespace freerouting::board {
class RoutingBoard;
}

namespace freerouting::datastructures {
class TimeLimit;
class Stoppable;
}

namespace freerouting::autoroute {

class IncompleteExpansionRoom;
class IncompleteFreeSpaceExpansionRoom;
class CompleteExpansionRoom;
class CompleteFreeSpaceExpansionRoom;
class DrillPageArray;
class ExpansionDoor;
class ExpansionRoom;
/** Tag for whole-plane incomplete rooms (defined in ExpansionRoom.h). */
struct WholePlaneShapeTag;

class AutorouteEngine {
public:
    AutorouteEngine(board::RoutingBoard* p_board, int p_trace_clearance_class_no, bool p_maintain_database);
    ~AutorouteEngine();

    void set_stoppable(datastructures::Stoppable* p_stoppable) { stoppable_ = p_stoppable; }
    void set_time_limit(int64_t p_time_ms);
    void set_net_no(int p_net_no) { net_no_ = p_net_no; }

    void init_connection(int p_net_no, datastructures::Stoppable* p_stoppable, int64_t p_time_limit_ms);

    bool route_all(int p_iteration_limit, datastructures::Stoppable* p_stoppable);
    void reset();
    void clear();

    int get_net_no() const;
    int generate_room_id_no();

    bool is_stop_requested() const;

    /**
     * Autoroutes a connection between p_start_set and p_dest_set. Items ripped
     * up by the maze search are collected in p_ripped_item_list and removed
     * before the new connection is inserted. Port of Java
     * AutorouteEngine.autorouteConnection().
     */
    AutorouteAttemptResult autoroute_connection(const board::ItemSet& p_start_set,
                                                const board::ItemSet& p_dest_set,
                                                const AutorouteControl& p_ctrl,
                                                board::ItemSet* p_ripped_item_list = nullptr,
                                                std::map<board::Item*, int>* p_ripup_costs = nullptr);

    /**
     * Java describeConnection: the items of both sets (Item.toString, set order) joined with ", ",
     * the two sets joined with " and ". Used in the failure details of autoroute_connection.
     */
    static std::string describe_connection(const board::ItemSet& p_start_set, const board::ItemSet& p_dest_set);

    board::ShapeSearchTree* get_autoroute_search_tree()
    {
        ensure_search_tree_initialized();
        return autoroute_search_tree_;
    }

    /** Returns the routing board of this autoroute engine. Mirrors Java AutorouteEngine.board. */
    board::RoutingBoard* board() { return board_; }

    /**
     * Returns the 2 dimensional array of drill pages used by the maze search.
     * Mirrors Java AutorouteEngine.drillPageArray. The array is nullptr for an
     * engine without a board.
     */
    DrillPageArray* drill_page_array() { return drill_page_array_.get(); }

    /**
     * Invalidates all drill pages intersecting with p_shape, so that they are
     * recalculated at the next call of get_drills(). Mirrors Java
     * AutorouteEngine.invalidateDrillPages().
     */
    void invalidate_drill_pages(const geometry::planar::IntBox& p_shape);

    /**
     * Returns true if the room database of this engine is maintained across
     * autoroute passes. Port of Java AutorouteEngine.maintainDatabase.
     */
    bool get_maintain_database() const { return maintain_database_; }

    /**
     * Adds p_room to the internal database of incomplete expansion rooms of
     * this engine. Takes ownership of p_room. Mirrors Java
     * AutorouteEngine.addIncompleteExpansionRoom().
     */
    IncompleteFreeSpaceExpansionRoom* add_incomplete_expansion_room(IncompleteFreeSpaceExpansionRoom* p_room);

    /**
     * Creates and registers an incomplete free space expansion room with an
     * exact shape and a contained shape (dynamic types kept). Mirrors Java
     * AutorouteEngine.addIncompleteExpansionRoom(TileShape, int, TileShape)
     * with a non-null shape.
     */
    IncompleteFreeSpaceExpansionRoom* add_incomplete_expansion_room(const geometry::planar::TileShape& p_shape,
        int p_layer, const geometry::planar::TileShape& p_contained_shape);

    /**
     * Creates and registers a whole-plane incomplete free space expansion
     * room. Mirrors Java
     * AutorouteEngine.addIncompleteExpansionRoom(null, layer, containedShape),
     * used for maze search start rooms and drill expansion rooms.
     */
    IncompleteFreeSpaceExpansionRoom* add_incomplete_expansion_room(WholePlaneShapeTag p_shape_kind,
        int p_layer, const geometry::planar::TileShape& p_contained_shape);

    /**
     * Returns the first incomplete expansion room of the engine database or
     * nullptr if the database is empty. Port of Java
     * AutorouteEngine.getFirstIncompleteExpansionRoom().
     */
    IncompleteFreeSpaceExpansionRoom* get_first_incomplete_expansion_room();

    /**
     * Removes all doors of p_room from both sides of the connection. The
     * incomplete free space rooms reached through the doors are removed from
     * the engine database as well. Port of Java
     * AutorouteEngine.removeAllDoors().
     */
    void remove_all_doors(ExpansionRoom* p_room);

    /**
     * Removes a complete expansion room from the room database and from the
     * autoroute search tree and creates a new incomplete expansion room for
     * every neighbour of the removed room, so that the free space of the
     * removed room stays reachable. Port of Java
     * AutorouteEngine.removeCompleteExpansionRoom().
     */
    void remove_complete_expansion_room(CompleteFreeSpaceExpansionRoom* p_room);

    /**
     * Completes the shapes of the neighbour rooms of p_room, so that the doors
     * of p_room will not change later on. An incomplete free space neighbour
     * is completed, an obstacle room without calculated doors gets its doors
     * calculated. Port of Java
     * AutorouteEngine.completeNeighbourRooms().
     */
    void complete_neighbour_rooms(CompleteExpansionRoom* p_room);

    /**
     * Returns the complete free space expansion rooms of the room database
     * which have a target door to one of the items in p_items. Port of Java
     * AutorouteEngine.getRoomsWithTargetItems(Set<Item>). The result is ordered
     * by the room id, mirroring the Java TreeSet.
     */
    std::vector<CompleteFreeSpaceExpansionRoom*> get_rooms_with_target_items(
        const board::ItemSet& p_items) const;

    /**
     * Completes the shape of p_room and returns the resulting complete free
     * space expansion rooms. p_room is removed from the engine database if it
     * was registered. Mirrors Java AutorouteEngine.completeExpansionRoom().
     *
     * The completion runs through ShapeSearchTree::complete_shape()
     * (WP-10 Increment C): a door to a 2-dimensional neighbour
     * CompleteFreeSpaceExpansionRoom supplies the ignore object and from-door
     * shape, the free space is computed by the search tree and every resulting
     * 2-dimensional piece becomes a CompleteFreeSpaceExpansionRoom registered
     * in the engine database and stored in the autoroute search tree. The
     * doors of the new rooms are calculated by SortedRoomNeighbours
     * (Java SortedRoomNeighbours.complete).
     *
     * Like in Java, the start shape is the board bounding box intersected with
     * p_room's own tile shape; a whole-plane room (Java null shape) therefore
     * completes to the free space of the whole board, which is divided into
     * sections by ShapeSearchTree::divide_large_room when it exceeds half of
     * the board in both directions. Sub-2-dimensional start shapes yield no
     * rooms, exactly as in Java.
     */
    std::vector<CompleteFreeSpaceExpansionRoom*> complete_expansion_room(IncompleteFreeSpaceExpansionRoom* p_room);

    /**
     * Takes ownership of p_door, a new door (or target door) of the room graph of this engine, and
     * returns it. Java creates doors with `new` and leaves them to the garbage collector; here every
     * door is freed with the engine (see door_store_). The rooms keep raw pointers.
     */
    ExpansionDoor* own_door(std::unique_ptr<ExpansionDoor> p_door);

    /** Test hook (T618a): the number of doors owned by this engine. */
    std::size_t owned_door_count() const { return door_store_.size(); }
    /** Test hook (T618a): true if p_door is owned by this engine (linear search). */
    bool owns_door(const ExpansionDoor* p_door) const;
    /** Test hook (T618a): the number of rooms dropped by clear() / reset() and kept until the engine dies. */
    std::size_t buried_room_count() const { return room_graveyard_.size(); }

    static constexpr int TRACE_WIDTH_TOLERANCE = 2;

    std::string to_string() const { return "AutorouteEngine"; }

private:
    board::RoutingBoard* board_ = nullptr;
    bool maintain_database_ = false;
    datastructures::Stoppable* stoppable_ = nullptr;
    int net_no_ = 0;
    int trace_clearance_class_no_ = 0;
    std::unique_ptr<datastructures::TimeLimit> time_limit_;

    /** The board's clearance-compensated autoroute tree (Java AutorouteEngine.autorouteSearchTree; not owned). */
    board::ShapeSearchTree* autoroute_search_tree_ = nullptr;

    /**
     * The pages of expansion drills used by the maze search to change the layer.
     * Mirrors Java AutorouteEngine.drillPageArray.
     */
    std::unique_ptr<DrillPageArray> drill_page_array_;
    
    // Lazy initialization of search tree
    void ensure_search_tree_initialized();
    /** Port of Java AutorouteEngine.resetAllDoors(). */
    void reset_all_doors();
    /** The board trace angle restriction as the board-level enum used by the locator. */
    board::AngleRestriction board_angle_restriction() const;

    /**
     * Removes all net dependent complete free space expansion rooms from the
     * database. Mirrors the net-change handling of Java
     * AutorouteEngine.initConnection().
     */
    void remove_net_dependent_rooms();

    /**
     * Removes p_room from the engine database of incomplete expansion rooms if
     * it was registered. The doors of p_room are removed first. Mirrors Java
     * AutorouteEngine.removeIncompleteExpansionRoom().
     */
    void remove_incomplete_expansion_room(IncompleteExpansionRoom* p_room);

    /**
     * Calculates the doors of the completed free space room of p_piece on layer
     * p_layer, adds the room to the room database and to the autoroute search
     * tree and appends it to p_result. Returns the new room or nullptr, if the
     * room calculation did not create a 2-dimensional complete free space room.
     * Port of Java AutorouteEngine.addCompleteRoom() together with
     * calculateDoors().
     */
    CompleteFreeSpaceExpansionRoom* add_complete_room(int p_layer,
        const board::ShapeSearchTree::CompleteShapePiece& p_piece,
        std::vector<CompleteFreeSpaceExpansionRoom*>& p_result);

    std::vector<std::unique_ptr<IncompleteFreeSpaceExpansionRoom>> incomplete_expansion_rooms_;
    std::vector<std::unique_ptr<CompleteFreeSpaceExpansionRoom>> complete_expansion_rooms_;
    // Removed rooms stay alive until the next engine reset: Java's garbage collector keeps a removed
    // room valid while callers (e.g. complete_neighbour_rooms) still iterate it.
    std::vector<std::unique_ptr<IncompleteFreeSpaceExpansionRoom>> retired_incomplete_rooms_;
    std::vector<std::unique_ptr<CompleteFreeSpaceExpansionRoom>> retired_complete_rooms_;
    /**
     * Rooms dropped by clear() / reset(). Java's garbage collector keeps such rooms alive while the
     * cached drills of the drill pages still reference them (Java clear() keeps the drill pages), so
     * they are only freed with the engine. Freeing them earlier let a new room reuse the address and
     * a stale drill compare equal to it. clear() also moves the obstacle rooms of the items' autoroute
     * infos here (T618a): the drills of via drill pages point at them as well.
     */
    std::vector<std::unique_ptr<ExpansionRoom>> room_graveyard_;
    /**
     * Every door created for this engine (T618a). Java drops a door when no room, maze list element or
     * backtrack pointer references it any more. Here removed doors stay alive until the engine dies,
     * because the maze list, the backtrack pointers of the maze search elements and the drills of the
     * kept drill pages may still point at them after remove_all_doors() and clear(). An engine lives
     * for one connection (fanout: up to three), so the cost is bounded.
     */
    std::vector<std::unique_ptr<ExpansionDoor>> door_store_;
    int expansion_room_instance_count_ = 0;

    /** Moves all room vectors into room_graveyard_ (Java: the rooms become unreferenced garbage). */
    void bury_all_rooms();

    /**
     * Moves the obstacle rooms of the autoroute infos of all board items into room_graveyard_ before
     * clear() drops the infos (Java board.clearAllItemTemporaryAutorouteData()).
     */
    void bury_item_expansion_rooms();
};

} // namespace freerouting::autoroute

#endif // AUTOROUTE_AUTOROUTE_ENGINE_H