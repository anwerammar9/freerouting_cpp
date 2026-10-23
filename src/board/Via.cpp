#include "board/Via.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <set>

#include "board/ConductionArea.h"
#include "board/Pin.h"
#include "board/ComponentObstacleArea.h"
#include "board/Padstack.h"
#include "board/Trace.h"
#include "geometry/planar/Polyline.h"
#include "rules/BoardRules.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Vector.h"
#include "geometry/planar/Shape.h"
#include "board/SearchTreeManager.h"
#include "board/ShapeSearchTree.h"
#include "board/BasicBoard.h"
#include "logger/FRLogger.h"

namespace freerouting::board {

int DrillItem::tile_shape_count() const
{
    if (padstack_ == nullptr)
    {
        return 1;
    }
    return padstack_->get_to_layer() - padstack_->get_from_layer() + 1;
}

int DrillItem::shape_layer(int p_index) const
{
    // Java DrillItem.shapeLayer
    const int index = std::min(std::max(p_index, 0), last_layer() - first_layer());
    return first_layer() + index;
}

const geometry::planar::Shape* DrillItem::get_shape(int p_index) const
{
    if (!shapes_precalculated_)
    {
        // All shapes are calculated at once, like in Java.
        precalculated_shapes_ = calculate_shapes();
        shapes_precalculated_ = true;
    }
    if (p_index < 0 || p_index >= static_cast<int>(precalculated_shapes_.size()))
    {
        return nullptr;
    }
    return precalculated_shapes_[p_index].get();
}

std::vector<std::unique_ptr<geometry::planar::Shape>> DrillItem::calculate_shapes() const
{
    return {};
}

std::shared_ptr<geometry::planar::TileShape> DrillItem::get_trace_connection_shape(
    const datastructures::ShapeTree& p_tree, int p_index) const
{
    // Java DrillItem.java:359 — `TileShape.getInstance(this.getCenter())`, the
    // degenerate box at the centre; the tree and index are ignored.
    (void)p_tree;
    (void)p_index;
    return std::make_shared<geometry::planar::IntBox>(
        geometry::planar::TileShape::get_instance(get_center()));
}

geometry::planar::IntBox DrillItem::get_bounding_box() const
{
    // Java starts from IntBox.EMPTY = (CRIT_INT, CRIT_INT, -CRIT_INT, -CRIT_INT), whose union with a
    // box is that box; the C++ IntBox::EMPTY is (0, 0, -1, -1), so the first shape box starts it.
    std::optional<geometry::planar::IntBox> result;
    for (int i = 0; i < tile_shape_count(); ++i)
    {
        if (const geometry::planar::Shape* curr_shape = get_shape(i))
        {
            const geometry::planar::IntBox curr_box = curr_shape->bounding_box();
            result = result.has_value() ? result->union_with(curr_box) : curr_box;
        }
    }
    return result.value_or(geometry::planar::IntBox::EMPTY);
}

void DrillItem::move_by(const geometry::planar::Vector& p_vector)
{
    namespace fp = geometry::planar;
    const fp::IntPoint old_center = get_center();
    // remember the contact situation of this drill item to traces on each layer. Java keeps them
    // in a TreeSet<TraceInfo> whose compareTo only compares the layer (descending), so the first
    // contact found on a layer wins.
    struct TraceInfo
    {
        int layer;
        int half_width;
        int clearance_class_index;
    };
    std::vector<TraceInfo> contact_trace_info;
    for (Item* curr_contact : get_normal_contacts())
    {
        auto* curr_trace = dynamic_cast<Trace*>(curr_contact);
        if (curr_trace == nullptr)
        {
            continue;
        }
        const int layer = curr_trace->get_layer();
        const bool layer_known = std::any_of(contact_trace_info.begin(), contact_trace_info.end(),
                                             [layer](const TraceInfo& p_info) { return p_info.layer == layer; });
        if (!layer_known)
        {
            contact_trace_info.push_back({layer, curr_trace->get_half_width(), curr_trace->get_clearance_class()});
        }
    }
    std::sort(contact_trace_info.begin(), contact_trace_info.end(),
              [](const TraceInfo& p_a, const TraceInfo& p_b) { return p_a.layer > p_b.layer; });

    // Java Item.moveBy: remove from the search trees, translate (DrillItem.translateBy clears the
    // derived shapes) and insert again. No undo in the C++ port.
    BasicBoard* board = get_board();
    const fp::FloatPoint float_vector = p_vector.to_float();
    const fp::IntPoint new_center(old_center.x + static_cast<int64_t>(std::llround(float_vector.x)),
                                  old_center.y + static_cast<int64_t>(std::llround(float_vector.y)));
    if (get_id() == 400)
    {
        logger::FRLogger::instance().trace("DBG_MOVE400 old=[" + std::to_string(old_center.x) + ","
            + std::to_string(old_center.y) + "] vecClass=" + typeid(p_vector).name() + " vec=["
            + std::to_string(float_vector.x) + "," + std::to_string(float_vector.y) + "] new=["
            + std::to_string(new_center.x) + "," + std::to_string(new_center.y) + "]");
    }
    if (board != nullptr && board->get_search_tree_manager() != nullptr)
    {
        board->get_search_tree_manager()->remove(this);
    }
    set_center(new_center);
    clear_derived_data();
    if (board == nullptr)
    {
        return;
    }
    if (board->get_search_tree_manager() != nullptr)
    {
        board->get_search_tree_manager()->insert(this);
    }

    // Insert a Trace from the old center to the new center, on all layers, where
    // this DrillItem was connected to a Trace.
    std::vector<fp::IntPoint> connect_points;
    connect_points.push_back(old_center);
    // Make sure, that the traces will remain 90- or 45-degree.
    const rules::AngleRestriction angle_restriction = board->get_rules().get_trace_angle_restriction();
    if (angle_restriction == rules::AngleRestriction::RIGHT)
    {
        connect_points.push_back(old_center.ninety_degree_corner(new_center, true));
    }
    else if (angle_restriction == rules::AngleRestriction::FORTY_FIVE)
    {
        connect_points.push_back(old_center.fortyfive_degree_corner(new_center, true));
    }
    connect_points.push_back(new_center);
    for (const TraceInfo& curr_trace_info : contact_trace_info)
    {
        for (const fp::IntPoint& curr_point : connect_points)
        {
            if (!board->get_bounding_box().contains(curr_point))
            {
                logger::FRLogger::instance().warn("LayeredBoard.insert_trace: input point out of range");
            }
        }
        board->insert_trace(std::make_shared<fp::Polyline>(fp::Polyline::from_corners(connect_points)),
                            curr_trace_info.layer, curr_trace_info.half_width, get_net_nos(),
                            curr_trace_info.clearance_class_index, FixedState::NOT_FIXED);
    }
}

void DrillItem::clear_derived_data()
{
    Item::clear_derived_data();
    precalculated_shapes_.clear();
    shapes_precalculated_ = false;
    // Java resets precalculatedFirstLayer/LastLayer; recompute the (side dependent) layer range.
    set_padstack(padstack_);
}

std::vector<std::shared_ptr<geometry::planar::TileShape>> DrillItem::calculate_tree_shapes(
    const ShapeSearchTree& p_search_tree) const
{
    if (padstack_ == nullptr)
    {
        // C++ only: drill items created without a library padstack keep the
        // bounding-box tree shape of the Item base class.
        return Item::calculate_tree_shapes(p_search_tree);
    }
    return p_search_tree.calculate_tree_shapes(*this);
}

std::vector<std::unique_ptr<geometry::planar::Shape>> Via::calculate_shapes() const
{
    // Port of Java Via.getShape.
    std::vector<std::unique_ptr<geometry::planar::Shape>> result;
    if (padstack_ == nullptr)
    {
        logger::FRLogger::instance().warn("Via.get_shape: padstack is null");
        return result;
    }
    const int shape_count = padstack_->get_to_layer() - padstack_->get_from_layer() + 1;
    const geometry::planar::IntPoint& center = get_center();
    const geometry::planar::IntVector translate_vector(center.x, center.y);
    for (int i = 0; i < shape_count; ++i)
    {
        const geometry::planar::Shape* curr_shape = padstack_->get_shape(i + first_layer());
        result.push_back(curr_shape != nullptr ? translate_pad_shape(*curr_shape, translate_vector) : nullptr);
    }
    return result;
}

double DrillItem::min_width() const
{
    double result = std::numeric_limits<double>::max();
    if (padstack_ != nullptr)
    {
        for (int layer = padstack_->get_from_layer(); layer <= padstack_->get_to_layer(); ++layer)
        {
            const geometry::planar::Shape* shape = padstack_->get_shape(layer);
            if (shape != nullptr)
            {
                geometry::planar::IntBox box = shape->bounding_box();
                result = std::min(result, static_cast<double>(box.width()));
                result = std::min(result, static_cast<double>(box.height()));
            }
        }
    }
    return result;
}

const geometry::planar::TileShape* DrillItem::get_tree_shape_on_layer(
    const ShapeSearchTree* p_search_tree, int p_layer) const
{
    // Mirrors Java DrillItem.getTreeShapeOnLayer(ShapeSearchTree, int).
    if (p_layer < from_layer_ || p_layer > to_layer_)
    {
        logger::FRLogger::instance().warn("DrillItem.get_tree_shape_on_layer: layer out of range");
        return nullptr;
    }
    if (p_search_tree == nullptr)
    {
        return nullptr;
    }
    return get_tree_shape(*p_search_tree, p_layer - from_layer_);
}

std::vector<Item*> DrillItem::get_normal_contacts() const
{
    std::vector<Item*> result;
    if (board_ == nullptr)
    {
        return result;
    }
    // Java queries with the degenerate point box TileShape.getInstance(center); the C++
    // MinAreaTree needs non-degenerate bounding shapes, so the box grows by 1 and the candidates
    // are filtered by Java's exact center / corner equality (tolerance-based matching causes false
    // cycle detection during trace normalization).
    const geometry::planar::FloatPoint center_fp = get_center().to_float();
    const geometry::planar::IntBox search_shape(
        static_cast<int64_t>(std::floor(center_fp.x)) - 1,
        static_cast<int64_t>(std::floor(center_fp.y)) - 1,
        static_cast<int64_t>(std::ceil(center_fp.x)) + 1,
        static_cast<int64_t>(std::ceil(center_fp.y)) + 1);
    // Java ignores the layer in the tree query (overlapping_objects(shape, -1));
    // the layer constraint is checked below via shares_layer.
    const std::set<SearchTreeObject*, TreeStorableLess> overlaps =
        board_->overlapping_objects(search_shape, -1);
    const geometry::planar::IntPoint& drill_center = get_center();
    ItemSet result_set;
    for (SearchTreeObject* curr_ob : overlaps)
    {
        Item* curr_item = dynamic_cast<Item*>(curr_ob);
        if (curr_item == nullptr || curr_item == this)
        {
            continue;
        }
        if (!curr_item->shares_net(this) || !curr_item->shares_layer(this))
        {
            continue;
        }
        if (const auto* curr_trace = dynamic_cast<const Trace*>(curr_item))
        {
            if (drill_center.equals(&curr_trace->first_corner()) || drill_center.equals(&curr_trace->last_corner()))
            {
                result_set.insert(curr_item);
            }
        }
        else if (const auto* curr_drill_item = dynamic_cast<const DrillItem*>(curr_item))
        {
            if (drill_center == curr_drill_item->get_center())
            {
                result_set.insert(curr_item);
            }
        }
        else if (const auto* curr_area = dynamic_cast<const ConductionArea*>(curr_item))
        {
            if (curr_area->get_area()->contains(get_center()))
            {
                result_set.insert(curr_item);
            }
        }
    }
    result.insert(result.end(), result_set.begin(), result_set.end());
    return result;
}

std::vector<std::shared_ptr<geometry::planar::Point>> DrillItem::get_ratsnest_corners() const
{
    std::vector<std::shared_ptr<geometry::planar::Point>> result;
    result.push_back(std::make_shared<geometry::planar::IntPoint>(get_center()));
    return result;
}

const geometry::planar::Point* DrillItem::normal_contact_point(const Item* p_other) const
{
    if (p_other == nullptr)
    {
        return nullptr;
    }
    if (const Trace* other_trace = dynamic_cast<const Trace*>(p_other))
    {
        // Mirrors Java DrillItem.normal_contact_point(Trace): the drill center
        // is the unique contact point iff it equals a trace corner on a
        // shared layer.
        if (!shares_layer(p_other))
        {
            return nullptr;
        }
        if (center_.equals(&other_trace->first_corner())
            || center_.equals(&other_trace->last_corner()))
        {
            return &center_;
        }
        return nullptr;
    }
    if (const DrillItem* other_drill = dynamic_cast<const DrillItem*>(p_other))
    {
        // Mirrors Java DrillItem.normal_contact_point(DrillItem): contact iff
        // centers are equal and the drill items share a layer.
        if (shares_layer(p_other) && center_.equals(&other_drill->get_center()))
        {
            return &center_;
        }
        return nullptr;
    }
    return nullptr;
}

DrillItem::DrillItem(const geometry::planar::IntPoint& p_center,
                       const std::vector<int>& p_net_nos,
                       int p_clearance_class,
                       int p_id_no,
                       int p_component_no,
                       FixedState p_fixed_state,
                       BasicBoard* p_board)
    : Item(p_net_nos, p_clearance_class, p_id_no, p_component_no, p_fixed_state, p_board),
      center_(p_center),
      from_layer_(0),
      to_layer_(0),
      padstack_(nullptr)
{
}

Via::Via(Padstack* p_padstack,
             const geometry::planar::IntPoint& p_center,
             const std::vector<int>& p_net_nos,
             int p_clearance_class,
             int p_id_no,
             int p_component_no,
             FixedState p_fixed_state,
             bool p_attach_allowed,
             BasicBoard* p_board)
    : DrillItem(p_center, p_net_nos, p_clearance_class, p_id_no, p_component_no, p_fixed_state, p_board),
      attach_allowed_(p_attach_allowed)
{
    padstack_ = p_padstack;
    // Mirrors Java DrillItem.first_layer/last_layer: the layer range of a drill
    // item is derived from its padstack (Java isPlacedOnFront always returns
    // true for the headless subset).
    if (padstack_ != nullptr)
    {
        from_layer_ = padstack_->get_from_layer();
        to_layer_ = padstack_->get_to_layer();
    }
}

void DrillItem::set_padstack(Padstack* p_padstack)
{
    padstack_ = p_padstack;
    if (padstack_ != nullptr)
    {
        if (is_placed_on_front() || padstack_->is_placed_absolute())
        {
            from_layer_ = padstack_->get_from_layer();
            to_layer_ = padstack_->get_to_layer();
        }
        else
        {
            from_layer_ = padstack_->board_layer_count() - padstack_->get_to_layer() - 1;
            to_layer_ = padstack_->board_layer_count() - padstack_->get_from_layer() - 1;
        }
    }
}

bool Via::is_routable() const
{
    // Port of Java Via.isRoutable(): !isUserFixed() && netCount() > 0.
    return !is_user_fixed() && !net_nos_.empty();
}

std::unique_ptr<Item> Via::copy(int p_id_no) const
{
    return std::make_unique<Via>(padstack_, get_center(), net_nos_, clearance_class_,
                                 p_id_no, component_no_, fixed_state_, attach_allowed_, board_);
}

std::string Via::to_string() const
{
    return "Via[id=" + std::to_string(id_no_) + "]";
}

const geometry::planar::TileShape* Via::get_tree_shape_on_layer(ShapeSearchTree* p_search_tree, int p_layer)
{
    if (!padstack_)
    {
        return nullptr;
    }
    int layer_index = p_layer - from_layer_;
    if (layer_index < 0 || layer_index >= tile_shape_count())
    {
        return nullptr;
    }
    return get_tree_shape(*p_search_tree, layer_index);
}

const geometry::planar::TileShape* Via::get_tree_shape_on_layer(const ShapeSearchTree* p_search_tree, int p_layer) const
{
    if (!padstack_)
    {
        return nullptr;
    }
    int layer_index = p_layer - from_layer_;
    if (layer_index < 0 || layer_index >= tile_shape_count())
    {
        return nullptr;
    }
    return get_tree_shape(*p_search_tree, layer_index);
}

bool Via::is_tail() const
{
    std::vector<Item*> contact_list = get_normal_contacts();
    if (contact_list.size() <= 1)
    {
        return true;
    }
    auto it = contact_list.begin();
    Item* current_contact_item = *it;
    int first_contact_first_layer = current_contact_item->first_layer();
    int first_contact_last_layer = current_contact_item->last_layer();
    for (++it; it != contact_list.end(); ++it)
    {
        current_contact_item = *it;
        if (current_contact_item->first_layer() != first_contact_first_layer
            || current_contact_item->last_layer() != first_contact_last_layer)
        {
            return false;
        }
    }
    return true;
}

bool Via::is_obstacle(const Item* p_other) const
{
    // Port of Java Via.isObstacle(Item).
    if (p_other == this || dynamic_cast<const ComponentObstacleArea*>(p_other) != nullptr)
    {
        return false;
    }
    if (const auto* area = dynamic_cast<const ConductionArea*>(p_other); area != nullptr && !area->get_is_obstacle())
    {
        return false;
    }
    if (!p_other->shares_net(this))
    {
        return true;
    }
    if (dynamic_cast<const Trace*>(p_other) != nullptr)
    {
        return false;
    }
    const auto* pin = dynamic_cast<const Pin*>(p_other);
    return !attach_allowed_ || pin == nullptr || !pin->drill_allowed();
}

} // namespace freerouting::board
