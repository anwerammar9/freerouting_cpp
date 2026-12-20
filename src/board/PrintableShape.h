#pragma once

// Port of app.freerouting.board.model.items.PrintableShape: a geometry.planar.Shape in user
// coordinates, as the item info printers show it. The texts come from TextManager (the 2.1 jar
// ships no resource bundles, so they are the keys: "circle", "radius", ...).

#include <locale>
#include <string>
#include <vector>

#include "geometry/planar/Point.h"

namespace freerouting::board {

class PrintableShape
{
public:
    virtual ~PrintableShape() = default;

    /** Java toString(): text information about the shape. */
    virtual std::string to_string() const = 0;

    class Circle;
    class Rectangle;
    class Polygon;

protected:
    explicit PrintableShape(std::locale p_locale) : locale_(std::move(p_locale)) {}

    std::locale locale_;
};

class PrintableShape::Circle final : public PrintableShape
{
public:
    Circle(geometry::planar::FloatPoint p_center, double p_radius, std::locale p_locale)
        : PrintableShape(std::move(p_locale)), center(p_center), radius(p_radius)
    {
    }

    std::string to_string() const override;

    const geometry::planar::FloatPoint center;
    const double radius;
};

class PrintableShape::Rectangle final : public PrintableShape
{
public:
    Rectangle(geometry::planar::FloatPoint p_lower_left, geometry::planar::FloatPoint p_upper_right,
              std::locale p_locale)
        : PrintableShape(std::move(p_locale)), lower_left(p_lower_left), upper_right(p_upper_right)
    {
    }

    std::string to_string() const override;

    const geometry::planar::FloatPoint lower_left;
    const geometry::planar::FloatPoint upper_right;
};

class PrintableShape::Polygon final : public PrintableShape
{
public:
    Polygon(std::vector<geometry::planar::FloatPoint> p_corners, std::locale p_locale)
        : PrintableShape(std::move(p_locale)), corners(std::move(p_corners))
    {
    }

    std::string to_string() const override;

    const std::vector<geometry::planar::FloatPoint> corners;
};

} // namespace freerouting::board
