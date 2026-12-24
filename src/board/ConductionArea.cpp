#include "board/ConductionArea.h"

#include <cmath>
#include <numbers>

#include <boost/geometry.hpp>
#include <boost/geometry/geometries/multi_polygon.hpp>
#include <boost/geometry/geometries/point_xy.hpp>
#include <boost/geometry/geometries/polygon.hpp>

#include "board/RoutingBoard.h"
#include "board/Unit.h"
#include "geometry/planar/CircleArea.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/PolylineArea.h"
#include "geometry/planar/PolylineShape.h"

#include <set>

#include "board/BasicBoard.h"
#include "board/ItemSelectionFilter.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "datastructures/ShapeTree.h"
#include "geometry/planar/Shape.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/TileShape.h"
#include "logger/FRLogger.h"

namespace freerouting::board {

namespace {

/**
 * Checks, whether p_shape contains p_point, accepting both integer and float points.
 */
bool shape_contains_point(const geometry::planar::TileShape& p_shape, const geometry::planar::Point& p_point)
{
    if (const auto* int_point = dynamic_cast<const geometry::planar::IntPoint*>(&p_point))
    {
        return p_shape.contains(*int_point);
    }
    if (const auto* float_point = dynamic_cast<const geometry::planar::FloatPoint*>(&p_point))
    {
        return p_shape.contains(*float_point);
    }
    return !p_shape.is_outside(p_point);
}

} // namespace

ConductionArea::ConductionArea(const std::shared_ptr<geometry::planar::Area>& p_area,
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
                               BasicBoard* p_board)
    : ObstacleArea(p_area, p_layer, p_translation, p_rotation_in_degree, p_side_changed, p_net_no_arr,
                   p_clearance_class, p_id_no, p_component_no, p_name, p_fixed_state, p_board),
      is_obstacle_(p_is_obstacle)
{
}

std::unique_ptr<Item> ConductionArea::copy(int p_id_no) const
{
    if (net_nos_.size() != 1)
    {
        logger::FRLogger::instance().warn(
            "ConductionArea.copy not yet implemented for areas with more than 1 net");
        return nullptr;
    }
    return std::make_unique<ConductionArea>(get_relative_area(), get_layer(), *get_translation(),
                                            get_rotation_in_degree(), get_side_changed(), net_nos_, clearance_class_,
                                            p_id_no, component_no_, get_name(), is_obstacle_, fixed_state_, board_);
}

std::vector<Item*> ConductionArea::calculate_normal_contacts() const
{
    std::vector<Item*> result;
    std::set<Item*, TreeStorableLess> result_set;
    for (int i = 0; i < tile_shape_count(); ++i)
    {
        const geometry::planar::TileShape* current_shape = get_tile_shape(i);
        if (current_shape == nullptr)
        {
            continue;
        }
        std::set<SearchTreeObject*, TreeStorableLess> overlaps =
            board_->overlapping_objects(*current_shape, get_layer());
        for (SearchTreeObject* p_curr_ob : overlaps)
        {
            auto* curr_item = as_board_item(p_curr_ob);
            if (curr_item == nullptr || curr_item == this)
            {
                continue;
            }
            if (!curr_item->shares_net(this) || !curr_item->shares_layer(this))
            {
                continue;
            }
            if (const auto* curr_trace = item_cast<Trace>(curr_item))
            {
                if (shape_contains_point(*current_shape, curr_trace->first_corner())
                    || shape_contains_point(*current_shape, curr_trace->last_corner()))
                {
                    result_set.insert(curr_item);
                }
            }
            else if (const auto* curr_drill_item = item_cast<DrillItem>(curr_item))
            {
                if (shape_contains_point(*current_shape, curr_drill_item->get_center()))
                {
                    result_set.insert(curr_item);
                }
            }
        }
    }
    result.insert(result.end(), result_set.begin(), result_set.end());
    return result;
}

std::vector<std::shared_ptr<geometry::planar::Point>> ConductionArea::get_ratsnest_corners() const
{
    std::vector<std::shared_ptr<geometry::planar::Point>> result;
    std::vector<geometry::planar::FloatPoint> corners = get_area()->corner_approx_arr();
    result.reserve(corners.size());
    for (const geometry::planar::FloatPoint& curr_corner : corners)
    {
        result.push_back(std::make_shared<geometry::planar::IntPoint>(curr_corner.round()));
    }
    return result;
}

std::shared_ptr<geometry::planar::TileShape> ConductionArea::get_trace_connection_shape(
    const datastructures::ShapeTree& p_search_tree, int p_index) const
{
    if (p_index < 0 || p_index >= tree_shape_count(p_search_tree))
    {
        logger::FRLogger::instance().warn("ConductionArea.get_trace_connection_shape p_index out of range");
        return nullptr;
    }
    const geometry::planar::TileShape* p_shape = get_tree_shape(p_search_tree, p_index);
    if (p_shape == nullptr)
    {
        return nullptr;
    }
    return std::shared_ptr<geometry::planar::TileShape>(p_shape->clone());
}

bool ConductionArea::is_obstacle(const Item* p_other) const
{
    if (!is_obstacle_)
    {
        return false;
    }
    return ObstacleArea::is_obstacle(p_other);
}

bool ConductionArea::is_trace_obstacle(int p_net_no) const
{
    return is_obstacle_ && !contains_net(p_net_no);
}

bool ConductionArea::is_drillable(int p_net_no) const
{
    return !is_obstacle_ || contains_net(p_net_no);
}

bool ConductionArea::is_selected_by_filter(const ItemSelectionFilter& p_filter) const
{
    if (!is_selected_by_fixed_filter(p_filter))
    {
        return false;
    }
    return p_filter.is_selected(ItemSelectionFilter::SelectableChoices::CONDUCTION);
}


namespace {

namespace bg = boost::geometry;
using FillPoint = bg::model::d2::point_xy<double>;
using FillPoly = bg::model::polygon<FillPoint>;
using FillMulti = bg::model::multi_polygon<FillPoly>;

/** Segments of a flattened circle (Java keeps the 4 cubic Bezier curves of Ellipse2D). */
constexpr int CIRCLE_SEGMENTS = 64;

/** Board units by which a thermal spoke reaches past its clearance border (C++ only, see the spokes). */
constexpr double SPOKE_OVERLAP = 1.0;

FillMulti make_ring_area(const std::vector<geometry::planar::FloatPoint>& p_corners)
{
    FillMulti result;
    if (p_corners.size() < 3)
    {
        return result;
    }
    FillPoly poly;
    for (const auto& c : p_corners)
    {
        poly.outer().emplace_back(c.x, c.y);
    }
    bg::correct(poly);
    if (bg::area(poly) != 0.0)
    {
        result.push_back(std::move(poly));
    }
    return result;
}

FillMulti circle_area(const geometry::planar::Circle& p_circle)
{
    std::vector<geometry::planar::FloatPoint> corners;
    const double cx = static_cast<double>(p_circle.center.x);
    const double cy = static_cast<double>(p_circle.center.y);
    const double r = static_cast<double>(p_circle.radius);
    for (int i = 0; i < CIRCLE_SEGMENTS; ++i)
    {
        const double a = 2.0 * std::numbers::pi * i / CIRCLE_SEGMENTS;
        corners.emplace_back(cx + r * std::cos(a), cy + r * std::sin(a));
    }
    return make_ring_area(corners);
}

FillMulti polyline_corners_area(const geometry::planar::PolylineShape& p_poly)
{
    std::vector<geometry::planar::FloatPoint> corners;
    const int count = p_poly.border_line_count();
    for (int i = 0; i < count; ++i)
    {
        corners.push_back(p_poly.corner_approx(i));
    }
    return make_ring_area(corners);
}

FillMulti tile_area(const geometry::planar::TileShape& p_tile)
{
    using namespace geometry::planar;
    if (p_tile.tile_kind() == TileKind::INT_BOX)
    {
        // new Rectangle2D.Double(ll.x, ll.y, width, height)
        const IntBox box = p_tile.bounding_box();
        return make_ring_area({ FloatPoint(static_cast<double>(box.ll.x), static_cast<double>(box.ll.y)),
                                FloatPoint(static_cast<double>(box.ur.x), static_cast<double>(box.ll.y)),
                                FloatPoint(static_cast<double>(box.ur.x), static_cast<double>(box.ur.y)),
                                FloatPoint(static_cast<double>(box.ll.x), static_cast<double>(box.ur.y)) });
    }
    std::vector<FloatPoint> corners;
    const int count = p_tile.border_line_count();
    for (int i = 0; i < count; ++i)
    {
        corners.push_back(p_tile.corner_approx(i));
    }
    return make_ring_area(corners);
}

/** Java getAwtAreaFromShapeInBoardUnits: Circle, IntBox and PolylineShape, else null (std::nullopt). */
std::optional<FillMulti> shape_area(const geometry::planar::Shape* p_shape)
{
    using namespace geometry::planar;
    if (p_shape == nullptr)
    {
        return std::nullopt;
    }
    if (const auto* circle = dynamic_cast<const Circle*>(p_shape))
    {
        return circle_area(*circle);
    }
    if (const auto* circle_area_shape = dynamic_cast<const CircleArea*>(p_shape))
    {
        return circle_area(circle_area_shape->circle());
    }
    if (const auto* convex_tile = dynamic_cast<const ConvexTileShape*>(p_shape))
    {
        return tile_area(convex_tile->tile());
    }
    if (const auto* poly = dynamic_cast<const PolylineShape*>(p_shape))
    {
        return polyline_corners_area(*poly);
    }
    return std::nullopt;
}

/** Java getAwtAreaInBoardUnits: a circle, or the border polygon minus the holes; null when unbounded. */
std::optional<FillMulti> board_area(const geometry::planar::Area* p_area)
{
    using namespace geometry::planar;
    if (p_area == nullptr || p_area->is_empty())
    {
        return std::nullopt;
    }
    if (const auto* circle = dynamic_cast<const CircleArea*>(p_area))
    {
        return circle_area(circle->circle());
    }
    if (const auto* polyline_area = dynamic_cast<const PolylineArea*>(p_area))
    {
        const auto& border = polyline_area->get_border();
        if (border == nullptr || !border->is_bounded())
        {
            return std::nullopt;
        }
        FillMulti result = polyline_corners_area(*border);
        for (const auto& hole : polyline_area->get_holes())
        {
            std::optional<FillMulti> hole_area = shape_area(hole.get());
            if (hole_area)
            {
                FillMulti diff;
                bg::difference(result, *hole_area, diff);
                result = std::move(diff);
            }
        }
        return result;
    }
    if (const auto* polygon_area = dynamic_cast<const PolygonArea*>(p_area))
    {
        std::vector<FloatPoint> corners;
        for (const auto& c : polygon_area->corners)
        {
            corners.push_back(c.to_float());
        }
        return make_ring_area(corners);
    }
    return std::nullopt;
}

/** The union of p_parts (pairwise, so a large pour does not repeat one growing union per item). */
FillMulti union_all(std::vector<FillMulti> p_parts)
{
    if (p_parts.empty())
    {
        return {};
    }
    while (p_parts.size() > 1)
    {
        std::vector<FillMulti> next;
        next.reserve((p_parts.size() + 1) / 2);
        for (std::size_t i = 0; i + 1 < p_parts.size(); i += 2)
        {
            FillMulti merged;
            bg::union_(p_parts[i], p_parts[i + 1], merged);
            next.push_back(std::move(merged));
        }
        if (p_parts.size() % 2 == 1)
        {
            next.push_back(std::move(p_parts.back()));
        }
        p_parts = std::move(next);
    }
    return std::move(p_parts.front());
}

/** The rectangle p_x, p_y, p_w, p_h rotated by p_angle around p_cx, p_cy (AffineTransform.getRotateInstance). */
FillMulti rotated_rect(double p_x, double p_y, double p_w, double p_h, double p_angle, double p_cx, double p_cy)
{
    const double cos_a = std::cos(p_angle);
    const double sin_a = std::sin(p_angle);
    const auto rot = [&](double x, double y) {
        const double dx = x - p_cx;
        const double dy = y - p_cy;
        return geometry::planar::FloatPoint(p_cx + dx * cos_a - dy * sin_a, p_cy + dx * sin_a + dy * cos_a);
    };
    return make_ring_area({ rot(p_x, p_y), rot(p_x + p_w, p_y), rot(p_x + p_w, p_y + p_h), rot(p_x, p_y + p_h) });
}

} // namespace

std::vector<ConductionArea::FillPolygon> ConductionArea::get_detailed_fill_area() const
{
    using namespace geometry::planar;
    std::vector<FillPolygon> result;
    auto* board = dynamic_cast<RoutingBoard*>(get_board());
    if (board == nullptr || board->communication() == nullptr)
    {
        return result;
    }
    const Communication& comm = *board->communication();
    const int layer_index = get_layer();

    // warmDetailedFillCache: the clearance lookup distance.
    double max_clearance_lookup_board = 2000.0 * comm.get_resolution(Unit::UM);
    const double max_matrix_clearance =
        board->get_rules().get_clearance_matrix().max_value(get_clearance_class(), layer_index);
    max_clearance_lookup_board =
        std::max(max_clearance_lookup_board, max_matrix_clearance + 100.0 * comm.get_resolution(Unit::UM));

    std::shared_ptr<Area> area = get_area();
    std::optional<FillMulti> fill = board_area(area.get());
    FillMulti fill_area = fill ? std::move(*fill) : FillMulti{};
    if (!fill_area.empty())
    {
        const IntBox bbox = get_bounding_box();
        const double spoke_width = 400.0 * comm.get_resolution(Unit::UM);
        const auto max_cl = static_cast<int64_t>(std::llround(max_clearance_lookup_board));
        const IntBox inflated_bbox(IntPoint(bbox.ll.x - max_cl, bbox.ll.y - max_cl),
                                   IntPoint(bbox.ur.x + max_cl, bbox.ur.y + max_cl));

        std::vector<FillMulti> foreign_clearances;
        std::vector<FillMulti> same_net_clearances;
        std::vector<FillMulti> same_net_spokes;

        for (SearchTreeObject* ob : board->overlapping_objects(inflated_bbox, layer_index))
        {
            Item* current_item = as_board_item(ob);
            if (current_item == nullptr || current_item == this)
            {
                continue;
            }
            if (!current_item->shares_layer(this))
            {
                continue;
            }
            if (current_item->is_trace() || item_cast<ConductionArea>(current_item) != nullptr)
            {
                if (current_item->shares_net(this))
                {
                    continue;
                }
            }
            const double clearance_dist =
                board->clearance_value(get_clearance_class(), current_item->get_clearance_class(), layer_index);
            DrillItem* drill_item = item_cast<DrillItem>(current_item);

            if (current_item->shares_net(this))
            {
                if (drill_item == nullptr)
                {
                    continue;
                }
                const FloatPoint center = drill_item->get_center().to_float();
                if (layer_index < drill_item->first_layer() || layer_index > drill_item->last_layer())
                {
                    logger::FRLogger::instance().warn("DrillItem.get_shape_on_layer: layer out of range");
                    continue;
                }
                const Shape* shape = drill_item->get_shape(layer_index - drill_item->first_layer());
                if (shape == nullptr)
                {
                    continue;
                }
                std::unique_ptr<Shape> enlarged = shape->enlarge(clearance_dist);
                std::optional<FillMulti> clearance_awt = shape_area(enlarged.get());
                if (!clearance_awt)
                {
                    continue;
                }
                const IntBox item_bbox = drill_item->get_bounding_box();
                const double max_dim =
                    static_cast<double>(std::max(item_bbox.width(), item_bbox.height()));
                const double expansion_radius_board = (max_dim / 2.0) + clearance_dist;
                const double half_spoke = spoke_width / 2.0;
                const double x = center.x - half_spoke;
                // + SPOKE_OVERLAP: see the clip below.
                const double y = center.y - (expansion_radius_board + SPOKE_OVERLAP);
                const double h = 2 * (expansion_radius_board + SPOKE_OVERLAP);
                FillMulti spokes;
                bg::union_(rotated_rect(x, y, spoke_width, h, std::numbers::pi / 4.0, center.x, center.y),
                           rotated_rect(x, y, spoke_width, h, -std::numbers::pi / 4.0, center.x, center.y),
                           spokes);
                // Java clips the spokes to clearanceAwt, so they end exactly on the hole border (the spoke length
                // often equals the octagon's diagonal offset too) and AWT merges them with the fill. Polygon
                // clipping in doubles leaves hairline gaps there: the spokes are one board unit longer and clipped
                // to the clearance shape grown by one unit, so they overlap the fill.
                std::unique_ptr<Shape> spoke_clip_shape = shape->enlarge(clearance_dist + SPOKE_OVERLAP);
                std::optional<FillMulti> spoke_clip = shape_area(spoke_clip_shape.get());
                FillMulti clipped;
                bg::intersection(spokes, spoke_clip ? *spoke_clip : *clearance_awt, clipped);
                same_net_clearances.push_back(std::move(*clearance_awt));
                same_net_spokes.push_back(std::move(clipped));
            }
            else if (drill_item != nullptr)
            {
                if (layer_index < drill_item->first_layer() || layer_index > drill_item->last_layer())
                {
                    logger::FRLogger::instance().warn("DrillItem.get_shape_on_layer: layer out of range");
                    continue;
                }
                const Shape* shape = drill_item->get_shape(layer_index - drill_item->first_layer());
                if (shape != nullptr)
                {
                    std::unique_ptr<Shape> enlarged = shape->enlarge(clearance_dist);
                    std::optional<FillMulti> clearance_awt = shape_area(enlarged.get());
                    if (clearance_awt)
                    {
                        foreign_clearances.push_back(std::move(*clearance_awt));
                    }
                }
            }
            else
            {
                const int shape_count = current_item->tile_shape_count();
                for (int i = 0; i < shape_count; ++i)
                {
                    if (current_item->shape_layer(i) != layer_index)
                    {
                        continue;
                    }
                    const TileShape* tile_shape = current_item->get_tile_shape(i);
                    if (tile_shape != nullptr)
                    {
                        std::unique_ptr<TileShape> enlarged = tile_shape->enlarge(clearance_dist);
                        if (enlarged != nullptr)
                        {
                            foreign_clearances.push_back(tile_area(*enlarged));
                        }
                    }
                }
            }
        }

        // fillArea.subtract(each foreign), subtract(each same-net), add(each spoke): the same set as one
        // subtraction of the unions.
        FillMulti cut = union_all(std::move(foreign_clearances));
        FillMulti same_net = union_all(std::move(same_net_clearances));
        FillMulti all_cut;
        bg::union_(cut, same_net, all_cut);
        FillMulti remaining;
        bg::difference(fill_area, all_cut, remaining);
        FillMulti spokes = union_all(std::move(same_net_spokes));
        FillMulti filled;
        bg::union_(remaining, spokes, filled);
        fill_area = std::move(filled);
    }

    for (const FillPoly& poly : fill_area)
    {
        FillPolygon island;
        const auto add_ring = [&island](const auto& p_ring) {
            std::vector<FloatPoint> ring;
            for (std::size_t i = 0; i + 1 < p_ring.size(); ++i) // the last point repeats the first
            {
                ring.emplace_back(bg::get<0>(p_ring[i]), bg::get<1>(p_ring[i]));
            }
            island.push_back(std::move(ring));
        };
        add_ring(poly.outer());
        for (const auto& inner : poly.inners())
        {
            add_ring(inner);
        }
        result.push_back(std::move(island));
    }
    return result;
}

bool ConductionArea::fill_polygon_contains(const FillPolygon& p_polygon, const geometry::planar::FloatPoint& p_point)
{
    if (p_polygon.empty())
    {
        return false;
    }
    FillPoly poly;
    const auto fill_ring = [](const std::vector<geometry::planar::FloatPoint>& p_src, auto& p_dst) {
        for (const auto& c : p_src)
        {
            p_dst.emplace_back(c.x, c.y);
        }
    };
    fill_ring(p_polygon[0], poly.outer());
    for (std::size_t i = 1; i < p_polygon.size(); ++i)
    {
        poly.inners().emplace_back();
        fill_ring(p_polygon[i], poly.inners().back());
    }
    bg::correct(poly);
    return bg::within(FillPoint(p_point.x, p_point.y), poly);
}

} // namespace freerouting::board
