#include "designforms/specctra/parser/WriteScopeParameter.h"
#include "geometry/planar/PolylineArea.h"
#include "geometry/planar/CircleArea.h"
#include "board/RoutingBoard.h"

#include <utility>

namespace freerouting::designforms::specctra::parser {

WriteScopeParameter::WriteScopeParameter(board::BasicBoard* p_board,
    settings::RouterSettings* p_autoroute_settings,
    datastructures::IndentFileWriter& p_file,
    std::string p_string_quote,
    CoordinateTransform p_coordinate_transform,
    bool p_compat_mode)
    : board(p_board)
    , autoroute_settings(p_autoroute_settings)
    , file(p_file)
    , coordinate_transform(p_coordinate_transform)
    , compat_mode(p_compat_mode)
    , identifier_type({ "(", ")", " ", ";", "-", "_" }, std::move(p_string_quote))
{
}


board::RoutingBoard& WriteScopeParameter::routing_board() const
{
    return static_cast<board::RoutingBoard&>(*board);
}

AreaBoundary split_area(const geometry::planar::Area& p_area)
{
    AreaBoundary result;
    if (const auto* polyline_area = dynamic_cast<const geometry::planar::PolylineArea*>(&p_area))
    {
        result.boundary = polyline_area->get_border().get();
        for (const auto& hole : polyline_area->get_holes())
        {
            result.holes.push_back(hole.get());
        }
    }
    else if (const auto* circle_area = dynamic_cast<const geometry::planar::CircleArea*>(&p_area))
    {
        result.boundary = &circle_area->circle();
    }
    else
    {
        // a Shape is its own boundary without holes
        result.boundary = &p_area;
    }
    return result;
}

} // namespace freerouting::designforms::specctra::parser
