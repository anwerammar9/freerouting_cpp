#pragma once

#include <type_traits>

#include <set>
#include <vector>
#include <memory>
#include <string>

#include "board/BoardItemType.h"
#include "board/FixedState.h"
#include "board/ItemSet.h"
#include "board/Layer.h"
#include "board/BasicBoard.h"
#include "board/SearchTreeObject.h"
#include "geometry/planar/IntBox.h"

namespace freerouting::geometry::planar {
class Polyline;
class Point;
class TileShape;
}

namespace freerouting::autoroute {
class ItemAutorouteInfo;
}

namespace freerouting::board {

class ItemSearchTreesInfo;
class ShapeSearchTree;
class ItemSelectionFilter;
class Via;
class Pin;
class PolylineTrace;
class Trace;
class DrillItem;
class ConductionArea;

class Item : public SearchTreeObject
{
public:
    virtual ~Item();

    int get_id() const { return id_no_; }

    const std::vector<int>& get_net_nos() const { return net_nos_; }

    int get_clearance_class() const { return clearance_class_; }
    void set_clearance_class(int p_class) { clearance_class_ = p_class; }

    FixedState get_fixed_state() const { return fixed_state_; }
    void set_fixed_state(FixedState p_state) { fixed_state_ = p_state; }

    int get_component_no() const { return component_no_; }
    void set_component_no(int p_no) { component_no_ = p_no; }

    /** Java Item.boundingBox(); DrillItem computes it from its shapes like Java. */
    virtual ::freerouting::geometry::planar::IntBox get_bounding_box() const { return bounding_box_; }
    void set_bounding_box(const ::freerouting::geometry::planar::IntBox& p_box) { bounding_box_ = p_box; }

    bool is_on_board() const { return on_board_; }
    void set_on_board(bool p_value) { on_board_ = p_value; }

    BasicBoard* get_board() const { return board_; }
    void set_board(BasicBoard* p_board) { board_ = p_board; }

    virtual int get_layer() const { return -1; }
    virtual int first_layer() const { return get_layer(); }
    virtual int last_layer() const { return get_layer(); }
    virtual bool shares_layer(const Item* p_other) const;
    /**
     * Returns true, if this item is an unfixed trace or via, so it can be routed
     * by the auto-router. Port of Java Item.isRoutable(), which returns false in
     * the base class; only Trace and Via override it.
     */
    virtual bool is_routable() const { return false; }

    /**
     * Java getBoardItemType(): the neutral semantic category of this item, tested in Java's instanceof
     * order (a ConductionArea is an ObstacleArea, so it is checked first).
     */
    BoardItemType get_board_item_type() const;
    virtual bool is_trace() const { return false; }
    virtual bool is_via() const { return false; }
    virtual bool is_pin() const { return false; }

    /**
     * This item as one of these classes, or nullptr: the result of a dynamic_cast to that class
     * (a subclass inherits the override) for one virtual call. Java uses instanceof; for
     * item_cast<T> below (C++ only).
     */
    virtual Trace* as_trace() { return nullptr; }
    virtual PolylineTrace* as_polyline_trace() { return nullptr; }
    virtual DrillItem* as_drill_item() { return nullptr; }
    virtual Via* as_via() { return nullptr; }
    virtual Pin* as_pin() { return nullptr; }
    virtual ConductionArea* as_conduction_area() { return nullptr; }

    /**
     * Returns an owned copy of this item with the given id.
     * Port of Java Item.copy(int). Returns nullptr for item types without a copy implementation.
     */
    virtual std::unique_ptr<Item> copy(int p_id_no) const { (void)p_id_no; return nullptr; }

    virtual int tile_shape_count() const { return 0; }
    /**
     * Java Item.getTileShape: the exact shape p_index of this item in the default search tree
     * (nullptr, with a warning, when the item has no board). The pointer is owned by the item's
     * search-tree cache and stays valid until clear_derived_data().
     */
    virtual const ::freerouting::geometry::planar::TileShape* get_tile_shape(int p_index) const;
    virtual int shape_layer(int p_index) const override { (void)p_index; return get_layer(); }

    virtual std::shared_ptr<autoroute::ItemAutorouteInfo> get_autoroute_info();
    /** Returns the autoroute info without creating it (may be null). Mirrors Java Item.getAutorouteInfoPur(). */
    std::shared_ptr<autoroute::ItemAutorouteInfo> get_autoroute_info_pur() const { return autoroute_info_; }
    /** Clears the data allocated for the autoroute algorithm. Mirrors Java Item.clearAutorouteInfo(). */
    void clear_autoroute_info() { autoroute_info_.reset(); }
    /**
     * Java Item.getNormalContacts(): the result of calculate_normal_contacts(), memoized per
     * board content for items on the board (C++ only, see board/NormalContactsCache.h). The
     * contacts depend only on the item entries of the default search tree and on item
     * properties, whose changes renew the epochs that key the cache.
     */
    std::vector<Item*> get_normal_contacts() const;

    /**
     * The uncached normal contacts, in Java TreeSet order (descending id). Overridden by the
     * connectable items (Trace, DrillItem, ConductionArea); empty otherwise.
     */
    virtual std::vector<Item*> calculate_normal_contacts() const;

    /**
     * Returns all connectable items with a direct contact to this item. The
     * result is empty if this item is not connectable. Mirrors Java
     * Item.getAllContacts().
     */
    ItemSet get_all_contacts() const;

    /**
     * Returns all connectable items with a direct contact to this item on
     * p_layer. The result is empty if this item is not connectable. Mirrors
     * Java Item.getAllContacts(int).
     */
    ItemSet get_all_contacts(int p_layer) const;

    virtual int first_common_layer(const Item* p_other) const;
    virtual bool shares_net(const Item* p_other) const;
    virtual bool shares_net_no(const std::vector<int>& p_net_no_arr) const;

    virtual bool contains_net(int p_net_no) const;

    /** Returns true if all nets of this item are normal (non-subnet) nets. */
    bool nets_normal() const;

    bool is_obstacle(int p_net_no) const override;
    bool is_trace_obstacle(int p_net_no) const override;

    // ---- Item.java virtuals (mirrors Java interface) ----

    /** Returns true if this item is an obstacle for the other item. */
    virtual bool is_obstacle(const Item* p_other) const;

    /** Returns the unique contact point between this item and p_other, or nullptr. */
    virtual const ::freerouting::geometry::planar::Point* normal_contact_point(const Item* p_other) const { (void)p_other; return nullptr; }

    /** Returns true if this item is not contacted at either endpoint (Trace/Via override). */
    virtual bool is_tail() const { return false; }

    /**
     * Returns the set of all Connectable items of the net with number p_net_no
     * which can be reached recursively via normal contacts from this item.
     * If p_net_no <= 0, the net number is ignored. If p_stop_at_plane, the
     * recursive algorithm stops, when a conduction area is reached, which does
     * not belong to a component.
     * Mirrors Java Item.get_connected_set(int, boolean).
     */
    ItemSet get_connected_set(int p_net_no, bool p_stop_at_plane) const;

    /**
     * Returns the connected set without stopping at planes. Mirrors Java
     * Item.get_connected_set(int).
     */
    ItemSet get_connected_set(int p_net_no) const { return get_connected_set(p_net_no, false); }

    /**
     * Returns all connectable items of the net with number p_net_no, which are
     * not electrically connected to this item. Mirrors Java
     * Item.get_unconnected_set(int).
     */
    ItemSet get_unconnected_set(int p_net_no) const;

    /** Returns the count of nets this item belongs to. Mirrors Java Item.net_count(). */
    int net_count() const { return static_cast<int>(net_nos_.size()); }

    /**
     * Returns the p_no-th net number of this item for
     * 0 <= p_no < net_count(). Mirrors Java Item.get_net_number(int).
     */
    int get_net_no(int p_no) const { return net_nos_[p_no]; }

    /**
     * Java Item.removeFromNet: removes the (last) occurrence of p_net_no from the nets of this
     * item; false if the item is not in that net. Like Java, no derived data is touched.
     */
    bool remove_from_net(int p_net_no);

    /**
     * Makes p_net_no the (first) net of this item; ignored for net numbers that are not normal or
     * exceed the board's nets. Mirrors Java Item.assignNetNo (the undo snapshot is not ported).
     */
    void assign_net_no(int p_net_no);

    /** Recursive part of get_connected_set. */
    void get_connected_set_recu(ItemSet& p_result, int p_net_no, bool p_stop_at_plane) const;

    /** Returns true if this item has overlapping contacts at the same endpoint. */
    virtual bool is_overlap() const { return false; }

    /** Returns true if this item cannot be moved by the push/shove algorithm. */
    virtual bool is_shove_fixed() const;

    /** Returns true if this item can be drilled through at the given net number. */
    virtual bool is_drillable(int p_net_no) const { (void)p_net_no; return false; }

    /** Returns uncontacted endpoints used for ratsnest display. */
    virtual std::vector<std::shared_ptr<::freerouting::geometry::planar::Point>> get_ratsnest_corners() const { return {}; }

    /** Returns true if this item is fixed by the user (fixed_state >= USER_FIXED). */
    virtual bool is_user_fixed() const;

    /**
     * Returns true if it is not allowed to delete this item. Items belonging
     * to a component are delete-fixed and so are conduction areas on
     * non-signal layers (power planes). Port of Java
     * Item.isDeletionForbidden().
     */
    bool is_deletion_forbidden() const;

    /** Returns true if this item contains exactly the same nets as p_other. */
    bool nets_equal(const Item* p_other) const;
    bool nets_equal(const std::vector<int>& p_net_no_arr) const;

    /**
     * Invalidates precalculated derived data (tree entries and shapes).
     * The caller must have removed the item from all search trees first.
     */
    virtual void clear_derived_data();

    /**
     * Returns true if this item is contained in the input filter.
     * Mirrors Item.java (abstract there); the base default returns true so
     * existing subclasses keep compiling until they override it.
     */
    virtual bool is_selected_by_filter(const ItemSelectionFilter& p_filter) const;

    /** Stop connection options for get_connection_items. */
    enum class StopConnectionOption
    {
        NONE,
        VIA,
        FANOUT_VIA
    };

    /** Returns connection items until next fork or terminal item. */
    virtual std::vector<Item*> get_connection_items(StopConnectionOption p_stop_option) const;

    /**
     * Returns true, if this via is directly or indirectly connected to a
     * nearby SMD-pin. If p_ignore_items is not nullptr, contact traces in it
     * are ignored. Mirrors Java Item.is_fanout_via().
     */
    bool is_fanout_via(const ItemSet* p_ignore_items) const;

    /** Test function checking the item for inconsistencies. */
    virtual bool validate();

    /** Recursive part of Trace.is_cycle. Returns true if p_search_item is reachable. */
    bool is_cycle_recu(ItemSet& p_visited_items,
                       const Item* p_search_item,
                       const Item* p_come_from_item,
                       bool p_ignore_areas) const;

    /**
     * The shape a trace has to reach to make contact with this item.
     * Java Connectable.getTraceConnectionShape — per item type, and for DrillItem
     * explicitly NOT the tree shape: the tree shape is enlarged by clearance
     * compensation, so its centre of gravity sits off the pin centre and a trace
     * ending there never registers as a contact (Trace::get_normal_contacts compares
     * exactly against get_center()).
     */
    virtual std::shared_ptr<::freerouting::geometry::planar::TileShape>
    get_trace_connection_shape(const datastructures::ShapeTree& p_tree, int p_index) const;

    // ================= ShapeTree::Storable =================
    int tree_shape_count(const datastructures::ShapeTree& p_tree) const override;
    const ::freerouting::geometry::planar::TileShape* get_tree_shape(const datastructures::ShapeTree& p_tree, int p_index) const override;
    void set_search_tree_entries(std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> p_entries, datastructures::ShapeTree& p_tree) override;
    int compare_to(const datastructures::ShapeTree::Storable& p_other) const override;
    bool is_board_item() const override { return true; }

    /**
     * Returns the tree entries of this item in p_tree as raw pointers.
     */
    std::vector<datastructures::ShapeTree::Leaf*> get_search_tree_entries(const ShapeSearchTree& p_tree) const;

    /**
     * Moves the tree entries of this item in p_tree out of this item.
     */
    std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> take_search_tree_entries(ShapeSearchTree& p_tree);
    /**
     * Java clearSearchTreeEntries (searchTreesInfo = null): drops the tree entries and the precalculated tree shapes
     * of every tree. They are recalculated if the item is inserted again.
     */
    void clear_search_tree_entries();

    /**
     * Returns the precalculated tree shapes of this item in p_tree, or
     * nullptr, if they are not calculated for that tree yet. Mirrors the
     * Java Item.getPrecalculatedTreeShapes(ShapeTree), which is read by
     * ShapeSearchTree.changeItemShape.
     */
    const std::vector<std::shared_ptr<::freerouting::geometry::planar::TileShape>>* get_precalculated_tree_shapes(
        const datastructures::ShapeTree& p_tree) const;

    /**
     * Stores p_shapes as the new precalculated tree shapes of this item in
     * p_tree. Mirrors Java Item.setPrecalculatedTreeShapes(TileShape[], ShapeTree).
     */
    void set_precalculated_tree_shapes(
        std::vector<std::shared_ptr<::freerouting::geometry::planar::TileShape>> p_shapes,
        const datastructures::ShapeTree& p_tree);

    virtual ::freerouting::geometry::planar::IntBox surrounding_octagon() const;
    /**
     * Java Item.toString(): the lower-case simple class name, plus " of component #<n>" for a
     * component item. Pin overrides it like Java.
     */
    virtual std::string to_string() const;
    /** Java getClass().getSimpleName() of the dynamic type (the C++ item classes carry Java's names). */
    std::string simple_class_name() const;

protected:
    /**
     * Renews the board's item content epoch (BasicBoard::get_item_content_epoch); called by every
     * in-place change of a property that normal contacts depend on.
     */
    void content_changed() const;

    Item(const std::vector<int>& p_net_nos, int p_clearance_class, int p_id_no,
         int p_component_no, FixedState p_fixed_state, BasicBoard* p_board);

    /**
     * Returns the tree shapes of this item for p_search_tree. Default
     * implementation uses the tile shapes of this item.
     */
    virtual std::vector<std::shared_ptr<::freerouting::geometry::planar::TileShape>> calculate_tree_shapes(const ShapeSearchTree& p_search_tree) const;

    /**
     * Internally used for implementing is_selected_by_filter.
     * Mirrors Item.java (protected there).
     */
    bool is_selected_by_fixed_filter(const ItemSelectionFilter& p_filter) const;

    int id_no_;
    std::vector<int> net_nos_;
    int clearance_class_;
    int component_no_;
    FixedState fixed_state_;
    ::freerouting::geometry::planar::IntBox bounding_box_;
    bool on_board_;
    BasicBoard* board_;
    double smallest_clearance_;
    std::shared_ptr<autoroute::ItemAutorouteInfo> autoroute_info_;

private:
    const std::vector<std::shared_ptr<::freerouting::geometry::planar::TileShape>>& ensure_tree_shapes(const datastructures::ShapeTree& p_tree) const;

    mutable std::unique_ptr<ItemSearchTreesInfo> search_trees_info_;
};

inline bool ItemIdDescending::operator()(const Item* p_a, const Item* p_b) const
{
    // Null-safe like TreeStorableLess (Java sets never hold null; C++ callers sometimes do).
    if (p_a == nullptr || p_b == nullptr)
    {
        return p_a == nullptr && p_b != nullptr;
    }
    return p_a->get_id() > p_b->get_id();
}

/** as_board_item(p_object) through the Storable::is_board_item virtual (C++ only). */
inline Item* as_board_item(datastructures::ShapeTree::Storable* p_object)
{
    return p_object != nullptr && p_object->is_board_item() ? static_cast<Item*>(p_object) : nullptr;
}

inline const Item* as_board_item(const datastructures::ShapeTree::Storable* p_object)
{
    return p_object != nullptr && p_object->is_board_item() ? static_cast<const Item*>(p_object) : nullptr;
}

/** dynamic_cast<T*>(p_item) for Trace, PolylineTrace, DrillItem, Via, Pin, ConductionArea. */
template <class T>
T* item_cast(Item* p_item)
{
    if (p_item == nullptr) return nullptr;
    if constexpr (std::is_same_v<T, Trace>) return p_item->as_trace();
    else if constexpr (std::is_same_v<T, PolylineTrace>) return p_item->as_polyline_trace();
    else if constexpr (std::is_same_v<T, DrillItem>) return p_item->as_drill_item();
    else if constexpr (std::is_same_v<T, Via>) return p_item->as_via();
    else if constexpr (std::is_same_v<T, Pin>) return p_item->as_pin();
    else if constexpr (std::is_same_v<T, ConductionArea>) return p_item->as_conduction_area();
    else static_assert(sizeof(T) == 0, "item_cast: no as_... accessor for this class");
}

template <class T>
const T* item_cast(const Item* p_item)
{
    return item_cast<T>(const_cast<Item*>(p_item));
}

/** item_cast<T> of a search tree object: nullptr unless it is a board item of class T. */
template <class T>
T* item_cast(datastructures::ShapeTree::Storable* p_object)
{
    return item_cast<T>(as_board_item(p_object));
}

template <class T>
const T* item_cast(const datastructures::ShapeTree::Storable* p_object)
{
    return item_cast<T>(as_board_item(p_object));
}

} // namespace freerouting::board