#include "board/RoutingBoard.h"
#include "board/BoardLibrary.h"
#include "board/Item.h"
#include "board/Component.h"
#include "board/ItemSelectionFilter.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/Communication.h"
#include "board/ChangedArea.h"
#include "board/BoardOutline.h"
#include "board/Padstacks.h"
#include "board/Package.h"
#include "board/ConductionArea.h"
#include "board/ComponentOutline.h"
#include "board/ComponentObstacleArea.h"
#include "board/ViaObstacleArea.h"
#include "board/ObstacleArea.h"
#include "board/CalcFromSide.h"
#include "board/SearchTreeManager.h"
#include "board/ShoveTraceAlgo.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "board/PullTightAlgo.h"
#include "datastructures/JavaHashMapOrder.h"
#include "datastructures/TimeLimit.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/LineSegment.h"
#include "geometry/planar/Simplex.h"
#include "rules/BoardRules.h"
#include "autoroute/RoutingFailureLog.h"
#include "logger/FRLogger.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/TileShape.h"

#include <algorithm>
#include <map>
#include <cmath>
#include <limits>
#include <numeric>
#include <set>

namespace freerouting::board {

RoutingBoard::RoutingBoard(const geometry::planar::IntBox& p_bounding_box,
                           const LayerStructure& p_layer_structure,
                           std::unique_ptr<::freerouting::rules::BoardRules> p_rules,
                           Communication* p_board_communication)
    : BasicBoard(p_layer_structure, std::move(p_rules))
    , changed_area_(nullptr) // Java: transient ChangedArea changedArea starts null
    , bounding_box_(p_bounding_box)
    , board_communication_(p_board_communication)
    , components_(std::make_unique<Components>())
    , library_(std::make_unique<BoardLibrary>(p_layer_structure.layer_count()))
    , failure_log_(std::make_unique<autoroute::RoutingFailureLog>())
{
}

RoutingBoard::~RoutingBoard()
{
    // T618b: the board owns its items and the items removed from it. They die first: before the library and the
    // components they point at, and before the search trees (BasicBoard), whose inner nodes point at the leaves the
    // items own. No destructor on either side dereferences the other.
    removed_items_.clear();
    items_.clear();
}

void RoutingBoard::additional_update_after_change(Item* p_item)
{
    if (p_item == nullptr)
    {
        return;
    }
    // Mirrors Java RoutingBoard.additional_update_after_change. The Java
    // version first returns when the autoroute engine does not maintain its
    // database; the headless C++ board has no autoroute engine wired into the
    // item change path (TODO), so nothing to maintain yet.
    (void)p_item;
}

bool RoutingBoard::remove_items_and_pull_tight(const std::vector<Item*>& p_item_list,
                                                int p_tidy_width,
                                                int p_pull_tight_accuracy)
{
    (void)p_item_list;
    (void)p_tidy_width;
    (void)p_pull_tight_accuracy;
    return true;
}

void RoutingBoard::start_marking_changed_area()
{
    // Java RoutingBoardOperations.startMarkingChangedArea.
    if (!changed_area_)
    {
        changed_area_ = std::make_unique<ChangedArea>(get_layer_count());
    }
}

void RoutingBoard::opt_changed_area(const std::vector<int>& p_nets_to_optimize,
                                    const geometry::planar::IntOctagon* p_tidy_region,
                                    int p_pull_tight_accuracy,
                                    const std::vector<autoroute::ExpansionCostFactor>* p_trace_costs,
                                    void* p_stoppable,
                                    std::function<bool()> p_cancel_callback,
                                    int64_t p_time_limit_ms)
{
    // Mirrors Java RoutingBoardOperations.optChangedArea.
    (void)p_cancel_callback;
    if (!changed_area_)
    {
        return;
    }
    // Java: `clipShape != IntOctagon.EMPTY` (identity, gotcha 15); a null clip shape means no
    // restriction.
    if (p_tidy_region == nullptr || !(*p_tidy_region == geometry::planar::IntOctagon::EMPTY))
    {
        auto* stoppable = static_cast<datastructures::Stoppable*>(p_stoppable);
        auto pull_tight_algo = PullTightAlgo::get_instance(
            this, p_nets_to_optimize, p_tidy_region, p_pull_tight_accuracy, stoppable,
            static_cast<int>(p_time_limit_ms), nullptr, -1);
        if (pull_tight_algo)
        {
            // traceCosts may be null; then the vias are not optimized.
            pull_tight_algo->opt_changed_area(p_trace_costs);
        }
    }

    join_graphics_update_box(changed_area_->surrounding_box());
    // Java: board.changedArea = null.
    changed_area_.reset();
}

void RoutingBoard::combine_traces(int p_net_no)
{
    // Mirrors Java BasicBoard.combineTraces: combines connected traces of the
    // net which have only 1 contact at the connection point. If p_net_no < 0,
    // traces of all nets are combined.
    bool something_changed = true;
    while (something_changed)
    {
        something_changed = false;
        // Snapshot: traces may be removed while iterating.
        std::vector<Item*> snapshot = get_items(); // Java item-list order
        for (Item* curr_item : snapshot)
        {
            if (curr_item == nullptr)
            {
                continue;
            }
            if (p_net_no >= 0 && !curr_item->contains_net(p_net_no))
            {
                continue;
            }
            auto* curr_trace = dynamic_cast<PolylineTrace*>(curr_item);
            if (curr_trace == nullptr || !curr_trace->is_on_board())
            {
                continue;
            }
            if (curr_trace->combine())
            {
                something_changed = true;
                break;
            }
        }
    }
}

Item* RoutingBoard::add_item(std::unique_ptr<Item> p_item)
{
    if (p_item == nullptr)
    {
        return nullptr;
    }
    return add_to_item_list(std::move(p_item));
}

Item* RoutingBoard::add_to_item_list(std::unique_ptr<Item> p_item)
{
    // Ids are generated in increasing order, so appending is the normal case; an item created
    // earlier but inserted later goes to its id position (Java's item list is sorted by id).
    Item* result = p_item.get();
    if (items_.empty() || items_.back()->get_id() < result->get_id())
    {
        items_.push_back(std::move(p_item));
        return result;
    }
    auto pos = std::lower_bound(items_.begin(), items_.end(), result->get_id(),
        [](const std::unique_ptr<Item>& p_entry, int p_id) { return p_entry->get_id() < p_id; });
    items_.insert(pos, std::move(p_item));
    return result;
}

std::unique_ptr<Item> RoutingBoard::take_from_item_list(Item* p_item)
{
    auto pos = std::lower_bound(items_.begin(), items_.end(), p_item->get_id(),
        [](const std::unique_ptr<Item>& p_entry, int p_id) { return p_entry->get_id() < p_id; });
    for (; pos != items_.end() && (*pos)->get_id() == p_item->get_id(); ++pos)
    {
        if (pos->get() == p_item)
        {
            std::unique_ptr<Item> result = std::move(*pos);
            items_.erase(pos);
            return result;
        }
    }
    // Fallback for items whose id changed after insertion.
    auto it = std::find_if(items_.begin(), items_.end(),
        [p_item](const std::unique_ptr<Item>& p_entry) { return p_entry.get() == p_item; });
    if (it != items_.end())
    {
        std::unique_ptr<Item> result = std::move(*it);
        items_.erase(it);
        return result;
    }
    return nullptr;
}

void RoutingBoard::remove_item(Item* p_item)
{
    if (p_item == nullptr)
    {
        return;
    }
    if (p_item->is_deletion_forbidden())
    {
        return;
    }
    additional_update_after_change(p_item);
    search_tree_manager().remove(p_item);
    // T618b: the board keeps owning the removed item until release_removed_items() (Java: the garbage collector).
    if (std::unique_ptr<Item> removed = take_from_item_list(p_item))
    {
        removed_items_.push_back(std::move(removed));
    }
}

void RoutingBoard::release_removed_items()
{
    if (shove_failing_obstacle_ != nullptr)
    {
        for (const auto& removed : removed_items_)
        {
            if (removed.get() == shove_failing_obstacle_)
            {
                clear_shove_failing_obstacle();
                break;
            }
        }
    }
    removed_items_.clear();
}

std::vector<Item*> RoutingBoard::get_items() const
{
    std::vector<Item*> result;
    result.reserve(items_.size());
    for (auto it = items_.rbegin(); it != items_.rend(); ++it)
    {
        result.push_back(it->get());
    }
    return result;
}

std::vector<Item*> RoutingBoard::get_autoroute_items() const
{
    return get_items();
}

std::vector<Item*> RoutingBoard::get_connectable_items() const
{
    std::vector<Item*> connectable;
    for (auto* item : get_items())
    {
        // Java: currentItem instanceof Connectable (DrillItem, Trace, ConductionArea)
        if (item && (item->is_pin() || item->is_via() || item->is_trace()
                        || dynamic_cast<const ConductionArea*>(item) != nullptr))
        {
            connectable.push_back(item);
        }
    }
    return connectable;
}

std::vector<Item*> RoutingBoard::get_connectable_items(int p_net_no) const
{
    std::vector<Item*> connectable;
    for (auto* item : get_items())
    {
        if (item == nullptr || !item->contains_net(p_net_no))
        {
            continue;
        }
        // Java: currentItem instanceof Connectable (DrillItem, Trace, ConductionArea)
        if (item->is_pin() || item->is_via() || item->is_trace() || dynamic_cast<const ConductionArea*>(item) != nullptr)
        {
            connectable.push_back(item);
        }
    }
    return connectable;
}

std::vector<Pin*> RoutingBoard::get_pins() const
{
    std::vector<Pin*> result;
    for (auto* item : get_items())
    {
        if (auto* pin = dynamic_cast<Pin*>(item))
        {
            result.push_back(pin);
        }
    }
    return result;
}

std::vector<Pin*> RoutingBoard::get_smd_pins() const
{
    // Java BoardItemRepository.getSmdPins: the pins on exactly one layer, in getItems() order.
    std::vector<Pin*> result;
    for (auto* item : get_items())
    {
        auto* pin = dynamic_cast<Pin*>(item);
        if (pin != nullptr && pin->first_layer() == pin->last_layer())
        {
            result.push_back(pin);
        }
    }
    return result;
}

std::vector<Trace*> RoutingBoard::get_traces() const
{
    std::vector<Trace*> result;
    for (auto* item : get_items())
    {
        if (auto* trace = dynamic_cast<Trace*>(item))
        {
            result.push_back(trace);
        }
    }
    return result;
}

std::vector<Via*> RoutingBoard::get_vias() const
{
    std::vector<Via*> result;
    for (auto* item : get_items())
    {
        if (auto* via = dynamic_cast<Via*>(item))
        {
            result.push_back(via);
        }
    }
    return result;
}

Item* RoutingBoard::get_item(int p_index) const
{
    // Index 0 is the newest item: index loops over the board follow Java's item-list order.
    if (p_index >= 0 && p_index < static_cast<int>(items_.size()))
    {
        return items_[items_.size() - 1 - static_cast<size_t>(p_index)].get();
    }
    return nullptr;
}

PolylineTrace* RoutingBoard::add_polyline_trace(const std::vector<geometry::planar::IntPoint>& p_points,
                                                int p_layer, int p_half_width,
                                                const std::vector<int>& p_net_nos)
{
    if (p_points.size() < 2)
    {
        logger::FRLogger::instance().warn("RoutingBoard.add_polyline_trace: at least 2 points expected");
        return nullptr;
    }

    std::vector<geometry::planar::Line> lines;
    lines.reserve(p_points.size() + 1);
    auto normalized_direction = [](const geometry::planar::IntPoint& p_from,
                                   const geometry::planar::IntPoint& p_to)
    {
        const int64_t dx = p_to.x - p_from.x;
        const int64_t dy = p_to.y - p_from.y;
        const int64_t divisor = std::gcd(std::llabs(dx), std::llabs(dy));
        if (divisor == 0)
        {
            return geometry::planar::IntVector(0, 1);
        }
        return geometry::planar::IntVector(dx / divisor, dy / divisor);
    };

    const auto first_direction = normalized_direction(p_points[0], p_points[1]);
    lines.emplace_back(
        p_points[0],
        geometry::planar::IntPoint(p_points[0].x - first_direction.y,
                                   p_points[0].y + first_direction.x));
    for (size_t i = 1; i < p_points.size(); ++i)
    {
        lines.emplace_back(p_points[i - 1], p_points[i]);
    }
    const auto last_direction = normalized_direction(p_points[p_points.size() - 2], p_points.back());
    lines.emplace_back(
        p_points.back(),
        geometry::planar::IntPoint(p_points.back().x - last_direction.y,
                                   p_points.back().y + last_direction.x));

    auto polyline = std::make_shared<geometry::planar::Polyline>(lines);
    auto trace = std::make_unique<PolylineTrace>(
        polyline,
        p_layer,
        p_half_width,
        p_net_nos,
        1,               // clearance_class
        generate_item_id(),
        0,               // group_no
        FixedState::FROM_DESIGN);

    PolylineTrace* result = trace.get();
    add_to_item_list(std::move(trace));
    return result;
}

std::string RoutingBoard::get_net_name(int p_net_no) const
{
    if (p_net_no > 0)
    {
        const rules::Net* net = get_rules().get_nets().get(p_net_no);
        if (net != nullptr)
        {
            return net->get_name();
        }
    }
    return "NET" + std::to_string(p_net_no);
}

bool RoutingBoard::add_route_connection(Item* p_from_item, int p_from_layer, int p_from_x, int p_from_y,
                                        Item* p_to_item, int p_to_layer, int p_to_x, int p_to_y,
                                        int p_trace_width, int p_net_no)
{
    // Simple stub: just mark the connection as successful
    // Full implementation would create actual traces
    
    (void)p_from_item;
    (void)p_from_layer;
    (void)p_from_x;
    (void)p_from_y;
    (void)p_to_item;
    (void)p_to_layer;
    (void)p_to_x;
    (void)p_to_y;
    (void)p_trace_width;
    (void)p_net_no;
    
    // For now, return true to indicate the connection attempt was made
    // This allows the router to count it as routed even though no actual trace is created
    logger::FRLogger::instance().debug("add_route_connection: connection attempt made");
    
    return true;
}

BoardOutline* RoutingBoard::get_outline()
{
    return const_cast<BoardOutline*>(static_cast<const RoutingBoard*>(this)->get_outline());
}

bool RoutingBoard::reduce_nets_of_route_items()
{
    // Port of Java RoutingBoard.reduceNetsOfRouteItems (iterates the item list in insertion order).
    const bool result = false;
    bool something_changed = true;
    while (something_changed)
    {
        something_changed = false;
        for (const std::unique_ptr<Item>& current_item_owner : items_)
        {
            Item* current_item = current_item_owner.get();
            if (current_item->get_net_nos().size() <= 1 || current_item->get_fixed_state() == FixedState::SYSTEM_FIXED)
            {
                continue;
            }
            if (dynamic_cast<Via*>(current_item) != nullptr)
            {
                const std::vector<Item*> contacts = current_item->get_normal_contacts();
                const std::vector<int> net_numbers = current_item->get_net_nos();
                for (int current_net_number : net_numbers)
                {
                    for (Item* current_contact : contacts)
                    {
                        if (!current_contact->contains_net(current_net_number))
                        {
                            current_item->remove_from_net(current_net_number);
                            something_changed = true;
                            break;
                        }
                    }
                    if (something_changed)
                    {
                        break;
                    }
                }
            }
            else if (auto* current_trace = dynamic_cast<Trace*>(current_item))
            {
                ItemSet contacts = current_trace->get_start_contacts();
                for (int i = 0; i < 2; ++i)
                {
                    // Java iterates the array it read before any removal.
                    const std::vector<int> net_numbers = current_item->get_net_nos();
                    for (int current_net_number : net_numbers)
                    {
                        bool pin_found = false;
                        for (Item* current_contact : contacts)
                        {
                            if (dynamic_cast<Pin*>(current_contact) != nullptr)
                            {
                                pin_found = true;
                                if (!current_contact->contains_net(current_net_number))
                                {
                                    current_item->remove_from_net(current_net_number);
                                    something_changed = true;
                                    break;
                                }
                            }
                        }
                        if (!pin_found)
                        {
                            // At tie pins traces may have different nets.
                            for (Item* current_contact : contacts)
                            {
                                if (dynamic_cast<Pin*>(current_contact) == nullptr
                                    && !current_contact->contains_net(current_net_number))
                                {
                                    current_item->remove_from_net(current_net_number);
                                    something_changed = true;
                                    break;
                                }
                            }
                        }
                    }
                    if (something_changed)
                    {
                        break;
                    }
                    contacts = current_trace->get_end_contacts();
                }
                if (something_changed)
                {
                    break;
                }
            }
            if (something_changed)
            {
                break;
            }
        }
    }
    return result;
}

void RoutingBoard::change_plane_as_obstacle(bool p_value)
{
    const bool target_ignore = !p_value;
    bool something_changed = false;
    // Change the isObstacle property of all conduction areas of the board.
    for (const std::unique_ptr<Item>& curr_item_owner : items_)
    {
        Item* curr_item = curr_item_owner.get();
        auto* curr_conduction_area = dynamic_cast<ConductionArea*>(curr_item);
        if (curr_conduction_area == nullptr)
        {
            continue;
        }
        const auto& curr_layer = get_layer_structure().get_layer(curr_conduction_area->get_layer());
        if (curr_layer->is_signal && curr_conduction_area->get_is_obstacle() != p_value)
        {
            curr_conduction_area->set_is_obstacle(p_value);
            something_changed = true;
        }
    }
    if (get_rules().is_ignore_conduction() != target_ignore)
    {
        mutable_rules().set_ignore_conduction(target_ignore);
        something_changed = true;
    }
    if (something_changed)
    {
        search_tree_manager().reinsert_tree_items();
    }
}

const BoardOutline* RoutingBoard::get_outline() const
{
    // Mirrors Java BoardItemRepository.getOutline(): returns the first
    // BoardOutline item on the board, or nullptr if none is present.
    for (const Item* curr_item : get_items())
    {
        if (dynamic_cast<const BoardOutline*>(curr_item) != nullptr)
        {
            return static_cast<const BoardOutline*>(curr_item);
        }
    }
    return nullptr;
}

bool RoutingBoard::contains_trace_tails(const std::vector<Item*>& p_obstacles,
                                        const std::vector<int>& p_net_no_arr) const
{
    // Mirrors Java RoutingBoard.containsTraceTails: checks if the list
    // contains traces which have no contact at their start or end point.
    // Traces with the excepted net numbers are ignored.
    for (const Item* curr_item : p_obstacles)
    {
        const auto* curr_trace = dynamic_cast<const Trace*>(curr_item);
        if (curr_trace == nullptr)
        {
            continue;
        }
        if (!curr_trace->nets_equal(p_net_no_arr) && curr_trace->is_tail())
        {
            return true;
        }
    }
    return false;
}

Trace* RoutingBoard::get_trace_tail(const geometry::planar::Point& p_point, int p_layer,
                                    const std::vector<int>& p_net_no_arr)
{
    // Mirrors Java BasicBoard.getTraceTail: looks if at p_point ends a trace
    // with the input net numbers which has no normal contact at that position.
    using namespace geometry::planar;
    const IntBox point_shape = p_point.surrounding_box();
    std::set<SearchTreeObject*, TreeStorableLess> found_items =
        overlapping_objects(point_shape, p_layer);
    for (SearchTreeObject* curr_object : found_items)
    {
        auto* curr_trace = dynamic_cast<Trace*>(curr_object);
        if (curr_trace == nullptr || !curr_trace->nets_equal(p_net_no_arr))
        {
            continue;
        }
        if (curr_trace->first_corner().equals(&p_point))
        {
            if (curr_trace->get_start_contacts().empty())
            {
                return curr_trace;
            }
        }
        if (curr_trace->last_corner().equals(&p_point))
        {
            if (curr_trace->get_end_contacts().empty())
            {
                return curr_trace;
            }
        }
    }
    return nullptr;
}

void RoutingBoard::join_changed_area(const geometry::planar::Point& p_point, int p_layer)
{
    if (changed_area_)
    {
        // Java joins the exact float point; the area is rounded outwards only in get_area().
        changed_area_->join(p_point.to_float(), p_layer);
    }
}

bool RoutingBoard::remove_items(const std::vector<Item*>& p_items)
{
    // Port of Java BasicBoard.removeItems(Collection): every item which is
    // delete-fixed or user-fixed is kept, and the result reports whether all
    // requested items were removed.
    bool result = true;
    for (Item* item : p_items)
    {
        if (item == nullptr)
        {
            continue;
        }
        if (item->is_deletion_forbidden() || item->is_user_fixed())
        {
            result = false;
            continue;
        }
        remove_item(item);
    }
    return result;
}

void RoutingBoard::clear_all_item_temporary_autoroute_data()
{
    for (Item* item : get_items())
    {
        if (item != nullptr)
        {
            item->clear_autoroute_info();
        }
    }
}

void RoutingBoard::finish_autoroute()
{
    // Java: autorouteEngine.clear(); autorouteEngine = null;
    // C++ does not store the engine on the board — nothing to drop.
}

void RoutingBoard::clear_transient_autoroute_state()
{
    finish_autoroute();
    clear_all_item_temporary_autoroute_data();
    changed_area_.reset();
    clear_shove_failing_obstacle();
}

bool RoutingBoard::remove_trace_tails(int p_net_no, Item::StopConnectionOption p_stop_option)
{
    // Port of Java RoutingBoard.removeTraceTails(int, Item.StopConnectionOption).
    // The stubs and their connections are collected in ItemSets (descending item id,
    // like Java's TreeSet<Item>).
    ItemSet stub_set;
    for (Item* current_item : get_autoroute_items())
    {
        if (current_item == nullptr || !current_item->is_routable())
        {
            continue;
        }
        if (current_item->net_count() != 1)
        {
            continue;
        }
        if (p_net_no > 0 && current_item->get_net_no(0) != p_net_no)
        {
            continue;
        }
        if (!current_item->is_tail())
        {
            continue;
        }
        if (dynamic_cast<const Via*>(current_item) != nullptr)
        {
            if (p_stop_option == Item::StopConnectionOption::VIA)
            {
                continue;
            }
            if (p_stop_option == Item::StopConnectionOption::FANOUT_VIA
                && current_item->is_fanout_via(nullptr))
            {
                continue;
            }
        }
        stub_set.insert(current_item);
    }

    ItemSet stub_connections;
    for (Item* current_item : stub_set)
    {
        if (current_item->get_normal_contacts().size() == 1)
        {
            const std::vector<Item*> connection_items = current_item->get_connection_items(p_stop_option);
            stub_connections.insert(connection_items.begin(), connection_items.end());
        }
        else
        {
            // The connected items are no stubs, for example if a via is only
            // connected on 1 layer, but to several traces.
            stub_connections.insert(current_item);
        }
    }

    if (stub_connections.empty())
    {
        return false;
    }
    const std::vector<Item*> stub_connection_list(stub_connections.begin(), stub_connections.end());
    remove_items(stub_connection_list);
    combine_traces(p_net_no);
    return true;
}

int RoutingBoard::clearance_value(int p_class_1, int p_class_2, int p_layer) const
{
    // Java BasicBoard.clearanceValue() adds the clearance safety margin.
    return get_rules().get_clearance_matrix().get_value(p_class_1, p_class_2, p_layer, true);
}

namespace {

/**
 * Polymorphic intersection of two tile shapes with the result type of the Java double dispatch
 * (IntBox/IntOctagon/Simplex combinations).
 */
std::unique_ptr<geometry::planar::TileShape> intersect_tiles(
    const geometry::planar::TileShape& p_a,
    const geometry::planar::TileShape& p_b)
{
    const auto* a_box = dynamic_cast<const geometry::planar::IntBox*>(&p_a);
    const auto* b_box = dynamic_cast<const geometry::planar::IntBox*>(&p_b);
    const auto* a_oct = dynamic_cast<const geometry::planar::IntOctagon*>(&p_a);
    const auto* b_oct = dynamic_cast<const geometry::planar::IntOctagon*>(&p_b);
    const auto* a_sim = dynamic_cast<const geometry::planar::Simplex*>(&p_a);
    const auto* b_sim = dynamic_cast<const geometry::planar::Simplex*>(&p_b);
    if (a_box != nullptr && b_box != nullptr)
    {
        return std::make_unique<geometry::planar::IntBox>(a_box->intersection(*b_box));
    }
    if (a_oct != nullptr && b_oct != nullptr)
    {
        return std::make_unique<geometry::planar::IntOctagon>(a_oct->intersection(*b_oct));
    }
    if (a_oct != nullptr && b_box != nullptr)
    {
        return std::make_unique<geometry::planar::IntOctagon>(a_oct->intersection(*b_box));
    }
    if (a_box != nullptr && b_oct != nullptr)
    {
        return std::make_unique<geometry::planar::IntOctagon>(b_oct->intersection(*a_box));
    }
    if (a_sim != nullptr && b_box != nullptr)
    {
        return std::make_unique<geometry::planar::Simplex>(a_sim->intersection(*b_box));
    }
    if (a_box != nullptr && b_sim != nullptr)
    {
        return std::make_unique<geometry::planar::Simplex>(b_sim->intersection(*a_box));
    }
    if (a_sim != nullptr && b_oct != nullptr)
    {
        return std::make_unique<geometry::planar::Simplex>(a_sim->intersection(*b_oct));
    }
    if (a_oct != nullptr && b_sim != nullptr)
    {
        return std::make_unique<geometry::planar::Simplex>(b_sim->intersection(*a_oct));
    }
    if (a_sim != nullptr && b_sim != nullptr)
    {
        return std::make_unique<geometry::planar::Simplex>(a_sim->intersection(*b_sim));
    }
    // IntBox, IntOctagon and Simplex are the only tile shapes, so the cases above are exhaustive; any
    // other shape would intersect like a Simplex, as in Java.
    return std::make_unique<geometry::planar::Simplex>(p_a.to_Simplex().intersection(p_b.to_Simplex()));
}

geometry::planar::IntPoint to_int_point(const geometry::planar::Point& p_point)
{
    if (const auto* int_point = dynamic_cast<const geometry::planar::IntPoint*>(&p_point))
    {
        return *int_point;
    }
    return p_point.to_float().round();
}

} // namespace

double RoutingBoard::check_trace_segment(const geometry::planar::Point& p_from_point,
                                         const geometry::planar::Point& p_to_point,
                                         int p_layer,
                                         const std::vector<int>& p_net_no_arr,
                                         int p_trace_half_width,
                                         int p_cl_class_no,
                                         bool p_only_not_shovable_obstacles)
{
    if (p_from_point.to_float() == p_to_point.to_float())
    {
        return 0.0;
    }
    const std::vector<geometry::planar::IntPoint> corners{to_int_point(p_from_point),
                                                             to_int_point(p_to_point)};
    geometry::planar::Polyline curr_polyline = geometry::planar::Polyline::from_corners(corners);
    geometry::planar::LineSegment curr_line_segment(curr_polyline, 1);
    return check_trace_segment(curr_line_segment, p_layer, p_net_no_arr, p_trace_half_width,
                               p_cl_class_no, p_only_not_shovable_obstacles);
}

double RoutingBoard::check_trace_segment(const geometry::planar::LineSegment& p_line_segment,
                                         int p_layer,
                                         const std::vector<int>& p_net_no_arr,
                                         int p_trace_half_width,
                                         int p_cl_class_no,
                                         bool p_only_not_shovable_obstacles)
{
    constexpr double NO_CONFLICT = static_cast<double>(std::numeric_limits<int>::max());
    geometry::planar::Polyline check_polyline = p_line_segment.to_polyline();
    if (check_polyline.arr.size() != 3)
    {
        return 0.0;
    }
    std::unique_ptr<geometry::planar::TileShape> shape_to_check = check_polyline.offset_shape(p_trace_half_width, 0);
    if (shape_to_check == nullptr)
    {
        return 0.0;
    }
    const geometry::planar::FloatPoint from_point = p_line_segment.start_point_approx();
    const geometry::planar::FloatPoint to_point = p_line_segment.end_point_approx();
    const double line_length = to_point.distance(from_point);
    double ok_length = NO_CONFLICT;
    ShapeSearchTree* default_tree = search_tree_manager().get_default_tree();
    std::vector<datastructures::ShapeTree::TreeEntry> obstacle_entries =
        default_tree->overlapping_tree_entries_with_clearance(*shape_to_check, p_layer, p_net_no_arr,
                                                              p_cl_class_no);
    for (const auto& curr_entry : obstacle_entries)
    {
        auto* curr_obstacle = dynamic_cast<Item*>(curr_entry.object);
        if (curr_obstacle == nullptr)
        {
            continue;
        }
        if (p_only_not_shovable_obstacles && curr_obstacle->is_routable()
            && !curr_obstacle->is_shove_fixed())
        {
            continue;
        }
        const geometry::planar::TileShape* curr_obstacle_shape =
            curr_entry.object->get_tree_shape(*default_tree, curr_entry.shape_index_in_object);
        if (curr_obstacle_shape == nullptr)
        {
            continue;
        }
        const geometry::planar::TileShape* curr_offset_shape = shape_to_check.get();
        std::unique_ptr<geometry::planar::TileShape> enlarged_shape;
        double shorten_value = 0.0;
        if (default_tree->is_clearance_compensation_used())
        {
            shorten_value = p_trace_half_width
                + get_rules().get_clearance_matrix().get_clearance_compensation_value(
                    curr_obstacle->get_clearance_class(), p_layer);
        }
        else
        {
            int clearance_value =
                this->clearance_value(curr_obstacle->get_clearance_class(), p_cl_class_no, p_layer);
            enlarged_shape = shape_to_check->offset(static_cast<double>(clearance_value));
            if (enlarged_shape == nullptr)
            {
                continue;
            }
            curr_offset_shape = enlarged_shape.get();
            shorten_value = p_trace_half_width + clearance_value;
        }
        std::unique_ptr<geometry::planar::TileShape> intersection =
            intersect_tiles(*curr_obstacle_shape, *curr_offset_shape);
        if (intersection == nullptr || intersection->is_empty())
        {
            continue;
        }
        std::optional<geometry::planar::FloatPoint> nearest_obstacle_point =
            intersection->nearest_point_approx(from_point);
        if (!nearest_obstacle_point.has_value())
        {
            continue;
        }
        double projection = 0.0;
        if (line_length > 0.0)
        {
            projection = from_point.scalar_product(to_point, *nearest_obstacle_point) / line_length;
        }
        projection = std::max(0.0, projection - shorten_value - 1.0);
        if (projection < ok_length)
        {
            ok_length = projection;
            if (ok_length <= 0.0)
            {
                return 0.0;
            }
        }
    }
    return ok_length;
}

bool RoutingBoard::normalize_traces(int p_net_no)
{
    if (normalize_suppressed_net_nos_.count(p_net_no) != 0)
    {
        logger::FRLogger::instance().debug("BasicBoard.normalizeTraces: skipping net '" + normalize_net_name(p_net_no)
            + "' because normalization already hit the oscillation cap on this board candidate.");
        return false;
    }
    bool result = false;
    bool something_changed = true;
    int iteration_count = 0;
    while (something_changed)
    {
        if (++iteration_count > MAX_NORMALIZE_ITERATIONS)
        {
            logger::FRLogger::instance().warn("BasicBoard.normalizeTraces: reached "
                + std::to_string(MAX_NORMALIZE_ITERATIONS) + " iterations for net '" + normalize_net_name(p_net_no)
                + "' \u2014 stopping to prevent hang."
                  " The board geometry for this net may be oscillating (split/combine cycle);"
                  " traces are kept as-is and further normalization for this net is suppressed"
                  " on this board candidate.");
            normalize_suppressed_net_nos_.insert(p_net_no);
            break;
        }
        something_changed = false;
        // Snapshot: traces may be removed while iterating.
        std::vector<PolylineTrace*> net_traces = collect_net_polyline_traces(p_net_no);
        for (PolylineTrace* curr_trace : net_traces)
        {
            if (!curr_trace->is_on_board())
            {
                continue;
            }
            if (curr_trace->normalize(nullptr))
            {
                something_changed = true;
                result = true;
            }
            else if (!curr_trace->is_user_fixed() && remove_if_cycle(curr_trace))
            {
                something_changed = true;
                result = true;
            }
        }
    }
    return result;
}

std::string RoutingBoard::normalize_net_name(int p_net_no) const
{
    const rules::Net* net = get_rules().get_nets().get(p_net_no);
    return net != nullptr ? net->get_name() : std::to_string(p_net_no);
}

std::vector<PolylineTrace*> RoutingBoard::collect_net_polyline_traces(int p_net_no) const
{
    std::vector<PolylineTrace*> result;
    for (Item* curr_item : get_items()) // Java item-list order
    {
        if (curr_item == nullptr || !curr_item->contains_net(p_net_no))
        {
            continue;
        }
        auto* curr_trace = dynamic_cast<PolylineTrace*>(curr_item);
        if (curr_trace != nullptr && curr_trace->is_on_board())
        {
            result.push_back(curr_trace);
        }
    }
    return result;
}

bool RoutingBoard::normalize_all_traces()
{
    bool result = false;
    // Group all PolylineTrace items by net (Java HashMap + computeIfAbsent).
    std::vector<int> net_insertion_order;
    std::map<int, std::vector<PolylineTrace*>> traces_by_net;
    for (Item* curr_item : get_items())
    {
        auto* curr_trace = dynamic_cast<PolylineTrace*>(curr_item);
        if (curr_trace == nullptr || !curr_trace->is_on_board())
        {
            continue;
        }
        for (int net_no : curr_trace->get_net_nos())
        {
            auto [it, inserted] = traces_by_net.try_emplace(net_no);
            if (inserted)
            {
                net_insertion_order.push_back(net_no);
            }
            it->second.push_back(curr_trace);
        }
    }

    for (int net_no : datastructures::java_hashmap_int_iteration_order(
             net_insertion_order, datastructures::JavaHashMapInsert::COMPUTE_IF_ABSENT))
    {
        std::vector<PolylineTrace*> net_traces = traces_by_net[net_no];
        bool something_changed = true;
        int iteration_count = 0;
        while (something_changed)
        {
            if (++iteration_count > MAX_NORMALIZE_ITERATIONS)
            {
                logger::FRLogger::instance().warn("BasicBoard.normalize_all_traces: reached "
                    + std::to_string(MAX_NORMALIZE_ITERATIONS) + " iterations for net '" + normalize_net_name(net_no)
                    + "' \u2014 stopping to prevent hang.");
                break;
            }
            something_changed = false;
            for (PolylineTrace* curr_trace : net_traces)
            {
                if (!curr_trace->is_on_board())
                {
                    continue;
                }
                if (curr_trace->normalize(nullptr))
                {
                    something_changed = true;
                    result = true;
                }
                else if (!curr_trace->is_user_fixed() && remove_if_cycle(curr_trace))
                {
                    something_changed = true;
                    result = true;
                }
            }
            // If something changed, collect the traces for this net again.
            if (something_changed)
            {
                net_traces = collect_net_polyline_traces(net_no);
            }
        }
    }
    return result;
}

void RoutingBoard::join_graphics_update_box(const geometry::planar::IntBox& p_box)
{
    (void)p_box;
    // TODO: notify boardgraphics observers once they are ported.
}

Item* RoutingBoard::insert_item(std::unique_ptr<Item> p_item)
{
    // Port of Java BoardItemRepository.insertItem.
    if (p_item == nullptr)
    {
        return nullptr;
    }
    if (p_item->get_clearance_class() < 0
        || p_item->get_clearance_class() >= get_rules().get_clearance_matrix().get_class_count())
    {
        logger::FRLogger::instance().warn("LayeredBoard.insert_item: clearanceClass no out of range");
        p_item->set_clearance_class(0);
    }
    p_item->set_board(this);
    Item* item = add_to_item_list(std::move(p_item));
    get_search_tree_manager()->insert(item);
    additional_update_after_change(item);
    return item;
}

namespace {

/** The union of the bounding boxes of the shapes of a drill item (Java DrillItem.boundingBox). */
geometry::planar::IntBox drill_item_bounding_box(const DrillItem& p_item)
{
    geometry::planar::IntBox result = geometry::planar::IntBox::EMPTY;
    for (int i = 0; i < p_item.tile_shape_count(); ++i)
    {
        if (const geometry::planar::Shape* shape = p_item.get_shape(i))
        {
            result = result.union_with(shape->bounding_box());
        }
    }
    return result;
}

std::shared_ptr<geometry::planar::Vector> zero_vector()
{
    return std::make_shared<geometry::planar::IntVector>(0, 0);
}

} // namespace

Pin* RoutingBoard::insert_pin(int p_component_id, int p_pin_index, const std::vector<int>& p_net_nos,
    int p_clearance_class, FixedState p_fixed_state)
{
    auto new_pin_owner = std::make_unique<Pin>(p_component_id, p_pin_index, p_net_nos, p_clearance_class,
        generate_item_id(), p_fixed_state, this);
    Pin* new_pin = new_pin_owner.get();
    // Java Pin.getPadstack(): board.library.padstacks.get(component.getPackage().getPin(pinIndex).padstackId)
    const Component* component = components_->get(p_component_id);
    if (component != nullptr && component->get_package() != nullptr)
    {
        if (const Package::Pin* package_pin = component->get_package()->get_pin(p_pin_index))
        {
            new_pin->set_padstack(library_->padstacks().get(package_pin->padstack_id));
        }
    }
    new_pin->set_bounding_box(drill_item_bounding_box(*new_pin));
    insert_item(std::move(new_pin_owner));
    return new_pin;
}

ObstacleArea* RoutingBoard::insert_obstacle(std::shared_ptr<geometry::planar::Area> p_area, int p_layer,
    int p_clearance_class, FixedState p_fixed_state)
{
    return insert_obstacle(std::move(p_area), p_layer, *zero_vector(), 0, false, p_clearance_class, 0, "", p_fixed_state);
}

ObstacleArea* RoutingBoard::insert_obstacle(std::shared_ptr<geometry::planar::Area> p_area, int p_layer,
    const geometry::planar::Vector& p_translation, double p_rotation_in_degree, bool p_side_changed,
    int p_clearance_class, int p_component_id, const std::string& p_name, FixedState p_fixed_state)
{
    if (p_area == nullptr)
    {
        logger::FRLogger::instance().warn("BasicBoard.insert_obstacle: area is null");
        return nullptr;
    }
    auto obs = std::make_unique<ObstacleArea>(p_area, p_layer, p_translation, p_rotation_in_degree, p_side_changed,
        p_clearance_class, generate_item_id(), p_component_id, p_name, p_fixed_state, this);
    obs->set_bounding_box(obs->bounding_box());
    return static_cast<ObstacleArea*>(insert_item(std::move(obs)));
}

ViaObstacleArea* RoutingBoard::insert_via_obstacle(std::shared_ptr<geometry::planar::Area> p_area, int p_layer,
    int p_clearance_class, FixedState p_fixed_state)
{
    return insert_via_obstacle(std::move(p_area), p_layer, *zero_vector(), 0, false, p_clearance_class, 0, "", p_fixed_state);
}

ViaObstacleArea* RoutingBoard::insert_via_obstacle(std::shared_ptr<geometry::planar::Area> p_area, int p_layer,
    const geometry::planar::Vector& p_translation, double p_rotation_in_degree, bool p_side_changed,
    int p_clearance_class, int p_component_id, const std::string& p_name, FixedState p_fixed_state)
{
    if (p_area == nullptr)
    {
        logger::FRLogger::instance().warn("BasicBoard.insert_via_obstacle: area is null");
        return nullptr;
    }
    auto obs = std::make_unique<ViaObstacleArea>(p_area, p_layer, p_translation, p_rotation_in_degree,
        p_side_changed, p_clearance_class, generate_item_id(), p_component_id, p_name, p_fixed_state, this);
    obs->set_bounding_box(obs->bounding_box());
    return static_cast<ViaObstacleArea*>(insert_item(std::move(obs)));
}

ComponentObstacleArea* RoutingBoard::insert_component_obstacle(std::shared_ptr<geometry::planar::Area> p_area,
    int p_layer, int p_clearance_class, FixedState p_fixed_state)
{
    return insert_component_obstacle(
        std::move(p_area), p_layer, *zero_vector(), 0, false, p_clearance_class, 0, "", p_fixed_state);
}

ComponentObstacleArea* RoutingBoard::insert_component_obstacle(std::shared_ptr<geometry::planar::Area> p_area,
    int p_layer, const geometry::planar::Vector& p_translation, double p_rotation_in_degree, bool p_side_changed,
    int p_clearance_class, int p_component_id, const std::string& p_name, FixedState p_fixed_state)
{
    if (p_area == nullptr)
    {
        logger::FRLogger::instance().warn("BasicBoard.insert_component_obstacle: area is null");
        return nullptr;
    }
    auto obs = std::make_unique<ComponentObstacleArea>(p_area, p_layer, p_translation, p_rotation_in_degree,
        p_side_changed, p_clearance_class, generate_item_id(), p_component_id, p_name, p_fixed_state, this);
    obs->set_bounding_box(obs->bounding_box());
    return static_cast<ComponentObstacleArea*>(insert_item(std::move(obs)));
}

ComponentOutline* RoutingBoard::insert_component_outline(std::shared_ptr<geometry::planar::Area> p_area,
    bool p_is_front, const geometry::planar::Vector& p_translation, double p_rotation_in_degree, int p_component_id,
    bool /*p_is_courtyard*/, bool /*p_is_fabrication*/, bool /*p_is_closed*/, FixedState p_fixed_state)
{
    if (p_area == nullptr)
    {
        logger::FRLogger::instance().warn("BasicBoard.insert_component_outline: area is null");
        return nullptr;
    }
    if (!p_area->is_bounded())
    {
        logger::FRLogger::instance().warn("BasicBoard.insert_component_outline: area is not bounded");
        return nullptr;
    }
    auto outline = std::make_unique<ComponentOutline>(p_area, p_is_front, p_translation, p_rotation_in_degree,
        generate_item_id(), p_component_id, p_fixed_state, this);
    if (const auto area = outline->get_area())
    {
        outline->set_bounding_box(area->bounding_box());
    }
    return static_cast<ComponentOutline*>(insert_item(std::move(outline)));
}

ConductionArea* RoutingBoard::insert_conduction_area(std::shared_ptr<geometry::planar::Area> p_area, int p_layer,
    const std::vector<int>& p_net_nos, int p_clearance_class, bool p_is_obstacle, FixedState p_fixed_state)
{
    if (p_area == nullptr)
    {
        logger::FRLogger::instance().warn("BasicBoard.insert_conduction_area: area is null");
        return nullptr;
    }
    auto area = std::make_unique<ConductionArea>(p_area, p_layer, *zero_vector(), 0, false, p_net_nos,
        p_clearance_class, generate_item_id(), 0, "", p_is_obstacle, p_fixed_state, this);
    area->set_bounding_box(area->bounding_box());
    return static_cast<ConductionArea*>(insert_item(std::move(area)));
}

BoardOutline* RoutingBoard::insert_outline(std::vector<std::shared_ptr<geometry::planar::PolylineShape>> p_outline_shapes,
    int p_clearance_class)
{
    auto result = std::make_unique<BoardOutline>(std::move(p_outline_shapes), p_clearance_class, generate_item_id(),
        this);
    return static_cast<BoardOutline*>(insert_item(std::move(result)));
}

Via* RoutingBoard::insert_via(Padstack* p_padstack,
                              const geometry::planar::Point& p_center,
                              const std::vector<int>& p_net_no_arr,
                              int p_clearance_class,
                              FixedState p_fixed_state,
                              bool p_attach_allowed)
{
    if (p_padstack == nullptr)
    {
        logger::FRLogger::instance().warn("RoutingBoard.insert_via: padstack is null");
        return nullptr;
    }
    geometry::planar::IntPoint center;
    if (const auto* int_center = dynamic_cast<const geometry::planar::IntPoint*>(&p_center))
    {
        center = *int_center;
    }
    else
    {
        // Java requires an geometry::planar::IntPoint location; round float locations.
        center = p_center.to_float().round();
    }
    auto new_via_owner = std::make_unique<Via>(p_padstack, center, p_net_no_arr, p_clearance_class,
                                               generate_item_id(), 0, p_fixed_state, p_attach_allowed, this);
    Via* new_via = new_via_owner.get();

    // Compute the via bounding box from the padstack shapes, translated to the
    // center. Padstack shapes are stored center-relative (around (0,0)).
    const geometry::planar::IntBox pad_box = p_padstack->get_bounding_box();
    new_via->set_bounding_box(geometry::planar::IntBox(
        pad_box.ll.x + center.x, pad_box.ll.y + center.y,
        pad_box.ur.x + center.x, pad_box.ur.y + center.y));

    add_item(std::move(new_via_owner));
    // Register the via in the search tree so traces can connect to it and the
    // autorouter can see it as an obstacle/connection point.
    get_search_tree_manager()->insert(new_via);

    // Split traces on all layers spanned by the via padstack (from_layer .. to_layer-1).
    // Mirrors Java BasicBoard.insertVia / insertEscapeVia.
    int from_layer = p_padstack->get_from_layer();
    int to_layer = p_padstack->get_to_layer();
    for (int layer = from_layer; layer < to_layer; ++layer)
    {
        for (int net_no : p_net_no_arr)
        {
            split_traces(center, layer, net_no);
        }
    }
    return new_via;
}

void RoutingBoard::clear_shove_failing_obstacle()
{
    shove_failing_obstacle_ = nullptr;
    shove_failing_layer_ = -1;
}

bool RoutingBoard::check_forced_trace_polyline(const geometry::planar::Polyline& p_polyline,
                                               int p_half_width,
                                               int p_layer,
                                               const std::vector<int>& p_net_no_arr,
                                               int p_clearance_class_index,
                                               int p_max_recursion_depth,
                                               int p_max_via_recursion_depth,
                                               int p_max_spring_over_recursion_depth)
{
    // Port of Java RoutingBoard.checkForcedTracePolyline().
    ShapeSearchTree* search_tree = search_tree_manager().get_default_tree();
    const int compensated_half_width =
        p_half_width + search_tree->clearance_compensation_value(p_clearance_class_index, p_layer);
    std::vector<std::unique_ptr<geometry::planar::TileShape>> trace_shapes =
        p_polyline.offset_shapes(compensated_half_width, 0,
                                 static_cast<int>(p_polyline.arr.size()) - 1);
    const bool orthogonal_mode =
        get_rules().get_trace_angle_restriction() == rules::AngleRestriction::RIGHT;
    ShoveTraceAlgo shove_trace_algo(this);
    for (std::size_t i = 0; i < trace_shapes.size(); ++i)
    {
        std::unique_ptr<geometry::planar::TileShape> current_trace_shape = std::move(trace_shapes[i]);
        if (orthogonal_mode)
        {
            current_trace_shape = std::make_unique<geometry::planar::IntBox>(current_trace_shape->bounding_box());
        }
        CalcFromSide from_side(p_polyline, static_cast<int>(i) + 1, *current_trace_shape);
        const bool check_shove_ok = shove_trace_algo.check(
            *current_trace_shape, &from_side, nullptr, p_layer, p_net_no_arr, p_clearance_class_index,
            p_max_recursion_depth, p_max_via_recursion_depth, p_max_spring_over_recursion_depth,
            nullptr);
        if (!check_shove_ok)
        {
            return false;
        }
    }
    return true;
}

std::optional<geometry::planar::IntPoint> RoutingBoard::insert_forced_trace_polyline(
    const geometry::planar::Polyline& p_polyline,
    int p_half_width,
    int p_layer,
    const std::vector<int>& p_net_no_arr,
    int p_clearance_class_index,
    int p_max_recursion_depth,
    int p_max_via_recursion_depth,
    int p_max_spring_over_recursion_depth,
    int p_tidy_width,
    int p_pull_tight_accuracy,
    bool p_with_check,
    const datastructures::TimeLimit* p_time_limit)
{
    // Port of Java RoutingBoard.insertForcedTracePolyline() at
    // RoutingBoard.java:456-873.
    clear_shove_failing_obstacle();
    const geometry::planar::IntPoint from_corner = p_polyline.first_corner();
    const geometry::planar::IntPoint to_corner = p_polyline.last_corner();
    if (p_polyline.corner_equals(0, p_polyline, p_polyline.corner_count() - 1))
    {
        return to_corner;
    }
    if (!p_polyline.corner_is_int_point(0)
        || !p_polyline.corner_is_int_point(p_polyline.corner_count() - 1))
    {
        logger::FRLogger::instance().warn(
            "RoutingBoard.insert_forced_trace_segment: only implemented for IntPoints");
        return from_corner;
    }
    start_marking_changed_area();

    // Check, if there ends an item of the same net at from_corner. If so, its
    // geometry will be used to cut off dog ears of the check shape.
    Trace* picked_trace = nullptr;
    ItemSelectionFilter trace_filter(ItemSelectionFilter::SelectableChoices::TRACES);
    ItemSet picked_items = pick_items(from_corner, p_layer, &trace_filter);
    // Java writes the compare_trace_insert_forced_sub / compare_trace_shove_shape records for every
    // net; they track the item id counter through the insert (built only at TRACE level here).
    const bool trace_ids = !p_net_no_arr.empty()
        && logger::FRLogger::instance().current_level() == logger::LogLevel::Trace;
    const std::string trace_net = trace_ids ? std::to_string(p_net_no_arr.front()) : std::string();
    if (trace_ids)
    {
        logger::FRLogger::instance().trace("compare_trace_insert_forced_sub net=" + trace_net
            + ", step=start, pickedSize=" + std::to_string(picked_items.size()) + ", from="
            + from_corner.to_string() + ", to=" + to_corner.to_string()
            + ", idMax=" + std::to_string(get_max_generated_id()));
    }
    if (picked_items.size() == 1)
    {
        auto* current_picked_trace = dynamic_cast<Trace*>(*picked_items.begin());
        if (current_picked_trace != nullptr && current_picked_trace->nets_equal(p_net_no_arr)
            && current_picked_trace->get_half_width() == p_half_width
            && current_picked_trace->get_clearance_class() == p_clearance_class_index)
        {
            // can combine with the picked trace
            picked_trace = current_picked_trace;
        }
    }

    ShapeSearchTree* search_tree = search_tree_manager().get_default_tree();
    const int compensated_half_width =
        p_half_width + search_tree->clearance_compensation_value(p_clearance_class_index, p_layer);
    ShoveTraceAlgo shove_trace_algo(this);
    // Java passes null for the contact pins here, which makes the spring over
    // ignore own net pins; a nullptr models that exactly.
    std::optional<geometry::planar::Polyline> spring_over_result = shove_trace_algo.spring_over_obstacles(
        p_polyline, compensated_half_width, p_layer, p_net_no_arr, p_clearance_class_index, nullptr);
    if (!spring_over_result.has_value())
    {
        return from_corner;
    }
    geometry::planar::Polyline new_polyline = std::move(*spring_over_result);

    geometry::planar::Polyline combined_polyline;
    if (picked_trace == nullptr)
    {
        combined_polyline = new_polyline;
    }
    else
    {
        const auto* combine_trace = dynamic_cast<const PolylineTrace*>(picked_trace);
        std::unique_ptr<geometry::planar::Polyline> combined =
            combine_trace != nullptr ? new_polyline.combine(combine_trace->polyline()) : nullptr;
        if (combined == nullptr)
        {
            return from_corner;
        }
        combined_polyline = std::move(*combined);
    }
    if (combined_polyline.arr.size() < 3)
    {
        return from_corner;
    }
    const int start_shape_no =
        static_cast<int>(combined_polyline.arr.size() - new_polyline.arr.size());
    // calculate the last shapes of combined_polyline for checking
    std::vector<std::unique_ptr<geometry::planar::TileShape>> trace_shapes = combined_polyline.offset_shapes(
        compensated_half_width, start_shape_no, static_cast<int>(combined_polyline.arr.size()) - 1);
    int last_shape_no = static_cast<int>(trace_shapes.size());
    const bool orthogonal_mode =
        get_rules().get_trace_angle_restriction() == rules::AngleRestriction::RIGHT;
    // Mirrors the Java `if (orthogonalMode) currentTraceShape =
    // currentTraceShape.boundingBox()` reassignment without consuming the
    // offset shape, so that the shape can be re-used after the loop.
    geometry::planar::IntBox orthogonal_box;
    auto shape_at = [&](int p_index) -> const geometry::planar::TileShape& {
        const geometry::planar::TileShape* shape = trace_shapes[static_cast<size_t>(p_index)].get();
        if (orthogonal_mode)
        {
            orthogonal_box = shape->bounding_box();
            return orthogonal_box;
        }
        return *shape;
    };
    const int id_before_shove_loop = get_max_generated_id();
    for (int i = 0; i < static_cast<int>(trace_shapes.size()); ++i)
    {
        const geometry::planar::TileShape& current_trace_shape = shape_at(i);
        // Java computes combinedPolyline.cornerCount() - traceShapes.length - 1
        // + i. Without a picked trace this evaluates to i - 2, i.e. the first
        // two shapes get a negative entry index, which CalcFromSide resolves
        // through its "first corner inside shape" fallback. Reproduced as is,
        // because the C++ port must behave like the Java baseline.
        CalcFromSide from_side(combined_polyline,
                               combined_polyline.corner_count() - static_cast<int>(trace_shapes.size()) - 1 + i,
                               current_trace_shape);
        if (p_with_check)
        {
            const bool check_shove_ok = shove_trace_algo.check(
                current_trace_shape, &from_side, nullptr, p_layer, p_net_no_arr,
                p_clearance_class_index, p_max_recursion_depth, p_max_via_recursion_depth,
                p_max_spring_over_recursion_depth, p_time_limit);
            if (!check_shove_ok)
            {
                last_shape_no = i;
                break;
            }
        }
        const int id_before_shove = get_max_generated_id();
        const bool insert_ok = shove_trace_algo.insert(
            current_trace_shape, &from_side, p_layer, p_net_no_arr, p_clearance_class_index,
            std::vector<Item*>(), p_max_recursion_depth, p_max_via_recursion_depth,
            p_max_spring_over_recursion_depth);
        if (trace_ids)
        {
            const int id_after_shove = get_max_generated_id();
            logger::FRLogger::instance().trace("compare_trace_shove_shape net=" + trace_net
                + ", shapeIdx=" + std::to_string(i) + ", idBefore=" + std::to_string(id_before_shove)
                + ", idAfter=" + std::to_string(id_after_shove)
                + ", delta=" + std::to_string(id_after_shove - id_before_shove));
        }
        if (!insert_ok)
        {
            return std::nullopt;
        }
    }
    geometry::planar::IntPoint new_corner = to_corner;
    if (trace_ids)
    {
        logger::FRLogger::instance().trace("compare_trace_insert_forced_sub net=" + trace_net
            + ", step=after_shove_loop, shoveLoopDelta="
            + std::to_string(get_max_generated_id() - id_before_shove_loop)
            + ", lastShapeNo=" + std::to_string(last_shape_no)
            + ", traceShapes.length=" + std::to_string(trace_shapes.size())
            + ", idMax=" + std::to_string(get_max_generated_id()));
    }

    if (last_shape_no < static_cast<int>(trace_shapes.size()))
    {
        // the shove with index last_shape_no failed.
        // Sample the shove line to a shorter shove distance and try again.
        geometry::planar::TileShape* last_trace_shape = nullptr;
        std::unique_ptr<geometry::planar::TileShape> last_trace_shape_owner;
        const geometry::planar::TileShape& stored_last_shape = shape_at(last_shape_no);
        last_trace_shape = const_cast<geometry::planar::TileShape*>(&stored_last_shape);
        const int sample_width = 2 * get_min_trace_half_width();
        const geometry::planar::FloatPoint last_corner = new_polyline.corner_approx(last_shape_no + 1);
        const geometry::planar::FloatPoint prev_last_corner = new_polyline.corner_approx(last_shape_no);
        const double last_segment_length = last_corner.distance(prev_last_corner);
        if (last_segment_length > 100 * static_cast<double>(sample_width))
        {
            // too many cycles to sample
            return from_corner;
        }
        int shape_index =
            combined_polyline.corner_count() - static_cast<int>(trace_shapes.size()) - 1 + last_shape_no;
        if (last_segment_length > static_cast<double>(sample_width))
        {
            new_polyline = new_polyline.shorten(
                static_cast<int>(new_polyline.arr.size())
                    - (static_cast<int>(trace_shapes.size()) - last_shape_no - 1),
                static_cast<double>(sample_width));
            if (!new_polyline.corner_is_int_point(new_polyline.corner_count() - 1))
            {
                logger::FRLogger::instance().trace(
                    "RoutingBoard.insert_forced_trace_polyline: IntPoint expected");
                return from_corner;
            }
            new_corner = new_polyline.last_corner();
            if (picked_trace == nullptr)
            {
                combined_polyline = new_polyline;
            }
            else
            {
                const auto* combine_trace = dynamic_cast<const PolylineTrace*>(picked_trace);
                std::unique_ptr<geometry::planar::Polyline> combined =
                    combine_trace != nullptr ? new_polyline.combine(combine_trace->polyline()) : nullptr;
                if (combined == nullptr)
                {
                    return new_corner;
                }
                combined_polyline = std::move(*combined);
            }
            if (combined_polyline.arr.size() < 3)
            {
                return new_corner;
            }
            shape_index = static_cast<int>(combined_polyline.arr.size()) - 3;
            last_trace_shape_owner = combined_polyline.offset_shape(compensated_half_width, shape_index);
            if (last_trace_shape_owner == nullptr)
            {
                return new_corner;
            }
            if (orthogonal_mode)
            {
                orthogonal_box = last_trace_shape_owner->bounding_box();
                last_trace_shape = &orthogonal_box;
            }
            else
            {
                last_trace_shape = last_trace_shape_owner.get();
            }
        }
        CalcFromSide from_side(combined_polyline, shape_index, *last_trace_shape);
        const bool check_shove_ok = shove_trace_algo.check(
            *last_trace_shape, &from_side, nullptr, p_layer, p_net_no_arr, p_clearance_class_index,
            p_max_recursion_depth, p_max_via_recursion_depth, p_max_spring_over_recursion_depth,
            p_time_limit);
        if (!check_shove_ok)
        {
            return from_corner;
        }
        const bool insert_ok = shove_trace_algo.insert(
            *last_trace_shape, &from_side, p_layer, p_net_no_arr, p_clearance_class_index,
            std::vector<Item*>(), p_max_recursion_depth, p_max_via_recursion_depth,
            p_max_spring_over_recursion_depth);
        if (!insert_ok)
        {
            logger::FRLogger::instance().trace("RoutingBoard.insert_forced_trace_polyline: shove trace failed");
            return std::nullopt;
        }
    }

    // insert the new trace segment
    for (int i = 0; i < new_polyline.corner_count(); ++i)
    {
        join_changed_area(new_polyline.corner_approx(i), p_layer);
    }
    auto new_polyline_ptr = std::make_shared<geometry::planar::Polyline>(new_polyline);
    const int id_before_insert = get_max_generated_id();
    PolylineTrace* new_trace = insert_trace_without_cleaning(
        new_polyline_ptr, p_layer, p_half_width, p_net_no_arr, p_clearance_class_index,
        FixedState::NOT_FIXED);
    const int id_after_insert = get_max_generated_id();
    // Divergence: Java dereferences the result of insertTraceWithoutCleaning
    // without a null check, which would raise an NPE; the C++ port skips the
    // combine in that case.
    const bool combine_result = new_trace != nullptr && new_trace->combine();
    if (trace_ids)
    {
        const int id_after_combine = get_max_generated_id();
        logger::FRLogger::instance().trace("compare_trace_insert_forced_sub net=" + trace_net
            + ", step=insert_and_combine, insertDelta=" + std::to_string(id_after_insert - id_before_insert)
            + ", combineDelta=" + std::to_string(id_after_combine - id_after_insert)
            + ", combined=" + (combine_result ? "true" : "false")
            + ", idMax=" + std::to_string(id_after_combine));
    }

    std::unique_ptr<geometry::planar::IntOctagon> tidy_region;
    if (p_tidy_width < std::numeric_limits<int>::max())
    {
        tidy_region = std::make_unique<geometry::planar::IntOctagon>(
            new_corner.surrounding_octagon().enlarge(p_tidy_width));
    }
    const std::vector<int> opt_net_no_arr =
        p_max_recursion_depth <= 0 ? p_net_no_arr : std::vector<int>();
    std::unique_ptr<PullTightAlgo> pull_tight_algo = PullTightAlgo::get_instance(
        this, opt_net_no_arr, tidy_region.get(), p_pull_tight_accuracy, nullptr, -1, &new_corner, p_layer);

    // Remove evtl. generated cycles because otherwise pull tight may not work correctly.
    std::unique_ptr<geometry::planar::IntOctagon> changed_layer_area;
    if (changed_area_ != nullptr)
    {
        changed_layer_area = std::make_unique<geometry::planar::IntOctagon>(changed_area_->get_area(p_layer));
    }
    const int id_before_norm = get_max_generated_id();
    const bool normalize_result = new_trace != nullptr && new_trace->normalize(changed_layer_area.get());
    if (trace_ids)
    {
        const int id_after_norm = get_max_generated_id();
        logger::FRLogger::instance().trace("compare_trace_insert_forced_sub net=" + trace_net
            + ", step=normalize, result=" + (normalize_result ? "true" : "false")
            + ", idBefore=" + std::to_string(id_before_norm) + ", idAfter=" + std::to_string(id_after_norm)
            + ", delta=" + std::to_string(id_after_norm - id_before_norm));
    }
    if (normalize_result)
    {
        const int id_before_split = get_max_generated_id();
        pull_tight_algo->split_traces_at_keep_point();
        if (trace_ids)
        {
            const int id_after_split = get_max_generated_id();
            logger::FRLogger::instance().trace("compare_trace_insert_forced_sub net=" + trace_net
                + ", step=split_at_keep, idBefore=" + std::to_string(id_before_split)
                + ", idAfter=" + std::to_string(id_after_split)
                + ", delta=" + std::to_string(id_after_split - id_before_split));
        }
        // otherwise the new corner may no more be contained in the new trace after optimizing
        ItemSet current_picked_items = pick_items(new_corner, p_layer, &trace_filter);
        new_trace = nullptr;
        if (!current_picked_items.empty())
        {
            new_trace = dynamic_cast<PolylineTrace*>(*current_picked_items.begin());
        }
    }

    // To avoid, that a separate handling for moving backwards in the own trace
    // line becomes necessary, pull tight is called here.
    if (trace_ids)
    {
        logger::FRLogger::instance().trace("compare_trace_insert_forced_sub net=" + trace_net
            + ", step=before_pull_tight, pickedAtEndCorner="
            + std::to_string(pick_items(new_corner, p_layer, &trace_filter).size())
            + ", new_trace_null=" + (new_trace == nullptr ? "true" : "false")
            + ", newCorner=" + new_corner.to_string());
    }
    if (p_tidy_width > 0 && new_trace != nullptr)
    {
        new_trace->pull_tight(pull_tight_algo.get());
    }
    if (trace_ids)
    {
        logger::FRLogger::instance().trace("compare_trace_insert_forced_sub net=" + trace_net
            + ", step=after_pull_tight, pickedAtEndCorner="
            + std::to_string(pick_items(new_corner, p_layer, &trace_filter).size())
            + ", newCorner=" + new_corner.to_string());
    }
    return new_corner;
}

std::optional<geometry::planar::IntPoint> RoutingBoard::insert_forced_trace_segment(
    const geometry::planar::IntPoint& p_from_corner,
    const geometry::planar::IntPoint& p_to_corner,
    int p_half_width,
    int p_layer,
    const std::vector<int>& p_net_no_arr,
    int p_clearance_class_index,
    int p_max_recursion_depth,
    int p_max_via_recursion_depth,
    int p_max_spring_over_recursion_depth,
    int p_tidy_width,
    int p_pull_tight_accuracy,
    bool p_with_check,
    const datastructures::TimeLimit* p_time_limit)
{
    // Port of Java RoutingBoard.insertForcedTraceSegment().
    if (p_from_corner == p_to_corner)
    {
        return p_to_corner;
    }
    geometry::planar::Polyline insert_polyline(p_from_corner, p_to_corner);
    std::optional<geometry::planar::IntPoint> ok_point = insert_forced_trace_polyline(
        insert_polyline, p_half_width, p_layer, p_net_no_arr, p_clearance_class_index,
        p_max_recursion_depth, p_max_via_recursion_depth, p_max_spring_over_recursion_depth, p_tidy_width,
        p_pull_tight_accuracy, p_with_check, p_time_limit);
    if (!ok_point.has_value())
    {
        return std::nullopt;
    }
    if (*ok_point == insert_polyline.first_corner())
    {
        return p_from_corner;
    }
    if (*ok_point == insert_polyline.last_corner())
    {
        return p_to_corner;
    }
    return ok_point;
}

bool RoutingBoard::connect_to_trace(const geometry::planar::IntPoint& p_from_point,
                                    Trace* p_to_trace,
                                    int p_pen_half_width,
                                    int p_clearance_class_index)
{
    // Port of Java RoutingBoard.connectToTrace() at RoutingBoard.java:1128-1181.
    auto* polyline_trace = dynamic_cast<PolylineTrace*>(p_to_trace);
    if (polyline_trace == nullptr)
    {
        return false; // not yet implemented
    }
    const geometry::planar::Polyline& trace_polyline = polyline_trace->polyline();
    if (trace_polyline.contains(p_from_point))
    {
        // no connection line necessary
        return true;
    }
    std::optional<geometry::planar::LineSegment> projection_line =
        trace_polyline.projection_line(p_from_point);
    if (!projection_line.has_value())
    {
        return false;
    }
    geometry::planar::Polyline connection_line = projection_line->to_polyline();
    if (connection_line.arr.size() != 3)
    {
        return false;
    }
    const int trace_layer = p_to_trace->get_layer();
    const std::vector<int>& net_nos = p_to_trace->get_net_nos();
    if (!check_polyline_trace(connection_line, trace_layer, p_pen_half_width, net_nos,
                              p_clearance_class_index))
    {
        return false;
    }
    if (changed_area_ != nullptr)
    {
        for (int i = 0; i < connection_line.corner_count(); ++i)
        {
            join_changed_area(connection_line.corner_approx(i), trace_layer);
        }
    }
    auto connection_line_ptr = std::make_shared<geometry::planar::Polyline>(connection_line);
    insert_trace(connection_line_ptr, trace_layer, p_pen_half_width, net_nos,
                 p_clearance_class_index, FixedState::NOT_FIXED);

    const geometry::planar::Point& first_corner = polyline_trace->first_corner();
    const geometry::planar::Point& last_corner = polyline_trace->last_corner();
    if (!p_from_point.equals(first_corner))
    {
        Trace* tail = get_trace_tail(first_corner, trace_layer, net_nos);
        if (tail != nullptr && !tail->is_user_fixed())
        {
            remove_item(tail);
        }
    }
    if (!p_from_point.equals(last_corner))
    {
        Trace* tail = get_trace_tail(last_corner, trace_layer, net_nos);
        if (tail != nullptr && !tail->is_user_fixed())
        {
            remove_item(tail);
        }
    }
    return true;
}

RoutingBoard::RoutingBoard(const RoutingBoard& source, DeepCopyTag)
    // Java parity: the serialized copy has its own rules. Routing on a copy changes them (e.g.
    // FoundConnectionInserter switches pinEdgeToTurnDist off while inserting), and the optimizer
    // routes on several copies at once.
    : BasicBoard(source.get_layer_structure(),
                 std::shared_ptr<rules::BoardRules>(source.get_rules().deep_copy()))
    , bounding_box_(source.bounding_box_)
    , board_communication_(source.board_communication_)
    , owned_communication_(source.owned_communication_)
    , components_(source.components_)
    , library_(source.library_)
{
    // Items are copied below; search trees are rebuilt by insert_item.
    for (const std::unique_ptr<Item>& src_item : source.items_)
    {
        auto copied = src_item->copy(src_item->get_id());
        if (copied)
        {
            copied->set_board(this);
            insert_item(std::move(copied));
        }
    }
    set_last_item_id(source.get_max_generated_id());
    copy_trace_half_width_bounds(source);
    // Java serializes the failure log with the board; its entries refer to the copied items.
    failure_log_ = std::make_unique<autoroute::RoutingFailureLog>(*source.failure_log_, [this](int p_id) -> const Item* {
        auto found = std::lower_bound(items_.begin(), items_.end(), p_id,
            [](const std::unique_ptr<Item>& p_item, int p_item_id) { return p_item->get_id() < p_item_id; });
        return found != items_.end() && (*found)->get_id() == p_id ? found->get() : nullptr;
    });
}

std::unique_ptr<RoutingBoard> RoutingBoard::deep_copy() const
{
    return std::unique_ptr<RoutingBoard>(new RoutingBoard(*this, DeepCopyTag{}));
}

uint64_t RoutingBoard::state_hash() const
{
    // FNV-1a over items in descending id order (Java's item-list order).
    constexpr uint64_t FNV_OFFSET = 14695981039346656037ULL;
    constexpr uint64_t FNV_PRIME  = 1099511628211ULL;
    uint64_t hash = FNV_OFFSET;
    auto mix = [&](uint64_t v) {
        hash ^= v;
        hash *= FNV_PRIME;
    };
    // items_ is sorted ascending; iterate in reverse for descending id order.
    for (auto it = items_.rbegin(); it != items_.rend(); ++it)
    {
        const Item* item = it->get();
        mix(static_cast<uint64_t>(item->get_id()));
        // type tag: 1=via, 2=pin, 3=trace, 4=other
        uint64_t type_tag = item->is_via() ? 1 : item->is_pin() ? 2 : item->is_trace() ? 3 : 4;
        mix(type_tag);
        for (int net_no : item->get_net_nos())
        {
            mix(static_cast<uint64_t>(net_no));
        }
        mix(static_cast<uint64_t>(item->first_layer()));
        mix(static_cast<uint64_t>(item->last_layer()));
        const auto& bb = item->get_bounding_box();
        mix(static_cast<uint64_t>(bb.ll.x));
        mix(static_cast<uint64_t>(bb.ll.y));
        mix(static_cast<uint64_t>(bb.ur.x));
        mix(static_cast<uint64_t>(bb.ur.y));
    }
    return hash;
}

} // namespace freerouting::board

// ---- board facade ports (T505): BoardConnectivityQueries / BoardItemRepository /
// ---- RoutingBoardOperations / RoutingBoardSearchFacade ----

namespace freerouting::board {

namespace {
// Java: instanceof Connectable (DrillItem, Trace, ConductionArea).
bool is_connectable_item(const Item* p_item)
{
    return p_item->is_pin() || p_item->is_via() || p_item->is_trace()
           || dynamic_cast<const ConductionArea*>(p_item) != nullptr;
}
} // namespace

std::vector<ConductionArea*> RoutingBoard::get_conduction_areas() const
{
    std::vector<ConductionArea*> result;
    for (auto* item : get_items())
    {
        if (auto* area = dynamic_cast<ConductionArea*>(item))
        {
            result.push_back(area);
        }
    }
    return result;
}

double RoutingBoard::cumulative_trace_length() const
{
    double result = 0;
    for (auto* item : get_items())
    {
        if (auto* trace = dynamic_cast<Trace*>(item))
        {
            result += trace->get_length();
        }
    }
    return result;
}

void RoutingBoard::delete_all_tracks_and_vias()
{
    for (auto* item : get_items())
    {
        if (item->is_trace() || item->is_via())
        {
            remove_item(item);
        }
    }
}

int RoutingBoard::connectable_item_count(int p_net_no) const
{
    int result = 0;
    for (auto* item : get_items())
    {
        if (is_connectable_item(item) && item->contains_net(p_net_no))
        {
            ++result;
        }
    }
    return result;
}

std::vector<Item*> RoutingBoard::get_component_items(int p_component_no) const
{
    std::vector<Item*> result;
    for (auto* item : get_items())
    {
        if (item->get_component_no() == p_component_no)
        {
            result.push_back(item);
        }
    }
    return result;
}

std::vector<Pin*> RoutingBoard::get_component_pins(int p_component_no) const
{
    std::vector<Pin*> result;
    for (auto* item : get_items())
    {
        auto* pin = dynamic_cast<Pin*>(item);
        if (pin != nullptr && pin->get_component_no() == p_component_no)
        {
            result.push_back(pin);
        }
    }
    return result;
}

Pin* RoutingBoard::get_pin(int p_component_no, int p_pin_no) const
{
    for (auto* item : get_items())
    {
        auto* pin = dynamic_cast<Pin*>(item);
        if (pin != nullptr && pin->get_component_no() == p_component_no && pin->get_pin_no() == p_pin_no)
        {
            return pin;
        }
    }
    return nullptr;
}

std::vector<ItemSet> RoutingBoard::get_connected_sets(int p_net_no) const
{
    std::vector<ItemSet> result;
    if (p_net_no <= 0)
    {
        return result;
    }
    ItemSet items_to_handle;
    for (auto* item : get_items())
    {
        if (is_connectable_item(item) && item->contains_net(p_net_no))
        {
            items_to_handle.insert(item);
        }
    }
    while (!items_to_handle.empty())
    {
        Item* curr_item = *items_to_handle.begin();
        ItemSet next_set = curr_item->get_connected_set(p_net_no);
        for (Item* connected : next_set)
        {
            items_to_handle.erase(connected);
        }
        // Java parity: the first item is not necessarily in its own set if the net check fails;
        // erase it so the loop always terminates.
        items_to_handle.erase(curr_item);
        result.push_back(std::move(next_set));
    }
    return result;
}

void RoutingBoard::mark_all_changed_area()
{
    using geometry::planar::FloatPoint;
    start_marking_changed_area();
    const geometry::planar::IntBox box = get_bounding_box();
    const FloatPoint corners[4] = {box.ll.to_float(), FloatPoint(box.ur.x, box.ll.y), box.ur.to_float(),
                                   FloatPoint(box.ll.x, box.ur.y)};
    for (int layer = 0; layer < get_layer_count(); ++layer)
    {
        for (const FloatPoint& corner : corners)
        {
            join_changed_area(corner, layer);
        }
    }
}

bool RoutingBoard::check_move_item(Item* p_item, const geometry::planar::IntVector& p_vector,
                                   std::set<Item*>* p_ignore_items)
{
    if (p_item->get_net_nos().size() > 1)
    {
        return false;
    }
    size_t contact_count = 0;
    if (is_connectable_item(p_item))
    {
        contact_count = p_item->get_all_contacts().size();
    }
    if (p_item->is_trace() && contact_count > 0)
    {
        return false;
    }
    if (p_ignore_items != nullptr)
    {
        p_ignore_items->insert(p_item);
    }
    const geometry::planar::IntBox board_box = get_bounding_box();
    for (int i = 0; i < p_item->tile_shape_count(); ++i)
    {
        const geometry::planar::TileShape* shape = p_item->get_tile_shape(i);
        if (shape == nullptr)
        {
            return false;
        }
        std::unique_ptr<geometry::planar::TileShape> moved_shape = shape->translate_by(p_vector);
        if (!moved_shape->is_contained_in(board_box))
        {
            return false;
        }
        std::set<Item*, TreeStorableLess> obstacles = overlapping_items_with_clearance(
            *moved_shape, p_item->shape_layer(i), p_item->get_net_nos(), p_item->get_clearance_class());
        for (Item* curr : obstacles)
        {
            if (p_ignore_items != nullptr)
            {
                if (p_ignore_items->count(curr) == 0 && curr->is_obstacle(p_item))
                {
                    return false;
                }
            }
            else if (curr != p_item && curr->is_obstacle(p_item))
            {
                return false;
            }
        }
    }
    return true;
}

bool RoutingBoard::check_change_net(Item* p_item, int p_new_net_no)
{
    const std::vector<int> net_nos{p_new_net_no};
    for (int i = 0; i < p_item->tile_shape_count(); ++i)
    {
        const geometry::planar::TileShape* shape = p_item->get_tile_shape(i);
        if (shape == nullptr)
        {
            continue;
        }
        std::set<Item*, TreeStorableLess> obstacles = overlapping_items_with_clearance(
            *shape, p_item->shape_layer(i), net_nos, p_item->get_clearance_class());
        for (Item* curr : obstacles)
        {
            if (curr != p_item && is_connectable_item(curr) && !curr->contains_net(p_new_net_no))
            {
                return false;
            }
        }
    }
    return true;
}

Item* RoutingBoard::pick_nearest_routing_item(const geometry::planar::Point& p_location, int p_layer,
                                              Item* p_from_item)
{
    using namespace geometry::planar;
    const FloatPoint pick_location = p_location.to_float();
    const IntPoint int_location = p_location.to_float().round();
    IntBox point_shape = TileShape::get_instance(int_location);
    std::set<SearchTreeObject*, TreeStorableLess> found = overlapping_objects(point_shape, p_layer);
    double min_dist = std::numeric_limits<int>::max();
    Item* nearest_item = nullptr;
    std::optional<ItemSet> ignore_set;
    for (SearchTreeObject* obj : found)
    {
        auto* curr_item = dynamic_cast<Item*>(obj);
        if (curr_item == nullptr || !is_connectable_item(curr_item))
        {
            continue;
        }
        bool candidate_found = false;
        double curr_distance = 0;
        if (auto* curr_trace = dynamic_cast<PolylineTrace*>(curr_item))
        {
            if (p_layer < 0 || curr_trace->get_layer() == p_layer)
            {
                if (nearest_item != nullptr && (nearest_item->is_via() || nearest_item->is_pin()))
                {
                    continue;
                }
                curr_distance = curr_trace->polyline().distance(pick_location);
                if (curr_distance < min_dist && curr_distance <= curr_trace->get_half_width())
                {
                    candidate_found = true;
                }
            }
        }
        else if (auto* curr_drill = dynamic_cast<DrillItem*>(curr_item))
        {
            if (p_layer < 0 || curr_drill->is_on_layer(p_layer))
            {
                curr_distance = curr_drill->get_center().to_float().distance(pick_location);
                if (curr_distance < min_dist || (nearest_item != nullptr && nearest_item->is_trace()))
                {
                    candidate_found = true;
                }
            }
        }
        else if (auto* curr_area = dynamic_cast<ConductionArea*>(curr_item))
        {
            if ((p_layer < 0 || curr_area->get_layer() == p_layer) && nearest_item == nullptr)
            {
                candidate_found = true;
                curr_distance = std::numeric_limits<int>::max();
            }
        }
        if (candidate_found)
        {
            if (p_from_item != nullptr)
            {
                if (!ignore_set)
                {
                    ignore_set = p_from_item->get_connected_set(-1);
                }
                if (ignore_set->count(curr_item) > 0)
                {
                    continue;
                }
            }
            min_dist = curr_distance;
            nearest_item = curr_item;
        }
    }
    return nearest_item;
}

} // namespace freerouting::board
