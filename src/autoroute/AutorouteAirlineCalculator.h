#pragma once

#include <array>
#include <limits>
#include <optional>
#include <type_traits>
#include <vector>

#include "board/Item.h"
#include "board/ItemSet.h"
#include "board/PolylineTrace.h"
#include "board/Via.h"
#include "geometry/planar/FloatLine.h"
#include "geometry/planar/Point.h"

namespace freerouting::autoroute {

namespace detail {
template <typename T>
const board::Item* to_item_pointer(const T& val)
{
    if constexpr (std::is_pointer_v<T>)
    {
        return val;
    }
    else
    {
        return val.get();
    }
}
} // namespace detail

/**
 * Calculates visual and diagnostic airline geometry for autoroute connections.
 * Port of Java app.freerouting.autoroute.pipeline.AutorouteAirlineCalculator.
 */
class AutorouteAirlineCalculator
{
public:
    AutorouteAirlineCalculator() = delete;
    ~AutorouteAirlineCalculator() = delete;
    AutorouteAirlineCalculator(const AutorouteAirlineCalculator&) = delete;
    AutorouteAirlineCalculator& operator=(const AutorouteAirlineCalculator&) = delete;

    /**
     * Calculates the airline (connecting line segment) between the closest pair of
     * DrillItems in from_items and to_items.
     * Port of Java AutorouteAirlineCalculator.calculateAirline().
     */
    template <typename ItemRangeA, typename ItemRangeB>
    static std::optional<geometry::planar::FloatLine> calculate_airline(
        const ItemRangeA& from_items,
        const ItemRangeB& to_items)
    {
        geometry::planar::FloatPoint from_corner;
        geometry::planar::FloatPoint to_corner;
        double min_distance = std::numeric_limits<double>::max();
        bool found = false;

        for (const auto& item_a : from_items)
        {
            const board::Item* current_from_item = detail::to_item_pointer(item_a);
            const auto* drill_from = dynamic_cast<const board::DrillItem*>(current_from_item);
            if (!drill_from)
            {
                continue;
            }
            geometry::planar::FloatPoint current_from_corner = drill_from->get_center().to_float();

            for (const auto& item_b : to_items)
            {
                const board::Item* current_to_item = detail::to_item_pointer(item_b);
                const auto* drill_to = dynamic_cast<const board::DrillItem*>(current_to_item);
                if (!drill_to)
                {
                    continue;
                }
                geometry::planar::FloatPoint current_to_corner = drill_to->get_center().to_float();
                double current_distance = current_from_corner.distance_square(current_to_corner);
                if (current_distance < min_distance)
                {
                    min_distance = current_distance;
                    from_corner = current_from_corner;
                    to_corner = current_to_corner;
                    found = true;
                }
            }
        }

        if (!found)
        {
            return std::nullopt;
        }
        return geometry::planar::FloatLine(from_corner, to_corner);
    }

    static std::optional<geometry::planar::FloatLine> calculate_airline(
        const board::ItemSet& from_items,
        const board::ItemSet& to_items);

    static std::optional<geometry::planar::FloatLine> calculate_airline(
        const std::vector<board::Item*>& from_items,
        const std::vector<board::Item*>& to_items);

    static std::optional<geometry::planar::FloatLine> calculate_airline(
        const std::vector<const board::Item*>& from_items,
        const std::vector<const board::Item*>& to_items);

    /**
     * Finds the point on trace that is closest to the given point.
     * Port of Java AutorouteAirlineCalculator.nearestPointOnTrace().
     */
    static std::optional<geometry::planar::FloatPoint> nearest_point_on_trace(
        const board::PolylineTrace& trace,
        const geometry::planar::FloatPoint& point);

    /**
     * Finds the closest pair of points between two traces.
     * Returns an array with two FloatPoints: [point_on_first_trace, point_on_second_trace].
     * Port of Java AutorouteAirlineCalculator.findClosestPointsBetweenTraces().
     */
    static std::array<geometry::planar::FloatPoint, 2> find_closest_points_between_traces(
        const board::PolylineTrace& first_trace,
        const board::PolylineTrace& second_trace);

    /**
     * Calculates the shortest reference-point distance for an item and its incomplete connections.
     * Returns Double::max() if no connections exist or item has no nets.
     * Port of Java AutorouteAirlineCalculator.calculateItemDistance().
     */
    static double calculate_item_distance(const board::Item* item);

    /**
     * Calculates the minimum reference-point distance between two collections of items.
     * Port of Java AutorouteAirlineCalculator.calculateMinDistance().
     */
    template <typename ItemRangeA, typename ItemRangeB>
    static double calculate_min_distance(
        const ItemRangeA& from_items,
        const ItemRangeB& to_items)
    {
        double min_distance = std::numeric_limits<double>::max();

        for (const auto& item_a : from_items)
        {
            const board::Item* from_item = detail::to_item_pointer(item_a);
            auto from_point = get_item_reference_point(from_item);
            if (!from_point.has_value())
            {
                continue;
            }

            for (const auto& item_b : to_items)
            {
                const board::Item* to_item = detail::to_item_pointer(item_b);
                auto to_point = get_item_reference_point(to_item);
                if (!to_point.has_value())
                {
                    continue;
                }

                double distance = from_point->distance(*to_point);
                if (distance < min_distance)
                {
                    min_distance = distance;
                }
            }
        }

        return min_distance;
    }

    static double calculate_min_distance(
        const board::ItemSet& from_items,
        const board::ItemSet& to_items);

    static double calculate_min_distance(
        const std::vector<board::Item*>& from_items,
        const std::vector<board::Item*>& to_items);

    static double calculate_min_distance(
        const std::vector<const board::Item*>& from_items,
        const std::vector<const board::Item*>& to_items);

    /**
     * Gets the reference point of an item for airline / distance calculations:
     * - DrillItem (Pin, Via): center point
     * - PolylineTrace: midpoint between first and last corner
     * - Other items: nullopt
     * Port of Java AutorouteAirlineCalculator.getItemReferencePoint().
     */
    static std::optional<geometry::planar::FloatPoint> get_item_reference_point(
        const board::Item* item);
};

} // namespace freerouting::autoroute

