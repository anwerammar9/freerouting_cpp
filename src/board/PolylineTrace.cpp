#include "board/PolylineTrace.h"

#include "board/BasicBoard.h"
#include "board/ConductionArea.h"
#include "board/Pin.h"
#include "board/PullTightAlgo.h"
#include "board/RoutingBoard.h"
#include "board/ShapeSearchTree.h"
#include "board/Via.h"
#include "geometry/planar/Direction.h"
#include "rules/BoardRules.h"
#include "datastructures/Signum.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/LineSegment.h"
#include "geometry/planar/Simplex.h"
#include "logger/FRLogger.h"
#include "rules/Net.h"
#include "rules/NetClass.h"

#include <algorithm>
#include <limits>

namespace freerouting {
namespace board {

PolylineTrace::PolylineTrace(const std::shared_ptr<geometry::planar::Polyline>& p_polyline,
                             int p_layer, int p_half_width,
                             const std::vector<int>& p_net_no_arr,
                             int p_clearance_type, int p_id_no, int p_group_no,
                             FixedState p_fixed_state)
    : Trace(p_layer, p_half_width, p_net_no_arr, p_clearance_type, p_id_no, p_group_no, p_fixed_state)
    , polyline_(p_polyline)
{
    if (p_polyline == nullptr || p_polyline->arr.size() < 3)
    {
        logger::FRLogger::instance().warn("PolylineTrace: polyline with >= 3 lines expected");
    }
    if (p_polyline != nullptr)
    {
        set_bounding_box(p_polyline->bounding_box().offset(get_half_width()));
    }
}

void PolylineTrace::ensure_corners() const
{
    if (!corner_points_.empty() || polyline_ == nullptr)
    {
        return;
    }
    // Java parity: Polyline.corner() returns the exact intersection of the adjacent lines, an
    // IntPoint or a RationalPoint. Pieces whose rational end corners are equal must combine (T611h).
    const int count = polyline_->corner_count();
    corner_points_.reserve(static_cast<size_t>(std::max(count, 0)));
    for (int i = 0; i < count; ++i)
    {
        corner_points_.push_back(std::shared_ptr<geometry::planar::Point>(polyline_->corner_exact(i)));
    }
}

const geometry::planar::Point& PolylineTrace::first_corner() const
{
    static const geometry::planar::IntPoint origin(0, 0);
    ensure_corners();
    if (corner_points_.empty())
    {
        return origin;
    }
    return *corner_points_.front();
}

std::shared_ptr<geometry::planar::Point> PolylineTrace::own_corner(int p_index) const
{
    ensure_corners();
    if (corner_points_.empty())
    {
        return std::make_shared<geometry::planar::IntPoint>(0, 0);
    }
    return (p_index < 0) ? corner_points_.back() : corner_points_[static_cast<size_t>(p_index)];
}

const geometry::planar::Point& PolylineTrace::last_corner() const
{
    static const geometry::planar::IntPoint origin(0, 0);
    ensure_corners();
    if (corner_points_.empty())
    {
        return origin;
    }
    return *corner_points_.back();
}

const std::vector<std::shared_ptr<geometry::planar::Point>>& PolylineTrace::corners() const
{
    ensure_corners();
    return corner_points_;
}

int PolylineTrace::corner_count() const
{
    if (polyline_ == nullptr)
    {
        return 0;
    }
    return static_cast<int>(std::max<int64_t>(polyline_->arr.size() - 1, 0));
}

const geometry::planar::Point& PolylineTrace::corner(int p_index) const
{
    static const geometry::planar::IntPoint origin(0, 0);
    ensure_corners();
    if (corner_points_.empty())
    {
        return origin;
    }
    const size_t index = static_cast<size_t>(std::clamp(p_index, 0, static_cast<int>(corner_points_.size()) - 1));
    return *corner_points_[index];
}

double PolylineTrace::get_length() const
{
    if (polyline_ == nullptr)
    {
        return 0.0;
    }
    return polyline_->length_approx();
}

int PolylineTrace::tile_shape_count() const
{
    if (polyline_ == nullptr)
    {
        return 0;
    }
    return static_cast<int>(std::max<int64_t>(polyline_->arr.size() - 2, 0));
}

std::shared_ptr<geometry::planar::TileShape> PolylineTrace::get_trace_connection_shape(
    const datastructures::ShapeTree& p_tree, int p_index) const
{
    (void)p_tree;
    if (p_index < 0 || p_index >= tile_shape_count())
    {
        logger::FRLogger::instance().warn("PolylineTrace.get_trace_connection_shape index out of range");
        return nullptr;
    }
    // Java PolylineTraceGeometry.connectionShape: the zero-width simplex of the
    // p_index + 1-th line segment.
    geometry::planar::LineSegment curr_line_segment(*polyline_, p_index + 1);
    std::unique_ptr<geometry::planar::Simplex> simplex = curr_line_segment.to_simplex();
    std::unique_ptr<geometry::planar::TileShape> result = simplex->simplify();
    return std::shared_ptr<geometry::planar::TileShape>(std::move(result));
}

std::vector<std::shared_ptr<geometry::planar::TileShape>> PolylineTrace::calculate_tree_shapes(
    const ShapeSearchTree& p_search_tree) const
{
    // Java PolylineTraceSearchTreeAdapter.calculateTreeShapes: the exact offset segment shapes.
    return p_search_tree.calculate_tree_shapes(*this);
}

void PolylineTrace::clear_derived_data()
{
    corner_points_.clear();
    Item::clear_derived_data();
}

namespace {

/** Java PolylineTraceSearchTreeAdapter.hasDefaultEntries. */
bool has_default_tree_entries(const PolylineTrace& p_first, const PolylineTrace& p_second)
{
    BasicBoard* board = p_first.get_board();
    if (board == nullptr || board->get_search_tree_manager() == nullptr)
    {
        return false;
    }
    const ShapeSearchTree* default_tree = board->get_search_tree_manager()->get_default_tree();
    return default_tree != nullptr && !p_first.get_search_tree_entries(*default_tree).empty()
        && !p_second.get_search_tree_entries(*default_tree).empty();
}

} // namespace

void PolylineTrace::replace_geometry(const geometry::planar::Polyline& p_new_polyline)
{
    // The old entries are removed before the geometry and the derived data are changed, and the
    // new geometry is inserted only after both changes are complete.
    SearchTreeManager* manager = get_board() != nullptr ? get_board()->get_search_tree_manager() : nullptr;
    if (manager != nullptr)
    {
        manager->remove(this);
    }
    polyline_ = std::make_shared<geometry::planar::Polyline>(p_new_polyline);
    clear_derived_data();
    set_bounding_box(polyline_->bounding_box().offset(get_half_width()));
    if (manager != nullptr)
    {
        manager->insert(this);
    }
}

void PolylineTrace::set_polyline_keeping_tree_entries(const geometry::planar::Polyline& p_new_polyline)
{
    polyline_ = std::make_shared<geometry::planar::Polyline>(p_new_polyline);
    corner_points_.clear();
    set_bounding_box(polyline_->bounding_box().offset(get_half_width()));
    content_changed();
}

void PolylineTrace::change(const std::shared_ptr<geometry::planar::Polyline>& p_new_polyline)
{
    if (p_new_polyline == nullptr)
    {
        return;
    }
    if (!is_on_board())
    {
        // Just change the polyline of this trace.
        polyline_ = p_new_polyline;
        corner_points_.clear();
        set_bounding_box(polyline_->bounding_box().offset(get_half_width()));
        content_changed();
        return;
    }
    BasicBoard* board = get_board();
    auto* routing_board = dynamic_cast<RoutingBoard*>(board);
    if (routing_board != nullptr)
    {
        routing_board->additional_update_after_change(this);
    }
    // Java: board.item_list.save_for_undo(this) - no undo in the C++ port.

    // Java parity: PolylineTrace.change compares the old and the new lines with
    // Java reference equality (newPolyline.lines[i] != lines.lines[i]), because
    // the tightener hands back the untouched Line objects of the old polyline.
    // Line::identity() stands in for the reference. A value comparison is not
    // enough: it decides the keep counts and with them which search tree leaves
    // are reused, and the leaf positions decide the visiting order of later tree
    // searches. E.g. a reversed polyline (correct_connection_to_pin at the end)
    // consists of new lines only, so Java rebuilds every leaf (T611i).
    const std::vector<geometry::planar::Line>& new_arr = p_new_polyline->arr;
    const std::vector<geometry::planar::Line>& old_arr = polyline_->arr;
    const int last_index = static_cast<int>(std::min(new_arr.size(), old_arr.size()));
    int index_of_first_different_line = last_index;
    for (int i = 0; i < last_index; ++i)
    {
        if (new_arr[i].identity() != old_arr[i].identity())
        {
            index_of_first_different_line = i;
            break;
        }
    }
    if (index_of_first_different_line == last_index)
    {
        return; // both polylines are equal, no change necessary
    }
    int index_of_last_different_line = -1;
    for (int i = 1; i <= last_index; ++i)
    {
        if (new_arr[new_arr.size() - i].identity() != old_arr[old_arr.size() - i].identity())
        {
            index_of_last_different_line = static_cast<int>(new_arr.size()) - i;
            break;
        }
    }
    if (index_of_last_different_line < 0)
    {
        return; // both polylines are equal, no change necessary
    }

    // Java ShapeSearchTree.changeEntries reuses the leaves outside the changed range, so they keep
    // their tree positions, which decide the visiting order of later tree searches (T611f). The
    // precalculated tree shapes must not be cleared here, change_entries updates them.
    const int keep_at_start_count = std::max(index_of_first_different_line - 2, 0);
    const int keep_at_end_count =
        std::max(static_cast<int>(new_arr.size()) - index_of_last_different_line - 3, 0);
    SearchTreeManager* manager = board != nullptr ? board->get_search_tree_manager() : nullptr;
    if (manager != nullptr)
    {
        manager->change_entries(*this, *p_new_polyline, keep_at_start_count, keep_at_end_count);
    }
    polyline_ = p_new_polyline;
    corner_points_.clear();
    set_bounding_box(polyline_->bounding_box().offset(get_half_width()));
    // change_entries renewed the tree epoch before the corners changed (normal contacts cache).
    content_changed();

    std::unique_ptr<geometry::planar::IntOctagon> clip_shape;
    if (routing_board != nullptr && routing_board->changed_area() != nullptr)
    {
        clip_shape = std::make_unique<geometry::planar::IntOctagon>(
            routing_board->changed_area()->get_area(get_layer()));
    }
    normalize(clip_shape.get());
}

bool PolylineTrace::pull_tight(bool p_own_net_only, int p_pull_tight_accuracy,
                               datastructures::Stoppable* p_stoppable)
{
    auto* routing_board = dynamic_cast<RoutingBoard*>(get_board());
    if (routing_board == nullptr)
    {
        return false;
    }
    std::vector<int> opt_net_no_arr;
    if (p_own_net_only)
    {
        opt_net_no_arr = get_net_nos();
    }
    std::unique_ptr<PullTightAlgo> pull_tight_algo = PullTightAlgo::get_instance(
        routing_board, opt_net_no_arr, nullptr, p_pull_tight_accuracy, p_stoppable, -1, nullptr,
        -1);
    return pull_tight(pull_tight_algo.get());
}

bool PolylineTrace::pull_tight(PullTightAlgo* p_pull_tight_algo)
{
    if (p_pull_tight_algo == nullptr || polyline_ == nullptr)
    {
        return false;
    }
    if (!is_on_board())
    {
        // This trace may have been deleted in a trace split for example
        return false;
    }
    if (is_shove_fixed())
    {
        return false;
    }
    if (!nets_normal())
    {
        return false;
    }
    const std::vector<int>& only_nets = p_pull_tight_algo->only_net_nos();
    if (!only_nets.empty() && !nets_equal(only_nets))
    {
        return false;
    }
    const std::vector<int>& net_nos = get_net_nos();
    if (!net_nos.empty())
    {
        const rules::Net* net = get_board()->get_rules().get_nets().get(net_nos[0]);
        if (net == nullptr || net->get_net_class() == nullptr
            || !net->get_net_class()->is_pull_tight())
        {
            return false;
        }
    }
    geometry::planar::Polyline new_lines = p_pull_tight_algo->pull_tight(
        *polyline_, get_layer(), get_half_width(), net_nos, get_clearance_class(),
        touching_pins_at_end_corners());
    // Java: newLines != lines (the tightener returns its input polyline when nothing changed).
    // The C++ returns a copy, so compare the identities of the lines.
    bool changed = new_lines.arr.size() != polyline_->arr.size();
    if (!changed)
    {
        for (size_t i = 0; i < new_lines.arr.size(); ++i)
        {
            if (new_lines.arr[i].identity() != polyline_->arr[i].identity())
            {
                changed = true;
                break;
            }
        }
    }
    if (changed)
    {
        change(std::make_shared<geometry::planar::Polyline>(new_lines));
        return true;
    }
    const rules::AngleRestriction angle_restriction = get_board()->get_rules().get_trace_angle_restriction();
    if (angle_restriction != rules::AngleRestriction::RIGHT
        && get_board()->get_rules().get_pin_edge_to_turn_dist() > 0)
    {
        if (swap_connection_to_pin(true))
        {
            pull_tight(p_pull_tight_algo);
            return true;
        }
        if (swap_connection_to_pin(false))
        {
            pull_tight(p_pull_tight_algo);
            return true;
        }
        // optimize algorithm could not improve the trace, try to remove acid traps
        if (correct_connection_to_pin(true, angle_restriction))
        {
            pull_tight(p_pull_tight_algo);
            return true;
        }
        if (correct_connection_to_pin(false, angle_restriction))
        {
            pull_tight(p_pull_tight_algo);
            return true;
        }
    }
    return false;
}

namespace {

/** The first Pin in p_contacts, or nullptr. */
Pin* first_contact_pin(const ItemSet& p_contacts)
{
    for (Item* curr_contact : p_contacts)
    {
        if (auto* pin = item_cast<Pin>(curr_contact))
        {
            return pin;
        }
    }
    return nullptr;
}

/** Java Line.direction(): the normalized direction of p_line. */
std::unique_ptr<geometry::planar::Direction> line_direction(const geometry::planar::Line& p_line)
{
    return geometry::planar::Direction::get_instance(p_line.direction());
}

} // namespace

bool PolylineTrace::check_connection_to_pin(bool p_at_start) const
{
    // Port of Java PolylineTrace.checkConnectionToPin().
    BasicBoard* board = get_board();
    if (board == nullptr || polyline_ == nullptr)
    {
        return true;
    }
    if (corner_count() < 2)
    {
        return true;
    }
    Pin* contact_pin = first_contact_pin(p_at_start ? get_start_contacts() : get_end_contacts());
    if (contact_pin == nullptr)
    {
        return true;
    }
    const std::vector<Pin::TraceExitRestriction> trace_exit_restrictions =
        contact_pin->get_trace_exit_restrictions(get_layer());
    if (trace_exit_restrictions.empty())
    {
        return true;
    }
    // Exact, like Java: a rational end corner changes the direction compared below.
    std::unique_ptr<geometry::planar::Point> end_corner;
    std::unique_ptr<geometry::planar::Point> prev_end_corner;
    if (p_at_start)
    {
        end_corner = polyline_->corner_exact(0);
        prev_end_corner = polyline_->corner_exact(1);
    }
    else
    {
        end_corner = polyline_->corner_exact(polyline_->corner_count() - 1);
        prev_end_corner = polyline_->corner_exact(polyline_->corner_count() - 2);
    }
    std::unique_ptr<geometry::planar::Direction> trace_end_direction =
        geometry::planar::Direction::get_instance(*end_corner, *prev_end_corner);
    if (trace_end_direction == nullptr)
    {
        return true;
    }
    const Pin::TraceExitRestriction* matching_exit_restriction = nullptr;
    for (const Pin::TraceExitRestriction& curr_exit_restriction : trace_exit_restrictions)
    {
        if (trace_end_direction->equals(&curr_exit_restriction.direction))
        {
            matching_exit_restriction = &curr_exit_restriction;
            break;
        }
    }
    if (matching_exit_restriction == nullptr)
    {
        return false;
    }
    const double edge_to_turn_dist = board->get_rules().get_pin_edge_to_turn_dist();
    if (edge_to_turn_dist < 0)
    {
        return false;
    }
    const double end_line_length = end_corner->to_float().distance(prev_end_corner->to_float());
    // Java BasicBoard.clearanceValue() adds the clearance safety margin.
    const double curr_clearance = board->get_rules().get_clearance_matrix().get_value(
        get_clearance_class(), contact_pin->get_clearance_class(), get_layer(), true);
    const double add_width = std::max(edge_to_turn_dist, curr_clearance + 1);
    const double preserve_length = matching_exit_restriction->min_trace_length + get_half_width() + add_width;
    return preserve_length <= end_line_length;
}

bool PolylineTrace::correct_connection_to_pin(bool p_at_start, rules::AngleRestriction p_angle_restriction)
{
    // Port of Java PolylineTrace.correctConnectionToPin().
    namespace fp = geometry::planar;
    if (check_connection_to_pin(p_at_start))
    {
        return false;
    }
    BasicBoard* board = get_board();
    const fp::Polyline trace_polyline = p_at_start ? *polyline_ : polyline_->reverse();
    Pin* contact_pin = first_contact_pin(p_at_start ? get_start_contacts() : get_end_contacts());
    if (contact_pin == nullptr)
    {
        return false;
    }
    const std::vector<Pin::TraceExitRestriction> trace_exit_restrictions =
        contact_pin->get_trace_exit_restrictions(get_layer());
    if (trace_exit_restrictions.empty())
    {
        return false;
    }
    auto* tile_pin_shape =
        dynamic_cast<const fp::ConvexTileShape*>(contact_pin->get_shape(get_layer() - contact_pin->first_layer()));
    if (tile_pin_shape == nullptr)
    {
        return false;
    }
    const double edge_to_turn_dist = board->get_rules().get_pin_edge_to_turn_dist();
    if (edge_to_turn_dist < 0)
    {
        return false;
    }
    const double curr_clearance = board->get_rules().get_clearance_matrix().get_value(
        get_clearance_class(), contact_pin->get_clearance_class(), get_layer(), true);
    const double add_width = std::max(edge_to_turn_dist, curr_clearance + 1);
    std::unique_ptr<fp::TileShape> offset_pin_shape = tile_pin_shape->tile().offset(get_half_width() + add_width);
    if (offset_pin_shape == nullptr)
    {
        return false;
    }
    if (p_angle_restriction == rules::AngleRestriction::RIGHT || offset_pin_shape->is_IntBox())
    {
        offset_pin_shape = std::make_unique<fp::IntBox>(offset_pin_shape->bounding_box());
    }
    else if (p_angle_restriction == rules::AngleRestriction::FORTY_FIVE)
    {
        offset_pin_shape = std::make_unique<fp::IntOctagon>(offset_pin_shape->bounding_octagon());
    }
    const std::vector<std::pair<int, int>> entries = offset_pin_shape->entrance_points(trace_polyline);
    if (entries.empty())
    {
        return false;
    }
    const std::pair<int, int> latest_entry_tuple = entries.back();
    const fp::FloatPoint trace_entry_location_approx =
        trace_polyline.arr[static_cast<size_t>(latest_entry_tuple.first)].intersection_approx(
            offset_pin_shape->border_line(latest_entry_tuple.second));
    // calculate the nearest legal pin exit point to trace_entry_location_approx
    double min_exit_corner_distance = std::numeric_limits<double>::max();
    std::optional<fp::Line> nearest_pin_exit_ray;
    int nearest_border_line_no = -1;
    std::optional<fp::IntDirection> pin_exit_direction;
    std::optional<fp::FloatPoint> nearest_exit_corner;
    constexpr double tolerance = 1;
    const fp::IntPoint pin_center = contact_pin->get_center();
    for (const Pin::TraceExitRestriction& curr_exit_restriction : trace_exit_restrictions)
    {
        const int curr_intersecting_border_line_no =
            offset_pin_shape->intersecting_border_line_no(pin_center, curr_exit_restriction.direction);
        if (curr_intersecting_border_line_no < 0)
        {
            continue;
        }
        const fp::Line curr_pin_exit_ray = fp::Line::get_instance(pin_center, curr_exit_restriction.direction);
        const fp::FloatPoint curr_exit_corner =
            curr_pin_exit_ray.intersection_approx(offset_pin_shape->border_line(curr_intersecting_border_line_no));
        const double curr_exit_corner_distance = curr_exit_corner.distance_square(trace_entry_location_approx);
        bool new_nearest_corner_found = false;
        if (curr_exit_corner_distance + tolerance < min_exit_corner_distance)
        {
            new_nearest_corner_found = true;
        }
        else if (curr_exit_corner_distance < min_exit_corner_distance + tolerance && nearest_exit_corner.has_value())
        {
            // the distances are near equal, compare to the previous corners of trace_polyline
            for (int i = 1; i < trace_polyline.corner_count(); ++i)
            {
                const fp::FloatPoint curr_trace_corner = trace_polyline.corner_approx(i);
                const double curr_trace_corner_distance = curr_trace_corner.distance_square(curr_exit_corner);
                const double old_trace_corner_distance = curr_trace_corner.distance_square(*nearest_exit_corner);
                if (curr_trace_corner_distance + tolerance < old_trace_corner_distance)
                {
                    new_nearest_corner_found = true;
                    break;
                }
                if (curr_trace_corner_distance > old_trace_corner_distance + tolerance)
                {
                    break;
                }
            }
        }
        if (new_nearest_corner_found)
        {
            min_exit_corner_distance = curr_exit_corner_distance;
            nearest_pin_exit_ray = curr_pin_exit_ray;
            nearest_border_line_no = curr_intersecting_border_line_no;
            pin_exit_direction.emplace(curr_exit_restriction.direction);
            nearest_exit_corner = curr_exit_corner;
        }
    }
    if (!nearest_pin_exit_ray.has_value())
    {
        // Java would fail with a NullPointerException below.
        return false;
    }

    // append the polygon piece around the border of the pin shape.
    const int corner_count = offset_pin_shape->border_line_count();
    const int clock_wise_side_diff = (nearest_border_line_no - latest_entry_tuple.second + corner_count) % corner_count;
    const int counter_clock_wise_side_diff =
        (latest_entry_tuple.second - nearest_border_line_no + corner_count) % corner_count;
    int curr_border_line_no = nearest_border_line_no;
    std::vector<fp::Line> curr_lines;
    curr_lines.push_back(*nearest_pin_exit_ray);
    if (counter_clock_wise_side_diff <= clock_wise_side_diff)
    {
        for (int i = 0; i <= counter_clock_wise_side_diff; ++i)
        {
            curr_lines.push_back(offset_pin_shape->border_line(curr_border_line_no));
            curr_border_line_no = (curr_border_line_no + 1) % corner_count;
        }
    }
    else
    {
        for (int i = 0; i <= clock_wise_side_diff; ++i)
        {
            curr_lines.push_back(offset_pin_shape->border_line(curr_border_line_no));
            curr_border_line_no = (curr_border_line_no - 1 + corner_count) % corner_count;
        }
    }
    curr_lines.push_back(trace_polyline.arr[static_cast<size_t>(latest_entry_tuple.first)]);

    const fp::Polyline border_polyline(curr_lines);
    if (!board->check_polyline_trace(border_polyline, get_layer(), get_half_width(), get_net_nos(),
                                     get_clearance_class()))
    {
        return false;
    }

    std::vector<fp::Line> cut_lines;
    cut_lines.push_back(curr_lines[curr_lines.size() - 2]);
    cut_lines.insert(cut_lines.end(), trace_polyline.arr.begin() + latest_entry_tuple.first, trace_polyline.arr.end());
    const fp::Polyline cut_polyline(cut_lines);
    fp::Polyline changed_polyline;
    if (cut_polyline.corner_equals(0, cut_polyline, cut_polyline.corner_count() - 1))
    {
        changed_polyline = border_polyline;
    }
    else
    {
        changed_polyline = *border_polyline.combine(cut_polyline);
    }
    if (!p_at_start)
    {
        changed_polyline = changed_polyline.reverse();
    }
    change(std::make_shared<fp::Polyline>(changed_polyline));

    // create a shove fixed exit line.
    std::vector<fp::Line> exit_lines;
    exit_lines.push_back(fp::Line::get_instance(pin_center, pin_exit_direction->turn_45_degree_int(2)));
    exit_lines.push_back(*nearest_pin_exit_ray);
    exit_lines.push_back(offset_pin_shape->border_line(nearest_border_line_no));
    board->insert_trace(std::make_shared<fp::Polyline>(exit_lines), get_layer(), get_half_width(), get_net_nos(),
                        get_clearance_class(), FixedState::SHOVE_FIXED);
    return true;
}

bool PolylineTrace::swap_connection_to_pin(bool p_at_start)
{
    // Port of Java PolylineTrace.swapConnectionToPin().
    namespace fp = geometry::planar;
    const fp::Polyline trace_polyline = p_at_start ? *polyline_ : polyline_->reverse();
    const ItemSet contact_list = p_at_start ? get_start_contacts() : get_end_contacts();
    if (contact_list.size() != 1)
    {
        return false;
    }
    Item* curr_contact = *contact_list.begin();
    auto* contact_trace = item_cast<PolylineTrace>(curr_contact);
    if (!(curr_contact->get_fixed_state() == FixedState::SHOVE_FIXED && contact_trace != nullptr))
    {
        return false;
    }
    const fp::Polyline& contact_polyline = contact_trace->polyline();
    const std::unique_ptr<fp::Direction> contact_last_line_direction =
        line_direction(contact_polyline.arr[contact_polyline.arr.size() - 2]);
    // look, if this trace has a sharp angle with the contact trace.
    const std::unique_ptr<fp::Direction> first_line_direction = line_direction(trace_polyline.arr[1]);
    // check for sharp angle
    bool check_swap = contact_last_line_direction->projection(*first_line_direction)
        == datastructures::Signum::NEGATIVE;
    if (!check_swap)
    {
        const double half_width = get_half_width();
        if (trace_polyline.arr.size() > 3
            && trace_polyline.corner_approx(0).distance_square(trace_polyline.corner_approx(1))
                <= half_width * half_width)
        {
            // check also for sharp angle with the second line
            check_swap = contact_last_line_direction->projection(*line_direction(trace_polyline.arr[2]))
                == datastructures::Signum::NEGATIVE;
        }
    }
    if (!check_swap)
    {
        return false;
    }
    Pin* contact_pin = first_contact_pin(contact_trace->get_start_contacts());
    if (contact_pin == nullptr)
    {
        return false;
    }
    const std::unique_ptr<fp::Polyline> combined_polyline = contact_polyline.combine(trace_polyline);
    const std::optional<fp::IntDirection> nearest_pin_exit_direction =
        contact_pin->calc_nearest_exit_restriction_direction(*combined_polyline, get_half_width(), get_layer());
    if (!nearest_pin_exit_direction.has_value()
        || line_direction(contact_polyline.arr[1])->equals(&*nearest_pin_exit_direction))
    {
        return false; // direction would not be changed
    }
    contact_trace->set_fixed_state(get_fixed_state());
    combine();
    return true;
}

namespace {

std::optional<geometry::planar::Line> line_through_point(
    const geometry::planar::IntPoint& p_point,
    const geometry::planar::Direction& p_dir)
{
    if (const auto* int_dir = dynamic_cast<const geometry::planar::IntDirection*>(&p_dir))
    {
        return geometry::planar::Line::get_instance(p_point, *int_dir);
    }
    return std::nullopt;
}

} // namespace

std::vector<Trace*> PolylineTrace::split(const geometry::planar::Point& p_point)
{
    std::vector<Trace*> result;
    if (polyline_ == nullptr)
    {
        return result;
    }
    const auto* int_point = dynamic_cast<const geometry::planar::IntPoint*>(&p_point);
    if (int_point == nullptr)
    {
        // Java: LineSegment.contains() is false for points, which are not IntPoints.
        logger::FRLogger::instance().warn(
            "LineSegments.contains currently only implemented for IntPoints");
        return result;
    }
    const geometry::planar::IntPoint& probe = *int_point;
    for (int i = 0; i + 2 < static_cast<int>(polyline_->arr.size()); ++i)
    {
        geometry::planar::LineSegment curr_segment(*polyline_, i + 1);
        if (curr_segment.contains(probe))
        {
            std::unique_ptr<geometry::planar::Direction> split_dir =
                geometry::planar::Direction::get_instance(curr_segment.get_line().direction());
            std::unique_ptr<geometry::planar::Direction> turned = split_dir->turn_45_degree(2);
            std::optional<geometry::planar::Line> split_line =
                line_through_point(probe, *turned);
            if (!split_line.has_value())
            {
                continue;
            }
            std::optional<std::array<PolylineTrace*, 2>> pieces =
                split_at_line(i + 1, *split_line);
            if (pieces.has_value())
            {
                for (PolylineTrace* piece : *pieces)
                {
                    if (piece != nullptr)
                    {
                        result.push_back(piece);
                    }
                }
                return result;
            }
        }
    }
    return result;
}

std::optional<std::array<PolylineTrace*, 2>> PolylineTrace::split_at_line(
    int p_line_no, const geometry::planar::Line& p_new_end_line)
{
    if (!is_on_board() || polyline_ == nullptr)
    {
        return std::nullopt;
    }
    // Java guard: if this trace cannot be deleted (e.g. USER_FIXED / protect), splitting would leave
    // the original on the board AND insert duplicate pieces, and the normalize loops would never
    // converge.
    if (is_deletion_forbidden())
    {
        return std::nullopt;
    }
    std::vector<std::unique_ptr<geometry::planar::Polyline>> split_polylines =
        polyline_->split(p_line_no, p_new_end_line);
    if (split_polylines.size() != 2)
    {
        return std::nullopt;
    }
    if (split_inside_drill_pad_prohibited(p_line_no, p_new_end_line))
    {
        return std::nullopt;
    }
    auto* routing_board = dynamic_cast<RoutingBoard*>(get_board());
    if (routing_board == nullptr)
    {
        return std::nullopt;
    }
    routing_board->remove_item(this);
    std::array<PolylineTrace*, 2> result{nullptr, nullptr};
    for (int k = 0; k < 2; ++k)
    {
        result[k] = get_board()->insert_trace_without_cleaning(
            std::make_shared<geometry::planar::Polyline>(*split_polylines[k]), get_layer(),
            get_half_width(), get_net_nos(), get_clearance_class(), get_fixed_state());
    }
    return result;
}

std::vector<PolylineTrace*> PolylineTrace::split(
    const geometry::planar::IntOctagon* p_clip_shape)
{
    std::vector<PolylineTrace*> result;
    if (!nets_normal())
    {
        // only normal nets are split
        result.push_back(this);
        return result;
    }
    BasicBoard* board = get_board();
    if (board == nullptr || polyline_ == nullptr)
    {
        result.push_back(this);
        return result;
    }
    auto* routing_board = dynamic_cast<RoutingBoard*>(board);
    bool own_trace_split = false;
    ShapeSearchTree* default_tree = board->get_search_tree_manager()->get_default_tree();
    const int line_count = static_cast<int>(polyline_->arr.size());
    for (int i = 0; i < line_count - 2 && !own_trace_split; ++i)
    {
        if (p_clip_shape != nullptr)
        {
            geometry::planar::LineSegment curr_segment(*polyline_, i + 1);
            if (!p_clip_shape->intersects(curr_segment.bounding_box()))
            {
                continue;
            }
        }
        const geometry::planar::TileShape* curr_shape = get_tree_shape(*default_tree, i);
        if (curr_shape == nullptr)
        {
            continue;
        }
        geometry::planar::LineSegment curr_line_segment(*polyline_, i + 1);
        // look for intersecting traces with the i-th line segment
        std::vector<ShapeSearchTree::TreeEntry> overlapping_entries;
        default_tree->overlapping_tree_entries(*curr_shape, get_layer(), overlapping_entries);
        for (size_t entry_idx = 0; entry_idx < overlapping_entries.size(); ++entry_idx)
        {
            if (!is_on_board())
            {
                // this trace has been deleted in a cleanup operation
                return result;
            }
            ShapeSearchTree::TreeEntry found_entry = overlapping_entries[entry_idx];
            auto* found_item = as_board_item(found_entry.object);
            if (found_item == nullptr)
            {
                continue;
            }
            if (found_item == this)
            {
                if (found_entry.shape_index_in_object >= i - 1
                    && found_entry.shape_index_in_object <= i + 1)
                {
                    // don't split own trace at this line or at neighbour lines
                    continue;
                }
                // try to handle intermediate segments of length 0 by comparing end corners
                if (i < found_entry.shape_index_in_object)
                {
                    if (polyline_->corner_equals(i + 1, *polyline_, found_entry.shape_index_in_object))
                    {
                        continue;
                    }
                }
                else
                {
                    if (polyline_->corner_equals(found_entry.shape_index_in_object + 1, *polyline_, i))
                    {
                        continue;
                    }
                }
            }
            if (!found_item->shares_net(this))
            {
                continue;
            }
            if (auto* found_trace = item_cast<PolylineTrace>(found_item))
            {
                geometry::planar::LineSegment found_line_segment(*found_trace->polyline_,
                                               found_entry.shape_index_in_object + 1);
                std::vector<geometry::planar::Line> intersecting_lines =
                    found_line_segment.intersection(curr_line_segment);
                std::vector<PolylineTrace*> split_pieces;
                bool found_trace_split = false;

                // try splitting the found trace first
                if (found_trace != this)
                {
                    for (geometry::planar::Line& intersecting_line : intersecting_lines)
                    {
                        const int line_no = found_entry.shape_index_in_object + 1;
                        std::optional<std::array<PolylineTrace*, 2>> curr_split_pieces =
                            found_trace->split_at_line(line_no, intersecting_line);
                        if (curr_split_pieces.has_value())
                        {
                            for (PolylineTrace* piece : *curr_split_pieces)
                            {
                                if (piece != nullptr)
                                {
                                    found_trace_split = true;
                                    split_pieces.push_back(piece);
                                }
                            }
                            if (found_trace_split)
                            {
                                // reread the overlapping tree entries because
                                // the board has changed. Java parity: Java appends
                                // to the same list and restarts its iterator, so the
                                // stale entries (of the removed found trace too) are
                                // visited again; the own trace may then be split at
                                // a segment of the removed trace (Issue508, T611f).
                                // Removed items stay alive, so the entries are safe.
                                default_tree->overlapping_tree_entries(
                                    *curr_shape, get_layer(), overlapping_entries);
                                entry_idx = static_cast<size_t>(-1);
                                break;
                            }
                        }
                    }
                    if (!found_trace_split)
                    {
                        split_pieces.push_back(found_trace);
                    }
                }
                // now try splitting the own trace
                std::vector<geometry::planar::Line> own_intersecting_lines =
                    curr_line_segment.intersection(found_line_segment);
                for (geometry::planar::Line& intersecting_line : own_intersecting_lines)
                {
                    std::optional<std::array<PolylineTrace*, 2>> curr_split_pieces =
                        split_at_line(i + 1, intersecting_line);
                    if (curr_split_pieces.has_value())
                    {
                        own_trace_split = true;
                        // this trace was split itself into 2.
                        if ((*curr_split_pieces)[0] != nullptr)
                        {
                            std::vector<PolylineTrace*> sub =
                                (*curr_split_pieces)[0]->split(p_clip_shape);
                            result.insert(result.end(), sub.begin(), sub.end());
                        }
                        if ((*curr_split_pieces)[1] != nullptr)
                        {
                            std::vector<PolylineTrace*> sub =
                                (*curr_split_pieces)[1]->split(p_clip_shape);
                            result.insert(result.end(), sub.begin(), sub.end());
                        }
                        break;
                    }
                }
                if (found_trace_split || own_trace_split)
                {
                    // something was split,
                    // remove cycles containing a split piece
                    for (PolylineTrace* curr_piece : split_pieces)
                    {
                        board->remove_if_cycle(curr_piece);
                    }
                    // remove cycles in the own split pieces last
                    // to preserve them, if possible
                    for (PolylineTrace* curr_piece : result)
                    {
                        board->remove_if_cycle(curr_piece);
                    }
                }
            }
            else if (auto* curr_drill_item = item_cast<DrillItem>(found_item))
            {
                const geometry::planar::IntPoint split_point = curr_drill_item->get_center();
                if (curr_line_segment.contains(split_point))
                {
                    std::unique_ptr<geometry::planar::Direction> split_dir =
                        geometry::planar::Direction::get_instance(
                            curr_line_segment.get_line().direction());
                    std::unique_ptr<geometry::planar::Direction> turned =
                        split_dir->turn_45_degree(2);
                    std::optional<geometry::planar::Line> split_line =
                        line_through_point(split_point, *turned);
                    if (split_line.has_value())
                    {
                        split_at_line(i + 1, *split_line);
                    }
                }
            }
            else if (!is_user_fixed())
            {
                if (auto* conduction = item_cast<ConductionArea>(found_item))
                {
                    (void)conduction;
                    bool ignore_areas = false;
                    const std::vector<int>& net_nos = get_net_nos();
                    if (!net_nos.empty())
                    {
                        const rules::Net* curr_net =
                            board->get_rules().get_nets().get(net_nos[0]);
                        if (curr_net != nullptr && curr_net->get_net_class() != nullptr)
                        {
                            ignore_areas = curr_net->get_net_class()
                                               ->is_ignore_cycles_with_areas();
                        }
                    }
                    ItemSet start_contacts = get_start_contacts();
                    ItemSet end_contacts = get_end_contacts();
                    if (!ignore_areas && start_contacts.count(found_item) > 0
                        && end_contacts.count(found_item) > 0)
                    {
                        // this trace can be removed because of cycle with conduction area
                        if (routing_board != nullptr)
                        {
                            routing_board->remove_item(this);
                        }
                        return result;
                    }
                }
            }
        }
    }
    if (!own_trace_split)
    {
        result.push_back(this);
    }
    if (result.size() > 1 && routing_board != nullptr)
    {
        for (Item* curr_item : result)
        {
            routing_board->additional_update_after_change(curr_item);
        }
    }
    return result;
}

bool PolylineTrace::combine()
{
    // Port of Java PolylineTrace.combine(). Java iterates instead of
    // recursing, because a long chain of combinable traces grew the call stack
    // by one frame per combined trace and crashed with a StackOverflowError.
    bool something_changed = false;
    while (is_on_board() && polyline_ != nullptr
           && (combine_at_start(true) || combine_at_end(true)))
    {
        something_changed = true;
        // Java notifies the board observers here; the C++ headless port has no
        // observer bus yet.
        if (auto* routing_board = dynamic_cast<RoutingBoard*>(get_board()))
        {
            routing_board->additional_update_after_change(this);
        }
    }
    return something_changed;
}

bool PolylineTrace::combine_at_start(bool p_ignore_areas)
{
    if (polyline_ == nullptr)
    {
        return false;
    }
    // Java copies the corner (Point startCorner = firstCorner()). first_corner()
    // returns a reference into corner_points_, which clear_derived_data() below
    // empties, so keep the corner alive with a copy of the cache entry.
    const std::shared_ptr<geometry::planar::Point> start_corner = own_corner(0);
    ItemSet contacts = get_normal_contacts(*start_corner, false);
    if (p_ignore_areas)
    {
        for (auto it = contacts.begin(); it != contacts.end();)
        {
            if (item_cast<ConductionArea>(*it) != nullptr)
            {
                it = contacts.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }
    if (contacts.size() != 1)
    {
        return false;
    }
    PolylineTrace* other_trace = nullptr;
    bool trace_found = false;
    bool reverse_order = false;
    for (Item* curr_ob : contacts)
    {
        auto* trace = item_cast<PolylineTrace>(curr_ob);
        if (trace == nullptr || trace->polyline_ == nullptr)
        {
            continue;
        }
        if (trace->get_layer() == get_layer() && trace->nets_equal(this)
            && trace->get_half_width() == get_half_width()
            && trace->get_fixed_state() == get_fixed_state() && !trace->is_deletion_forbidden()
            && !is_deletion_forbidden())
        {
            if (start_corner->equals(&trace->last_corner()))
            {
                other_trace = trace;
                trace_found = true;
                break;
            }
            if (start_corner->equals(&trace->first_corner()))
            {
                other_trace = trace;
                reverse_order = true;
                trace_found = true;
                break;
            }
        }
    }
    if (!trace_found || other_trace == nullptr)
    {
        return false;
    }

    // Java: board.item_list.save_for_undo(this) - no undo in the C++ port.
    const std::vector<geometry::planar::Line>& this_lines = polyline_->arr;
    const std::vector<geometry::planar::Line>& other_arr = other_trace->polyline_->arr;
    if (this_lines.size() < 3 || other_arr.size() < 3)
    {
        return false;
    }
    std::vector<geometry::planar::Line> other_lines;
    if (reverse_order)
    {
        other_lines.reserve(other_arr.size());
        for (int i = static_cast<int>(other_arr.size()) - 1; i >= 0; --i)
        {
            other_lines.push_back(other_arr[i].opposite());
        }
    }
    else
    {
        other_lines = other_arr;
    }
    const bool skip_line =
        other_lines[other_lines.size() - 2].is_equal_or_opposite(this_lines[1]);
    std::vector<geometry::planar::Line> new_lines;
    new_lines.reserve(this_lines.size() + other_lines.size());
    for (size_t i = 0; i + 1 < other_lines.size(); ++i)
    {
        new_lines.push_back(other_lines[i]);
    }
    if (skip_line)
    {
        // junction line duplicated: drop it once
        new_lines.pop_back();
    }
    for (size_t i = 1; i < this_lines.size(); ++i)
    {
        new_lines.push_back(this_lines[i]);
    }
    geometry::planar::Polyline joined_polyline(new_lines);
    BasicBoard* board = get_board();
    if (board == nullptr)
    {
        return false;
    }
    SearchTreeManager* manager = board->get_search_tree_manager();
    const int new_line_count =
        static_cast<int>(this_lines.size() + other_lines.size()) - 2 - (skip_line ? 1 : 0);
    if (static_cast<int>(joined_polyline.arr.size()) != new_line_count || !has_default_tree_entries(*this, *other_trace))
    {
        // consecutive parallel lines were skipped at the join location or a trace lacks
        // search tree entries: combine without performance optimization
        replace_geometry(joined_polyline);
    }
    else
    {
        // Java reuses the tree entries; this keeps the leaves at their tree positions, which
        // decide the visiting order of later tree searches (T611f).
        int to_no = static_cast<int>(other_lines.size());
        if (skip_line)
        {
            --to_no;
        }
        manager->merge_entries_in_front(*other_trace, *this, joined_polyline,
                                        static_cast<int>(other_lines.size()) - 3, to_no);
        set_polyline_keeping_tree_entries(joined_polyline);
    }
    auto* routing_board = dynamic_cast<RoutingBoard*>(board);
    if (polyline_->arr.size() < 3)
    {
        if (routing_board != nullptr)
        {
            routing_board->remove_item(this);
        }
        if (manager != nullptr)
        {
            manager->remove(this);
        }
    }
    if (routing_board != nullptr)
    {
        routing_board->remove_item(other_trace);
    }
    if (manager != nullptr)
    {
        manager->remove(other_trace);
    }
    if (routing_board != nullptr)
    {
        routing_board->join_changed_area(start_corner->to_float(), get_layer());
    }
    return true;
}

bool PolylineTrace::combine_at_end(bool p_ignore_areas)
{
    if (polyline_ == nullptr)
    {
        return false;
    }
    // Java copies the corner (Point endCorner = lastCorner()), see combine_at_start().
    const std::shared_ptr<geometry::planar::Point> end_corner = own_corner(-1);
    ItemSet contacts = get_normal_contacts(*end_corner, false);
    if (p_ignore_areas)
    {
        for (auto it = contacts.begin(); it != contacts.end();)
        {
            if (item_cast<ConductionArea>(*it) != nullptr)
            {
                it = contacts.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }
    if (contacts.size() != 1)
    {
        return false;
    }
    PolylineTrace* other_trace = nullptr;
    bool trace_found = false;
    bool reverse_order = false;
    for (Item* curr_ob : contacts)
    {
        auto* trace = item_cast<PolylineTrace>(curr_ob);
        if (trace == nullptr || trace->polyline_ == nullptr)
        {
            continue;
        }
        if (trace->get_layer() == get_layer() && trace->nets_equal(this)
            && trace->get_half_width() == get_half_width()
            && trace->get_fixed_state() == get_fixed_state() && !trace->is_deletion_forbidden()
            && !is_deletion_forbidden())
        {
            if (end_corner->equals(&trace->first_corner()))
            {
                other_trace = trace;
                trace_found = true;
                break;
            }
            if (end_corner->equals(&trace->last_corner()))
            {
                other_trace = trace;
                reverse_order = true;
                trace_found = true;
                break;
            }
        }
    }
    if (!trace_found || other_trace == nullptr)
    {
        return false;
    }

    const std::vector<geometry::planar::Line>& this_lines = polyline_->arr;
    const std::vector<geometry::planar::Line>& other_arr = other_trace->polyline_->arr;
    if (this_lines.size() < 3 || other_arr.size() < 3)
    {
        return false;
    }
    std::vector<geometry::planar::Line> other_lines;
    if (reverse_order)
    {
        other_lines.reserve(other_arr.size());
        for (int i = static_cast<int>(other_arr.size()) - 1; i >= 0; --i)
        {
            other_lines.push_back(other_arr[i].opposite());
        }
    }
    else
    {
        other_lines = other_arr;
    }
    const bool skip_line =
        this_lines[this_lines.size() - 2].is_equal_or_opposite(other_lines[1]);
    std::vector<geometry::planar::Line> new_lines;
    new_lines.reserve(this_lines.size() + other_lines.size());
    for (size_t i = 0; i + 1 < this_lines.size(); ++i)
    {
        new_lines.push_back(this_lines[i]);
    }
    size_t other_start = 1;
    if (skip_line)
    {
        // junction line duplicated: drop it once (overwrites the last pushed
        // line, mirroring the Java arraycopy overlap)
        new_lines.pop_back();
    }
    for (size_t i = other_start; i < other_lines.size(); ++i)
    {
        new_lines.push_back(other_lines[i]);
    }
    geometry::planar::Polyline joined_polyline(new_lines);
    BasicBoard* board = get_board();
    if (board == nullptr)
    {
        return false;
    }
    SearchTreeManager* manager = board->get_search_tree_manager();
    const int new_line_count =
        static_cast<int>(this_lines.size() + other_lines.size()) - 2 - (skip_line ? 1 : 0);
    if (static_cast<int>(joined_polyline.arr.size()) != new_line_count || !has_default_tree_entries(*this, *other_trace))
    {
        // consecutive parallel lines were skipped at the join location or a trace lacks
        // search tree entries: combine without performance optimization
        replace_geometry(joined_polyline);
    }
    else
    {
        // reuse the tree entries like Java (see combine_at_start)
        int to_no = static_cast<int>(this_lines.size());
        if (skip_line)
        {
            --to_no;
        }
        manager->merge_entries_at_end(*other_trace, *this, joined_polyline,
                                      static_cast<int>(this_lines.size()) - 3, to_no);
        set_polyline_keeping_tree_entries(joined_polyline);
    }
    auto* routing_board = dynamic_cast<RoutingBoard*>(board);
    if (polyline_->arr.size() < 3)
    {
        if (routing_board != nullptr)
        {
            routing_board->remove_item(this);
        }
        if (manager != nullptr)
        {
            manager->remove(this);
        }
    }
    if (routing_board != nullptr)
    {
        routing_board->remove_item(other_trace);
    }
    if (manager != nullptr)
    {
        manager->remove(other_trace);
    }
    if (routing_board != nullptr)
    {
        routing_board->join_changed_area(end_corner->to_float(), get_layer());
    }
    return true;
}

bool PolylineTrace::normalize(const geometry::planar::IntOctagon* p_clip_shape)
{
    return normalize_impl(p_clip_shape, 0);
}

bool PolylineTrace::normalize_impl(const geometry::planar::IntOctagon* p_clip_shape,
                                   int p_normalization_depth)
{
    static constexpr int MAX_NORMALIZATION_DEPTH = 16;
    if (p_normalization_depth > MAX_NORMALIZATION_DEPTH)
    {
        // Java logs this at debug level: it is expected for geometrically complex traces.
        logger::FRLogger::instance().debug(
            "PolylineTrace.normalize: max normalization depth (" + std::to_string(MAX_NORMALIZATION_DEPTH)
            + ") reached for trace #" + std::to_string(get_id()) + " on net "
            + std::to_string(net_count() > 0 ? get_net_no(0) : -1)
            + " \xE2\x80\x94 stopping recursion, trace kept as-is.");
        return false;
    }

    // Java notifies observers here; skipped in the C++ headless port.
    std::vector<PolylineTrace*> split_pieces = split(p_clip_shape);
    bool result = split_pieces.size() != 1;
    for (PolylineTrace* curr_split_trace : split_pieces)
    {
        if (curr_split_trace != nullptr && curr_split_trace->is_on_board())
        {
            bool trace_combined = curr_split_trace->combine();
            if (curr_split_trace->corner_count() == 2
                && curr_split_trace->first_corner().equals(&curr_split_trace->last_corner()))
            {
                // remove trace with only 1 corner - only if deletion is allowed. USER_FIXED traces
                // cannot be removed; skipping them prevents an endless normalize_traces loop.
                if (!curr_split_trace->is_deletion_forbidden())
                {
                    if (auto* routing_board = dynamic_cast<RoutingBoard*>(curr_split_trace->get_board()))
                    {
                        routing_board->remove_item(curr_split_trace);
                        result = true;
                    }
                }
                else
                {
                    logger::FRLogger::instance().debug(
                        "PolylineTrace.normalize: skipping removal of degenerate user-fixed trace #"
                        + std::to_string(curr_split_trace->get_id()) + " on net "
                        + std::to_string(curr_split_trace->net_count() > 0 ? curr_split_trace->get_net_no(0) : -1)
                        + " (first==last corner)");
                }
            }
            else if (trace_combined)
            {
                curr_split_trace->normalize_impl(p_clip_shape, p_normalization_depth + 1);
                result = true;
            }
        }
    }
    return result;
}

bool PolylineTrace::split_inside_drill_pad_prohibited(
    int p_line_no, const geometry::planar::Line& p_line) const
{
    if (board_ == nullptr || polyline_ == nullptr)
    {
        return false;
    }
    std::unique_ptr<geometry::planar::Point> intersection =
        polyline_->arr[p_line_no].intersection(p_line);
    if (intersection == nullptr)
    {
        return false;
    }
    ItemSet overlap_items = board_->pick_items(*intersection, get_layer(), nullptr);
    bool pad_found = false;
    for (Item* curr_item : overlap_items)
    {
        if (!curr_item->shares_net(this))
        {
            continue;
        }
        if (auto* curr_pin = item_cast<Pin>(curr_item))
        {
            if (curr_pin->get_center().equals(intersection.get()))
            {
                return false; // split always at the center of a drill item.
            }
            pad_found = true;
        }
        else if (auto* curr_trace = item_cast<Trace>(curr_item))
        {
            if ((curr_trace != this
                 && curr_trace->first_corner().equals(intersection.get()))
                || curr_trace->last_corner().equals(intersection.get()))
            {
                return false;
            }
        }
    }
    return pad_found;
}

std::unique_ptr<Item> PolylineTrace::copy(int p_id_no) const
{
    return std::make_unique<PolylineTrace>(polyline_, get_layer(), get_half_width(),
                                          net_nos_, clearance_class_, p_id_no,
                                          component_no_, fixed_state_);
}

} // namespace board
} // namespace freerouting
