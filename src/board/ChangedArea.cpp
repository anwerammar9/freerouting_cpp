#include "board/ChangedArea.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace freerouting::board {

void ChangedArea::MutableOctagon::set_empty()
{
    lx = INT_MAX;
    ly = INT_MAX;
    rx = INT_MIN;
    uy = INT_MIN;
    ulx = INT_MAX;
    lrx = INT_MIN;
    llx = INT_MAX;
    urx = INT_MIN;
}

geometry::planar::IntOctagon ChangedArea::MutableOctagon::to_int() const
{
    // Java MutableOctagon.toInt(): the smallest IntOctagon containing this octagon. A degenerate
    // (1-dimensional) octagon is not empty.
    if (rx < lx || uy < ly || lrx < ulx || urx < llx)
    {
        return geometry::planar::IntOctagon::EMPTY;
    }
    return geometry::planar::IntOctagon(static_cast<int>(std::floor(lx)), static_cast<int>(std::floor(ly)),
                                        static_cast<int>(std::ceil(rx)), static_cast<int>(std::ceil(uy)),
                                        static_cast<int>(std::floor(ulx)), static_cast<int>(std::ceil(lrx)),
                                        static_cast<int>(std::floor(llx)), static_cast<int>(std::ceil(urx)));
}

ChangedArea::ChangedArea(int p_layer_count)
    : layer_count_(p_layer_count)
    , arr_(static_cast<std::size_t>(std::max(p_layer_count, 0)))
{
    for (MutableOctagon& octagon : arr_)
    {
        octagon.set_empty();
    }
}

void ChangedArea::join(const geometry::planar::FloatPoint& p_point, int p_layer)
{
    if (p_layer < 0 || p_layer >= layer_count_)
    {
        return;
    }
    MutableOctagon& current = arr_[static_cast<std::size_t>(p_layer)];
    current.lx = std::min(p_point.x, current.lx);
    current.ly = std::min(p_point.y, current.ly);
    current.rx = std::max(current.rx, p_point.x);
    current.uy = std::max(current.uy, p_point.y);

    double tmp = p_point.x - p_point.y;
    current.ulx = std::min(current.ulx, tmp);
    current.lrx = std::max(current.lrx, tmp);

    tmp = p_point.x + p_point.y;
    current.llx = std::min(current.llx, tmp);
    current.urx = std::max(current.urx, tmp);
}

void ChangedArea::join(int64_t p_x, int64_t p_y, int p_layer)
{
    join(geometry::planar::FloatPoint(static_cast<double>(p_x), static_cast<double>(p_y)), p_layer);
}

void ChangedArea::join(int64_t p_right, int64_t p_top, int64_t p_left, int64_t p_bottom, int p_layer)
{
    join(p_left, p_bottom, p_layer);
    join(p_right, p_bottom, p_layer);
    join(p_right, p_top, p_layer);
    join(p_left, p_top, p_layer);
}

bool ChangedArea::is_empty() const
{
    for (const MutableOctagon& octagon : arr_)
    {
        if (!(octagon.to_int() == geometry::planar::IntOctagon::EMPTY))
        {
            return false;
        }
    }
    return true;
}

void ChangedArea::clear()
{
    for (MutableOctagon& octagon : arr_)
    {
        octagon.set_empty();
    }
}

geometry::planar::IntOctagon ChangedArea::get_area(int p_layer) const
{
    if (p_layer < 0 || p_layer >= layer_count_)
    {
        return geometry::planar::IntOctagon::EMPTY;
    }
    return arr_[static_cast<std::size_t>(p_layer)].to_int();
}

void ChangedArea::set_empty(int p_layer)
{
    if (p_layer < 0 || p_layer >= layer_count_)
    {
        return;
    }
    arr_[static_cast<std::size_t>(p_layer)].set_empty();
}

geometry::planar::IntBox ChangedArea::surrounding_box() const
{
    int llx = INT_MAX;
    int lly = INT_MAX;
    int urx = INT_MIN;
    int ury = INT_MIN;
    for (const MutableOctagon& current : arr_)
    {
        llx = std::min(llx, static_cast<int>(std::floor(current.lx)));
        lly = std::min(lly, static_cast<int>(std::floor(current.ly)));
        urx = std::max(urx, static_cast<int>(std::ceil(current.rx)));
        ury = std::max(ury, static_cast<int>(std::ceil(current.uy)));
    }
    if (llx > urx || lly > ury)
    {
        return geometry::planar::IntBox::EMPTY;
    }
    return geometry::planar::IntBox(llx, lly, urx, ury);
}

} // namespace freerouting::board
