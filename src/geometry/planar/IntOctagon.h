#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "geometry/planar/Point.h"
#include "geometry/planar/RegularTileShape.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/FortyfiveDegreeDirection.h"
#include "geometry/planar/Limits.h"
#include "geometry/planar/TileShape.h"

namespace freerouting {
namespace geometry {
namespace planar {

class Simplex;

class IntOctagon final : public RegularTileShape
{
public:
    static constexpr TileKind KIND = TileKind::INT_OCTAGON;

    // Java parity: leftX, bottomY, rightX, topY, upperLeftDiagonalX,
    // lowerRightDiagonalX, lowerLeftDiagonalX, upperRightDiagonalX
    int64_t left;
    int64_t bottom;
    int64_t right;
    int64_t top;
    int64_t left_top;       // ulx  (upper-left diagonal x-intercept)
    int64_t right_bottom;   // lrx  (lower-right diagonal x-intercept)
    int64_t left_bottom;    // llx  (lower-left diagonal x-intercept)
    int64_t right_top;      // urx  (upper-right diagonal x-intercept)

    IntOctagon(int64_t p_left, int64_t p_bottom, int64_t p_right, int64_t p_top,
               int64_t p_left_top, int64_t p_right_bottom,
               int64_t p_left_bottom, int64_t p_right_top);
    IntOctagon();

    // ---- TileShape pure virtuals -------------------------------------------

    bool is_empty() const override;
    bool is_bounded() const override;
    int dimension() const override;
    int border_line_count() const override { return 8; }
    bool corner_is_bounded(int /*p_no*/) const override { return true; }
    IntPoint corner(int p_no) const override;
    FloatPoint corner_approx(int p_no) const override;
    std::vector<FloatPoint> corner_approx_arr() const override;
    Line border_line(int p_no) const override;
    int border_line_index(const Line& p_line) const override;
    bool is_IntBox() const override;
    bool is_IntOctagon() const override { return true; }
    IntBox bounding_box() const override;
    Simplex to_Simplex() const override;
    bool contains(const IntPoint& p_point) const override;
    FloatPoint centre_of_gravity() const override;
    double circumference() const override;
    std::unique_ptr<TileShape> simplify() const override;
    std::unique_ptr<TileShape> clone() const override;

    /**
     * Java IntOctagon.splitToConvex (RegularTileShape): this octagon is its own
     * (and only) convex piece, keeping the IntOctagon dynamic type.
     */
    std::vector<std::unique_ptr<TileShape>> split_to_convex() const override;

    // ---- TileShape derived queries -----------------------------------------

    using TileShape::contains;

    bool is_normalized() const;
    int64_t corner_x(int p_no) const;
    int64_t corner_y(int p_no) const;
    double area() const override;
    double max_width() const;
    double min_width() const;

    IntOctagon bounding_octagon() const { return *this; }

    bool contains(const FloatPoint& p_point) const override;
    bool is_contained_in(const IntBox& p_box) const override;
    bool is_contained_in(const IntOctagon& p_other) const override;
    // Inline (below): the search trees call it some 10^8 times per board (T610b, T809).
    bool intersects(const IntOctagon& p_other) const;
    bool intersects(const IntBox& p_other) const;
    bool overlaps(const IntOctagon& p_other) const;

    IntOctagon intersection(const IntOctagon& p_other) const;
    IntOctagon intersection(const IntBox& p_other) const;
    IntOctagon union_with(const IntOctagon& p_other) const;
    IntOctagon union_with(const IntBox& p_other) const;

    IntOctagon bounding_tile() const { return *this; }
    std::vector<IntOctagon> cutout_from(const IntOctagon& p_d) const;
    std::vector<IntOctagon> cutout_from(const IntBox& p_d) const;
    std::vector<Simplex> cutout_from(const Simplex& p_simplex) const;

    IntOctagon translate_by(const IntVector& p_rel) const;
    IntOctagon offset(double p_distance) const;
    IntOctagon enlarge(double p_offset) const { return offset(p_offset); }

    int64_t left_x_value(int64_t p_y) const;
    int64_t right_x_value(int64_t p_y) const;
    int64_t lower_y_value(int64_t p_x) const;
    int64_t upper_y_value(int64_t p_x) const;

    Side compare(const IntOctagon& p_other, int p_edge_no) const override;
    Side compare(const IntBox& p_other, int p_edge_no) const override;
    Side side_of_border_line(int p_x, int p_y, int p_border_line_no) const;

    // ---- RegularTileShape polymorphic ops -----------------------------------

    Side compare(const RegularTileShape& p_other, int p_edge_no) const override;
    std::unique_ptr<RegularTileShape> union_with(const RegularTileShape& p_other) const override;
    bool contains(const RegularTileShape& p_other) const override;
    bool intersects(const RegularTileShape& p_other) const override;

    IntOctagon bounding_shape(const ShapeBoundingDirections& p_dirs) const override;

    IntPoint border_point(const IntPoint& p_point, FortyfiveDegreeDirection p_dir) const;

    /**
     * Calculates the sorted p_max_result_points nearest points on the border of
     * this octagon in the 45-degree directions. p_point is assumed to be
     * located in the interior of this octagon. p_max_result_points is capped
     * at 8. Port of IntOctagon.nearest_border_projections(IntPoint, int).
     */
    std::vector<IntPoint> nearest_border_projections(const IntPoint& p_point, int p_max_result_points) const;

    bool operator==(const IntOctagon& other) const;
    std::string to_string() const;

    IntOctagon normalize() const;
    IntOctagon intersection_with_simplify(const IntOctagon& p_other) const;

    static const IntOctagon EMPTY;
};


/**
 * Java IntOctagon.isEmpty(): only IntOctagon::EMPTY is empty. The member is_empty() also treats every
 * degenerate (1-dimensional or point) octagon as empty (01_MEMORY gotcha 15); use this function where
 * Java code calls isEmpty() on an octagon.
 */
bool java_is_empty(const IntOctagon& p_oct);

/** Java TileShape.isEmpty() for any tile shape: java_is_empty() for an octagon, else is_empty(). */
bool java_is_empty(const TileShape& p_shape);

/** Java IntOctagon.dimension(): -1 for EMPTY, 0 for a point, 1 for a segment, else 2 (gotcha 15). */
int java_dimension(const IntOctagon& p_oct);

inline bool IntOctagon::intersects(const IntOctagon& p_other) const
{
    if (std::max(p_other.left, left) > std::min(p_other.right, right)) return false;
    if (std::max(p_other.bottom, bottom) > std::min(p_other.top, top)) return false;
    if (std::max(p_other.left_bottom, left_bottom) > std::min(p_other.right_top, right_top)) return false;
    return std::max(p_other.left_top, left_top) <= std::min(p_other.right_bottom, right_bottom);
}

/**
 * p_shape.intersects(p_octagon) without a virtual call when p_shape is an octagon (the bounding
 * shapes of a 45 degree search tree). C++ only.
 */
inline bool tile_intersects(const RegularTileShape& p_shape, const IntOctagon& p_octagon)
{
    if (const IntOctagon* shape_octagon = tile_cast<IntOctagon>(&p_shape))
    {
        return shape_octagon->intersects(p_octagon);
    }
    return p_shape.intersects(p_octagon);
}

} // namespace planar
} // namespace geometry
} // namespace freerouting