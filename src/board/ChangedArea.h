#pragma once

#include <vector>
#include <memory>

#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/Point.h"

namespace freerouting::board {

/**
 * Used internally for marking changed areas on the board after shoving and optimizing items. Port of
 * Java ChangedArea: one octagon with double coordinates per layer, including the two diagonal
 * directions, so a straight horizontal or vertical trace marks a 1-dimensional (but not empty)
 * area.
 */
class ChangedArea
{
public:
    ChangedArea(int p_layer_count);

    /** Enlarges the octagon on p_layer, so that it contains p_point. Mirrors Java ChangedArea.join(FloatPoint, int). */
    void join(const geometry::planar::FloatPoint& p_point, int p_layer);
    void join(int64_t p_x, int64_t p_y, int p_layer);
    /** C++ convenience: joins the 4 corners of the box (p_left, p_bottom)..(p_right, p_top). */
    void join(int64_t p_right, int64_t p_top, int64_t p_left, int64_t p_bottom, int p_layer);

    /** True, if no layer has a marked area. */
    bool is_empty() const;
    void clear();

    int layer_count() const { return layer_count_; }

    /**
     * Returns the smallest IntOctagon containing the marking octagon on p_layer, or
     * IntOctagon::EMPTY if nothing was marked. Mirrors Java ChangedArea.getArea(int).
     */
    geometry::planar::IntOctagon get_area(int p_layer) const;

    /**
     * Returns the bounding box of all marked areas across all layers.
     * Mirrors Java ChangedArea.surroundingBox().
     */
    geometry::planar::IntBox surrounding_box() const;

    /**
     * Resets the marking octagon on layer p_layer to empty.
     * Mirrors Java ChangedArea.setEmpty(int) via MutableOctagon.setEmpty().
     */
    void set_empty(int p_layer);

private:
    /** Java ChangedArea.MutableOctagon. */
    struct MutableOctagon
    {
        double lx;
        double ly;
        double rx;
        double uy;
        double ulx;
        double lrx;
        double llx;
        double urx;

        void set_empty();
        geometry::planar::IntOctagon to_int() const;
    };

    int layer_count_;
    std::vector<MutableOctagon> arr_;
};

} // namespace freerouting::board
