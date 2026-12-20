#pragma once

#include <array>
#include <cstdint>
#include <cmath>
#include <compare>
#include <optional>
#include <string>
#include <memory>
#include <vector>

namespace freerouting {
namespace geometry {
namespace planar {

/**
 * The value of p_value as a Java int: Java hashes like getId() are computed in 32-bit int arithmetic,
 * which wraps around. Wrapping the exact 64-bit result once is equivalent, because + and * modulo
 * 2^32 commute with the wrap. The ids are compared as tie-breakers, so the wrapped value matters.
 */
inline int64_t to_java_int(int64_t p_value)
{
    return static_cast<int32_t>(static_cast<uint32_t>(static_cast<uint64_t>(p_value)));
}

/**
 * Java `(int) p_value` for a double: NaN becomes 0 and values outside the int range saturate to
 * Integer.MIN_VALUE / Integer.MAX_VALUE. A plain static_cast is undefined behaviour there (and gives
 * INT_MIN on x86 for +infinity).
 */
inline int java_double_to_int(double p_value)
{
    if (std::isnan(p_value))
    {
        return 0;
    }
    if (p_value >= 2147483647.0)
    {
        return 2147483647;
    }
    if (p_value <= -2147483648.0)
    {
        return -2147483647 - 1;
    }
    return static_cast<int>(p_value);
}

class IntBox;
class IntOctagon;
class Vector;
class FloatPoint;
class Line;
class IntDirection;

enum class Side
{
    ON_THE_LEFT,
    ON_THE_RIGHT,
    COLLINEAR,
    NO_SIDE
};

class Point
{
public:
    virtual ~Point() = default;

    virtual std::unique_ptr<Point> translate_by(const Vector& p_vector) const = 0;
    virtual std::unique_ptr<Vector> difference_by(const Point& p_other) const = 0;
    virtual FloatPoint to_float() const = 0;
    virtual bool is_infinite() const = 0;
    virtual IntBox surrounding_box() const = 0;
    virtual IntOctagon surrounding_octagon() const = 0;
    virtual bool is_contained_in(const IntBox& p_box) const = 0;
    virtual Side side_of(const Line& p_line) const = 0;
    virtual std::unique_ptr<Point> perpendicular_projection(const Line& p_line) const = 0;
    virtual int compare_x(const Point& p_other) const = 0;
    virtual int compare_y(const Point& p_other) const = 0;
    virtual std::string to_string() const = 0;
    virtual bool equals(const Point* p_other) const;

    static std::unique_ptr<Point> get_instance(int64_t p_x, int64_t p_y);
    static std::unique_ptr<Point> get_instance(int64_t p_x, int64_t p_y, int64_t p_z);
};

class IntPoint : public Point
{
public:
    int64_t x;
    int64_t y;

    IntPoint() : x(0), y(0) {}
    IntPoint(int64_t p_x, int64_t p_y) : x(p_x), y(p_y) {}
    IntPoint(const IntPoint& other) = default;
    IntPoint& operator=(const IntPoint&) = default;
    IntPoint& operator=(IntPoint&&) = default;

    bool operator==(const IntPoint& other) const { return x == other.x && y == other.y; }

    bool equals(const Point& other) const;
    bool equals(const Point* p_other) const override;

    bool is_infinite() const override { return false; }
    IntBox surrounding_box() const override;
    IntOctagon surrounding_octagon() const override;
    bool is_contained_in(const IntBox& p_box) const override;
    std::unique_ptr<Point> translate_by(const Vector& p_vector) const override;
    std::unique_ptr<Vector> difference_by(const Point& p_other) const override;
    Side side_of(const Line& p_line) const override;
    Side side_of(const IntPoint& p_1, const IntPoint& p_2) const;
    FloatPoint to_float() const override; // inline, below FloatPoint
    std::unique_ptr<Point> perpendicular_projection(const Line& p_line) const override;
    int compare_x(const Point& p_other) const override;
    int compare_y(const Point& p_other) const override;
    int compare_x(const IntPoint& p_other) const;
    int compare_y(const IntPoint& p_other) const;
    int compare_x_y(const IntPoint& p_other) const;
    std::string to_string() const override;

    int64_t determinant(const IntPoint& p_other) const;
    double distance_square(const IntPoint& p_to_point) const;
    double distance(const IntPoint& p_to_point) const;
    IntPoint turn_90_degree(int p_factor, const IntPoint& p_pole) const;
    IntPoint mirror_vertical(const IntPoint& p_pole) const;
    IntPoint mirror_horizontal(const IntPoint& p_pole) const;
    IntPoint orthogonal_projection(const IntPoint& p_other) const;
    IntPoint fortyfive_degree_projection(const IntPoint& p_other) const;
    IntPoint fortyfive_degree_corner(const IntPoint& p_to_point, bool p_left_turn) const;
    IntPoint ninety_degree_corner(const IntPoint& p_to_point, bool p_left_turn) const;
    double signed_area(const IntPoint& p_1, const IntPoint& p_2) const;

    IntPoint round() const { return *this; }
    IntDirection perpendicular_direction(const Line& p_line) const;

    /**
     * Returns a unique identification number for this point to allow
     * deterministic sorting. Port of Java IntPoint.getId().
     */
    int64_t get_id() const { return to_java_int(31 * x + y); }
};

class FloatPoint : public Point
{
public:
    double x;
    double y;

    FloatPoint() : x(0.0), y(0.0) {}
    FloatPoint(double p_x, double p_y);
    FloatPoint(const FloatPoint& other) = default;
    FloatPoint& operator=(const FloatPoint&) = default;
    FloatPoint& operator=(FloatPoint&&) = default;

    bool operator==(const FloatPoint& other) const { return x == other.x && y == other.y; }
    bool equals(const Point* p_other) const override;
    double size() const;

    bool is_infinite() const override { return false; }
    IntBox surrounding_box() const override;
    IntOctagon surrounding_octagon() const override;
    bool is_contained_in(const IntBox& p_box) const override;
    std::unique_ptr<Point> translate_by(const Vector& p_vector) const override;
    std::unique_ptr<Vector> difference_by(const Point& p_other) const override;
    Side side_of(const Line& p_line) const override;
    FloatPoint to_float() const override { return *this; }
    std::unique_ptr<Point> perpendicular_projection(const Line& p_line) const override;
    int compare_x(const Point& p_other) const override;
    int compare_y(const Point& p_other) const override;
    /** Java toString() = toString(Locale.ENGLISH): "(x , y)", NumberFormat with at most 4 fraction digits. */
    std::string to_string() const override;
    /**
     * Java toString(Locale, fractionDigits, padding): "X " + x + "   Y " + (-y), each with exactly
     * p_fraction_digits fraction digits and left-padded to p_padding characters.
     */
    std::string to_string(int p_fraction_digits, int p_padding) const;

    double distance_square(const FloatPoint& p_other) const;
    double distance(const FloatPoint& p_other) const;
    double weighted_distance(const FloatPoint& p_other, double p_horizontal_weight,
                             double p_vertical_weight) const;
    FloatPoint middle_point(const FloatPoint& p_other) const;
    FloatPoint change_size(double p_new_size) const;
    FloatPoint rotate(double p_angle, const FloatPoint& p_pole) const;
    FloatPoint change_length(const FloatPoint& p_to_point, double p_new_length) const;
    FloatPoint projection_approx(const Line& p_line) const;
    double scalar_product(const FloatPoint& p_from, const FloatPoint& p_to) const;
    bool is_contained_in_box(const FloatPoint& p_a, const FloatPoint& p_b, double p_tolerance) const;
    Side side_of(const FloatPoint& p_1, const FloatPoint& p_2) const;
    FloatPoint turn_90_degree(int p_factor) const;
    FloatPoint turn_90_degree(int p_factor, const FloatPoint& p_from_point) const;

    /**
     * Calculates the touching points of the tangents from this point to a
     * circle around p_to_point with radius p_distance. Solves the quadratic
     * equation which results by substituting x by the term in y from the
     * equation of the polar line of the circle and putting it into the circle
     * equation. Returns an empty vector, if this point is inside the circle.
     * Port of Java FloatPoint.tangentialPoints().
     */
    std::vector<FloatPoint> tangential_points(const FloatPoint& p_to_point, double p_distance) const;

    /**
     * Calculates the left tangential point of the line from this point to a
     * circle around p_to_point with radius p_distance. Returns nothing, if
     * this point is inside the circle. Port of Java
     * FloatPoint.leftTangentialPoint().
     */
    std::optional<FloatPoint> left_tangential_point(const FloatPoint& p_to_point, double p_distance) const;

    /**
     * Calculates the right tangential point of the line from this point to a
     * circle around p_to_point with radius p_distance. Returns nothing, if
     * this point is inside the circle. Port of Java
     * FloatPoint.rightTangentialPoint().
     */
    std::optional<FloatPoint> right_tangential_point(const FloatPoint& p_to_point, double p_distance) const;

    IntPoint round() const;
};

inline FloatPoint IntPoint::to_float() const
{
    return FloatPoint(static_cast<double>(x), static_cast<double>(y));
}

} // namespace planar
} // namespace geometry
} // namespace freerouting