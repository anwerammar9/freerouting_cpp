#pragma once

#include "autoroute/MazeSearchElement.h"
#include "autoroute/ExpandableObject.h"
#include "board/SearchTreeObject.h"
#include "datastructures/ShapeTree.h"
#include "geometry/planar/FloatLine.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Simplex.h"
#include <memory>
#include <optional>
#include <vector>
#include <set>
#include <type_traits>

namespace freerouting::geometry::planar {
class TileShape;
class FloatLine;
}

namespace freerouting::board {
class RoutingBoard;
class Item;
class ShapeSearchTree;
}

namespace freerouting::autoroute {

class AutorouteEngine;
class ExpansionDoor;
class ObstacleExpansionRoom;
class IncompleteFreeSpaceExpansionRoom;
class CompleteFreeSpaceExpansionRoom;

class ExpansionRoom
{
public:
    virtual ~ExpansionRoom() = default;

    /**
     * This room as one of the concrete room classes, or nullptr: the result of a dynamic_cast
     * to that class (a subclass inherits the override) for one virtual call. Java uses
     * instanceof; for room_cast<T> below (C++ only).
     */
    virtual ObstacleExpansionRoom* as_obstacle_room() { return nullptr; }
    virtual IncompleteFreeSpaceExpansionRoom* as_incomplete_free_space_room() { return nullptr; }
    virtual CompleteFreeSpaceExpansionRoom* as_complete_free_space_room() { return nullptr; }

    virtual void add_door(ExpansionDoor* p_door) = 0;
    virtual std::vector<ExpansionDoor*> get_doors() const = 0;
    virtual void clear_doors() = 0;
    virtual void reset_doors() = 0;
    virtual bool door_exists(ExpansionRoom* p_other) const = 0;
    virtual bool remove_door(ExpandableObject* p_door) = 0;
    virtual geometry::planar::IntBox get_shape() const = 0;
    virtual int get_layer() const = 0;
    virtual int get_room_id() const = 0;

    /**
     * Returns the exact shape of this room. Port of Java getShape() on the room
     * hierarchy, which returns a TileShape: the dynamic type is kept (an IntOctagon
     * in the 45 degree tree, an IntBox in the 90 degree tree, otherwise a Simplex),
     * because Java dispatches on it (e.g. IntOctagon.contains(FloatPoint) is
     * border-inclusive, the TileShape version is not).
     */
    virtual const geometry::planar::TileShape& get_shape_tile() const = 0;
};

class CompleteExpansionRoom : public ExpansionRoom
{
public:
    CompleteExpansionRoom(int p_layer, int p_room_id);
    virtual ~CompleteExpansionRoom() = default;

    void add_door(ExpansionDoor* p_door) override;
    std::vector<ExpansionDoor*> get_doors() const override;
    void clear_doors() override;
    void reset_doors() override;
    bool door_exists(ExpansionRoom* p_other) const override;
    bool remove_door(ExpandableObject* p_door) override;
    geometry::planar::IntBox get_shape() const override;
    const geometry::planar::TileShape& get_shape_tile() const override;
    int get_layer() const override { return layer_; }
    int get_room_id() const override { return room_id_; }

    std::vector<ExpansionDoor*>& target_doors() { return target_doors_; }
    const std::vector<ExpansionDoor*>& target_doors() const { return target_doors_; }

    void add_target_door(ExpansionDoor* p_door);
    bool all_doors_calculated() const { return doors_calculated_; }
    void set_doors_calculated(bool p_value) { doors_calculated_ = p_value; }

protected:
    int layer_;
    int room_id_;
    std::vector<ExpansionDoor*> doors_;
    std::vector<ExpansionDoor*> target_doors_;
    bool doors_calculated_ = false;
};

class CompleteFreeSpaceExpansionRoom : public CompleteExpansionRoom, public board::SearchTreeObject
{
public:
    CompleteFreeSpaceExpansionRoom* as_complete_free_space_room() override { return this; }
    CompleteFreeSpaceExpansionRoom(int p_layer, int p_room_id, const geometry::planar::TileShape& p_shape);
    virtual ~CompleteFreeSpaceExpansionRoom() = default;

    geometry::planar::IntBox get_shape() const override;
    const geometry::planar::TileShape& get_shape_tile() const override { return *shape_tile_; }

    /**
     * Replaces the exact shape of this room. Used when a room is enlarged while
     * an edge is removed on an empty region (tryRemoveEdge). Mirrors the Java
     * setShapeOnTile() on CompleteFreeSpaceExpansionRoom.
     */
    void set_shape_tile(const geometry::planar::TileShape& p_shape) { shape_tile_ = p_shape.clone(); }

    // ================= ShapeTree::Storable =================
    int tree_shape_count(const datastructures::ShapeTree& p_tree) const override;
    const geometry::planar::TileShape* get_tree_shape(const datastructures::ShapeTree& p_tree, int p_index) const override;
    void set_search_tree_entries(std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> p_entries,
        datastructures::ShapeTree& p_tree) override;
    int compare_to(const datastructures::ShapeTree::Storable& p_other) const override;

    // ================= board::SearchTreeObject =================
    bool is_obstacle(int p_net_no) const override { (void)p_net_no; return true; }
    bool is_trace_obstacle(int p_net_no) const override { (void)p_net_no; return true; }
    int shape_layer(int p_index) const override { (void)p_index; return get_layer(); }
    bool is_free_space_room() const override { return true; }
    int get_id() const override { return room_id_; }

    /**
     * Removes the tree entries of this room from p_tree. Mirrors
     * Java CompleteFreeSpaceExpansionRoom.removeFromTree().
     */
    void remove_from_tree(board::ShapeSearchTree& p_tree);

    /**
     * Marks this room as overlapping with net dependent objects. In this case
     * it cannot be retained when the net number changes in autorouting.
     * Mirrors Java CompleteFreeSpaceExpansionRoom.setNetDependent().
     */
    void set_net_dependent() { room_is_net_dependent_ = true; }
    bool is_net_dependent() const { return room_is_net_dependent_; }

    /**
     * Creates the doors from this room to the connectable items of p_net_no
     * overlapping this room which are represented in the autoroute search
     * tree by p_own_net_object. The created doors are stored as target doors.
     * Port of Java CompleteFreeSpaceExpansionRoom.calculateTargetDoors().
     *
     * The C++ rooms carry IntBox shapes only, so the door candidates are the
     * net items stored under the given tree entry whose tree shape intersects
     * the room shape. Divergence: Java tests the exact trace connection shape
     * of the (dead) C++ `Connectable` interface; here a connectable object is
     * any routeable item (trace, drill or conduction area) and its connection
     * shape is approximated by its tree shape.
     *
     * The doors are owned by p_autoroute_engine (T618a); nothing is created
     * without an engine.
     */
    void calculate_target_doors(const datastructures::ShapeTree::TreeEntry& p_own_net_object,
        int p_net_no, board::ShapeSearchTree* p_autoroute_tree, AutorouteEngine* p_autoroute_engine);

private:
    std::unique_ptr<geometry::planar::TileShape> shape_tile_;
    std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> tree_entries_;
    bool room_is_net_dependent_ = false;
};

class ObstacleExpansionRoom : public CompleteExpansionRoom
{
public:
    ObstacleExpansionRoom* as_obstacle_room() override { return this; }
    ObstacleExpansionRoom(board::Item* p_item, int p_index_in_item, int p_layer, const geometry::planar::IntBox& p_shape);

    /**
     * Constructs the expansion room of the p_index_in_item-th tree shape of
     * p_item. The layer and the shape are taken from the tree shape, the room
     * id is set to (item id << 10) | index. Port of the Java
     * ObstacleExpansionRoom(Item, int, ShapeSearchTree) constructor.
     */
    ObstacleExpansionRoom(board::Item* p_item, int p_index_in_item, board::ShapeSearchTree* p_shape_tree);
    virtual ~ObstacleExpansionRoom() = default;

    geometry::planar::IntBox get_shape() const override;
    const geometry::planar::TileShape& get_shape_tile() const override { return *shape_tile_; }
    board::Item* get_item() const { return item_; }
    int get_index_in_item() const { return index_in_item_; }

    /**
     * Tries to create a 2-dimensional door between this room and p_other.
     * A door is only created for routable items sharing a net; two rooms of
     * the same item are only connected if their shapes are neighbouring along
     * a trace polyline. Returns true if a door was created. Port of Java
     * ObstacleExpansionRoom.createOverlapDoor(). The door is owned by
     * p_autoroute_engine (T618a); nothing is created without an engine.
     */
    bool create_overlap_door(ObstacleExpansionRoom* p_other, AutorouteEngine* p_autoroute_engine);

private:
    board::Item* item_;
    int index_in_item_;
    geometry::planar::IntBox shape_;
    std::unique_ptr<geometry::planar::TileShape> shape_tile_;
};

class IncompleteExpansionRoom : public ExpansionRoom
{
public:
    IncompleteExpansionRoom(ExpansionRoom* p_source_room, int p_layer, const geometry::planar::IntBox& p_shape);
    virtual ~IncompleteExpansionRoom() = default;

    void add_door(ExpansionDoor* p_door) override;
    std::vector<ExpansionDoor*> get_doors() const override;
    void clear_doors() override;
    void reset_doors() override;
    bool door_exists(ExpansionRoom* p_other) const override;
    bool remove_door(ExpandableObject* p_door) override;
    geometry::planar::IntBox get_shape() const override { return shape_; }
    const geometry::planar::TileShape& get_shape_tile() const override { return shape_; }
    int get_layer() const override { return layer_; }
    int get_room_id() const override { return room_id_; }

private:
    int layer_;
    int room_id_;
    const geometry::planar::IntBox shape_;
    std::vector<ExpansionDoor*> doors_;
};

/**
 * Tag for IncompleteFreeSpaceExpansionRoom constructors whose room shape is
 * the whole plane. Java represents the whole plane as a null shape
 * ("If shape == null, it means shape is the whole plane"), which C++ cannot
 * express with a value type.
 */
struct WholePlaneShapeTag
{
};
inline constexpr WholePlaneShapeTag kWholePlaneShape{};

class IncompleteFreeSpaceExpansionRoom : public IncompleteExpansionRoom
{
public:
    IncompleteFreeSpaceExpansionRoom* as_incomplete_free_space_room() override { return this; }
    IncompleteFreeSpaceExpansionRoom(ExpansionRoom* p_source_room, int p_layer, const geometry::planar::IntBox& p_shape);

    /**
     * Creates an incomplete free space expansion room with an exact shape and a
     * contained shape (both cloned, keeping their dynamic type). Mirrors the
     * Java constructor IncompleteFreeSpaceExpansionRoom(TileShape, int,
     * TileShape) with a non-null shape.
     */
    IncompleteFreeSpaceExpansionRoom(ExpansionRoom* p_source_room, int p_layer,
        const geometry::planar::TileShape& p_shape, const geometry::planar::TileShape& p_contained_shape);

    /**
     * Creates an incomplete free space expansion room whose shape is the whole
     * plane, with p_contained_shape as the shape that must be contained in the
     * completed room. Mirrors the Java constructor
     * IncompleteFreeSpaceExpansionRoom(null, layer, containedShape).
     *
     * Deviation: Java getShape() returns null for such a room (used only as
     * the completeShape start-shape signal and NPEs everywhere else); the C++
     * get_shape() reports the empty box and is_whole_plane() distinguishes the
     * whole-plane case. Whole-plane rooms never acquire doors before they are
     * completed, so no other code observes the shape.
     */
    IncompleteFreeSpaceExpansionRoom(ExpansionRoom* p_source_room, int p_layer, WholePlaneShapeTag,
        const geometry::planar::TileShape& p_contained_shape);
    virtual ~IncompleteFreeSpaceExpansionRoom() = default;

    geometry::planar::IntBox get_shape() const override;
    const geometry::planar::TileShape& get_shape_tile() const override { return *shape_tile_; }
    const geometry::planar::TileShape& get_contained_shape_tile() const { return *contained_shape_tile_; }
    void set_shape_tile(const geometry::planar::TileShape& p_shape) { shape_tile_ = p_shape.clone(); }
    void set_contained_shape_tile(const geometry::planar::TileShape& p_shape)
    {
        contained_shape_tile_ = p_shape.clone();
    }

    /** True if this room's shape is the whole plane (Java null shape). */
    bool is_whole_plane() const { return whole_plane_; }

    /**
     * Returns a unique identification number for this room: a stable hash of
     * the room shape and the room layer. Port of Java
     * IncompleteFreeSpaceExpansionRoom.getId().
     */
    int get_room_id() const override
    {
        return static_cast<int>(31 * get_shape().get_id() + get_layer());
    }

private:
    std::unique_ptr<geometry::planar::TileShape> shape_tile_;
    std::unique_ptr<geometry::planar::TileShape> contained_shape_tile_;
    bool whole_plane_ = false;
};

class ExpansionDoor : public ExpandableObject
{
public:
    ExpansionDoor(ExpansionRoom* p_first_room, ExpansionRoom* p_second_room, int p_dimension);

    /**
     * Creates a door between p_first_room and p_second_room with the dimension
     * of the intersection of the room shapes. Port of the Java
     * ExpansionDoor(ExpansionRoom, ExpansionRoom) constructor.
     */
    ExpansionDoor(ExpansionRoom* p_first_room, ExpansionRoom* p_second_room);

    ExpansionRoom* other_room(ExpansionRoom* p_room);
    CompleteExpansionRoom* other_room(CompleteExpansionRoom* p_room) override;

    int get_dimension() const override { return dimension_; }
    geometry::planar::IntBox get_shape() const override;

    /**
     * Exact door shape: the intersection of the exact shapes of the 2 rooms. Port of Java
     * ExpansionDoor.getShape(); get_shape() is its bounding box.
     */
    std::unique_ptr<geometry::planar::TileShape> get_shape_tile() const;
    std::unique_ptr<geometry::planar::TileShape> get_shape_exact() const override { return get_shape_tile(); }

    int maze_search_element_count() const override;
    MazeSearchElement* get_maze_search_element(int p_no) override;
    void reset() override;

    /**
     * Returns a unique identification number for this door: a stable,
     * order-independent combination of the room ids of both sides. Port of
     * Java ExpansionDoor.getId().
     */
    int64_t get_id() const override;

    std::vector<geometry::planar::FloatLine> get_section_segments(double p_offset);

    ExpansionRoom* first_room_ = nullptr;
    ExpansionRoom* second_room_ = nullptr;

private:
    void allocate_sections(int p_count);
    std::optional<geometry::planar::FloatLine> calc_door_line_segment(
        const geometry::planar::TileShape& p_door_shape) const;

    int dimension_ = 1;
    std::vector<MazeSearchElement> section_arr_;
};

class TargetItemExpansionDoor : public ExpansionDoor
{
public:
    /**
     * Creates the target door of p_room to p_item. The door shape is the
     * intersection of the bounding box of the p_tree_entry_no-th tree shape
     * of p_item with the shape of p_room. Mirrors the shape computation of
     * the Java TargetItemExpansionDoor constructor (the C++ IntBox rooms
     * cannot represent the exact Simplex intersection).
     */
    TargetItemExpansionDoor(CompleteExpansionRoom* p_room, board::Item* p_item, int p_tree_entry_no,
        board::ShapeSearchTree* p_tree);
    virtual ~TargetItemExpansionDoor() = default;

geometry::planar::IntBox get_shape() const override;
    /** Exact shape: target tree shape intersected with the exact room shape (Java constructor). */
    std::unique_ptr<geometry::planar::TileShape> get_shape_exact() const override { return shape_tile_->clone(); }

    /**
     * A target door has exactly one maze search element, which the Java
     * TargetItemExpansionDoor creates in its constructor. Port of Java
     * TargetItemExpansionDoor.mazeSearchElementCount(),
     * getMazeSearchElement() and reset().
     */
    int maze_search_element_count() const override { return 1; }
    MazeSearchElement* get_maze_search_element(int p_no) override;
    void reset() override;

    /**
     * Returns a unique identification number for this target door: a hash of
     * the target item id and the room id. Port of Java
     * TargetItemExpansionDoor.getId().
     */
    int64_t get_id() const override;

    board::Item* item = nullptr;
    int tree_entry_no = 0;
    bool is_target_door() const { return true; }

    /**
     * Returns true if the target item of this door is a destination item of
     * the current autoroute connection. Port of Java
     * TargetItemExpansionDoor.isDestinationDoor(): the C++
     * ItemAutorouteInfo has no isDestination(), so the inverse of
     * is_start_info() is used, exactly as in Java.
     */
    bool is_destination_door() const;

    ExpansionRoom* get_room() const { return room_; }

    /**
     * The complete room of this target door. Port of the Java
     * TargetItemExpansionDoor.room field, which is a CompleteExpansionRoom.
     */
    CompleteExpansionRoom* get_complete_room() const { return room_; }

private:
    CompleteExpansionRoom* room_;
    geometry::planar::IntBox shape_;
    std::unique_ptr<geometry::planar::TileShape> shape_tile_;
    MazeSearchElement maze_search_info_;
};

/**
 * Java `object instanceof ExpansionDoor`. The C++ TargetItemExpansionDoor derives from ExpansionDoor,
 * while the Java one only implements ExpandableObject, so a plain dynamic_cast<ExpansionDoor*> would
 * also accept target doors (and e.g. apply the destination pin neckdown to a start pin door).
 */
inline ExpansionDoor* as_expansion_door(ExpandableObject* p_object)
{
    if (dynamic_cast<TargetItemExpansionDoor*>(p_object) != nullptr)
    {
        return nullptr;
    }
    return dynamic_cast<ExpansionDoor*>(p_object);
}

/**
 * dynamic_cast<CompleteFreeSpaceExpansionRoom*>(p_object): the only search tree object that is a
 * room, the only one whose is_free_space_room() is true (C++ only).
 */
inline CompleteFreeSpaceExpansionRoom* as_free_space_room(board::SearchTreeObject* p_object)
{
    return p_object != nullptr && p_object->is_free_space_room()
        ? static_cast<CompleteFreeSpaceExpansionRoom*>(p_object)
        : nullptr;
}

/** dynamic_cast<T*>(p_room) for the concrete room classes, through the as_..._room() virtuals. */
template <class T>
T* room_cast(ExpansionRoom* p_room)
{
    if (p_room == nullptr) return nullptr;
    if constexpr (std::is_same_v<T, ObstacleExpansionRoom>) return p_room->as_obstacle_room();
    else if constexpr (std::is_same_v<T, IncompleteFreeSpaceExpansionRoom>) return p_room->as_incomplete_free_space_room();
    else if constexpr (std::is_same_v<T, CompleteFreeSpaceExpansionRoom>) return p_room->as_complete_free_space_room();
    else static_assert(sizeof(T) == 0, "room_cast: not a concrete room class");
}

template <class T>
const T* room_cast(const ExpansionRoom* p_room)
{
    return room_cast<T>(const_cast<ExpansionRoom*>(p_room));
}

} // namespace freerouting::autoroute
