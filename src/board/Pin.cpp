#include "board/Pin.h"
#include "board/ItemSelectionFilter.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

#include "board/BoardLibrary.h"
#include "board/Component.h"
#include "board/Padstack.h"
#include "board/Trace.h"
#include "board/ObstacleArea.h"
#include "board/Padstacks.h"
#include "board/RoutingBoard.h"
#include "board/Package.h"
#include "board/LogicalPart.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/Direction.h"
#include "geometry/planar/FortyfiveDegreeDirection.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/LineSegment.h"
#include "geometry/planar/Shape.h"
#include "geometry/planar/TileShape.h"
#include "logger/FRLogger.h"

namespace freerouting::board {

Pin::Pin(int p_component_no,
             int p_pin_no,
             const std::vector<int>& p_net_nos,
             int p_clearance_class,
             int p_id_no,
             FixedState p_fixed_state,
             BasicBoard* p_board)
    : DrillItem(geometry::planar::IntPoint(0, 0), p_net_nos, p_clearance_class,
                p_id_no, p_component_no, p_fixed_state, p_board),
      pin_no_(p_pin_no),
      changed_to_(nullptr)
{
    changed_to_ = this;
    // Java Pin passes a null center to the DrillItem constructor, so that the
    // pin center is calculated from the component placement on the first
    // get_center() call.
    center_is_set_ = false;
    // Java Pin.getPadstack() resolves the padstack from the component package
    // on every call; the C++ DrillItem caches it, so resolve it here. Without
    // this every Pin created outside RoutingBoard::insert_pin (above all
    // Pin::copy, used by RoutingBoard::deep_copy) would keep a null padstack,
    // which makes its tree shapes empty and hides the pin from every search
    // tree.
    set_padstack(lookup_padstack());
}

Padstack* Pin::lookup_padstack() const
{
    // Port of Java Pin.getPadstack().
    const Component* component = get_component();
    if (component == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.get_padstack; component not found");
        return nullptr;
    }
    const Package* lib_package = component->get_package();
    if (lib_package == nullptr)
    {
        return nullptr;
    }
    const Package::Pin* package_pin = lib_package->get_pin(pin_no_);
    if (package_pin == nullptr)
    {
        return nullptr;
    }
    const auto* routing_board = dynamic_cast<const RoutingBoard*>(board_);
    if (routing_board == nullptr)
    {
        return nullptr;
    }
    return routing_board->library().padstacks().get(package_pin->padstack_id);
}

/**
 * Returns the component of this pin or nullptr, if this pin does not belong
 * to a component on the board. Mirrors the repeated
 * board.components.get(getComponentId()) lookups of the Java Pin class.
 */
Component* Pin::get_component() const
{
    // Divergence: Java board.components.get() looks up the component by its
    // 1 based component id, while the compiled C++ Components class looks up
    // a component by its index in the board component list. A pin therefore
    // refers to its component by that index in the C++ port.
    const auto* routing_board = dynamic_cast<const RoutingBoard*>(board_);
    if (routing_board == nullptr || routing_board->components() == nullptr || get_component_no() < 0)
    {
        return nullptr;
    }
    return routing_board->components()->get(get_component_no());
}

geometry::planar::IntPoint Pin::relative_location() const
{
    // Port of Java Pin.relative_location(). The Java IntVector of a package pin
    // is represented by an IntPoint in C++.
    geometry::planar::IntPoint rel_location(0, 0);
    const Component* component = get_component();
    if (component == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.relative_location: component not found");
        return rel_location;
    }
    const Package* lib_package = component->get_package();
    if (lib_package == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.relative_location: package not found");
        return rel_location;
    }
    const Package::Pin* package_pin = lib_package->get_pin(pin_no_);
    if (package_pin == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.relative_location: pin no out of range");
        return rel_location;
    }
    const geometry::planar::IntPoint package_rel_location(package_pin->relative_location.x, package_pin->relative_location.y);
    rel_location = package_rel_location;
    const double component_rotation = component->get_rotation();
    const auto* routing_board = dynamic_cast<const RoutingBoard*>(board_);
    const bool flip_style_rotate_first =
        routing_board != nullptr && routing_board->get_flip_style_rotate_first();
    if (!component->is_placed_on_front() && !flip_style_rotate_first)
    {
        rel_location = geometry::planar::IntPoint(-package_rel_location.x, package_rel_location.y);
    }
    if (std::fmod(component_rotation, 90.0) == 0.0)
    {
        const int component_ninety_degree_factor = static_cast<int>(component_rotation) / 90;
        if (component_ninety_degree_factor != 0)
        {
            rel_location =
                rel_location.turn_90_degree(component_ninety_degree_factor, geometry::planar::IntPoint(0, 0));
        }
    }
    else
    {
        // rotation may be not exact. Java subtracts the origin point from the
        // rounded float vector here, which is a no-op.
        geometry::planar::FloatPoint location_approx = rel_location.to_float();
        location_approx = location_approx.rotate(component_rotation * std::acos(-1.0) / 180.0,
            geometry::planar::FloatPoint(0, 0));
        rel_location = location_approx.round();
    }
    if (!component->is_placed_on_front() && flip_style_rotate_first)
    {
        rel_location = geometry::planar::IntPoint(-rel_location.x, rel_location.y);
    }
    return rel_location;
}

std::optional<std::string> Pin::name() const
{
    // Port of Java Pin.name().
    const Component* component = get_component();
    if (component == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.name: component not found");
        return std::nullopt;
    }
    const Package* lib_package = component->get_package();
    if (lib_package == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.name: package not found");
        return std::nullopt;
    }
    const Package::Pin* package_pin = lib_package->get_pin(pin_no_);
    if (package_pin == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.name: pin no out of range");
        return std::nullopt;
    }
    return package_pin->name;
}

const geometry::planar::IntPoint& Pin::get_center() const
{
    // Port of Java Pin.get_center(). Java raises a NullPointerException, if
    // the component of the pin is not found; the C++ port returns the
    // unchanged center of the DrillItem base class.
    if (center_is_set_)
    {
        return center_;
    }
    const Component* component = get_component();
    if (component == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.get_center: component not found");
        return center_;
    }
    const geometry::planar::IntPoint rel_location = relative_location();
    geometry::planar::IntPoint pin_center(component->get_location().x + rel_location.x,
        component->get_location().y + rel_location.y);

    // check that the pin center is inside the pin shape and correct it eventually
    const Padstack* padstack = get_padstack();
    if (padstack == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.get_center: padstack not found");
    }
    else
    {
        const geometry::planar::Shape* current_shape = nullptr;
        for (int i = 0; i < padstack->get_to_layer() - padstack->get_from_layer() + 1; i++)
        {
            current_shape = get_shape(i);
            if (current_shape != nullptr)
            {
                break;
            }
        }
        if (current_shape == nullptr)
        {
            logger::FRLogger::instance().warn("Pin: At least 1 shape != null expected");
        }
        else if (!current_shape->contains_inside(pin_center))
        {
            pin_center = current_shape->centre_of_gravity().round();
        }
    }
    center_ = pin_center;
    center_is_set_ = true;
    return center_;
}

double Pin::min_width(int p_layer) const
{
    // Port of Java Pin.getMinWidth(int).
    const Padstack* padstack = get_padstack();
    if (padstack == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.min_width: padstack is null");
        return 0;
    }
    const int padstack_layer = get_padstack_layer(p_layer - first_layer());
    const geometry::planar::Shape* padstack_shape = padstack->get_shape(padstack_layer);
    if (padstack_shape == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.min_width: padstackShape is null");
        return 0;
    }
    return padstack_shape->bounding_box().min_width();
}

double Pin::get_max_width(int p_layer) const
{
    // Port of Java Pin.getMaxWidth(int).
    const Padstack* padstack = get_padstack();
    if (padstack == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.get_max_width: padstack is null");
        return 0;
    }
    const int padstack_layer = get_padstack_layer(p_layer - first_layer());
    const geometry::planar::Shape* padstack_shape = padstack->get_shape(padstack_layer);
    if (padstack_shape == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.get_max_width: padstackShape is null");
        return 0;
    }
    return padstack_shape->bounding_box().max_width();
}

int Pin::get_trace_neckdown_halfwidth(int p_layer) const
{
    // Port of Java Pin.getTraceNeckdownHalfwidth(int).
    const double result = std::max(0.5 * min_width(p_layer) - 1, 1.0);
    return static_cast<int>(result);
}

std::vector<Pin::TraceExitRestriction> Pin::get_trace_exit_restrictions(int p_layer) const
{
    // Port of Java Pin.getTraceExitRestrictions(int).
    std::vector<TraceExitRestriction> result;
    const Padstack* pin_padstack = get_padstack();
    if (pin_padstack == nullptr)
    {
        return result;
    }

    const int padstack_layer = get_padstack_layer(p_layer - first_layer());

    double pad_xy_factor = 1.5;
    // Setting 1.5 to a higher factor may hinder the shove algorithm of the
    // autorouter between the pins of SMD components, because the channels can
    // get blocked by the shove_fixed stubs.

    auto* routing_board = dynamic_cast<const RoutingBoard*>(board_);
    Component* component = nullptr;
    if (routing_board != nullptr && routing_board->components() != nullptr
        && get_component_no() > 0)
    {
        component = routing_board->components()->get(get_component_no());
        if (component != nullptr && component->get_package() != nullptr
            && component->get_package()->pin_count() <= 3)
        {
            pad_xy_factor *= 2; // allow connection to the longer side also for shorter pads
        }
    }

    std::vector<std::unique_ptr<geometry::planar::Direction>> padstack_exit_directions =
        pin_padstack->get_trace_exit_directions(padstack_layer, pad_xy_factor);
    if (padstack_exit_directions.empty() || component == nullptr)
    {
        return result;
    }

    // Java: Shape currentShape = this.getShape(layer - firstLayer()); it must be a TileShape.
    auto* tile_pad_shape = dynamic_cast<const geometry::planar::ConvexTileShape*>(get_shape(p_layer - first_layer()));
    if (tile_pad_shape == nullptr)
    {
        return result;
    }
    const geometry::planar::TileShape* pad_shape = &tile_pad_shape->tile();

    const double component_rotation = component->get_rotation();
    const geometry::planar::IntPoint pin_center = get_center();
    const geometry::planar::FloatPoint center_approx = pin_center.to_float();

    for (const auto& padstack_exit_direction : padstack_exit_directions)
    {
        const Package* lib_package = component->get_package();
        if (lib_package == nullptr)
        {
            continue;
        }
        const Package::Pin* package_pin = lib_package->get_pin(pin_no_);
        if (package_pin == nullptr)
        {
            continue;
        }
        const double current_rotation_in_degree = component_rotation + package_pin->rotation_in_degree;
        std::unique_ptr<geometry::planar::Direction> current_exit_direction;
        if (std::fmod(current_rotation_in_degree, 45.0) == 0.0)
        {
            int fortyfive_degree_factor = static_cast<int>(current_rotation_in_degree) / 45;
            current_exit_direction = padstack_exit_direction->turn_45_degree(fortyfive_degree_factor);
        }
        else
        {
            double current_angle_in_radian =
                current_rotation_in_degree * std::acos(-1.0) / 180.0 + padstack_exit_direction->angle_approx();
            current_exit_direction = geometry::planar::Direction::get_instance_approx(current_angle_in_radian);
        }
        if (current_exit_direction == nullptr)
        {
            continue;
        }
        auto* int_exit_direction = dynamic_cast<const geometry::planar::IntDirection*>(
            current_exit_direction.get());
        if (int_exit_direction == nullptr)
        {
            continue;
        }

        // Calculate the minimum line length from the pin center into the exit direction
        int intersecting_border_line_no =
            pad_shape->intersecting_border_line_no(pin_center, *int_exit_direction);
        if (intersecting_border_line_no < 0)
        {
            logger::FRLogger::instance().warn("Pin.get_trace_exit_restrictions: border line not found");
            continue;
        }
        geometry::planar::Line current_exit_line =
            geometry::planar::Line::get_instance(pin_center, *int_exit_direction);
        geometry::planar::FloatPoint nearest_border_point =
            current_exit_line.intersection_approx(pad_shape->border_line(intersecting_border_line_no));
        result.push_back(TraceExitRestriction{*int_exit_direction,
            center_approx.distance(nearest_border_point)});
    }
    return result;
}

bool Pin::has_trace_exit_restrictions() const
{
    for (int layer = first_layer(); layer <= last_layer(); ++layer)
    {
        if (!get_trace_exit_restrictions(layer).empty())
        {
            return true;
        }
    }
    return false;
}

std::optional<geometry::planar::FloatPoint> Pin::nearest_trace_exit_corner(
    const geometry::planar::FloatPoint& p_from_point, int p_trace_half_width, int p_layer) const
{
    // Port of Java Pin.nearestTraceExitCorner().
    const std::vector<TraceExitRestriction> trace_exit_restrictions =
        get_trace_exit_restrictions(p_layer);
    if (trace_exit_restrictions.empty())
    {
        return std::nullopt;
    }
    const Padstack* pin_padstack = get_padstack();
    if (pin_padstack == nullptr)
    {
        return std::nullopt;
    }
    (void)pin_padstack;
    // Java: Shape pinShape = this.getShape(layer - firstLayer()); it must be a TileShape.
    auto* tile_pin_shape = dynamic_cast<const geometry::planar::ConvexTileShape*>(get_shape(p_layer - first_layer()));
    if (tile_pin_shape == nullptr)
    {
        return std::nullopt;
    }
    const geometry::planar::TileShape* pin_shape = &tile_pin_shape->tile();
    auto* routing_board = dynamic_cast<const RoutingBoard*>(board_);
    if (routing_board == nullptr)
    {
        return std::nullopt;
    }
    const double edge_to_turn_dist = routing_board->get_rules().get_pin_edge_to_turn_dist();
    if (edge_to_turn_dist < 0)
    {
        return std::nullopt;
    }
    std::unique_ptr<geometry::planar::TileShape> offset_pin_shape =
        pin_shape->offset(edge_to_turn_dist + p_trace_half_width);
    if (offset_pin_shape == nullptr)
    {
        return std::nullopt;
    }

    // Calculate the nearest legal pin exit point to p_from_point
    const geometry::planar::IntPoint pin_center = get_center();
    double min_exit_corner_distance = std::numeric_limits<double>::max();
    std::optional<geometry::planar::FloatPoint> nearest_exit_corner;
    for (const TraceExitRestriction& current_exit_restriction : trace_exit_restrictions)
    {
        int current_intersecting_border_line_no =
            offset_pin_shape->intersecting_border_line_no(pin_center, current_exit_restriction.direction);
        if (current_intersecting_border_line_no < 0)
        {
            continue;
        }
        geometry::planar::Line current_pin_exit_ray =
            geometry::planar::Line::get_instance(pin_center, current_exit_restriction.direction);
        geometry::planar::FloatPoint current_exit_corner =
            current_pin_exit_ray.intersection_approx(
                offset_pin_shape->border_line(current_intersecting_border_line_no));
        double current_exit_corner_distance = current_exit_corner.distance_square(p_from_point);
        if (current_exit_corner_distance < min_exit_corner_distance)
        {
            min_exit_corner_distance = current_exit_corner_distance;
            nearest_exit_corner = current_exit_corner;
        }
    }
    return nearest_exit_corner;
}

std::optional<geometry::planar::IntDirection> Pin::calc_nearest_exit_restriction_direction(
    const geometry::planar::Polyline& p_trace_polyline, int p_trace_half_width, int p_layer) const
{
    // Port of Java Pin.calcNearestExitRestrictionDirection().
    const std::vector<TraceExitRestriction> trace_exit_restrictions =
        get_trace_exit_restrictions(p_layer);
    if (trace_exit_restrictions.empty())
    {
        return std::nullopt;
    }
    auto* tile_pin_shape = dynamic_cast<const geometry::planar::ConvexTileShape*>(get_shape(p_layer - first_layer()));
    if (tile_pin_shape == nullptr)
    {
        return std::nullopt;
    }
    auto* routing_board = dynamic_cast<const RoutingBoard*>(board_);
    if (routing_board == nullptr)
    {
        return std::nullopt;
    }
    const double edge_to_turn_dist = routing_board->get_rules().get_pin_edge_to_turn_dist();
    if (edge_to_turn_dist < 0)
    {
        return std::nullopt;
    }
    std::unique_ptr<geometry::planar::TileShape> offset_pin_shape =
        tile_pin_shape->tile().offset(edge_to_turn_dist + p_trace_half_width);
    if (offset_pin_shape == nullptr)
    {
        return std::nullopt;
    }
    const std::vector<std::pair<int, int>> entries = offset_pin_shape->entrance_points(p_trace_polyline);
    if (entries.empty())
    {
        return std::nullopt;
    }
    const std::pair<int, int>& latest_entry_tuple = entries.back();
    const geometry::planar::FloatPoint trace_entry_location_approx =
        p_trace_polyline.arr[static_cast<size_t>(latest_entry_tuple.first)].intersection_approx(
            offset_pin_shape->border_line(latest_entry_tuple.second));
    // calculate the nearest legal pin exit point to trace_entry_location_approx
    double min_exit_corner_distance = std::numeric_limits<double>::max();
    std::optional<geometry::planar::FloatPoint> nearest_exit_corner;
    std::optional<geometry::planar::IntDirection> pin_exit_direction;
    constexpr double tolerance = 1;
    const geometry::planar::IntPoint pin_center = get_center();
    for (const TraceExitRestriction& current_exit_restriction : trace_exit_restrictions)
    {
        const int current_intersecting_border_line_no =
            offset_pin_shape->intersecting_border_line_no(pin_center, current_exit_restriction.direction);
        if (current_intersecting_border_line_no < 0)
        {
            continue;
        }
        const geometry::planar::Line current_pin_exit_ray =
            geometry::planar::Line::get_instance(pin_center, current_exit_restriction.direction);
        const geometry::planar::FloatPoint current_exit_corner = current_pin_exit_ray.intersection_approx(
            offset_pin_shape->border_line(current_intersecting_border_line_no));
        const double current_exit_corner_distance =
            current_exit_corner.distance_square(trace_entry_location_approx);
        bool new_nearest_corner_found = false;
        if (current_exit_corner_distance + tolerance < min_exit_corner_distance)
        {
            new_nearest_corner_found = true;
        }
        else if (current_exit_corner_distance < min_exit_corner_distance + tolerance
                 && nearest_exit_corner.has_value())
        {
            // the distances are near equal, compare to the previous corners of p_trace_polyline
            for (int i = 1; i < p_trace_polyline.corner_count(); ++i)
            {
                const geometry::planar::FloatPoint current_trace_corner = p_trace_polyline.corner_approx(i);
                const double current_trace_corner_distance =
                    current_trace_corner.distance_square(current_exit_corner);
                const double old_trace_corner_distance =
                    current_trace_corner.distance_square(*nearest_exit_corner);
                if (current_trace_corner_distance + tolerance < old_trace_corner_distance)
                {
                    new_nearest_corner_found = true;
                    break;
                }
                if (current_trace_corner_distance > old_trace_corner_distance + tolerance)
                {
                    break;
                }
            }
        }
        if (new_nearest_corner_found)
        {
            min_exit_corner_distance = current_exit_corner_distance;
            pin_exit_direction.emplace(current_exit_restriction.direction);
            nearest_exit_corner = current_exit_corner;
        }
    }
    return pin_exit_direction;
}

bool Pin::is_placed_on_front() const
{
    const Component* component = get_component();
    return component == nullptr || component->is_placed_on_front();
}

int Pin::get_padstack_layer(int p_index) const
{
    // Port of Java Pin.getPadstackLayer.
    const Padstack* padstack = get_padstack();
    const Component* component = get_component();
    if (padstack == nullptr || component == nullptr || component->is_placed_on_front() || padstack->is_placed_absolute())
    {
        return p_index + first_layer();
    }
    return padstack->board_layer_count() - p_index - first_layer() - 1;
}

std::vector<std::unique_ptr<geometry::planar::Shape>> Pin::calculate_shapes() const
{
    // Port of Java Pin.getShape: all shapes are calculated at once.
    std::vector<std::unique_ptr<geometry::planar::Shape>> result;
    const Padstack* padstack = get_padstack();
    if (padstack == nullptr)
    {
        return result;
    }
    const Component* component = get_component();
    if (component == nullptr)
    {
        // C++ only: Java pins always belong to a component (it would throw
        // here). Pins built without a component (unit-test fixtures) use the
        // padstack shapes at the pin center, like a via.
        const geometry::planar::IntVector translate_vector(get_center().x, get_center().y);
        for (int i = 0; i < padstack->get_to_layer() - padstack->get_from_layer() + 1; ++i)
        {
            const geometry::planar::Shape* curr_shape = padstack->get_shape(i + first_layer());
            result.push_back(curr_shape != nullptr ? translate_pad_shape(*curr_shape, translate_vector) : nullptr);
        }
        return result;
    }
    const Package* lib_package = component->get_package();
    if (lib_package == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.get_shape: package not found");
        return result;
    }
    const Package::Pin* package_pin = lib_package->get_pin(pin_no_);
    if (package_pin == nullptr)
    {
        logger::FRLogger::instance().warn("Pin.get_shape: pinNo out of range");
        return result;
    }
    const geometry::planar::IntPoint zero(0, 0);
    const bool flip_style_rotate_first = board_ != nullptr && board_->get_flip_style_rotate_first();
    const bool mirror_on_y_axis = !component->is_placed_on_front() && !flip_style_rotate_first;
    // Java Vector.mirrorAtYAxis: (x, y) -> (-x, y)
    const geometry::planar::IntVector rel_location = mirror_on_y_axis
        ? geometry::planar::IntVector(-package_pin->relative_location.x, package_pin->relative_location.y)
        : geometry::planar::IntVector(package_pin->relative_location.x, package_pin->relative_location.y);
    const double component_rotation = component->get_rotation();
    const geometry::planar::IntPoint component_location = component->get_location();
    const geometry::planar::IntVector component_translation(component_location.x, component_location.y);
    constexpr double kPi = 3.14159265358979323846;

    const int shape_count = padstack->get_to_layer() - padstack->get_from_layer() + 1;
    result.resize(static_cast<size_t>(shape_count));
    for (int shape_index = 0; shape_index < shape_count; ++shape_index)
    {
        const geometry::planar::Shape* padstack_shape = padstack->get_shape(get_padstack_layer(shape_index));
        if (padstack_shape == nullptr)
        {
            continue;
        }
        std::unique_ptr<geometry::planar::Shape> curr_shape;
        const double pin_rotation = package_pin->rotation_in_degree;
        if (std::fmod(pin_rotation, 90.0) == 0.0)
        {
            const int pin_ninety_degree_factor = static_cast<int>(pin_rotation) / 90;
            if (pin_ninety_degree_factor != 0)
            {
                curr_shape = turn_90_degree_pad_shape(*padstack_shape, pin_ninety_degree_factor, zero);
            }
        }
        else
        {
            curr_shape = rotate_approx_pad_shape(
                *padstack_shape, pin_rotation * kPi / 180.0, geometry::planar::FloatPoint(0, 0));
        }
        const geometry::planar::Shape& rotated_shape = curr_shape ? *curr_shape : *padstack_shape;
        std::unique_ptr<geometry::planar::Shape> mirrored_shape;
        if (mirror_on_y_axis)
        {
            mirrored_shape = mirror_vertical_pad_shape(rotated_shape, zero);
        }
        // translate the shape first relative to the component
        std::unique_ptr<geometry::planar::Shape> translated_shape =
            translate_pad_shape(mirrored_shape ? *mirrored_shape : rotated_shape, rel_location);
        if (translated_shape == nullptr)
        {
            continue;
        }
        if (std::fmod(component_rotation, 90.0) == 0.0)
        {
            const int component_ninety_degree_factor = static_cast<int>(component_rotation) / 90;
            if (component_ninety_degree_factor != 0)
            {
                translated_shape = turn_90_degree_pad_shape(*translated_shape, component_ninety_degree_factor, zero);
            }
        }
        else
        {
            translated_shape = rotate_approx_pad_shape(
                *translated_shape, component_rotation * kPi / 180.0, geometry::planar::FloatPoint(0, 0));
        }
        if (translated_shape && !component->is_placed_on_front() && flip_style_rotate_first)
        {
            translated_shape = mirror_vertical_pad_shape(*translated_shape, zero);
        }
        if (translated_shape)
        {
            result[shape_index] = translate_pad_shape(*translated_shape, component_translation);
        }
    }
    return result;
}

std::unique_ptr<Item> Pin::copy(int p_id_no) const
{
    return std::make_unique<Pin>(component_no_, pin_no_, net_nos_, clearance_class_,
                                 p_id_no, fixed_state_, board_);
}

std::string Pin::to_string() const
{
    // Port of Java Pin.toString(): "pin #<pinIndex> of component #<componentId>".
    std::string result = "pin";
    if (pin_no_ > 0)
    {
        result += " #" + std::to_string(pin_no_);
    }
    if (get_component_no() > 0)
    {
        result += " of component #" + std::to_string(get_component_no());
    }
    return result;
}

bool Pin::is_obstacle(const Item* p_other) const
{
    // Port of Java Pin.isObstacle(Item).
    if (p_other == this || dynamic_cast<const ObstacleArea*>(p_other) != nullptr)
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
    // Same-net vias must be allowed to contact SMD pins during fanout.
    return !drill_allowed() || dynamic_cast<const Via*>(p_other) == nullptr;
}

bool Pin::is_selected_by_filter(const ItemSelectionFilter& p_filter) const
{
    if (!is_selected_by_fixed_filter(p_filter))
    {
        return false;
    }
    return p_filter.is_selected(ItemSelectionFilter::SelectableChoices::PINS);
}

} // namespace freerouting::board

namespace freerouting::board {

void Pin::rotate_approx(double p_angle_in_degree, const geometry::planar::FloatPoint& p_pole)
{
    (void)p_angle_in_degree;
    (void)p_pole;
    center_is_set_ = false;
    clear_derived_data();
}

void Pin::change_placement_side(const geometry::planar::IntPoint& p_pole)
{
    (void)p_pole;
    center_is_set_ = false;
    clear_derived_data();
}

std::vector<Pin*> Pin::get_swappable_pins() const
{
    std::vector<Pin*> result;
    const Component* component = get_component();
    if (component == nullptr)
    {
        return result;
    }
    const LogicalPart* logical_part = component->get_logical_part();
    if (logical_part == nullptr)
    {
        return result;
    }
    const LogicalPart::PartPin* this_part_pin = logical_part->get_pin(pin_no_);
    if (this_part_pin == nullptr || this_part_pin->gate_pin_swap_code <= 0)
    {
        return result;
    }
    // look up all part pins with the same gate name and the same gate pin swap code
    for (int i = 0; i < logical_part->pin_count(); i++)
    {
        if (i == pin_no_)
        {
            continue;
        }
        const LogicalPart::PartPin* current = logical_part->get_pin(i);
        if (current != nullptr && current->gate_pin_swap_code == this_part_pin->gate_pin_swap_code
            && current->gate_name == this_part_pin->gate_name)
        {
            Pin* found = nullptr;
            for (Item* item : get_board()->get_items())
            {
                Pin* pin = item->is_pin() ? static_cast<Pin*>(item) : nullptr;
                if (pin != nullptr && pin->get_component_no() == get_component_no()
                    && pin->get_pin_no() == current->pin_index)
                {
                    found = pin;
                    break;
                }
            }
            if (found != nullptr)
            {
                result.push_back(found);
            }
            else
            {
                logger::FRLogger::instance().warn("Pin.get_swappable_pins: swappable pin not found");
            }
        }
    }
    std::sort(result.begin(), result.end(), [](const Pin* a, const Pin* b) { return a->get_id() < b->get_id(); });
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

bool Pin::swap(Pin* p_other)
{
    if (net_count() > 1 || p_other->net_count() > 1)
    {
        logger::FRLogger::instance().warn("Pin.swap not yet implemented for pins belonging to more than 1 net ");
        return false;
    }
    const int this_net_no = net_count() > 0 ? get_net_no(0) : 0;
    const int other_net_no = p_other->net_count() > 0 ? p_other->get_net_no(0) : 0;
    assign_net_no(other_net_no);
    p_other->assign_net_no(this_net_no);
    std::swap(changed_to_, p_other->changed_to_);
    return true;
}

} // namespace freerouting::board
