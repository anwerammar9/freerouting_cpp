#include "autoroute/AutorouteDiagnostic.h"

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <vector>

#include "geometry/planar/IntBox.h"

namespace freerouting::autoroute {
namespace {

TEST(AutorouteDiagnosticTest, KeepsItsComponentsAndReachesASink)
{
    auto shape = std::make_shared<geometry::planar::IntBox>(0, 0, 100, 50);
    const AutorouteDiagnostic diagnostic(AutorouteDiagnostic::Kind::OBSTACLE_ROOM, shape, 1, 0.5);
    EXPECT_EQ(AutorouteDiagnostic::Kind::OBSTACLE_ROOM, diagnostic.kind());
    EXPECT_EQ(shape.get(), &diagnostic.shape());
    EXPECT_EQ(1, diagnostic.layer());
    EXPECT_DOUBLE_EQ(0.5, diagnostic.intensity());

    std::vector<AutorouteDiagnostic::Kind> received;
    const AutorouteDiagnostic::Sink sink = [&received](const AutorouteDiagnostic& p_diagnostic) {
        received.push_back(p_diagnostic.kind());
    };
    sink(diagnostic);
    sink(AutorouteDiagnostic(AutorouteDiagnostic::Kind::EXPANSION_DRILL, shape, 0, 0.0));
    EXPECT_EQ((std::vector<AutorouteDiagnostic::Kind>{ AutorouteDiagnostic::Kind::OBSTACLE_ROOM,
                  AutorouteDiagnostic::Kind::EXPANSION_DRILL }),
        received);
}

// Java: Objects.requireNonNull(shape) and "intensity must not be negative".
TEST(AutorouteDiagnosticTest, RejectsANullShapeAndANegativeIntensity)
{
    auto shape = std::make_shared<geometry::planar::IntBox>(0, 0, 10, 10);
    EXPECT_THROW(AutorouteDiagnostic(AutorouteDiagnostic::Kind::FREE_SPACE_ROOM, nullptr, 0, 1.0),
        std::invalid_argument);
    EXPECT_THROW(AutorouteDiagnostic(AutorouteDiagnostic::Kind::FREE_SPACE_ROOM, shape, 0, -0.1),
        std::invalid_argument);
    EXPECT_NO_THROW(AutorouteDiagnostic(AutorouteDiagnostic::Kind::FREE_SPACE_ROOM, shape, 0, 0.0));
}

} // namespace
} // namespace freerouting::autoroute
