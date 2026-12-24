#pragma once

#include <memory>
#include <string>
#include <vector>

#include "board/FixedState.h"
#include "board/ObstacleArea.h"

namespace freerouting::geometry::planar {
class Area;
class FloatPoint;
class Point;
class TileShape;
class Vector;
}

namespace freerouting::datastructures {
class ShapeTree;
}

namespace freerouting::board {

class ItemSelectionFilter;

/**
 * A ObstacleArea, which can be electrically connected to other items.
 * Mirrors Java ConductionArea.java.
 */
class ConductionArea : public ObstacleArea
{
public:
    ConductionArea* as_conduction_area() override { return this; }
    ConductionArea(const std::shared_ptr<geometry::planar::Area>& p_area,
                   int p_layer,
                   const geometry::planar::Vector& p_translation,
                   double p_rotation_in_degree,
                   bool p_side_changed,
                   const std::vector<int>& p_net_no_arr,
                   int p_clearance_class,
                   int p_id_no,
                   int p_component_no,
                   const std::string& p_name,
                   bool p_is_obstacle,
                   FixedState p_fixed_state,
                   BasicBoard* p_board);

    std::unique_ptr<Item> copy(int p_id_no) const;

    std::vector<Item*> calculate_normal_contacts() const override;
    std::vector<std::shared_ptr<geometry::planar::Point>> get_ratsnest_corners() const override;
    /** Java ConductionArea.java:368 — the only Connectable that returns its tree shape. */
    std::shared_ptr<geometry::planar::TileShape> get_trace_connection_shape(
        const datastructures::ShapeTree& p_search_tree, int p_index) const override;

    bool is_obstacle(const Item* p_other) const override;
    bool get_is_obstacle() const { return is_obstacle_; }
    void set_is_obstacle(bool p_value) { is_obstacle_ = p_value; }
    bool is_trace_obstacle(int p_net_no) const override;
    bool is_drillable(int p_net_no) const override;
    bool is_selected_by_filter(const ItemSelectionFilter& p_filter) const override;

    /**
     * One island of a detailed fill: [0] its outside ring, then its holes, each ring as corner points in board
     * units (closed implicitly).
     */
    using FillPolygon = std::vector<std::vector<geometry::planar::FloatPoint>>;

    /**
     * Java getDetailedFillArea (ensureDetailedFillCache): the area minus the clearances of the foreign items and of
     * the same-net drill items, plus the thermal spokes to those drill items. Java builds it as a java.awt.geom.Area
     * (circles as Bezier curves); this port uses Boost.Geometry polygons, circles flattened to 64 segments, so the
     * result is one polygon per island (Java's decomposeAreaIntoIslands). Not cached (Java caches per board
     * revision). Empty when the area is empty or not on a RoutingBoard.
     */
    std::vector<FillPolygon> get_detailed_fill_area() const;

    /** Java java.awt.geom.Area.contains(x, y) for one fill island (holes excluded). */
    static bool fill_polygon_contains(const FillPolygon& p_polygon, const geometry::planar::FloatPoint& p_point);

private:
    bool is_obstacle_;
};

} // namespace freerouting::board