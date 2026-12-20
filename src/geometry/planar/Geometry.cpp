#include "datastructures/JavaFormat.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/Vector.h"
#include "geometry/planar/Direction.h"
#include "geometry/planar/Rational.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <sstream>

namespace freerouting {
namespace geometry {
namespace planar {

// ============== IntPoint Implementation ==============

bool IntPoint::equals(const Point& other) const
{
    const IntPoint* other_int = dynamic_cast<const IntPoint*>(&other);
    if (other_int == nullptr)
        return false;
    return x == other_int->x && y == other_int->y;
}

IntBox IntPoint::surrounding_box() const
{
    return IntBox(*this, *this);
}

IntOctagon IntPoint::surrounding_octagon() const
{
    int64_t tmp_1 = x - y;
    int64_t tmp_2 = x + y;
    return IntOctagon(x, y, x, y, tmp_1, tmp_1, tmp_2, tmp_2);
}

bool IntPoint::is_contained_in(const IntBox& p_box) const
{
    return x >= p_box.ll.x && y >= p_box.ll.y && x <= p_box.ur.x && y <= p_box.ur.y;
}

std::string IntPoint::to_string() const
{
    std::ostringstream ss;
    ss << "(" << x << "," << y << ")";
    return ss.str();
}

int64_t IntPoint::determinant(const IntPoint& p_other) const
{
    return x * p_other.y - y * p_other.x;
}

double IntPoint::distance_square(const IntPoint& p_to_point) const
{
    double dx = static_cast<double>(p_to_point.x - x);
    double dy = static_cast<double>(p_to_point.y - y);
    return dx * dx + dy * dy;
}

double IntPoint::distance(const IntPoint& p_to_point) const
{
    return std::sqrt(distance_square(p_to_point));
}

IntPoint IntPoint::orthogonal_projection(const IntPoint& p_other) const
{
    const int64_t horizontal_distance = std::llabs(x - p_other.x);
    const int64_t vertical_distance = std::llabs(y - p_other.y);
    if (horizontal_distance <= vertical_distance)
    {
        return IntPoint(p_other.x, y);
    }
    return IntPoint(x, p_other.y);
}

IntPoint IntPoint::fortyfive_degree_projection(const IntPoint& p_other) const
{
    const int64_t dx = x - p_other.x;
    const int64_t dy = y - p_other.y;
    const double diagonal_1 = (static_cast<double>(dy) - static_cast<double>(dx)) / 2.0;
    const double diagonal_2 = (static_cast<double>(dy) + static_cast<double>(dx)) / 2.0;
    const std::array<double, 4> distances = {
        std::abs(static_cast<double>(dx)),
        std::abs(static_cast<double>(dy)),
        std::abs(diagonal_1),
        std::abs(diagonal_2),
    };

    int best_idx = 0;
    for (int i = 1; i < 4; ++i)
    {
        if (distances[i] < distances[best_idx])
        {
            best_idx = i;
        }
    }

    if (best_idx == 0)
    {
        return IntPoint(p_other.x, y);
    }
    if (best_idx == 1)
    {
        return IntPoint(x, p_other.y);
    }
    if (best_idx == 2)
    {
        const int64_t diag = static_cast<int64_t>(diagonal_2);
        return IntPoint(p_other.x + diag, p_other.y + diag);
    }

    const int64_t diag = static_cast<int64_t>(diagonal_1);
    return IntPoint(p_other.x - diag, p_other.y + diag);
}

IntPoint IntPoint::fortyfive_degree_corner(const IntPoint& p_to_point, bool p_left_turn) const
{
    const int64_t dx = p_to_point.x - x;
    const int64_t dy = p_to_point.y - y;

    if (dy > 0 && dy < dx)
    {
        return p_left_turn ? IntPoint(p_to_point.x - dy, y) : IntPoint(x + dy, p_to_point.y);
    }
    if (dx > 0 && dy > dx)
    {
        return p_left_turn ? IntPoint(p_to_point.x, y + dx) : IntPoint(x, p_to_point.y - dx);
    }
    if (dx < 0 && dy > -dx)
    {
        return p_left_turn ? IntPoint(x, p_to_point.y + dx) : IntPoint(p_to_point.x, y - dx);
    }
    if (dy > 0 && dy < -dx)
    {
        return p_left_turn ? IntPoint(x - dy, p_to_point.y) : IntPoint(p_to_point.x + dy, y);
    }
    if (dy < 0 && dy > dx)
    {
        return p_left_turn ? IntPoint(p_to_point.x - dy, y) : IntPoint(x + dy, p_to_point.y);
    }
    if (dx < 0 && dy < dx)
    {
        return p_left_turn ? IntPoint(p_to_point.x, y + dx) : IntPoint(x, p_to_point.y - dx);
    }
    if (dx > 0 && dy < -dx)
    {
        return p_left_turn ? IntPoint(x, p_to_point.y + dx) : IntPoint(p_to_point.x, y - dx);
    }
    if (dy < 0 && dy > -dx)
    {
        return p_left_turn ? IntPoint(x - dy, p_to_point.y) : IntPoint(p_to_point.x + dy, y);
    }

    // Already a multiple of 45 degree; Java returns null in this case.
    return *this;
}

IntPoint IntPoint::ninety_degree_corner(const IntPoint& p_to_point, bool p_left_turn) const
{
    const int64_t dx = p_to_point.x - x;
    const int64_t dy = p_to_point.y - y;

    if ((dx > 0 && dy > 0) || (dx < 0 && dy < 0))
    {
        return p_left_turn ? IntPoint(p_to_point.x, y) : IntPoint(x, p_to_point.y);
    }
    if ((dx < 0 && dy > 0) || (dx > 0 && dy < 0))
    {
        return p_left_turn ? IntPoint(x, p_to_point.y) : IntPoint(p_to_point.x, y);
    }

    // Already orthogonal; Java returns null in this case.
    return *this;
}

std::unique_ptr<Point> IntPoint::translate_by(const Vector& p_vector) const
{
    const IntVector* v = dynamic_cast<const IntVector*>(&p_vector);
    if (v)
    {
        return std::make_unique<IntPoint>(x + v->x, y + v->y);
    }
    const RationalVector* rv = dynamic_cast<const RationalVector*>(&p_vector);
    if (rv)
    {
        // Java parity: IntPoint.translate_by(RationalVector) = p_vector.add_to(this)
        return rv->add_to(*this);
    }
    throw std::runtime_error("IntPoint::translate_by: not implemented for this vector type");
}

std::unique_ptr<Vector> IntPoint::difference_by(const Point& p_other) const
{
    const IntPoint* other_int = dynamic_cast<const IntPoint*>(&p_other);
    if (other_int)
    {
        return std::make_unique<IntVector>(x - other_int->x, y - other_int->y);
    }
    const RationalPoint* other_rat = dynamic_cast<const RationalPoint*>(&p_other);
    if (other_rat)
    {
        // Java parity: IntPoint.difference_by(RationalPoint) =
        // p_other.difference_by(this).negate()
        std::unique_ptr<Vector> tmp = other_rat->difference_by(*this);
        return tmp->negate();
    }
    throw std::runtime_error("IntPoint::difference_by: not implemented for this point type");
}

Side IntPoint::side_of(const Line& p_line) const
{
    auto v1 = difference_by(p_line.a);
    auto v2 = p_line.b.difference_by(p_line.a);
    return v1->side_of(*v2);
}

std::unique_ptr<Point> IntPoint::perpendicular_projection(const Line& p_line) const
{
    // Port of Java IntPoint.perpendicularProjection: exact BigInteger arithmetic,
    // an IntPoint if the projection is integral, else a RationalPoint. The C++
    // once truncated with int64 division, so a non-integral projection landed
    // beside the line (TileShape::contains_on_border_line_no then returned -1,
    // the "CalcFromSide: this.no >= 0 expected" flood) and the products could
    // overflow for board coordinates.
    using datastructures::BigInt;
    const IntVector v = p_line.direction();
    const BigInt vxvx = BigInt(v.x) * v.x;
    const BigInt vyvy = BigInt(v.y) * v.y;
    const BigInt vxvy = BigInt(v.x) * v.y;
    BigInt denominator = vxvx + vyvy;
    const BigInt det = BigInt(p_line.a.x) * p_line.b.y - BigInt(p_line.a.y) * p_line.b.x;
    const BigInt point_x(x);
    const BigInt point_y(y);

    BigInt proj_x = vxvx * point_x + vxvy * point_y + det * v.y;
    BigInt proj_y = vxvy * point_x + vyvy * point_y - det * v.x;

    if (denominator != 0)
    {
        if (denominator < 0)
        {
            denominator = -denominator;
            proj_x = -proj_x;
            proj_y = -proj_y;
        }
        if (proj_x % denominator == 0 && proj_y % denominator == 0)
        {
            proj_x /= denominator;
            proj_y /= denominator;
            // Java projX.intValue(): the coordinates of an integral projection of a
            // board point fit an int.
            return std::make_unique<IntPoint>(static_cast<int64_t>(proj_x), static_cast<int64_t>(proj_y));
        }
    }
    // Java parity: a zero denominator (degenerate line) also ends here.
    return std::make_unique<RationalPoint>(proj_x, proj_y, denominator);
}

int IntPoint::compare_x(const Point& p_other) const
{
    const IntPoint* other_int = dynamic_cast<const IntPoint*>(&p_other);
    if (other_int)
        return compare_x(*other_int);
    const RationalPoint* other_rat = dynamic_cast<const RationalPoint*>(&p_other);
    if (other_rat)
        return -other_rat->compare_x(*this);
    // C++ only: a FloatPoint (Java FloatPoint is no Point).
    const double other_x = p_other.to_float().x;
    if (static_cast<double>(x) > other_x) return 1;
    if (static_cast<double>(x) < other_x) return -1;
    return 0;
}

int IntPoint::compare_y(const Point& p_other) const
{
    const IntPoint* other_int = dynamic_cast<const IntPoint*>(&p_other);
    if (other_int)
        return compare_y(*other_int);
    const RationalPoint* other_rat = dynamic_cast<const RationalPoint*>(&p_other);
    if (other_rat)
        return -other_rat->compare_y(*this);
    // C++ only: a FloatPoint (Java FloatPoint is no Point).
    const double other_y = p_other.to_float().y;
    if (static_cast<double>(y) > other_y) return 1;
    if (static_cast<double>(y) < other_y) return -1;
    return 0;
}

int IntPoint::compare_x(const IntPoint& p_other) const
{
    if (x > p_other.x) return 1;
    if (x < p_other.x) return -1;
    return 0;
}

int IntPoint::compare_y(const IntPoint& p_other) const
{
    if (y > p_other.y) return 1;
    if (y < p_other.y) return -1;
    return 0;
}

int IntPoint::compare_x_y(const IntPoint& p_other) const
{
    const int result_x = compare_x(p_other);
    if (result_x != 0)
    {
        return result_x;
    }
    return compare_y(p_other);
}

double IntPoint::signed_area(const IntPoint& p_1, const IntPoint& p_2) const
{
    IntVector d21(p_2.x - p_1.x, p_2.y - p_1.y);
    IntVector d01(x - p_1.x, y - p_1.y);
    return static_cast<double>(d21.determinant(d01));
}

// ============== FloatPoint Implementation ==============

FloatPoint::FloatPoint(double p_x, double p_y)
    : x(p_x), y(p_y)
{
}

IntBox FloatPoint::surrounding_box() const
{
    return IntBox(static_cast<int64_t>(std::floor(x)), static_cast<int64_t>(std::floor(y)),
                  static_cast<int64_t>(std::ceil(x)), static_cast<int64_t>(std::ceil(y)));
}

IntOctagon FloatPoint::surrounding_octagon() const
{
    return surrounding_box().bounding_octagon();
}

bool FloatPoint::is_contained_in(const IntBox& p_box) const
{
    return x >= p_box.ll.x && y >= p_box.ll.y && x <= p_box.ur.x && y <= p_box.ur.y;
}

std::unique_ptr<Point> FloatPoint::translate_by(const Vector& p_vector) const
{
    const IntVector* v = dynamic_cast<const IntVector*>(&p_vector);
    if (v)
    {
        return std::make_unique<FloatPoint>(x + static_cast<double>(v->x), y + static_cast<double>(v->y));
    }
    const RationalVector* rv = dynamic_cast<const RationalVector*>(&p_vector);
    if (rv)
    {
        FloatPoint vf = rv->to_float();
        return std::make_unique<FloatPoint>(x + vf.x, y + vf.y);
    }
    throw std::runtime_error("FloatPoint::translate_by: not implemented for this vector type");
}

std::unique_ptr<Vector> FloatPoint::difference_by(const Point& p_other) const
{
    const FloatPoint* other_fp = dynamic_cast<const FloatPoint*>(&p_other);
    if (other_fp)
    {
        return std::make_unique<IntVector>(
            static_cast<int64_t>(other_fp->x - x),
            static_cast<int64_t>(other_fp->y - y));
    }
    FloatPoint other = p_other.to_float();
    return std::make_unique<IntVector>(
        static_cast<int64_t>(other.x - x),
        static_cast<int64_t>(other.y - y));
}

Side FloatPoint::side_of(const Line& p_line) const
{
    double v1x = x - p_line.a.x;
    double v1y = y - p_line.a.y;
    double v2x = static_cast<double>(p_line.b.x - p_line.a.x);
    double v2y = static_cast<double>(p_line.b.y - p_line.a.y);
    double det = v1x * v2y - v1y * v2x;
    // The point form, like IntPoint/RationalPoint::side_of(Line) and Java
    // Point.sideOf(Line) (Java FloatPoint.sideOf(a, b)): the side of this point
    // relative to the line. It once returned the line form's sign.
    if (det < 0) return Side::ON_THE_LEFT;
    if (det > 0) return Side::ON_THE_RIGHT;
    return Side::COLLINEAR;
}

std::unique_ptr<Point> FloatPoint::perpendicular_projection(const Line& p_line) const
{
    IntVector v = p_line.direction();
    double vx = static_cast<double>(v.x);
    double vy = static_cast<double>(v.y);
    double denominator = vx * vx + vy * vy;
    
    if (denominator < 1e-10)
        return std::make_unique<FloatPoint>(p_line.a.x, p_line.a.y);
    
    double det = p_line.a.x * p_line.b.y - p_line.a.y * p_line.b.x;
    double proj_x = (vx * vx * x + vx * vy * y + det * vy) / denominator;
    double proj_y = (vx * vy * x + vy * vy * y - det * vx) / denominator;
    
    return std::make_unique<FloatPoint>(proj_x, proj_y);
}

int FloatPoint::compare_x(const Point& p_other) const
{
    const FloatPoint* other_fp = dynamic_cast<const FloatPoint*>(&p_other);
    if (other_fp)
    {
        if (x > other_fp->x) return 1;
        if (x < other_fp->x) return -1;
        return 0;
    }
    double other_x = p_other.to_float().x;
    if (x > other_x) return 1;
    if (x < other_x) return -1;
    return 0;
}

int FloatPoint::compare_y(const Point& p_other) const
{
    const FloatPoint* other_fp = dynamic_cast<const FloatPoint*>(&p_other);
    if (other_fp)
    {
        if (y > other_fp->y) return 1;
        if (y < other_fp->y) return -1;
        return 0;
    }
    double other_y = p_other.to_float().y;
    if (y > other_y) return 1;
    if (y < other_y) return -1;
    return 0;
}

std::string FloatPoint::to_string() const
{
    return "(" + datastructures::java_number_format(x, 0, 4) + " , " + datastructures::java_number_format(y, 0, 4)
           + ")";
}

std::string FloatPoint::to_string(int p_fraction_digits, int p_padding) const
{
    // Java String.format("%" + padding + "s", ...): right-aligned in p_padding characters.
    const auto pad = [p_padding](std::string p_text) {
        if (static_cast<int>(p_text.size()) < p_padding)
        {
            p_text.insert(0, static_cast<std::size_t>(p_padding) - p_text.size(), ' ');
        }
        return p_text;
    };
    return "X " + pad(datastructures::java_number_format(x, p_fraction_digits, p_fraction_digits)) + "   Y "
           + pad(datastructures::java_number_format(-y, p_fraction_digits, p_fraction_digits));
}

double FloatPoint::distance_square(const FloatPoint& p_other) const
{
    double dx = p_other.x - x;
    double dy = p_other.y - y;
    return dx * dx + dy * dy;
}

double FloatPoint::distance(const FloatPoint& p_other) const
{
    return std::sqrt(distance_square(p_other));
}

double FloatPoint::weighted_distance(const FloatPoint& p_other, double p_horizontal_weight,
                                     double p_vertical_weight) const
{
    double delta_x = (x - p_other.x) * p_horizontal_weight;
    double delta_y = (y - p_other.y) * p_vertical_weight;
    return std::sqrt(delta_x * delta_x + delta_y * delta_y);
}

FloatPoint FloatPoint::middle_point(const FloatPoint& p_other) const
{
    return FloatPoint((x + p_other.x) / 2.0, (y + p_other.y) / 2.0);
}

FloatPoint FloatPoint::rotate(double p_angle, const FloatPoint& p_pole) const
{
    if (p_angle == 0)
    {
        return *this;
    }
    double dx = x - p_pole.x;
    double dy = y - p_pole.y;
    double sin_angle = std::sin(p_angle);
    double cos_angle = std::cos(p_angle);
    double new_dx = dx * cos_angle - dy * sin_angle;
    double new_dy = dx * sin_angle + dy * cos_angle;
    return FloatPoint(p_pole.x + new_dx, p_pole.y + new_dy);
}

FloatPoint FloatPoint::change_length(const FloatPoint& p_to_point, double p_new_length) const
{
    double dx = p_to_point.x - x;
    double dy = p_to_point.y - y;
    if (dx == 0 && dy == 0)
    {
        return p_to_point;
    }
    double length = std::sqrt(dx * dx + dy * dy);
    double new_x = x + (dx * p_new_length) / length;
    double new_y = y + (dy * p_new_length) / length;
    return FloatPoint(new_x, new_y);
}

FloatPoint FloatPoint::change_size(double p_new_size) const
{
    if (x == 0 && y == 0)
    {
        // the size of the zero point cannot be changed
        return *this;
    }
    double length = std::sqrt(x * x + y * y);
    double new_x = (x * p_new_size) / length;
    double new_y = (y * p_new_size) / length;
    return FloatPoint(new_x, new_y);
}

FloatPoint FloatPoint::projection_approx(const Line& p_line) const
{
    return perpendicular_projection(p_line)->to_float();
}

IntPoint FloatPoint::round() const
{
    // Java Math.round(x) == floor(x + 0.5) (rounds halves towards +infinity)
    return IntPoint(static_cast<int64_t>(std::floor(x + 0.5)),
                    static_cast<int64_t>(std::floor(y + 0.5)));
}

double FloatPoint::scalar_product(const FloatPoint& p_from, const FloatPoint& p_to) const
{
    double dx1 = p_from.x - x;
    double dy1 = p_from.y - y;
    double dx2 = p_to.x - x;
    double dy2 = p_to.y - y;
    return dx1 * dx2 + dy1 * dy2;
}

bool FloatPoint::is_contained_in_box(const FloatPoint& p_a, const FloatPoint& p_b, double p_tolerance) const
{
    double min_x = std::min(p_a.x, p_b.x) - p_tolerance;
    double max_x = std::max(p_a.x, p_b.x) + p_tolerance;
    double min_y = std::min(p_a.y, p_b.y) - p_tolerance;
    double max_y = std::max(p_a.y, p_b.y) + p_tolerance;
    return x >= min_x && x <= max_x && y >= min_y && y <= max_y;
}

Side FloatPoint::side_of(const FloatPoint& p_1, const FloatPoint& p_2) const
{
    double d21_x = p_2.x - p_1.x;
    double d21_y = p_2.y - p_1.y;
    double d01_x = x - p_1.x;
    double d01_y = y - p_1.y;
    double determinant = d21_x * d01_y - d21_y * d01_x;
    if (determinant > 0)
    {
        return Side::ON_THE_LEFT;
    }
    if (determinant < 0)
    {
        return Side::ON_THE_RIGHT;
    }
    return Side::COLLINEAR;
}

FloatPoint FloatPoint::turn_90_degree(int p_factor, const FloatPoint& p_from_point) const
{
    double dx = x - p_from_point.x;
    double dy = y - p_from_point.y;
    double new_x = p_from_point.x - p_factor * dy;
    double new_y = p_from_point.y + p_factor * dx;
    return FloatPoint(new_x, new_y);
}

std::vector<FloatPoint> FloatPoint::tangential_points(const FloatPoint& p_to_point, double p_distance) const
{
    // turn the situation 90 degree if the x difference is smaller
    // than the y difference for better numerical stability
    double dx = std::abs(x - p_to_point.x);
    double dy = std::abs(y - p_to_point.y);
    bool situation_turned = dy > dx;
    FloatPoint pole;
    FloatPoint circle_center;

    if (situation_turned)
    {
        // turn the situation by 90 degree
        pole = FloatPoint(-y, x);
        circle_center = FloatPoint(-p_to_point.y, p_to_point.x);
    }
    else
    {
        pole = *this;
        circle_center = p_to_point;
    }

    dx = pole.x - circle_center.x;
    dy = pole.y - circle_center.y;
    double dx_square = dx * dx;
    double dy_square = dy * dy;
    double dist_square = dx_square + dy_square;
    double radius_square = p_distance * p_distance;
    double discriminant = radius_square * dy_square - (radius_square - dx_square) * dist_square;

    if (discriminant <= 0)
    {
        // pole is inside the circle.
        return {};
    }
    double square_root = std::sqrt(discriminant);

    std::vector<FloatPoint> result(2);

    double a1 = radius_square * dy;
    double dy1 = (a1 + p_distance * square_root) / dist_square;
    double dy2 = (a1 - p_distance * square_root) / dist_square;

    double first_point_y = dy1 + circle_center.y;
    double first_point_x = (radius_square - dy * dy1) / dx + circle_center.x;
    double second_point_y = dy2 + circle_center.y;
    double second_point_x = (radius_square - dy * dy2) / dx + circle_center.x;

    if (situation_turned)
    {
        // turn the result by 270 degree
        result[0] = FloatPoint(first_point_y, -first_point_x);
        result[1] = FloatPoint(second_point_y, -second_point_x);
    }
    else
    {
        result[0] = FloatPoint(first_point_x, first_point_y);
        result[1] = FloatPoint(second_point_x, second_point_y);
    }
    return result;
}

std::optional<FloatPoint> FloatPoint::left_tangential_point(const FloatPoint& p_to_point, double p_distance) const
{
    std::vector<FloatPoint> tangent_points = tangential_points(p_to_point, p_distance);
    if (tangent_points.size() < 2)
    {
        return std::nullopt;
    }
    if (p_to_point.side_of(*this, tangent_points[0]) == Side::ON_THE_RIGHT)
    {
        return tangent_points[0];
    }
    return tangent_points[1];
}

std::optional<FloatPoint> FloatPoint::right_tangential_point(const FloatPoint& p_to_point, double p_distance) const
{
    std::vector<FloatPoint> tangent_points = tangential_points(p_to_point, p_distance);
    if (tangent_points.size() < 2)
    {
        return std::nullopt;
    }
    if (p_to_point.side_of(*this, tangent_points[0]) == Side::ON_THE_LEFT)
    {
        return tangent_points[0];
    }
    return tangent_points[1];
}

IntDirection IntPoint::perpendicular_direction(const Line& p_line) const
{
    Side side = p_line.side_of(*this);
    if (side == Side::COLLINEAR)
    {
        return IntDirection::NULL_DIR;
    }
    // Java IntPoint.perpendicular_direction uses IntPoint.side_of(Line), which is
    // the negate of Line.side_of(p_point). Hence the factor must be flipped here.
    int factor = (side == Side::ON_THE_LEFT) ? 2 : 6;
    IntVector d = p_line.direction();
    int64_t g = std::gcd(std::llabs(d.x), std::llabs(d.y));
    if (g == 0)
    {
        return IntDirection::NULL_DIR;
    }
    // Java Line.direction() normalizes by gcd; mirror that for exact parity.
    IntDirection line_dir(d.x / g, d.y / g);
    return line_dir.turn_45_degree_int(factor);
}

} // namespace planar
} // namespace geometry
} // namespace freerouting