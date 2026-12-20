#include "board/PrintableShape.h"

#include "datastructures/JavaFormat.h"
#include "management/TextManager.h"

namespace freerouting::board {

std::string PrintableShape::Circle::to_string() const
{
    const management::TextManager tm(locale_);
    std::string result = tm.get_text("circle") + ": ";
    if (center.x != 0 || center.y != 0)
    {
        // Java: no separator between the center and the radius text.
        result += tm.get_text("center") + " =" + center.to_string();
    }
    result += tm.get_text("radius") + " = "
              + datastructures::java_number_format(static_cast<float>(radius), 0, 4);
    return result;
}

std::string PrintableShape::Rectangle::to_string() const
{
    const management::TextManager tm(locale_);
    return tm.get_text("rectangle") + ": " + tm.get_text("lowerLeft") + " = " + lower_left.to_string() + ", "
           + tm.get_text("upperRight") + " = " + upper_right.to_string();
}

std::string PrintableShape::Polygon::to_string() const
{
    const management::TextManager tm(locale_);
    std::string result = tm.get_text("polygon") + ": ";
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        if (i > 0)
        {
            result += ", ";
        }
        result += corners[i].to_string();
    }
    return result;
}

} // namespace freerouting::board
