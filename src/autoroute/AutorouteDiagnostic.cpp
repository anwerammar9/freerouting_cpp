#include "autoroute/AutorouteDiagnostic.h"

#include <stdexcept>
#include <utility>

namespace freerouting::autoroute {

AutorouteDiagnostic::AutorouteDiagnostic(Kind p_kind, std::shared_ptr<const geometry::planar::TileShape> p_shape,
    int p_layer, double p_intensity)
    : kind_(p_kind), shape_(std::move(p_shape)), layer_(p_layer), intensity_(p_intensity)
{
    if (shape_ == nullptr)
    {
        throw std::invalid_argument("shape");
    }
    if (p_intensity < 0)
    {
        throw std::invalid_argument("intensity must not be negative");
    }
}

} // namespace freerouting::autoroute
