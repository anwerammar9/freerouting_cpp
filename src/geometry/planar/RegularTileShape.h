#pragma once

#include <memory>
#include <vector>

#include "geometry/planar/TileShape.h"

namespace freerouting {
namespace geometry {
namespace planar {

class IntBox;
class IntOctagon;

/**
 * Abstract base class for TileShapes whose border lines may have only
 * directions out of a fixed set of regular directions (orthogonal or
 * multiple-of-45-degree), as for example axis parallel box shapes.
 *
 * Port of the Java RegularTileShape (geometry/planar/RegularTileShape.java).
 * In this C++ port IntBox and IntOctagon inherit from this class, mirroring
 * the Java hierarchy. The polymorphic compare/union ops accept the base type
 * and dispatch on the runtime type of the operand.
 */
class RegularTileShape : public TileShape
{
public:
    ~RegularTileShape() override = default;

protected:
    RegularTileShape() = default;
    explicit RegularTileShape(TileKind p_kind) : TileShape(p_kind) {}
    RegularTileShape(const RegularTileShape&) = default;
    RegularTileShape& operator=(const RegularTileShape&) = default;

public:

    /**
     * Java RegularTileShape overrides TileShape.splitToConvex() and returns
     * this shape itself as the single convex piece (both IntBox and IntOctagon
     * are convex). Port of Java RegularTileShape.splitToConvex().
     */
    std::vector<std::unique_ptr<TileShape>> split_to_convex() const override;

    // Keep the base contains() overloads visible next to the overloads below.
    using TileShape::contains;

    /**
     * Compares the edgelines of index p_edge_no of this regular TileShape and
     * p_other. Returns Side.ON_THE_LEFT, if the edgeline of this shape is to
     * the left of the edgeline of p_other; Side.COLLINEAR, if the edgelines
     * are equal, and Side.ON_THE_RIGHT, if this edgeline is to the right of
     * the edgeline of p_other.
     */
    virtual Side compare(const RegularTileShape& p_other, int p_edge_no) const = 0;

    /**
     * Calculates the smallest RegularTileShape containing this shape and
     * p_other. The runtime type of the result (IntBox or IntOctagon) depends
     * on the runtime type of the argument.
     */
    virtual std::unique_ptr<RegularTileShape> union_with(const RegularTileShape& p_other) const = 0;

    /**
     * Returns true, if p_other is completely contained in this shape.
     */
    virtual bool contains(const RegularTileShape& p_other) const = 0;

    /**
     * Returns true, if this shape and p_other have a non-empty intersection.
     */
    virtual bool intersects(const RegularTileShape& p_other) const = 0;

    // ---- auxiliary operations on the concrete operand types -----------------

    virtual Side compare(const IntBox& p_other, int p_edge_no) const = 0;
    virtual Side compare(const IntOctagon& p_other, int p_edge_no) const = 0;
    virtual bool is_contained_in(const IntBox& p_other) const = 0;
    virtual bool is_contained_in(const IntOctagon& p_other) const = 0;
};

/**
 * Java RegularTileShape.splitToConvex() (IntBox and IntOctagon are regular and
 * convex, so the shape itself is its only convex piece). Defined in
 * RegularTileShape.cpp; IntBox/IntOctagon override it to keep their dynamic
 * type (the type Java dispatches on in cutout/dimension, see T611f).
 */
inline std::vector<std::unique_ptr<TileShape>> RegularTileShape::split_to_convex() const
{
    std::vector<std::unique_ptr<TileShape>> result;
    result.emplace_back(clone());
    return result;
}

} // namespace planar
} // namespace geometry
} // namespace freerouting