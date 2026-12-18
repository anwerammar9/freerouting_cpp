#include "autoroute/AutorouteAirlineCalculator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace freerouting::autoroute {

std::optional<geometry::planar::FloatLine> AutorouteAirlineCalculator::calculate_airline(
    const board::ItemSet& from_items,
    const board::ItemSet& to_items)
{
    return calculate_airline<board::ItemSet, board::ItemSet>(from_items, to_items);
}

std::optional<geometry::planar::FloatLine> AutorouteAirlineCalculator::calculate_airline(
    const std::vector<board::Item*>& from_items,
    const std::vector<board::Item*>& to_items)
{
    return calculate_airline<std::vector<board::Item*>, std::vector<board::Item*>>(from_items, to_items);
}

std::optional<geometry::planar::FloatLine> AutorouteAirlineCalculator::calculate_airline(
    const std::vector<const board::Item*>& from_items,
    const std::vector<const board::Item*>& to_items)
{
    return calculate_airline<std::vector<const board::Item*>, std::vector<const board::Item*>>(from_items, to_items);
}

std::optional<geometry::planar::FloatPoint> AutorouteAirlineCalculator::nearest_point_on_trace(
    const board::PolylineTrace& trace,
    const geometry::planar::FloatPoint& point)
{
    if (trace.corner_count() == 0)
    {
        return std::nullopt;
    }

    double min_distance = std::numeric_limits<double>::max();
    geometry::planar::FloatPoint nearest_point;
    bool found = false;

    geometry::planar::FloatPoint first_corner = trace.first_corner().to_float();
    geometry::planar::FloatPoint last_corner = trace.last_corner().to_float();

    double distance_to_first = point.distance(first_corner);
    double distance_to_last = point.distance(last_corner);

    if (distance_to_first < min_distance)
    {
        min_distance = distance_to_first;
        nearest_point = first_corner;
        found = true;
    }

    if (distance_to_last < min_distance)
    {
        min_distance = distance_to_last;
        nearest_point = last_corner;
        found = true;
    }

    int seg_count = std::min(trace.corner_count() - 1, trace.polyline().corner_count() - 1);
    for (int i = 0; i < seg_count; ++i)
    {
        geometry::planar::FloatPoint segment_start = trace.polyline().corner_approx(i);
        geometry::planar::FloatPoint segment_end = trace.polyline().corner_approx(i + 1);
        geometry::planar::FloatLine segment(segment_start, segment_end);

        geometry::planar::FloatPoint projection = segment.perpendicular_projection(point);
        if (projection.is_contained_in_box(segment_start, segment_end, 0.01))
        {
            double distance = point.distance(projection);
            if (distance < min_distance)
            {
                min_distance = distance;
                nearest_point = projection;
                found = true;
            }
        }
    }

    if (!found)
    {
        return std::nullopt;
    }
    return nearest_point;
}

std::array<geometry::planar::FloatPoint, 2> AutorouteAirlineCalculator::find_closest_points_between_traces(
    const board::PolylineTrace& first_trace,
    const board::PolylineTrace& second_trace)
{
    double min_distance = std::numeric_limits<double>::max();
    std::array<geometry::planar::FloatPoint, 2> result{};

    if (first_trace.corner_count() == 0 || second_trace.corner_count() == 0)
    {
        return result;
    }

    geometry::planar::FloatPoint first_trace_start = first_trace.first_corner().to_float();
    const geometry::planar::FloatPoint first_trace_end = first_trace.last_corner().to_float();
    geometry::planar::FloatPoint second_trace_start = second_trace.first_corner().to_float();
    geometry::planar::FloatPoint second_trace_end = second_trace.last_corner().to_float();

    double distance = first_trace_start.distance(second_trace_start);
    if (distance < min_distance)
    {
        min_distance = distance;
        result[0] = first_trace_start;
        result[1] = second_trace_start;
    }

    distance = first_trace_start.distance(second_trace_end);
    if (distance < min_distance)
    {
        min_distance = distance;
        result[0] = first_trace_start;
        result[1] = second_trace_end;
    }

    distance = first_trace_end.distance(second_trace_start);
    if (distance < min_distance)
    {
        min_distance = distance;
        result[0] = first_trace_end;
        result[1] = second_trace_start;
    }

    distance = first_trace_end.distance(second_trace_end);
    if (distance < min_distance)
    {
        min_distance = distance;
        result[0] = first_trace_end;
        result[1] = second_trace_end;
    }

    int first_seg_count = std::min(first_trace.corner_count() - 1, first_trace.polyline().corner_count() - 1);
    int second_seg_count = std::min(second_trace.corner_count() - 1, second_trace.polyline().corner_count() - 1);

    for (int i = 0; i < first_seg_count; ++i)
    {
        geometry::planar::FloatPoint first_segment_start = first_trace.polyline().corner_approx(i);
        geometry::planar::FloatPoint first_segment_end = first_trace.polyline().corner_approx(i + 1);
        geometry::planar::FloatLine first_segment(first_segment_start, first_segment_end);

        for (int j = 0; j < second_seg_count; ++j)
        {
            geometry::planar::FloatPoint second_segment_start = second_trace.polyline().corner_approx(j);
            geometry::planar::FloatPoint second_segment_end = second_trace.polyline().corner_approx(j + 1);
            geometry::planar::FloatLine second_segment(second_segment_start, second_segment_end);

            geometry::planar::FloatPoint point_on_first = first_segment.nearest_segment_point(second_segment_start);
            geometry::planar::FloatPoint point_on_second = second_segment.perpendicular_projection(point_on_first);

            if (!point_on_second.is_contained_in_box(second_segment_start, second_segment_end, 0.01))
            {
                double dist_to_start = point_on_first.distance(second_segment_start);
                double dist_to_end = point_on_first.distance(second_segment_end);
                point_on_second = dist_to_start < dist_to_end ? second_segment_start : second_segment_end;
            }

            point_on_first = first_segment.nearest_segment_point(point_on_second);

            distance = point_on_first.distance(point_on_second);
            if (distance < min_distance)
            {
                min_distance = distance;
                result[0] = point_on_first;
                result[1] = point_on_second;
            }
        }
    }

    return result;
}

double AutorouteAirlineCalculator::calculate_item_distance(const board::Item* item)
{
    if (item == nullptr || item->net_count() == 0)
    {
        return std::numeric_limits<double>::max();
    }

    int net_number = item->get_net_no(0);
    board::ItemSet unconnected_set = item->get_unconnected_set(net_number);
    board::ItemSet connected_set = item->get_connected_set(net_number);

    if (unconnected_set.empty())
    {
        return 0.0;
    }

    if (connected_set.empty())
    {
        std::vector<const board::Item*> single_item{item};
        return calculate_min_distance(single_item, unconnected_set);
    }

    return calculate_min_distance(connected_set, unconnected_set);
}

double AutorouteAirlineCalculator::calculate_min_distance(
    const board::ItemSet& from_items,
    const board::ItemSet& to_items)
{
    return calculate_min_distance<board::ItemSet, board::ItemSet>(from_items, to_items);
}

double AutorouteAirlineCalculator::calculate_min_distance(
    const std::vector<board::Item*>& from_items,
    const std::vector<board::Item*>& to_items)
{
    return calculate_min_distance<std::vector<board::Item*>, std::vector<board::Item*>>(from_items, to_items);
}

double AutorouteAirlineCalculator::calculate_min_distance(
    const std::vector<const board::Item*>& from_items,
    const std::vector<const board::Item*>& to_items)
{
    return calculate_min_distance<std::vector<const board::Item*>, std::vector<const board::Item*>>(from_items, to_items);
}

std::optional<geometry::planar::FloatPoint> AutorouteAirlineCalculator::get_item_reference_point(
    const board::Item* item)
{
    if (item == nullptr)
    {
        return std::nullopt;
    }

    if (const auto* drill_item = dynamic_cast<const board::DrillItem*>(item))
    {
        return drill_item->get_center().to_float();
    }
    if (const auto* trace = dynamic_cast<const board::PolylineTrace*>(item))
    {
        geometry::planar::FloatPoint first = trace->first_corner().to_float();
        geometry::planar::FloatPoint last = trace->last_corner().to_float();
        return geometry::planar::FloatPoint((first.x + last.x) / 2.0, (first.y + last.y) / 2.0);
    }
    return std::nullopt;
}

} // namespace freerouting::autoroute

