#include "geometry/planar/TileShape.h"
#include "geometry/planar/Polygon.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "geometry/planar/Direction.h"
#include "geometry/planar/FloatLine.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/LineSegment.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/Simplex.h"
#include "logger/FRLogger.h"

namespace freerouting {
namespace geometry {
namespace planar {

bool TileShape::is_outside(const IntPoint& p_point) const
{
    int line_count = border_line_count();
    if (line_count == 0)
    {
        return true;
    }
    for (int i = 0; i < line_count; i++)
    {
        if (border_line(i).side_of(p_point) == Side::ON_THE_LEFT)
        {
            return true;
        }
    }
    return false;
}

bool TileShape::contains(const TileShape& p_other) const
{
    const int line_count = border_line_count();
    const int other_line_count = p_other.border_line_count();
    for (int i = 0; i < other_line_count; ++i)
    {
        if (dynamic_cast<const Simplex*>(&p_other) == nullptr)
        {
            if (is_outside(p_other.corner(i)))
            {
                return false;
            }
            continue;
        }
        // Java Simplex.corner(i) = lines[i].intersection(lines[i - 1]).
        const Line prev = p_other.border_line(i == 0 ? other_line_count - 1 : i - 1);
        const std::unique_ptr<Point> corner = p_other.border_line(i).intersection(prev);
        if (corner == nullptr || line_count == 0)
        {
            return false;
        }
        for (int j = 0; j < line_count; ++j)
        {
            // Java isOutside: borderLine(j).sideOf(corner) == ON_THE_LEFT, i.e. the point form
            // Point::side_of(Line) is ON_THE_RIGHT (gotcha 43).
            if (corner->side_of(border_line(j)) == Side::ON_THE_RIGHT)
            {
                return false;
            }
        }
    }
    return true;
}

bool TileShape::is_outside(const Point& p_point) const
{
    const int line_count = border_line_count();
    for (int i = 0; i < line_count; i++)
    {
        if (border_line(i).side_of(p_point) == Side::ON_THE_LEFT)
        {
            return true;
        }
    }
    return line_count == 0;
}

bool TileShape::contains_inside(const Point& p_point) const
{
    const int line_count = border_line_count();
    for (int i = 0; i < line_count; i++)
    {
        if (border_line(i).side_of(p_point) != Side::ON_THE_RIGHT)
        {
            return false;
        }
    }
    return line_count > 0;
}

bool TileShape::contains_inside(const IntPoint& p_point) const
{
    int line_count = border_line_count();
    if (line_count == 0)
    {
        return false;
    }
    for (int i = 0; i < line_count; i++)
    {
        if (border_line(i).side_of(p_point) != Side::ON_THE_RIGHT)
        {
            return false;
        }
    }
    return true;
}

bool TileShape::contains(const FloatPoint& p_point) const
{
    return contains(p_point, 0);
}

bool TileShape::contains(const FloatPoint& p_point, double p_tolerance) const
{
    int line_count = border_line_count();
    if (line_count == 0)
    {
        return false;
    }
    for (int i = 0; i < line_count; i++)
    {
        if (border_line(i).side_of(p_point, p_tolerance) != Side::ON_THE_RIGHT)
        {
            return false;
        }
    }
    return true;
}

bool TileShape::contains_approx(const TileShape& p_other) const
{
    for (const FloatPoint& curr_corner : p_other.corner_approx_arr())
    {
        if (!contains(curr_corner))
        {
            return false;
        }
    }
    return true;
}

Side TileShape::side_of_border(const FloatPoint& p_point, double p_tolerance) const
{
    int line_count = border_line_count();
    if (line_count == 0)
    {
        return Side::COLLINEAR;
    }
    Side result = Side::ON_THE_RIGHT; // point is inside
    for (int i = 0; i < line_count; i++)
    {
        Side curr_side = border_line(i).side_of(p_point, p_tolerance);
        if (curr_side == Side::ON_THE_LEFT)
        {
            return Side::ON_THE_LEFT; // point is outside
        }
        if (curr_side == Side::COLLINEAR)
        {
            result = curr_side;
        }
    }
    return result;
}

int TileShape::contains_on_border_line_no(const IntPoint& p_point) const
{
    int line_count = border_line_count();
    if (line_count == 0)
    {
        return -1;
    }
    int containing_line_no = -1;
    for (int i = 0; i < line_count; i++)
    {
        Side side_of = border_line(i).side_of(p_point);
        if (side_of == Side::ON_THE_LEFT)
        {
            // p_point outside the convex shape
            return -1;
        }
        if (side_of == Side::COLLINEAR)
        {
            containing_line_no = i;
        }
    }
    return containing_line_no;
}

int TileShape::contains_on_border_line_no(const Point& p_point) const
{
    if (const auto* int_point = dynamic_cast<const IntPoint*>(&p_point))
    {
        return contains_on_border_line_no(*int_point);
    }
    int line_count = border_line_count();
    if (line_count == 0)
    {
        return -1;
    }
    int containing_line_no = -1;
    for (int i = 0; i < line_count; i++)
    {
        Side side_of = border_line(i).side_of(p_point);
        if (side_of == Side::ON_THE_LEFT)
        {
            // p_point outside the convex shape
            return -1;
        }
        if (side_of == Side::COLLINEAR)
        {
            containing_line_no = i;
        }
    }
    return containing_line_no;
}

std::unique_ptr<Point> TileShape::corner_exact(int p_no) const
{
    if (dynamic_cast<const Simplex*>(this) != nullptr)
    {
        const int line_count = border_line_count();
        if (line_count > 0)
        {
            const int no = std::clamp(p_no, 0, line_count - 1);
            std::unique_ptr<Point> result =
                border_line(no).intersection(border_line(no == 0 ? line_count - 1 : no - 1));
            if (result != nullptr)
            {
                return result;
            }
        }
    }
    return std::make_unique<IntPoint>(corner(p_no));
}

int TileShape::equals_corner(const Point& p_point) const
{
    int line_count = border_line_count();
    for (int i = 0; i < line_count; i++)
    {
        if (p_point.equals(corner_exact(i).get()))
        {
            return i;
        }
    }
    return -1;
}

int TileShape::prev_no(int p_no) const
{
    if (p_no == 0)
    {
        return border_line_count() - 1;
    }
    return p_no - 1;
}

int TileShape::next_no(int p_no) const
{
    int count = border_line_count();
    if (count <= 0)
    {
        return p_no;
    }
    return (p_no + 1) % count;
}

std::vector<int> TileShape::touching_sides(const TileShape& p_other) const
{
    // Java Line.direction() returns a Direction; the C++ port only has the
    // raw IntVector, so the direction pairs are compared through a temporary
    // IntDirection.
    struct DirectionPair
    {
        int64_t x = 0;
        int64_t y = 0;
    };
    const auto line_direction = [](const Line& p_line) {
        IntVector vector = p_line.direction();
        return DirectionPair{vector.x, vector.y};
    };
    const auto opposite_direction = [](DirectionPair p_direction) {
        return DirectionPair{-p_direction.x, -p_direction.y};
    };
    const auto compare_direction = [](DirectionPair p_a, DirectionPair p_b) {
        return IntDirection(p_a.x, p_a.y).compareTo(IntDirection(p_b.x, p_b.y));
    };

    // Search the first edge line of p_other with reverse direction >= right.
    int side_no2 = -1;
    DirectionPair dir2;
    bool dir2_found = false;
    for (int i = 0; i < p_other.border_line_count(); i++)
    {
        DirectionPair current_direction = line_direction(p_other.border_line(i));
        if (compare_direction(current_direction, {IntDirection::LEFT.x, IntDirection::LEFT.y}) >= 0)
        {
            side_no2 = i;
            dir2 = opposite_direction(current_direction);
            dir2_found = true;
            break;
        }
    }
    if (!dir2_found)
    {
        logger::FRLogger::instance().warn("TileShape::touching_sides: dir2 not found");
        return {};
    }

    int this_count = border_line_count();
    int other_count = p_other.border_line_count();
    if (this_count == 0 || other_count == 0)
    {
        return {};
    }
    int side_no1 = 0;
    DirectionPair dir1 = line_direction(border_line(0));
    const int max_ind = this_count + other_count;

    for (int i = 0; i < max_ind; i++)
    {
        int compare = compare_direction(dir2, dir1);
        if (compare == 0)
        {
            if (border_line(side_no1).is_equal_or_opposite(p_other.border_line(side_no2)))
            {
                return {side_no1, side_no2};
            }
        }
        if (compare >= 0)
        {
            // dir2 is bigger than dir1
            side_no1 = (side_no1 + 1) % this_count;
            dir1 = line_direction(border_line(side_no1));
        }
        else
        {
            // dir1 is bigger than dir2
            side_no2 = (side_no2 + 1) % other_count;
            dir2 = opposite_direction(line_direction(p_other.border_line(side_no2)));
        }
    }
    return {};
}

std::vector<FloatPoint> TileShape::nearest_relative_outside_locations(const TileShape& p_shape, int p_count) const
{
    const int line_count = border_line_count();
    // Java this.intersects(shape): closed shapes, touching counts.
    bool shapes_intersect;
    if ((is_IntOctagon() || dynamic_cast<const IntBox*>(this) != nullptr)
        && (p_shape.is_IntOctagon() || dynamic_cast<const IntBox*>(&p_shape) != nullptr))
    {
        shapes_intersect = bounding_octagon().intersects(p_shape.bounding_octagon());
    }
    else
    {
        shapes_intersect = !to_Simplex().intersection(p_shape.to_Simplex()).is_empty();
    }
    if (p_count <= 0 || line_count < 3 || !shapes_intersect)
    {
        return {};
    }
    const int result_count = std::min(p_count, line_count);
    std::vector<FloatPoint> translate_coors(static_cast<size_t>(result_count), FloatPoint(0, 0));
    std::vector<double> min_dists(static_cast<size_t>(result_count), std::numeric_limits<double>::max());

    int curr_ind = line_count - 1;
    const int other_line_count = p_shape.border_line_count();
    for (int next_ind = 0; next_ind < line_count; next_ind++)
    {
        double curr_max_dist = 0;
        FloatPoint curr_translate_coor(0, 0);
        const Line curr_border_line = border_line(curr_ind);
        for (int corner_index = 0; corner_index < other_line_count; corner_index++)
        {
            const FloatPoint curr_corner = p_shape.corner_approx(corner_index);
            if (curr_border_line.side_of(curr_corner) == Side::ON_THE_RIGHT)
            {
                const FloatPoint projection = curr_corner.projection_approx(curr_border_line);
                const double curr_distance = projection.distance_square(curr_corner);
                if (curr_distance > curr_max_dist)
                {
                    curr_max_dist = curr_distance;
                    curr_translate_coor = FloatPoint(projection.x - curr_corner.x, projection.y - curr_corner.y);
                }
            }
        }
        for (int j = 0; j < result_count; j++)
        {
            if (curr_max_dist < min_dists[static_cast<size_t>(j)])
            {
                // Java parity: the shift copies the previous slot forward in ascending order, so
                // every later slot gets the value of slot j (not a real insertion).
                for (int k = j + 1; k < result_count; k++)
                {
                    min_dists[static_cast<size_t>(k)] = min_dists[static_cast<size_t>(k - 1)];
                    translate_coors[static_cast<size_t>(k)] = translate_coors[static_cast<size_t>(k - 1)];
                }
                min_dists[static_cast<size_t>(j)] = curr_max_dist;
                translate_coors[static_cast<size_t>(j)] = curr_translate_coor;
                break;
            }
        }
        curr_ind = next_ind;
    }
    return translate_coors;
}

std::unique_ptr<TileShape> TileShape::intersection_by_type(const TileShape& p_first, const TileShape& p_second)
{
    const auto* first_box = dynamic_cast<const IntBox*>(&p_first);
    const auto* second_box = dynamic_cast<const IntBox*>(&p_second);
    if (first_box != nullptr && second_box != nullptr)
    {
        return std::make_unique<IntBox>(first_box->intersection(*second_box));
    }
    const bool first_is_oct = first_box != nullptr || dynamic_cast<const IntOctagon*>(&p_first) != nullptr;
    const bool second_is_oct = second_box != nullptr || dynamic_cast<const IntOctagon*>(&p_second) != nullptr;
    if (first_is_oct && second_is_oct)
    {
        return std::make_unique<IntOctagon>(p_first.bounding_octagon().intersection(p_second.bounding_octagon()));
    }
    return std::make_unique<Simplex>(p_first.to_Simplex().intersection(p_second.to_Simplex()));
}

std::unique_ptr<TileShape> TileShape::intersection_of(const TileShape& p_first, const TileShape& p_second)
{
    Simplex result = p_first.to_Simplex().intersection(p_second.to_Simplex());
    // Java Simplex.intersection() returns the Simplex of the reduced line set
    // without simplifying it. Simplifying a 0 or 1 dimensional result would
    // convert it into a degenerate regular shape, because Simplex::simplify()
    // only checks the 45 degree multiples of the border lines and not the
    // dimension, so a valid segment would be reported as an empty octagon.
    // Only 2 dimensional results are converted to the cheaper regular shape.
    if (result.dimension() == 2)
    {
        return result.simplify();
    }
    return std::make_unique<Simplex>(std::move(result));
}

bool TileShape::contains_on_border(const IntPoint& p_point) const
{
    return contains_on_border_line_no(p_point) >= 0;
}

double TileShape::area() const
{
    if (!is_bounded())
    {
        return std::numeric_limits<double>::max();
    }
    if (dimension() < 2)
    {
        return 0;
    }
    // calculate half of the absolute value of
    // x0 (y1 - yn-1) + x1 (y2 - y0) + x2 (y3 - y1) + ...+ xn-1( y0 - yn-2)
    double result = 0;
    int corner_count = border_line_count();
    FloatPoint prev_corner = corner_approx(corner_count - 2);
    FloatPoint curr_corner = corner_approx(corner_count - 1);
    for (int i = 0; i < corner_count; i++)
    {
        FloatPoint next_corner = corner_approx(i);
        result += curr_corner.x * (next_corner.y - prev_corner.y);
        prev_corner = curr_corner;
        curr_corner = next_corner;
    }
    result = 0.5 * std::abs(result);
    return result;
}

double TileShape::distance(const FloatPoint& p_point) const
{
    std::optional<FloatPoint> nearest_point = nearest_point_approx(p_point);
    if (!nearest_point.has_value())
    {
        return std::numeric_limits<double>::max();
    }
    return nearest_point->distance(p_point);
}

double TileShape::border_distance(const FloatPoint& p_point) const
{
    std::optional<FloatPoint> nearest_point = nearest_border_point_approx(p_point);
    if (!nearest_point.has_value())
    {
        return std::numeric_limits<double>::max();
    }
    return nearest_point->distance(p_point);
}

double TileShape::smallest_radius() const
{
    return border_distance(centre_of_gravity());
}

std::unique_ptr<Point> TileShape::nearest_point(const IntPoint& p_from_point) const
{
    if (!is_outside(p_from_point))
    {
        return std::make_unique<IntPoint>(p_from_point);
    }
    return nearest_border_point(p_from_point);
}

std::optional<FloatPoint> TileShape::nearest_point_approx(const FloatPoint& p_from_point) const
{
    if (this->contains(p_from_point))
    {
        return p_from_point;
    }
    return nearest_border_point_approx(p_from_point);
}

std::unique_ptr<Point> TileShape::nearest_border_point(const Point& p_from_point) const
{
    int line_count = border_line_count();
    if (line_count == 0)
    {
        return nullptr;
    }
    FloatPoint from_point_f = p_from_point.to_float();
    if (line_count == 1)
    {
        return p_from_point.perpendicular_projection(border_line(0));
    }
    double min_dist = std::numeric_limits<double>::max();
    int min_dist_ind = 0;

    // calculate the distance to the nearest corner first
    for (int i = 0; i < line_count; i++)
    {
        FloatPoint curr_corner_f = corner_approx(i);
        double curr_dist = curr_corner_f.distance_square(from_point_f);
        if (curr_dist < min_dist)
        {
            min_dist = curr_dist;
            min_dist_ind = i;
        }
    }

    // Java corner(i) = lines[i].intersection(lines[i - 1]), exact. The C++ corner()
    // is rounded, so intersect the lines here (a FloatPoint where Java has a
    // RationalPoint, see 01_MEMORY gotcha 41).
    const int prev_corner_line = (min_dist_ind == 0) ? line_count - 1 : min_dist_ind - 1;
    std::unique_ptr<Point> nearest_point = border_line(min_dist_ind).intersection(border_line(prev_corner_line));
    if (nearest_point == nullptr)
    {
        nearest_point = std::make_unique<IntPoint>(corner(min_dist_ind));
    }

    int prev_ind = line_count - 2;
    int curr_ind = line_count - 1;

    for (int next_ind = 0; next_ind < line_count; next_ind++)
    {
        std::unique_ptr<Point> projection = p_from_point.perpendicular_projection(border_line(curr_ind));
        if ((!corner_is_bounded(curr_ind)
                || border_line(prev_ind).side_of(*projection) == Side::ON_THE_RIGHT)
            && (!corner_is_bounded(next_ind)
                || border_line(next_ind).side_of(*projection) == Side::ON_THE_RIGHT))
        {
            FloatPoint projection_f = projection->to_float();
            double curr_dist = projection_f.distance_square(from_point_f);
            if (curr_dist < min_dist)
            {
                min_dist = curr_dist;
                nearest_point = std::move(projection);
            }
        }
        prev_ind = curr_ind;
        curr_ind = next_ind;
    }
    return nearest_point;
}

std::optional<FloatPoint> TileShape::nearest_border_point_approx(const FloatPoint& p_from_point) const
{
    std::vector<FloatPoint> nearest_points = nearest_border_points_approx(p_from_point, 1);
    if (nearest_points.empty())
    {
        return std::nullopt;
    }
    return nearest_points[0];
}

std::vector<FloatPoint> TileShape::nearest_border_points_approx(const FloatPoint& p_from_point, int p_count) const
{
    if (p_count <= 0)
    {
        return {};
    }
    int line_count = border_line_count();
    int result_count = std::min(p_count, line_count);
    if (line_count == 0)
    {
        return {};
    }
    if (line_count == 1)
    {
        std::vector<FloatPoint> result;
        std::unique_ptr<Point> projection = p_from_point.perpendicular_projection(border_line(0));
        result.emplace_back(static_cast<FloatPoint&>(*projection));
        return result;
    }
    if (this->dimension() == 0)
    {
        std::vector<FloatPoint> result;
        result.emplace_back(corner_approx(0));
        return result;
    }
    std::vector<FloatPoint> nearest_points(result_count, FloatPoint(0, 0));
    std::vector<double> min_dists(result_count, std::numeric_limits<double>::max());

    auto insert_point = [&nearest_points, &min_dists, result_count](double p_curr_dist, const FloatPoint& p_point)
    {
        for (int j = 0; j < result_count; j++)
        {
            if (p_curr_dist < min_dists[j])
            {
                for (int k = j + 1; k < result_count; k++)
                {
                    min_dists[k] = min_dists[k - 1];
                    nearest_points[k] = nearest_points[k - 1];
                }
                min_dists[j] = p_curr_dist;
                nearest_points[j] = p_point;
                break;
            }
        }
    };

    // calculate the distances to the nearest corners first
    for (int i = 0; i < line_count; i++)
    {
        if (corner_is_bounded(i))
        {
            FloatPoint curr_corner = corner_approx(i);
            double curr_dist = curr_corner.distance_square(p_from_point);
            insert_point(curr_dist, curr_corner);
        }
    }

    int prev_ind = line_count - 2;
    int curr_ind = line_count - 1;

    for (int next_ind = 0; next_ind < line_count; next_ind++)
    {
        std::unique_ptr<Point> projection = p_from_point.perpendicular_projection(border_line(curr_ind));
        FloatPoint projected_point = static_cast<FloatPoint&>(*projection);
        if ((!corner_is_bounded(curr_ind)
                || border_line(prev_ind).side_of(projected_point) == Side::ON_THE_RIGHT)
            && (!corner_is_bounded(next_ind)
                || border_line(next_ind).side_of(projected_point) == Side::ON_THE_RIGHT))
        {
            double curr_dist = projected_point.distance_square(p_from_point);
            insert_point(curr_dist, projected_point);
        }
        prev_ind = curr_ind;
        curr_ind = next_ind;
    }
    return nearest_points;
}

int TileShape::index_of_nearest_corner(const IntPoint& p_from_point) const
{
    FloatPoint from_point_f = p_from_point.to_float();
    int result = 0;
    int corner_count = border_line_count();
    // The Java original initializes min_dist with Double.MIN_VALUE which
    // prevents the loop from ever updating result. The C++ port fixes this by
    // starting from the maximal distance.
    double min_dist = std::numeric_limits<double>::max();
    for (int i = 0; i < corner_count; i++)
    {
        double curr_dist = corner_approx(i).distance(from_point_f);
        if (curr_dist < min_dist)
        {
            min_dist = curr_dist;
            result = i;
        }
    }
    return result;
}

int TileShape::index_of_left_most_corner(const FloatPoint& p_from_point) const
{
    FloatPoint left_most_corner = corner_approx(0);
    int corner_count = border_line_count();
    int result = 0;
    for (int i = 1; i < corner_count; i++)
    {
        FloatPoint current_corner = corner_approx(i);
        if (current_corner.side_of(p_from_point, left_most_corner) == Side::ON_THE_LEFT)
        {
            left_most_corner = current_corner;
            result = i;
        }
    }
    return result;
}

int TileShape::index_of_right_most_corner(const FloatPoint& p_from_point) const
{
    FloatPoint right_most_corner = corner_approx(0);
    int corner_count = border_line_count();
    int result = 0;
    for (int i = 1; i < corner_count; i++)
    {
        FloatPoint current_corner = corner_approx(i);
        if (current_corner.side_of(p_from_point, right_most_corner) == Side::ON_THE_RIGHT)
        {
            right_most_corner = current_corner;
            result = i;
        }
    }
    return result;
}

std::optional<FloatLine> TileShape::diagonal_corner_segment() const
{
    // Java parity (gotcha 15): Java TileShape.isEmpty() is identity with IntOctagon.EMPTY for an
    // octagon, so a degenerate (1-dimensional) octagon door still has a corner segment. The C++
    // IntOctagon::is_empty() is true for it (T611f: Issue026, horizontal door in the 45 degree
    // connection locator).
    const auto* octagon = dynamic_cast<const IntOctagon*>(this);
    if (octagon != nullptr ? *octagon == IntOctagon::EMPTY : this->is_empty())
    {
        return std::nullopt;
    }
    FloatPoint first_corner = this->corner_approx(0);
    FloatPoint last_corner = this->corner_approx(this->border_line_count() / 2);
    return FloatLine(first_corner, last_corner);
}

std::optional<FloatLine> TileShape::polar_line_segment(const FloatPoint& p_from_point) const
{
    // Java parity (gotcha 15): only IntOctagon.EMPTY is empty, a 1-dimensional door has a segment.
    const auto* octagon = dynamic_cast<const IntOctagon*>(this);
    if (octagon != nullptr ? *octagon == IntOctagon::EMPTY : this->is_empty())
    {
        logger::FRLogger::instance().warn("TileShape.polar_line_segment: shape is empty");
        return std::nullopt;
    }
    FloatPoint left_most_corner = this->corner_approx(0);
    FloatPoint right_most_corner = this->corner_approx(0);
    int corner_count = border_line_count();
    for (int i = 1; i < corner_count; i++)
    {
        FloatPoint current_corner = this->corner_approx(i);
        if (current_corner.side_of(p_from_point, right_most_corner) == Side::ON_THE_RIGHT)
        {
            right_most_corner = current_corner;
        }
        if (current_corner.side_of(p_from_point, left_most_corner) == Side::ON_THE_LEFT)
        {
            left_most_corner = current_corner;
        }
    }
    return FloatLine(left_most_corner, right_most_corner);
}

double TileShape::length() const
{
    if (!this->is_bounded())
    {
        return static_cast<double>(std::numeric_limits<int>::max());
    }
    int dim = this->dimension();
    if (dim <= 0)
    {
        return 0;
    }
    if (dim == 1)
    {
        return this->circumference() / 2;
    }
    // now the shape is 2-dimensional
    double max_distance = -1;
    double max_distance_2 = -1;
    FloatPoint gravity_point = this->centre_of_gravity();
    for (int i = 0; i < border_line_count(); i++)
    {
        double curr_distance = std::abs(border_line(i).signed_distance(gravity_point));
        if (curr_distance > max_distance)
        {
            max_distance_2 = max_distance;
            max_distance = curr_distance;
        }
        else if (curr_distance > max_distance_2)
        {
            max_distance_2 = curr_distance;
        }
    }
    return max_distance + max_distance_2;
}

double TileShape::distance_to_the_left(const Line& p_line) const
{
    double result = static_cast<double>(std::numeric_limits<int>::max());
    for (int i = 0; i < this->border_line_count(); i++)
    {
        FloatPoint curr_corner = this->corner_approx(i);
        Side line_side = p_line.side_of(curr_corner, 1);
        if (line_side == Side::COLLINEAR)
        {
            line_side = p_line.side_of(*this->corner_exact(i));
        }
        if (line_side == Side::ON_THE_RIGHT)
        {
            // curr_point would be outside the result shape
            result = -1;
            break;
        }
        result = std::min(result, p_line.signed_distance(curr_corner));
    }
    return result;
}

Side TileShape::side_of(const Line& p_line) const
{
    bool on_the_left = false;
    bool on_the_right = false;
    for (int i = 0; i < this->border_line_count(); i++)
    {
        Side curr_side = p_line.side_of(*this->corner_exact(i));
        if (curr_side == Side::ON_THE_LEFT)
        {
            on_the_right = true;
        }
        else if (curr_side == Side::ON_THE_RIGHT)
        {
            on_the_left = true;
        }
        if (on_the_left && on_the_right)
        {
            return Side::COLLINEAR;
        }
    }
    Side result;
    if (on_the_left)
    {
        result = Side::ON_THE_LEFT;
    }
    else
    {
        result = Side::ON_THE_RIGHT;
    }
    return result;
}

std::vector<std::unique_ptr<TileShape>> TileShape::split_to_convex() const
{
    // Java default: the shape itself is the only convex piece.
    std::vector<std::unique_ptr<TileShape>> result;
    result.emplace_back(clone());
    return result;
}

bool TileShape::is_intersected_interior_by(const LineSegment& p_line_segment) const
{
    // Java passes the exact (possibly rational) end points.
    return is_intersected_interior_by(
        p_line_segment.start_point_exact(), p_line_segment.end_point_exact(), p_line_segment.get_line());
}

bool TileShape::is_intersected_interior_by(const Point& p_start_point, const Point& p_end_point,
    const Line& p_line) const
{
    FloatPoint float_start_point = p_start_point.to_float();
    FloatPoint float_end_point = p_end_point.to_float();

    const int line_count = this->border_line_count();
    std::vector<Side> border_line_side_of_start_point_arr(static_cast<size_t>(line_count));
    std::vector<Side> border_line_side_of_end_point_arr(static_cast<size_t>(line_count));
    for (int i = 0; i < line_count; i++)
    {
        Line current_border_line = this->border_line(i);
        Side border_line_side_of_start_point = current_border_line.side_of(float_start_point, 1);
        if (border_line_side_of_start_point == Side::COLLINEAR)
        {
            border_line_side_of_start_point = current_border_line.side_of(p_start_point);
        }
        Side border_line_side_of_end_point = current_border_line.side_of(float_end_point, 1);
        if (border_line_side_of_end_point == Side::COLLINEAR)
        {
            border_line_side_of_end_point = current_border_line.side_of(p_end_point);
        }
        if (border_line_side_of_start_point != Side::ON_THE_RIGHT
            && border_line_side_of_end_point != Side::ON_THE_RIGHT)
        {
            // both endpoints are outside the borderLine, no intersection possible
            return false;
        }
        border_line_side_of_start_point_arr[static_cast<size_t>(i)] = border_line_side_of_start_point;
        border_line_side_of_end_point_arr[static_cast<size_t>(i)] = border_line_side_of_end_point;
    }
    bool start_point_is_inside = true;
    for (int i = 0; i < line_count; i++)
    {
        if (border_line_side_of_start_point_arr[static_cast<size_t>(i)] != Side::ON_THE_RIGHT)
        {
            start_point_is_inside = false;
            break;
        }
    }
    if (start_point_is_inside)
    {
        return true;
    }
    bool end_point_is_inside = true;
    for (int i = 0; i < line_count; i++)
    {
        if (border_line_side_of_end_point_arr[static_cast<size_t>(i)] != Side::ON_THE_RIGHT)
        {
            end_point_is_inside = false;
            break;
        }
    }
    if (end_point_is_inside)
    {
        return true;
    }
    Line segment_line = p_line;
    // Check, if this line segment intersects a border line of this shape.
    for (int i = 0; i < line_count; i++)
    {
        Side border_line_side_of_start_point = border_line_side_of_start_point_arr[static_cast<size_t>(i)];
        Side border_line_side_of_end_point = border_line_side_of_end_point_arr[static_cast<size_t>(i)];
        if (border_line_side_of_start_point != border_line_side_of_end_point)
        {
            if ((border_line_side_of_start_point == Side::COLLINEAR && border_line_side_of_end_point == Side::ON_THE_LEFT)
                || (border_line_side_of_end_point == Side::COLLINEAR && border_line_side_of_start_point == Side::ON_THE_LEFT))
            {
                // the interior of shape is not intersected.
                continue;
            }
            Side prev_corner_side = segment_line.side_of(this->corner_approx(i), 1);
            if (prev_corner_side == Side::COLLINEAR)
            {
                prev_corner_side = segment_line.side_of(*this->corner_exact(i));
            }
            int next_corner_index = (i == line_count - 1) ? 0 : i + 1;
            Side next_corner_side = segment_line.side_of(this->corner_approx(next_corner_index), 1);
            if (next_corner_side == Side::COLLINEAR)
            {
                next_corner_side = segment_line.side_of(*this->corner_exact(next_corner_index));
            }
            if ((prev_corner_side == Side::ON_THE_LEFT && next_corner_side == Side::ON_THE_RIGHT)
                || (prev_corner_side == Side::ON_THE_RIGHT && next_corner_side == Side::ON_THE_LEFT))
            {
                // this line segment crosses a border line of this shape
                return true;
            }
        }
    }
    return false;
}

std::vector<std::pair<int, int>> TileShape::entrance_points(const Polyline& p_polyline) const
{
    std::vector<std::pair<int, int>> result;
    result.reserve(2 * p_polyline.arr.size());
    int prev_line_no = -1;
    int prev_edge_no = -1;
    for (size_t line_no = 1; line_no + 1 < p_polyline.arr.size(); ++line_no)
    {
        LineSegment curr_seg(p_polyline, static_cast<int>(line_no));
        std::vector<int> curr_intersections = curr_seg.border_intersections(*this);
        for (int edge_no : curr_intersections)
        {
            if (static_cast<int>(line_no) != prev_line_no || edge_no != prev_edge_no)
            {
                result.emplace_back(static_cast<int>(line_no), edge_no);
                prev_line_no = static_cast<int>(line_no);
                prev_edge_no = edge_no;
            }
        }
    }
    return result;
}

namespace {

template <typename T>
std::vector<std::unique_ptr<TileShape>> wrap_tile_pieces(std::vector<T> pieces)
{
    std::vector<std::unique_ptr<TileShape>> result;
    result.reserve(pieces.size());
    for (auto& piece : pieces)
    {
        result.emplace_back(std::make_unique<T>(std::move(piece)));
    }
    return result;
}

} // namespace

// Port of Java TileShape.cutout: this.cutout(p_shape) == p_shape.cutout_from(this),
// i.e. the pieces of this shape minus p_shape. Java IntBox.cutout additionally
// simplifies every piece; Simplex.cutout and IntOctagon.cutout do not.
std::vector<std::unique_ptr<TileShape>> TileShape::cutout(const TileShape& p_shape) const
{
    std::vector<std::unique_ptr<TileShape>> result = cutout_pieces(p_shape);
    if (dynamic_cast<const IntBox*>(this) != nullptr)
    {
        for (auto& piece : result)
        {
            piece = piece->simplify();
        }
    }
    return result;
}

std::vector<std::unique_ptr<TileShape>> TileShape::cutout_pieces(const TileShape& p_shape) const
{
    if (const auto* hole_simplex = dynamic_cast<const Simplex*>(&p_shape))
    {
        if (const auto* divide_simplex = dynamic_cast<const Simplex*>(this))
        {
            return wrap_tile_pieces(hole_simplex->cutout_from(*divide_simplex));
        }
        if (const auto* divide_octagon = dynamic_cast<const IntOctagon*>(this))
        {
            return wrap_tile_pieces(hole_simplex->cutout_from(*divide_octagon));
        }
        if (const auto* divide_box = dynamic_cast<const IntBox*>(this))
        {
            return wrap_tile_pieces(hole_simplex->cutout_from(*divide_box));
        }
    }
    else if (const auto* hole_octagon = dynamic_cast<const IntOctagon*>(&p_shape))
    {
        if (const auto* divide_simplex = dynamic_cast<const Simplex*>(this))
        {
            return wrap_tile_pieces(hole_octagon->cutout_from(*divide_simplex));
        }
        if (const auto* divide_octagon = dynamic_cast<const IntOctagon*>(this))
        {
            return wrap_tile_pieces(hole_octagon->cutout_from(*divide_octagon));
        }
        if (const auto* divide_box = dynamic_cast<const IntBox*>(this))
        {
            return wrap_tile_pieces(hole_octagon->cutout_from(*divide_box));
        }
    }
    else if (const auto* hole_box = dynamic_cast<const IntBox*>(&p_shape))
    {
        if (const auto* divide_simplex = dynamic_cast<const Simplex*>(this))
        {
            return wrap_tile_pieces(hole_box->cutout_from(*divide_simplex));
        }
        if (const auto* divide_octagon = dynamic_cast<const IntOctagon*>(this))
        {
            return wrap_tile_pieces(hole_box->cutout_from(*divide_octagon));
        }
        if (const auto* divide_box = dynamic_cast<const IntBox*>(this))
        {
            return wrap_tile_pieces(hole_box->cutout_from(*divide_box));
        }
    }

    logger::FRLogger::instance().warn("TileShape.cutout: unsupported shape combination");
    return {};
}

std::unique_ptr<TileShape> TileShape::get_instance(const std::vector<Line>& p_line_arr)
{
    Simplex simplex = Simplex::get_instance(p_line_arr);
    return simplex.simplify();
}

std::unique_ptr<TileShape> TileShape::get_instance(const std::vector<IntPoint>& p_convex_polygon)
{
    std::vector<Line> line_arr;
    line_arr.reserve(p_convex_polygon.size());
    for (size_t j = 0; j + 1 < p_convex_polygon.size(); j++)
    {
        line_arr.emplace_back(p_convex_polygon[j], p_convex_polygon[j + 1]);
    }
    if (!p_convex_polygon.empty())
    {
        line_arr.emplace_back(p_convex_polygon.back(), p_convex_polygon.front());
    }
    return get_instance(line_arr);
}

std::unique_ptr<TileShape> TileShape::enlarge(double p_offset) const
{
    if (const auto* b = dynamic_cast<const IntBox*>(this))
    {
        return std::make_unique<IntOctagon>(b->enlarge(p_offset));
    }
    if (const auto* o = dynamic_cast<const IntOctagon*>(this))
    {
        return std::make_unique<IntOctagon>(o->enlarge(p_offset));
    }
    if (const auto* s = dynamic_cast<const Simplex*>(this))
    {
        return std::make_unique<Simplex>(s->enlarge(p_offset));
    }
    logger::FRLogger::instance().warn("TileShape.enlarge: unsupported shape type");
    return clone();
}

std::vector<std::unique_ptr<TileShape>> TileShape::divide_into_sections(double p_max_section_width) const
{
    std::vector<std::unique_ptr<TileShape>> result;
    if (is_empty())
    {
        result.push_back(clone());
        return result;
    }
    for (const IntBox& section_box : bounding_box().divide_into_sections(p_max_section_width))
    {
        // Java intersectionWithSimplify(sectionBox)
        std::unique_ptr<TileShape> curr_section = intersection_of(*this, section_box);
        if (curr_section->dimension() == 2)
        {
            result.push_back(std::move(curr_section));
        }
    }
    return result;
}

std::unique_ptr<TileShape> TileShape::offset(double p_dist) const
{
    if (auto* s = dynamic_cast<const Simplex*>(this))
    {
        return std::make_unique<Simplex>(s->offset(p_dist));
    }
    if (auto* b = dynamic_cast<const IntBox*>(this))
    {
        return std::make_unique<IntBox>(b->offset(p_dist));
    }
    if (auto* o = dynamic_cast<const IntOctagon*>(this))
    {
        return std::make_unique<IntOctagon>(o->offset(p_dist));
    }
    logger::FRLogger::instance().warn("TileShape.offset: unsupported shape type");
    return clone();
}

std::unique_ptr<TileShape> TileShape::turn_90_degree(int p_factor, const IntPoint& p_pole) const
{
    if (const auto* box = dynamic_cast<const IntBox*>(this))
    {
        return std::make_unique<IntBox>(box->turn_90_degree(p_factor, p_pole));
    }
    std::vector<Line> new_lines;
    new_lines.reserve(border_line_count());
    for (int i = 0; i < border_line_count(); ++i)
    {
        new_lines.push_back(border_line(i).turn_90_degree(p_factor, p_pole));
    }
    return get_instance(new_lines);
}

std::unique_ptr<TileShape> TileShape::rotate_approx(double p_angle, const FloatPoint& p_pole) const
{
    if (p_angle == 0)
    {
        return clone();
    }
    std::vector<IntPoint> new_corners;
    new_corners.reserve(border_line_count());
    for (int i = 0; i < border_line_count(); ++i)
    {
        new_corners.push_back(corner_approx(i).rotate(p_angle, p_pole).round());
    }
    const std::vector<IntPoint> polygon_corners = Polygon(new_corners).corner_array();
    if (polygon_corners.size() >= 3)
    {
        return get_instance(polygon_corners);
    }
    if (polygon_corners.size() == 2)
    {
        const Polyline curr_polyline = Polyline::from_corners(polygon_corners);
        return LineSegment(curr_polyline, 0).to_simplex();
    }
    if (polygon_corners.size() == 1)
    {
        return std::make_unique<IntBox>(get_instance(polygon_corners[0]));
    }
    return std::make_unique<Simplex>(Simplex::EMPTY);
}

std::unique_ptr<TileShape> TileShape::mirror_vertical(const IntPoint& p_pole) const
{
    std::vector<Line> new_lines;
    new_lines.reserve(border_line_count());
    for (int i = 0; i < border_line_count(); ++i)
    {
        new_lines.push_back(border_line(i).mirror_vertical(p_pole));
    }
    return get_instance(new_lines);
}

std::unique_ptr<TileShape> TileShape::mirror_horizontal(const IntPoint& p_pole) const
{
    std::vector<Line> new_lines;
    new_lines.reserve(border_line_count());
    for (int i = 0; i < border_line_count(); ++i)
    {
        new_lines.push_back(border_line(i).mirror_horizontal(p_pole));
    }
    return get_instance(new_lines);
}

std::unique_ptr<TileShape> TileShape::translate_by(const IntVector& p_vector) const
{
    if (const auto* box = dynamic_cast<const IntBox*>(this))
    {
        return std::make_unique<IntBox>(box->translate_by(p_vector));
    }
    if (const auto* oct = dynamic_cast<const IntOctagon*>(this))
    {
        return std::make_unique<IntOctagon>(oct->translate_by(p_vector));
    }
    if (const auto* simplex = dynamic_cast<const Simplex*>(this))
    {
        return std::make_unique<Simplex>(simplex->translate_by(p_vector));
    }
    logger::FRLogger::instance().warn("TileShape.translate_by: unsupported shape type");
    return clone();
}

// Port of Java TileShape.cutout(Polyline): cuts the parts of p_polyline which
// are in the interior of this shape out of the polyline and returns the
// remaining outside pieces. Pieces completely contained in the border of this
// shape are not returned.
std::vector<Polyline> TileShape::cutout(const Polyline& p_polyline) const
{
    std::vector<std::pair<int, int>> intersection_no = entrance_points(p_polyline);
    const std::unique_ptr<Point> first_corner = p_polyline.corner_exact(0);
    const bool first_corner_is_inside = first_corner != nullptr && contains_inside(*first_corner);
    if (intersection_no.empty())
    {
        // no intersections
        if (first_corner_is_inside)
        {
            // polyline is contained completely in this shape
            return {};
        }
        // polyline is completely outside
        return {p_polyline};
    }

    std::vector<Polyline> pieces;
    int current_intersection_no = 0;
    std::pair<int, int> current_intersection_tuple = intersection_no[current_intersection_no];
    std::unique_ptr<Point> first_intersection =
        p_polyline.arr[current_intersection_tuple.first]
            .intersection(border_line(current_intersection_tuple.second));
    const bool first_corner_equals_intersection =
        first_corner != nullptr && first_corner->equals(first_intersection.get());
    if (!first_corner_is_inside)
    {
        // calculate the outside piece at the start
        if (!first_corner_equals_intersection)
        {
            // otherwise skip 1 point outside the polyline at the start
            const int current_polyline_intersection_no = current_intersection_tuple.first;
            std::vector<Line> current_lines;
            current_lines.reserve(current_polyline_intersection_no + 2);
            for (int i = 0; i <= current_polyline_intersection_no; i++)
            {
                current_lines.push_back(p_polyline.arr[i]);
            }
            // close the polyline piece with the intersected edge line
            current_lines.push_back(border_line(current_intersection_tuple.second));
            Polyline current_piece(std::move(current_lines));
            if (!current_piece.is_empty())
            {
                pieces.push_back(std::move(current_piece));
            }
        }
        current_intersection_no++;
    }
    while (current_intersection_no < static_cast<int>(intersection_no.size()) - 1)
    {
        // calculate the next outside polyline piece
        current_intersection_tuple = intersection_no[current_intersection_no];
        const std::pair<int, int> next_intersection_tuple = intersection_no[current_intersection_no + 1];
        const int current_intersection_no_of_polyline = current_intersection_tuple.first;
        const int next_intersection_no_of_polyline = next_intersection_tuple.first;
        // check that at least 1 corner of the polyline with a number between
        // current_intersection_no_of_polyline and next_intersection_no_of_polyline is not
        // contained in this shape. Otherwise the part of the polyline between
        // these intersections is completely contained in the border and can be
        // ignored.
        bool insert_piece = false;
        for (int i = current_intersection_no_of_polyline + 1; i < next_intersection_no_of_polyline; i++)
        {
            if (const auto corner = p_polyline.corner_exact(i); corner != nullptr && is_outside(*corner))
            {
                insert_piece = true;
                break;
            }
        }
        if (insert_piece)
        {
            const int piece_line_count = next_intersection_no_of_polyline -
                                        current_intersection_no_of_polyline + 3;
            std::vector<Line> current_lines;
            current_lines.reserve(piece_line_count);
            current_lines.push_back(border_line(current_intersection_tuple.second));
            for (int i = 1; i < piece_line_count - 1; i++)
            {
                current_lines.push_back(p_polyline.arr[current_intersection_no_of_polyline + i - 1]);
            }
            current_lines.push_back(border_line(next_intersection_tuple.second));
            Polyline current_piece(std::move(current_lines));
            if (!current_piece.is_empty())
            {
                pieces.push_back(std::move(current_piece));
            }
        }
        current_intersection_no += 2;
    }
    if (current_intersection_no <= static_cast<int>(intersection_no.size()) - 1)
    {
        // calculate the outside piece at the end
        current_intersection_tuple = intersection_no[current_intersection_no];
        const int current_polyline_intersection_no = current_intersection_tuple.first;
        const int piece_line_count = static_cast<int>(p_polyline.arr.size()) -
                                     current_polyline_intersection_no + 1;
        std::vector<Line> current_lines;
        current_lines.reserve(piece_line_count);
        current_lines.push_back(border_line(current_intersection_tuple.second));
        for (int i = 1; i < piece_line_count; i++)
        {
            current_lines.push_back(p_polyline.arr[current_polyline_intersection_no + i - 1]);
        }
        Polyline current_piece(std::move(current_lines));
        if (!current_piece.is_empty())
        {
            pieces.push_back(std::move(current_piece));
        }
    }
    return pieces;
}

std::unique_ptr<TileShape> TileShape::shrink(double p_offset) const
{    std::unique_ptr<TileShape> result = offset(-p_offset);
    if (result && result->is_empty())
    {
        IntBox centre_box = centre_of_gravity().surrounding_box();
        result = TileShape::intersection_of(*this, centre_box);
    }
    return result;
}

double TileShape::min_width() const
{
    if (auto* s = dynamic_cast<const Simplex*>(this))
    {
        return s->min_width();
    }
    if (auto* b = dynamic_cast<const IntBox*>(this))
    {
        return b->min_width();
    }
    if (auto* o = dynamic_cast<const IntOctagon*>(this))
    {
        return o->min_width();
    }
    logger::FRLogger::instance().warn("TileShape.min_width: unsupported shape type");
    return 0.0;
}

double TileShape::max_width() const
{
    if (auto* s = dynamic_cast<const Simplex*>(this))
    {
        return s->max_width();
    }
    if (auto* b = dynamic_cast<const IntBox*>(this))
    {
        return b->max_width();
    }
    if (auto* o = dynamic_cast<const IntOctagon*>(this))
    {
        return o->max_width();
    }
    logger::FRLogger::instance().warn("TileShape.max_width: unsupported shape type");
    return 0.0;
}

IntOctagon TileShape::bounding_octagon() const
{
    if (auto* s = dynamic_cast<const Simplex*>(this))
    {
        return s->bounding_octagon();
    }
    if (auto* o = dynamic_cast<const IntOctagon*>(this))
    {
        return o->bounding_octagon();
    }
    if (auto* b = dynamic_cast<const IntBox*>(this))
    {
        // Java IntBox.boundingOctagon() returns this.toIntOctagon().
        return b->to_IntOctagon();
    }
    logger::FRLogger::instance().warn("TileShape.bounding_octagon: unsupported shape type");
    return IntOctagon::EMPTY;
}

bool TileShape::is_contained_in(const IntBox& p_box) const
{
    if (auto* b = dynamic_cast<const IntBox*>(this))
    {
        return b->is_contained_in(p_box);
    }
    if (auto* o = dynamic_cast<const IntOctagon*>(this))
    {
        return o->is_contained_in(p_box);
    }
    if (auto* s = dynamic_cast<const Simplex*>(this))
    {
        if (s->is_empty())
        {
            return true;
        }
        // Java PolylineShape.isContainedIn(IntBox)
        return p_box.contains(s->bounding_box());
    }
    logger::FRLogger::instance().warn("TileShape.is_contained_in: unsupported shape type");
    return false;
}

bool TileShape::intersects(const TileShape& p_other) const
{
    // Java parity: Shape.intersects(Shape) is resolved by double dispatch on the concrete
    // operand types (Shape.intersects(IntBox|IntOctagon|Simplex|Circle)). Both a box and an
    // octagon are regular tile shapes with 4 or 8 axis parallel or 45 degree border lines, so
    // their intersection test reduces to the regular test; any pair involving a Simplex (which
    // may have arbitrary border directions) falls back to the Simplex intersection test.
    const auto* self_box = dynamic_cast<const IntBox*>(this);
    const auto* other_box = dynamic_cast<const IntBox*>(&p_other);
    const bool self_is_regular = self_box != nullptr || dynamic_cast<const IntOctagon*>(this) != nullptr;
    const bool other_is_regular = other_box != nullptr || dynamic_cast<const IntOctagon*>(&p_other) != nullptr;
    if (self_is_regular && other_is_regular)
    {
        if (self_box != nullptr && other_box != nullptr)
        {
            return self_box->intersects(*other_box);
        }
        return bounding_octagon().intersects(p_other.bounding_octagon());
    }
    return !to_Simplex().intersection(p_other.to_Simplex()).is_empty();
}

std::unique_ptr<TileShape> TileShape::get_instance(const Line& p_line)
{
    std::vector<Line> lines{p_line};
    return std::make_unique<Simplex>(Simplex::get_instance(lines));
}

IntOctagon TileShape::get_instance(int p_lx, int p_ly, int p_rx, int p_uy, int p_ulx, int p_lrx, int p_llx,
    int p_urx)
{
    IntOctagon oct(p_lx, p_ly, p_rx, p_uy, p_ulx, p_lrx, p_llx, p_urx);
    return oct.normalize();
}

IntOctagon TileShape::get_instance(int p_lower_left_x, int p_lower_left_y, int p_upper_right_x,
    int p_upper_right_y)
{
    IntBox box(p_lower_left_x, p_lower_left_y, p_upper_right_x, p_upper_right_y);
    return box.to_IntOctagon();
}

IntBox TileShape::get_instance(const IntPoint& p_point)
{
    return p_point.surrounding_box();
}

int TileShape::intersecting_border_line_no(const Point& p_from_point,
                                           const Direction& p_direction) const
{
    constexpr double PARALLEL_SENTINEL = 2147483647.0;
    FloatPoint from_point;
    if (const auto* int_point = dynamic_cast<const IntPoint*>(&p_from_point))
    {
        if (!contains(*int_point))
        {
            return -1;
        }
        from_point = int_point->to_float();
    }
    else
    {
        from_point = p_from_point.to_float();
        if (!contains(from_point))
        {
            return -1;
        }
    }
    // Line through p_from_point along p_direction (Java new Line(Point, Direction)).
    IntPoint origin = from_point.round();
    std::unique_ptr<Vector> dir_vec = p_direction.get_vector();
    std::unique_ptr<Point> second = dir_vec->add_to(origin);
    const IntPoint* second_int = dynamic_cast<const IntPoint*>(second.get());
    if (second_int == nullptr || *second_int == origin)
    {
        return -1;
    }
    Line intersection_line(origin, *second_int);
    const FloatPoint second_line_point = second_int->to_float();
    int result = -1;
    double min_distance = std::numeric_limits<double>::max();
    for (int i = 0; i < border_line_count(); ++i)
    {
        const Line curr_border_line = border_line(i);
        const FloatPoint curr_intersection =
            curr_border_line.intersection_approx(intersection_line);
        if (curr_intersection.x >= PARALLEL_SENTINEL)
        {
            continue; // lines are parallel
        }
        const double curr_distance = curr_intersection.distance_square(from_point);
        if (curr_distance < min_distance)
        {
            const bool direction_ok =
                curr_border_line.side_of(second_line_point) == Side::ON_THE_LEFT
                || second_line_point.distance_square(curr_intersection) < curr_distance;
            if (direction_ok)
            {
                result = i;
                min_distance = curr_distance;
            }
        }
    }
    return result;
}

} // namespace planar
} // namespace geometry
} // namespace freerouting