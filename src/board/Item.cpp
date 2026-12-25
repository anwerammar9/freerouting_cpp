#include "board/Item.h"
#include "board/SearchTreeManager.h"
#include "board/ShapeSearchTree.h"
#include "board/BoardOutline.h"
#include "board/ComponentObstacleArea.h"
#include "board/ComponentOutline.h"
#include "board/ConductionArea.h"
#include "board/ItemSearchTreesInfo.h"
#include "board/ItemSelectionFilter.h"
#include "board/NormalContactsCache.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/ShapeSearchTree.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "board/ViaObstacleArea.h"
#include "autoroute/ItemAutorouteInfo.h"
#include "board/BasicBoard.h"
#include "geometry/planar/IntOctagon.h"
#include "logger/FRLogger.h"
#include "rules/BoardRules.h"
#include "rules/Net.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cxxabi.h>
#include <memory>
#include <typeinfo>

namespace freerouting::board {

BoardItemType Item::get_board_item_type() const
{
    if (dynamic_cast<const Pin*>(this) != nullptr)
    {
        return BoardItemType::PIN;
    }
    if (dynamic_cast<const Via*>(this) != nullptr)
    {
        return BoardItemType::VIA;
    }
    if (dynamic_cast<const Trace*>(this) != nullptr)
    {
        return BoardItemType::TRACE;
    }
    if (dynamic_cast<const ConductionArea*>(this) != nullptr)
    {
        return BoardItemType::CONDUCTION_AREA;
    }
    if (dynamic_cast<const ViaObstacleArea*>(this) != nullptr)
    {
        return BoardItemType::VIA_OBSTACLE_AREA;
    }
    if (dynamic_cast<const ComponentObstacleArea*>(this) != nullptr)
    {
        return BoardItemType::COMPONENT_OBSTACLE_AREA;
    }
    if (dynamic_cast<const ObstacleArea*>(this) != nullptr)
    {
        return BoardItemType::OBSTACLE_AREA;
    }
    if (dynamic_cast<const ComponentOutline*>(this) != nullptr)
    {
        return BoardItemType::COMPONENT_OUTLINE;
    }
    if (dynamic_cast<const BoardOutline*>(this) != nullptr)
    {
        return BoardItemType::BOARD_OUTLINE;
    }
    return BoardItemType::OTHER;
}

namespace {

/** Mirrors Java Item.PROTECT_FANOUT_LENGTH. */
constexpr double kProtectFanoutLength = 400.0;

} // namespace

Item::~Item() = default;

Item::Item(const std::vector<int>& p_net_nos, int p_clearance_class, int p_id_no,
             int p_component_no, FixedState p_fixed_state, BasicBoard* p_board)
    : id_no_(p_id_no <= 0 && p_board != nullptr ? p_board->generate_item_id() : p_id_no),
      net_nos_(p_net_nos),
      clearance_class_(p_clearance_class),
      component_no_(p_component_no),
      fixed_state_(p_fixed_state),
      on_board_(false),
      board_(p_board),
      smallest_clearance_(0)
{
}

std::string Item::to_string() const
{
    std::string result = simple_class_name();
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (component_no_ > 0)
    {
        result += " of component #" + std::to_string(component_no_);
    }
    return result;
}

std::string Item::simple_class_name() const
{
    const char* mangled = typeid(*this).name();
    int status = 0;
    std::unique_ptr<char, void (*)(void*)> demangled(
        abi::__cxa_demangle(mangled, nullptr, nullptr, &status), std::free);
    std::string result = (status == 0 && demangled) ? demangled.get() : mangled;
    const std::string::size_type last_scope = result.rfind("::");
    return last_scope == std::string::npos ? result : result.substr(last_scope + 2);
}

std::shared_ptr<autoroute::ItemAutorouteInfo> Item::get_autoroute_info()
{
    if (!autoroute_info_)
    {
        autoroute_info_ = std::make_shared<autoroute::ItemAutorouteInfo>(this);
    }
    return autoroute_info_;
}

std::vector<Item*> Item::calculate_normal_contacts() const
{
    return {};
}

std::vector<Item*> Item::get_normal_contacts() const
{
    // Only items in the search trees are cached: their geometry changes go through the tree (item
    // epoch) or renew the board's item content epoch. Temporary items are computed every time.
    if (board_ == nullptr || !on_board_ || !NormalContactsCache::enabled())
    {
        return calculate_normal_contacts();
    }
    const SearchTreeManager* manager = board_->get_search_tree_manager();
    const ShapeSearchTree* tree = manager != nullptr ? manager->get_default_tree() : nullptr;
    if (tree == nullptr)
    {
        return calculate_normal_contacts();
    }
    const NormalContactsCache::Key key{tree->get_item_epoch(), board_->get_item_content_epoch()};
    NormalContactsCache& cache = NormalContactsCache::for_this_thread();
    if (const std::vector<Item*>* hit = cache.find(key, this))
    {
        if (NormalContactsCache::verify_enabled())
        {
            NormalContactsCache::verify(*this, *hit, calculate_normal_contacts());
        }
        return *hit;
    }
    std::vector<Item*> result = calculate_normal_contacts();
    cache.put(key, this, result);
    return result;
}

namespace {

/**
 * Returns true, if p_item implements the Java Connectable interface. In Java
 * the interface is implemented by Trace (and therefore PolylineTrace),
 * DrillItem (and therefore Pin and Via) and ConductionArea; the C++
 * Connectable class is a dead draft which no real item derives from, so the
 * check is reproduced with dynamic_casts.
 */
bool is_connectable(const Item* p_item)
{
    return p_item != nullptr &&
           (item_cast<Trace>(p_item) != nullptr ||
            item_cast<DrillItem>(p_item) != nullptr ||
            item_cast<ConductionArea>(p_item) != nullptr);
}

} // namespace

ItemSet Item::get_all_contacts() const
{
    // Port of Java Item.getAllContacts().
    ItemSet result;
    if (board_ == nullptr || !is_connectable(this))
    {
        return result;
    }
    for (int i = 0; i < tile_shape_count(); i++)
    {
        const geometry::planar::TileShape* tile_shape = get_tile_shape(i);
        if (tile_shape == nullptr)
        {
            continue;
        }
        std::set<SearchTreeObject*, TreeStorableLess> overlapping_objects =
            board_->overlapping_objects(*tile_shape, shape_layer(i));
        for (SearchTreeObject* curr_object : overlapping_objects)
        {
            auto* curr_item = as_board_item(curr_object);
            if (curr_item == nullptr)
            {
                continue;
            }
            if (curr_item != this && is_connectable(curr_item) && curr_item->shares_net(this))
            {
                result.insert(curr_item);
            }
        }
    }
    return result;
}

ItemSet Item::get_all_contacts(int p_layer) const
{
    // Port of Java Item.getAllContacts(int).
    ItemSet result;
    if (board_ == nullptr || !is_connectable(this))
    {
        return result;
    }
    for (int i = 0; i < tile_shape_count(); i++)
    {
        if (shape_layer(i) != p_layer)
        {
            continue;
        }
        const geometry::planar::TileShape* tile_shape = get_tile_shape(i);
        if (tile_shape == nullptr)
        {
            continue;
        }
        std::set<SearchTreeObject*, TreeStorableLess> overlapping_objects =
            board_->overlapping_objects(*tile_shape, p_layer);
        for (SearchTreeObject* curr_object : overlapping_objects)
        {
            auto* curr_item = as_board_item(curr_object);
            if (curr_item == nullptr)
            {
                continue;
            }
            if (curr_item != this && is_connectable(curr_item) && curr_item->shares_net(this))
            {
                result.insert(curr_item);
            }
        }
    }
    return result;
}

ItemSet Item::get_connected_set(int p_net_no, bool p_stop_at_plane) const
{
    ItemSet result;
    if (p_net_no > 0 && !contains_net(p_net_no))
    {
        return result;
    }
    result.insert(const_cast<Item*>(this));
    get_connected_set_recu(result, p_net_no, p_stop_at_plane);
    return result;
}

ItemSet Item::get_unconnected_set(int p_net_no) const
{
    // Port of Java Item.get_unconnected_set(int): an ItemSet, ordered like Java's
    // TreeSet<Item> (descending item id).
    ItemSet result;
    if (p_net_no > 0 && !contains_net(p_net_no))
    {
        return result;
    }
    // Java BasicBoard.get_connectable_items() is a RoutingBoard method in C++.
    const auto* routing_board = dynamic_cast<const RoutingBoard*>(board_);
    if (routing_board == nullptr)
    {
        return result;
    }
    if (p_net_no > 0)
    {
        const std::vector<Item*> connectable_items = routing_board->get_connectable_items(p_net_no);
        result.insert(connectable_items.begin(), connectable_items.end());
    }
    else
    {
        for (int curr_net_no : net_nos_)
        {
            const std::vector<Item*> connectable_items = routing_board->get_connectable_items(curr_net_no);
            result.insert(connectable_items.begin(), connectable_items.end());
        }
    }
    const ItemSet connected_items = get_connected_set(p_net_no);
    for (Item* curr_item : connected_items)
    {
        result.erase(curr_item);
    }
    return result;
}

void Item::get_connected_set_recu(ItemSet& p_result, int p_net_no, bool p_stop_at_plane) const
{
    const std::vector<Item*> contact_list = get_normal_contacts();
    for (Item* curr_contact : contact_list)
    {
        if (p_stop_at_plane)
        {
            const auto* curr_area = item_cast<ConductionArea>(curr_contact);
            if (curr_area != nullptr && curr_contact->get_component_no() <= 0)
            {
                continue;
            }
        }
        if (p_net_no > 0 && !curr_contact->contains_net(p_net_no))
        {
            continue;
        }
        if (p_result.insert(curr_contact).second)
        {
            curr_contact->get_connected_set_recu(p_result, p_net_no, p_stop_at_plane);
        }
    }
}

int Item::first_common_layer(const Item* p_other) const
{
    if (!p_other) return -1;
    const int max_first_layer = std::max(first_layer(), p_other->first_layer());
    const int min_last_layer = std::min(last_layer(), p_other->last_layer());
    if (max_first_layer > min_last_layer)
    {
        return -1;
    }
    return max_first_layer;
}

bool Item::shares_net(const Item* p_other) const
{
    if (!p_other) return false;
    return shares_net_no(p_other->net_nos_);
}

bool Item::shares_net_no(const std::vector<int>& p_net_no_arr) const
{
    for (int this_net : net_nos_)
    {
        for (int other_net : p_net_no_arr)
        {
            if (this_net == other_net) return true;
        }
    }
    return false;
}

bool Item::remove_from_net(int p_net_no)
{
    int found_index = -1;
    for (int i = 0; i < static_cast<int>(net_nos_.size()); ++i)
    {
        if (net_nos_[static_cast<std::size_t>(i)] == p_net_no)
        {
            found_index = i;
        }
    }
    if (found_index < 0)
    {
        return false;
    }
    net_nos_.erase(net_nos_.begin() + found_index);
    content_changed();
    return true;
}

bool Item::shares_layer(const Item* p_other) const
{
    if (!p_other) return false;
    const int max_first_layer = std::max(first_layer(), p_other->first_layer());
    const int min_last_layer = std::min(last_layer(), p_other->last_layer());
    return max_first_layer <= min_last_layer;
}

const ::freerouting::geometry::planar::TileShape* Item::get_tile_shape(int p_index) const
{
    // Port of Java Item.getTileShape.
    if (board_ == nullptr || board_->get_search_tree_manager() == nullptr)
    {
        logger::FRLogger::instance().warn("Item.get_tile_shape: app.freerouting.board is null");
        return nullptr;
    }
    const ShapeSearchTree* default_tree = board_->get_search_tree_manager()->get_default_tree();
    if (default_tree == nullptr)
    {
        return nullptr;
    }
    return get_tree_shape(*default_tree, p_index);
}

::freerouting::geometry::planar::IntBox Item::surrounding_octagon() const
{
    return bounding_box_;
}

bool Item::nets_equal(const Item* p_other) const
{
    if (p_other == nullptr)
    {
        return false;
    }
    return nets_equal(p_other->net_nos_);
}

bool Item::nets_equal(const std::vector<int>& p_net_no_arr) const
{
    // Java netsEqual: the same number of nets and every net contained, in any order.
    if (net_nos_.size() != p_net_no_arr.size())
    {
        return false;
    }
    for (const int net_no : p_net_no_arr)
    {
        if (!contains_net(net_no))
        {
            return false;
        }
    }
    return true;
}

void Item::clear_derived_data()
{
    search_trees_info_.reset();
    content_changed();
}

void Item::content_changed() const
{
    if (board_ != nullptr)
    {
        board_->item_content_changed();
    }
}

bool Item::nets_normal() const
{
    for (int net_no : net_nos_)
    {
        if (!rules::Nets::is_normal_net_no(net_no))
        {
            return false;
        }
    }
    return true;
}

bool Item::contains_net(int p_net_no) const
{
    if (p_net_no <= 0)
    {
        return false;
    }
    for (int net_no : net_nos_)
    {
        if (net_no == p_net_no)
        {
            return true;
        }
    }
    return false;
}

bool Item::is_obstacle(int p_net_no) const
{
    return !contains_net(p_net_no);
}

bool Item::is_trace_obstacle(int p_net_no) const
{
    return !contains_net(p_net_no);
}

bool Item::is_obstacle(const Item* p_other) const
{
    (void)p_other;
    return true;
}

bool Item::is_shove_fixed() const
{
    return static_cast<int>(fixed_state_) >= static_cast<int>(FixedState::SHOVE_FIXED);
}

bool Item::is_user_fixed() const
{
    return static_cast<int>(fixed_state_) >= static_cast<int>(FixedState::USER_FIXED);
}

bool Item::is_deletion_forbidden() const
{
    // Items belonging to a component are delete_fixed.
    if (component_no_ > 0 || is_user_fixed())
    {
        return true;
    }
    // Also power planes are delete_fixed.
    if (const ConductionArea* area = item_cast<ConductionArea>(this))
    {
        BasicBoard* board = get_board();
        if (board == nullptr)
        {
            return false;
        }
        const int layer_no = area->get_layer();
        if (layer_no < 0 || layer_no >= board->get_layer_structure().layer_count())
        {
            return false;
        }
        return !board->get_layer_structure().get_layer(layer_no)->is_signal;
    }
    return false;
}

bool Item::is_selected_by_filter(const ItemSelectionFilter& p_filter) const
{
    (void)p_filter;
    return true;
}

bool Item::is_selected_by_fixed_filter(const ItemSelectionFilter& p_filter) const
{
    if (is_user_fixed())
    {
        return p_filter.is_selected(ItemSelectionFilter::SelectableChoices::FIXED);
    }
    return p_filter.is_selected(ItemSelectionFilter::SelectableChoices::UNFIXED);
}

bool Item::validate()
{
    if (tile_shape_count() == 0)
    {
        return true;
    }
    bool result = true;
    for (int i = 0; i < tile_shape_count(); ++i)
    {
        const geometry::planar::TileShape* shape = get_tile_shape(i);
        if (shape == nullptr || shape->is_empty())
        {
            result = false;
        }
    }
    return result;
}

bool Item::is_cycle_recu(ItemSet& p_visited_items,
                         const Item* p_search_item,
                         const Item* p_come_from_item,
                         bool p_ignore_areas) const
{
    if (p_ignore_areas && item_cast<ConductionArea>(this) != nullptr)
    {
        return false;
    }
    const std::vector<Item*> contact_list = get_normal_contacts();
    for (Item* curr_contact : contact_list)
    {
        if (curr_contact == p_come_from_item)
        {
            continue;
        }
        if (curr_contact == p_search_item)
        {
            return true;
        }
        if (p_visited_items.insert(curr_contact).second)
        {
            if (curr_contact->is_cycle_recu(p_visited_items, p_search_item, this, p_ignore_areas))
            {
                return true;
            }
        }
    }
    return false;
}

std::shared_ptr<geometry::planar::TileShape> Item::get_trace_connection_shape(
    const datastructures::ShapeTree& p_tree, int p_index) const
{
    // Fallback for items without a Java override: the tree shape. DrillItem and
    // PolylineTrace override this with their Java shapes; ConductionArea's Java
    // override returns the tree shape too.
    const geometry::planar::TileShape* shape = get_tree_shape(p_tree, p_index);
    if (shape == nullptr)
    {
        return nullptr;
    }
    return std::shared_ptr<geometry::planar::TileShape>(shape->clone());
}

int Item::tree_shape_count(const datastructures::ShapeTree& p_tree) const
{
    return static_cast<int>(ensure_tree_shapes(p_tree).size());
}

const geometry::planar::TileShape* Item::get_tree_shape(const datastructures::ShapeTree& p_tree, int p_index) const
{
    const std::vector<std::shared_ptr<geometry::planar::TileShape>>& shapes = ensure_tree_shapes(p_tree);
    if (p_index < 0 || static_cast<size_t>(p_index) >= shapes.size())
    {
        return nullptr;
    }
    return shapes[static_cast<size_t>(p_index)].get();
}

void Item::set_search_tree_entries(std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> p_entries, datastructures::ShapeTree& p_tree)
{
    if (!search_trees_info_)
    {
        search_trees_info_ = std::make_unique<ItemSearchTreesInfo>();
    }
    search_trees_info_->set_tree_entries(std::move(p_entries), p_tree);
}

int Item::compare_to(const datastructures::ShapeTree::Storable& p_other) const
{
    // Java: instanceof Item (a non-item, e.g. an expansion room, sorts after the items).
    if (!p_other.is_board_item())
    {
        return 1;
    }
    return static_cast<const Item&>(p_other).id_no_ - id_no_;
}

std::vector<datastructures::ShapeTree::Leaf*> Item::get_search_tree_entries(const ShapeSearchTree& p_tree) const
{
    if (!search_trees_info_)
    {
        return {};
    }
    return search_trees_info_->get_tree_entries(p_tree);
}

std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> Item::take_search_tree_entries(ShapeSearchTree& p_tree)
{
    if (!search_trees_info_)
    {
        return {};
    }
    return search_trees_info_->take_tree_entries(p_tree);
}

void Item::clear_search_tree_entries()
{
    search_trees_info_.reset();
}

const std::vector<std::shared_ptr<geometry::planar::TileShape>>* Item::get_precalculated_tree_shapes(
    const datastructures::ShapeTree& p_tree) const
{
    if (!search_trees_info_)
    {
        search_trees_info_ = std::make_unique<ItemSearchTreesInfo>();
    }
    return search_trees_info_->get_precalculated_tree_shapes(p_tree);
}

void Item::set_precalculated_tree_shapes(
    std::vector<std::shared_ptr<geometry::planar::TileShape>> p_shapes,
    const datastructures::ShapeTree& p_tree)
{
    if (!search_trees_info_)
    {
        search_trees_info_ = std::make_unique<ItemSearchTreesInfo>();
    }
    search_trees_info_->set_precalculated_tree_shapes(std::move(p_shapes), p_tree);
}

std::vector<std::shared_ptr<geometry::planar::TileShape>> Item::calculate_tree_shapes(const ShapeSearchTree& p_search_tree) const
{
    // Java Item.calculateTreeShapes is abstract; every concrete item type overrides it
    // (ComponentOutline returns no shapes, like this default).
    (void)p_search_tree;
    return {};
}

const std::vector<std::shared_ptr<geometry::planar::TileShape>>& Item::ensure_tree_shapes(const datastructures::ShapeTree& p_tree) const
{
    if (!search_trees_info_)
    {
        search_trees_info_ = std::make_unique<ItemSearchTreesInfo>();
    }
    const std::vector<std::shared_ptr<geometry::planar::TileShape>>* stored_shapes = search_trees_info_->get_precalculated_tree_shapes(p_tree);
    if (stored_shapes == nullptr)
    {
        const ShapeSearchTree& search_tree = static_cast<const ShapeSearchTree&>(p_tree);
        search_trees_info_->set_precalculated_tree_shapes(calculate_tree_shapes(search_tree), p_tree);
        stored_shapes = search_trees_info_->get_precalculated_tree_shapes(p_tree);
    }
    return *stored_shapes;
}

std::vector<Item*> Item::get_connection_items(StopConnectionOption p_stop_option) const
{
    const std::vector<Item*> contacts = get_normal_contacts();
    ItemSet result;
    if (is_routable())
    {
        result.insert(const_cast<Item*>(this));
    }
    for (Item* current_item : contacts)
    {
        const geometry::planar::Point* prev_contact_point = normal_contact_point(current_item);
        if (prev_contact_point == nullptr)
        {
            // no unique contact point
            continue;
        }
        int prev_contact_layer = first_common_layer(current_item);
        if (const Trace* start_trace = item_cast<Trace>(this))
        {
            // Check, that there is only 1 contact at this location.
            // Only for pins and vias items of more than 1 connection
            // are collected.
            const ItemSet check_contacts = start_trace->get_normal_contacts(*prev_contact_point, false);
            if (check_contacts.size() != 1)
            {
                continue;
            }
        }
        // Search from current_item along the contacts
        // until the next fork or nonroute item.
        for (;;)
        {
            if (!current_item->is_routable())
            {
                // connection ends
                break;
            }
            if (item_cast<Via>(current_item) != nullptr)
            {
                if (p_stop_option == StopConnectionOption::VIA)
                {
                    break;
                }
                if (p_stop_option == StopConnectionOption::FANOUT_VIA
                    && current_item->is_fanout_via(&result))
                {
                    break;
                }
            }
            result.insert(current_item);
            const std::vector<Item*> current_ob_contacts = current_item->get_normal_contacts();
            // Filter the contacts at the previous contact point, because we
            // were already there. If then there is not exactly 1 new contact
            // left, there is a stub or a fork.
            const geometry::planar::Point* next_contact_point = nullptr;
            int next_contact_layer = -1;
            Item* next_contact = nullptr;
            bool fork_found = false;
            for (Item* tmp_contact : current_ob_contacts)
            {
                const int tmp_contact_layer = current_item->first_common_layer(tmp_contact);
                if (tmp_contact_layer >= 0)
                {
                    const geometry::planar::Point* tmp_contact_point = current_item->normal_contact_point(tmp_contact);
                    if (tmp_contact_point == nullptr)
                    {
                        // no unique contact point
                        fork_found = true;
                        break;
                    }
                    if (prev_contact_layer != tmp_contact_layer
                        || !prev_contact_point->equals(tmp_contact_point))
                    {
                        if (next_contact != nullptr)
                        {
                            // second new contact found
                            fork_found = true;
                            break;
                        }
                        next_contact = tmp_contact;
                        next_contact_point = tmp_contact_point;
                        next_contact_layer = tmp_contact_layer;
                    }
                }
            }
            if (next_contact == nullptr || fork_found)
            {
                break;
            }
            current_item = next_contact;
            prev_contact_point = next_contact_point;
            prev_contact_layer = next_contact_layer;
        }
    }
    return std::vector<Item*>(result.begin(), result.end());
}

bool Item::is_fanout_via(const ItemSet* p_ignore_items) const
{
    const std::vector<Item*> contact_list = get_normal_contacts();
    for (Item* current_contact : contact_list)
    {
        if (item_cast<Pin>(current_contact) != nullptr
            && current_contact->first_layer() == current_contact->last_layer()
            && static_cast<int>(current_contact->get_normal_contacts().size()) <= 1)
        {
            return true;
        }
        if (const Trace* current_trace = item_cast<Trace>(current_contact))
        {
            if (p_ignore_items != nullptr
                && p_ignore_items->find(current_contact) != p_ignore_items->end())
            {
                continue;
            }
            if (current_trace->get_length() >= kProtectFanoutLength * current_trace->get_half_width())
            {
                continue;
            }
            const std::vector<Item*> trace_contact_list = current_trace->get_normal_contacts();
            for (Item* tmp_contact : trace_contact_list)
            {
                if (item_cast<Pin>(tmp_contact) != nullptr
                    && tmp_contact->first_layer() == tmp_contact->last_layer()
                    && static_cast<int>(tmp_contact->get_normal_contacts().size()) <= 1)
                {
                    return true;
                }
                if (const PolylineTrace* contact_trace = item_cast<PolylineTrace>(tmp_contact))
                {
                    // look for shove fixed exit traces of SMD-pins
                    if (contact_trace->get_fixed_state() == FixedState::SHOVE_FIXED
                        && contact_trace->corner_count() == 2)
                    {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

void Item::assign_net_no(int p_net_no)
{
    if (!rules::Nets::is_normal_net_no(p_net_no))
    {
        return;
    }
    if (board_ == nullptr || p_net_no > board_->get_rules().get_nets().max_net_no())
    {
        logger::FRLogger::instance().warn("Item.assign_net_no: netNumber to big");
        return;
    }
    // Java: board.itemList.saveForUndo(this) - no undo in the C++ port.
    if (net_nos_.empty())
    {
        net_nos_.resize(1);
    }
    else if (net_nos_.size() > 1)
    {
        logger::FRLogger::instance().warn("Item.assign_net_no: unexpected netCount > 1");
    }
    net_nos_[0] = p_net_no;
    content_changed();
}

} // namespace freerouting::board
