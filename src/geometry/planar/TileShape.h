#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "geometry/planar/Point.h"
#include "geometry/planar/Vector.h"

namespace freerouting {
namespace geometry {
namespace planar {

class Direction;
class IntBox;
class IntOctagon;
class Simplex;
class FloatLine;
class ShapeBoundingDirections;

/**
 * Abstract base class for all convex tile shapes (Simplex, IntOctagon, IntBox).
 * A TileShape is a convex polygon defined as the intersection of half-planes,
 * each half-plane being the positive side of a directed border line.
 *
 * Port of the Java TileShape contract. The polymorphic operations
 * (intersection, cutout, cutout_from, offset, ...) are deferred in this C++
 * port because the concrete classes disagree on return types; they are
 * implemented per-class on the concrete types.
 */
/**
 * The concrete tile shape classes, for tile_cast (C++ only). Java dispatches on the operand type
 * with instanceof or double dispatch; dynamic_cast in the innermost search tree and geometry
 * loops cost about 30 % of the routing time, a virtual kind and a static_cast do the same.
 */
enum class TileKind : unsigned char
{
    OTHER,
    SIMPLEX,
    INT_BOX,
    INT_OCTAGON
};

class TileShape
{
public:
    virtual ~TileShape() = default;

    /**
     * The concrete class of this shape: Simplex, IntBox and IntOctagon are final. A field set by
     * the constructor, not a virtual, so that tile_cast costs a load and a compare.
     */
    TileKind tile_kind() const { return kind_; }

    // ---- geometric queries -------------------------------------------------

    virtual bool is_empty() const = 0;
    virtual bool is_bounded() const = 0;
    virtual int dimension() const = 0;
    virtual int border_line_count() const = 0;
    virtual bool corner_is_bounded(int p_no) const = 0;
    virtual IntPoint corner(int p_no) const = 0;
    /**
     * Java corner(no): exact, i.e. a RationalPoint where the border lines of a Simplex intersect in a non-integral
     * point. corner() rounds there (01_MEMORY gotcha 41).
     */
    std::unique_ptr<Point> corner_exact(int p_no) const;
    virtual FloatPoint corner_approx(int p_no) const = 0;
    virtual std::vector<FloatPoint> corner_approx_arr() const = 0;
    virtual Line border_line(int p_no) const = 0;
    virtual int border_line_index(const Line& p_line) const = 0;
    virtual bool is_IntBox() const = 0;
    virtual bool is_IntOctagon() const = 0;
    virtual IntBox bounding_box() const = 0;
    virtual Simplex to_Simplex() const = 0;
    virtual bool contains(const IntPoint& p_point) const = 0;
    virtual FloatPoint centre_of_gravity() const = 0;
    virtual double circumference() const = 0;

    /**
     * Calculates for this shape a surrounding regular tile shape with the
     * fixed directions of p_dirs. Implemented on the concrete tile types via
     * ShapeBoundingDirections::bounds. C++ returns IntOctagon for both the 4-
     * and 8-direction cases (an IntBox is representable as an octagon).
     */
    virtual IntOctagon bounding_shape(const ShapeBoundingDirections& p_dirs) const = 0;

    /**
     * Converts the physical instance of this shape to a simpler physical
     * instance, if possible (for example a Simplex to an IntOctagon).
     */
    virtual std::unique_ptr<TileShape> simplify() const = 0;
    virtual std::unique_ptr<TileShape> clone() const = 0;

    // ---- default methods (implemented on top of the pure virtuals) ---------

    bool is_outside(const IntPoint& p_point) const;
    bool contains_inside(const IntPoint& p_point) const;
    /** Java isOutside(Point) / containsInside(Point): exact for a RationalPoint too. */
    bool is_outside(const Point& p_point) const;
    bool contains_inside(const Point& p_point) const;
    // Virtual like Java TileShape.contains(FloatPoint): IntOctagon overrides it with a
    // border-inclusive test, while the generic version excludes points on a border line.
    virtual bool contains(const FloatPoint& p_point) const;
    bool contains(const FloatPoint& p_point, double p_tolerance) const;
    /**
     * Java TileShape.contains(TileShape): every corner of p_other is not outside this shape (border
     * included). A Simplex corner is the border line intersection (Line::intersection: an IntPoint
     * or a RationalPoint), not the rounded Simplex::corner.
     */
    bool contains(const TileShape& p_other) const;

    /** Returns true, if the approximated corners of p_other are all contained in this shape. */
    bool contains_approx(const TileShape& p_other) const;
    Side side_of_border(const FloatPoint& p_point, double p_tolerance) const;
    int contains_on_border_line_no(const IntPoint& p_point) const;
    /** Java containsOnBorderLineNo(Point): exact for a RationalPoint too. */
    int contains_on_border_line_no(const Point& p_point) const;

    /**
     * If p_point is equal to a corner of this shape, the number of that corner
     * is returned; -1 otherwise. Port of Java PolylineShape.equalsCorner().
     */
    int equals_corner(const Point& p_point) const;

    /** Returns the previous border line or corner number of this shape. */
    int prev_no(int p_no) const;

    /** Returns the next border line or corner number of this shape. */
    int next_no(int p_no) const;

    /**
     * Calculates, if this shape and p_other have a common border piece and
     * returns the indices in this shape and p_other of the touching edge
     * lines. Otherwise an empty vector is returned. Used if the intersection
     * shape is 1-dimensional. Port of Java TileShape.touchingSides().
     */
    std::vector<int> touching_sides(const TileShape& p_other) const;

    /**
     * Returns the number of the border line hit by the ray from p_from_point
     * along p_direction, or -1 if p_from_point is outside this shape.
     * Mirrors Java TileShape.intersecting_border_line_no().
     */
    int intersecting_border_line_no(const Point& p_from_point,
                                     const Direction& p_direction) const;
    bool contains_on_border(const IntPoint& p_point) const;
    // virtual like Java: IntOctagon and IntBox override it with a closed formula (same value: the
    // corner products are exact in double for board coordinates).
    virtual double area() const;
    double distance(const FloatPoint& p_point) const;
    double border_distance(const FloatPoint& p_point) const;
    double smallest_radius() const;
    /** Java nearestPoint(Point): exact (a RationalPoint for a non-integral projection), null if no border. */
    std::unique_ptr<Point> nearest_point(const IntPoint& p_from_point) const;
    std::optional<FloatPoint> nearest_point_approx(const FloatPoint& p_from_point) const;
    /** Java nearestBorderPoint(Point): exact (a RationalPoint for a non-integral projection), null if no border. */
    std::unique_ptr<Point> nearest_border_point(const Point& p_from_point) const;
    std::optional<FloatPoint> nearest_border_point_approx(const FloatPoint& p_from_point) const;
    std::vector<FloatPoint> nearest_border_points_approx(const FloatPoint& p_from_point, int p_count) const;

    /**
     * Port of Java TileShape.nearestRelativeOutsideLocations: approximations of the p_count
     * shortest translations (relative coordinates) that move p_shape outside this shape across one
     * of its border lines, shortest first. Empty if the shapes do not intersect.
     */
    std::vector<FloatPoint> nearest_relative_outside_locations(const TileShape& p_shape, int p_count) const;
    int index_of_nearest_corner(const IntPoint& p_from_point) const;

    /**
     * Returns the index of the corner of this shape, so that all other points
     * of the shape are to the right of the line from p_from_point to this
     * corner. Port of Java PolylineShape.indexOfLeftMostCorner().
     */
    int index_of_left_most_corner(const FloatPoint& p_from_point) const;

    /**
     * Returns the index of the corner of this shape, so that all other points
     * of the shape are to the left of the line from p_from_point to this
     * corner. Port of Java PolylineShape.indexOfRightMostCorner().
     */
    int index_of_right_most_corner(const FloatPoint& p_from_point) const;

    std::optional<FloatLine> diagonal_corner_segment() const;

    /**
     * Returns a FloatLine result, so that result.a() is an approximation of
     * the left most corner of this shape when viewed from p_from_point, and
     * result.b() an approximation of the right most corner. Returns nothing
     * for an empty shape. Port of Java
     * PolylineShape.polarLineSegment().
     */
    std::optional<FloatLine> polar_line_segment(const FloatPoint& p_from_point) const;

    double length() const;
    Side side_of(const Line& p_line) const;
    double distance_to_the_left(const Line& p_line) const;

    /**
     * Java TileShape.splitToConvex() is a default implementation living on the
     * TileShape base class: it returns this shape as the only convex piece, but
     * the concrete Java types override it (RegularTileShape via IntBox/IntOctagon
     * and Simplex). Dispatching to the concrete override here is behaviour, not
     * an optimization: Java PolylineArea.splitToConvex() splits its border shape
     * into convex pieces *before* cutting the holes out, so a non-convex border
     * polygon yields several page pieces where this base method yields one.
     * Port of Java TileShape.splitToConvex().
     */
    virtual std::vector<std::unique_ptr<TileShape>> split_to_convex() const;

    /**
     * Checks, if p_line_segment has a common point with the interior of this
     * shape. Port of Java TileShape.isIntersectedInteriorBy(LineSegment).
     */
    bool is_intersected_interior_by(const class LineSegment& p_line_segment) const;

    /**
     * Checks if the line segment defined by p_start_point, p_end_point and
     * p_line has a common point with the interior of this shape. Port of Java
     * TileShape.isIntersectedInteriorBy(Point, Point, Line).
     */
    bool is_intersected_interior_by(const Point& p_start_point, const Point& p_end_point,
                                    const Line& p_line) const;

    /**
     * Returns entrance points of p_polyline into this shape.
     * Each entry is {line_no, edge_no} where line_no is the index in
     * p_polyline.arr and edge_no is the border line index of this shape.
     * Mirrors Java TileShape.entrance_points(Polyline).
     */
    std::vector<std::pair<int, int>> entrance_points(const class Polyline& p_polyline) const;

    /**
     * Polymorphic offset — enlarges this shape by p_dist and returns the
     * result as a heap-allocated TileShape. Dispatched to the concrete
     * IntBox / IntOctagon / Simplex implementations. Headless routing
     * needs this for ShapeTraceEntries shove calculations.
     */
    std::unique_ptr<TileShape> offset(double p_dist) const;

    /**
     * Polymorphic Java TileShape.enlarge: IntBox -> its bounding octagon
     * offset by p_offset (always an IntOctagon), IntOctagon -> offset,
     * Simplex -> Simplex.enlarge (offset clipped to the offset bounding octagon).
     */
    std::unique_ptr<TileShape> enlarge(double p_offset) const;

    /**
     * Divides this shape into sections of width and height at most about
     * p_max_section_width (the intersections with the sections of the bounding
     * box). Port of Java TileShape.divideIntoSections.
     */
    std::vector<std::unique_ptr<TileShape>> divide_into_sections(double p_max_section_width) const;

    /**
     * Shrinks this shape by p_offset. If the shrunk shape is empty, the result
     * is the intersection of this shape with the bounding box of its centre of
     * gravity, so that the shape does not vanish completely. Port of Java
     * TileShape.shrink().
     */
    std::unique_ptr<TileShape> shrink(double p_offset) const;

    /**
     * Cuts p_shape out of this shape and divides the result into convex
     * pieces. Port of the Java TileShape.cutout: the actual division is
     * delegated to the concrete cutout_from pair (this may be a Simplex,
     * IntOctagon or IntBox at runtime), so the returned pieces may be any
     * mix of the concrete tile types.
     */
    std::vector<std::unique_ptr<TileShape>> cutout(const TileShape& p_shape) const;

    /**
     * Turns this shape by p_factor times 90 degree around p_pole. Port of Java
     * TileShape.turn90Degree (IntBox keeps its own override, which returns a box).
     */
    std::unique_ptr<TileShape> turn_90_degree(int p_factor, const IntPoint& p_pole) const;

    /**
     * Rotates this shape approximately by p_angle (radians) around p_pole; the
     * rotated corners are rounded to integers. Port of Java TileShape.rotateApprox.
     */
    std::unique_ptr<TileShape> rotate_approx(double p_angle, const FloatPoint& p_pole) const;

    /** Mirrors this shape at the vertical line through p_pole. Port of Java TileShape.mirrorVertical. */
    std::unique_ptr<TileShape> mirror_vertical(const IntPoint& p_pole) const;

    /** Mirrors this shape at the horizontal line through p_pole. Port of Java TileShape.mirrorHorizontal. */
    std::unique_ptr<TileShape> mirror_horizontal(const IntPoint& p_pole) const;

    /** Translates this shape by p_vector, keeping the concrete type (Java translateBy overrides). */
    std::unique_ptr<TileShape> translate_by(const IntVector& p_vector) const;

    /**
     * Cuts out the parts of p_polyline in the interior of this shape and
     * returns the remaining pieces of the polyline. Pieces completely
     * contained in the border of this shape are not returned. Port of Java
     * TileShape.cutout(Polyline), which is the base of the spring-over
     * algorithm of TraceShover.
     */
    std::vector<class Polyline> cutout(const class Polyline& p_polyline) const;

    /**
     * Returns the smallest width of this convex shape. Dispatched to the
     * concrete IntBox / IntOctagon / Simplex implementations. Port of Java
     * TileShape.minWidth().
     */
    double min_width() const;

    /**
     * Returns the largest width of this convex shape. Dispatched to the
     * concrete IntBox / IntOctagon / Simplex implementations. Port of Java
     * TileShape.maxWidth().
     */
    double max_width() const;

    /**
     * Returns the smallest octagon with axis parallel and 45 degree border
     * lines containing this shape. Dispatched to the concrete IntOctagon /
     * Simplex implementations. Port of Java TileShape.boundingOctagon().
     */
    IntOctagon bounding_octagon() const;

    /**
     * Returns true, if p_box contains this shape. Dispatched to the concrete
     * IntBox / IntOctagon implementations; a Simplex is contained in the box
     * if all of its corners are. Port of Java TileShape.isContainedIn(IntBox),
     * which the shove algorithm uses to reject shapes outside the board.
     */
    bool is_contained_in(const IntBox& p_box) const;

    /**
     * Returns true, if this shape and p_other have a common point (touching
     * shapes count as intersecting). Port of Java Shape.intersects(Shape), which
     * TileShape inherits: the double dispatch reduces to the regular-shape test
     * for two IntBox/IntOctagon operands and to the Simplex test otherwise.
     */
    bool intersects(const TileShape& p_other) const;

    // ---- static factories ----------------------------------------------------

    /**
     * Creates a convex shape defined by the half-planes of p_line_arr and
     * simplifies the result to the simplest physical representation.
     */
    static std::unique_ptr<TileShape> get_instance(const std::vector<Line>& p_line_arr);

    /**
     * The port of Java TileShape.intersection(TileShape), with the result type of its double
     * dispatch, not simplified: IntBox x IntBox is an IntBox, any other IntBox/IntOctagon pair an
     * IntOctagon, and a pair with a Simplex a Simplex. The type matters wherever Java dispatches on
     * it again (cutout, contains) and for degenerate results (integer octagon corners).
     */
    static std::unique_ptr<TileShape> intersection_of(const TileShape& p_first, const TileShape& p_second);

    /**
     * Creates a TileShape from the corners of a convex IntPoint polygon.
     */
    static std::unique_ptr<TileShape> get_instance(const std::vector<IntPoint>& p_convex_polygon);

    /**
     * Creates a half-plane from a directed line.
     */
    static std::unique_ptr<TileShape> get_instance(const Line& p_line);

    /**
     * Creates a normalized IntOctagon from the input values.
     */
    static IntOctagon get_instance(int p_lx, int p_ly, int p_rx, int p_uy, int p_ulx, int p_lrx, int p_llx,
        int p_urx);

    /**
     * Creates a boxlike convex shape (IntOctagon).
     */
    static IntOctagon get_instance(int p_lower_left_x, int p_lower_left_y, int p_upper_right_x,
        int p_upper_right_y);

    /**
     * Creates the smallest IntBox containing p_point.
     */
    static IntBox get_instance(const IntPoint& p_point);

private:
    /** Dispatches p_shape.cutout_from(this) on the concrete types (Java double dispatch). */
    std::vector<std::unique_ptr<TileShape>> cutout_pieces(const TileShape& p_shape) const;

protected:
    TileShape() = default;
    explicit TileShape(TileKind p_kind) : kind_(p_kind) {}
    TileShape(const TileShape&) = default;
    TileShape& operator=(const TileShape&) = default;

private:
    TileKind kind_ = TileKind::OTHER;
};

/**
 * dynamic_cast<const T*>(p_shape) for the final tile shape classes T (Simplex, IntBox,
 * IntOctagon): nullptr unless p_shape is a T.
 */
template <class T>
inline const T* tile_cast(const TileShape* p_shape)
{
    return p_shape != nullptr && p_shape->tile_kind() == T::KIND ? static_cast<const T*>(p_shape) : nullptr;
}

template <class T>
inline T* tile_cast(TileShape* p_shape)
{
    return p_shape != nullptr && p_shape->tile_kind() == T::KIND ? static_cast<T*>(p_shape) : nullptr;
}

} // namespace planar
} // namespace geometry
} // namespace freerouting