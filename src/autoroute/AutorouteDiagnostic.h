#pragma once

#include <functional>
#include <memory>

namespace freerouting::geometry::planar {
class TileShape;
} // namespace freerouting::geometry::planar

namespace freerouting::autoroute {

/**
 * Port of app.freerouting.autoroute.AutorouteDiagnostic (a record): one shape of the maze search
 * (a free-space or obstacle room, an expansion drill) for an optional visual diagnostic.
 * Java's compact constructor rejects a null kind or shape (NullPointerException) and a negative
 * intensity (IllegalArgumentException); the C++ throws std::invalid_argument for both.
 */
class AutorouteDiagnostic
{
public:
    enum class Kind
    {
        FREE_SPACE_ROOM,
        OBSTACLE_ROOM,
        EXPANSION_DRILL
    };

    /** Java AutorouteDiagnostic.Sink (a functional interface). */
    using Sink = std::function<void(const AutorouteDiagnostic&)>;

    AutorouteDiagnostic(Kind p_kind, std::shared_ptr<const geometry::planar::TileShape> p_shape, int p_layer,
        double p_intensity);

    Kind kind() const { return kind_; }
    const geometry::planar::TileShape& shape() const { return *shape_; }
    int layer() const { return layer_; }
    double intensity() const { return intensity_; }

private:
    Kind kind_;
    std::shared_ptr<const geometry::planar::TileShape> shape_;
    int layer_;
    double intensity_;
};

} // namespace freerouting::autoroute
