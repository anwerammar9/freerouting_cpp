#include "designforms/specctra/parser/Plane.h"
#include "rules/Net.h"
#include "rules/BoardRules.h"
#include "designforms/specctra/parser/WriteScopeParameter.h"
#include "designforms/specctra/parser/Layer.h"
#include "designforms/specctra/parser/CoordinateTransform.h"
#include "board/Layer.h"
#include "board/ConductionArea.h"
#include "board/BasicBoard.h"

#include <algorithm>

#include "designforms/specctra/parser/Keyword.h"
#include "designforms/specctra/parser/ReadScopeParameter.h"
#include "designforms/specctra/parser/Shape.h"
#include "logger/FRLogger.h"

namespace freerouting::designforms::specctra::parser {

namespace {

bool equals_ignore_case(const std::string& p_left, const std::string& p_right)
{
    return p_left.size() == p_right.size()
        && std::equal(p_left.begin(), p_left.end(), p_right.begin(),
            [](unsigned char p_a, unsigned char p_b) { return std::tolower(p_a) == std::tolower(p_b); });
}

} // namespace

bool Plane::read_scope(ReadScopeParameter& p_par) const
{
    auto& log = logger::FRLogger::instance();
    // read the net name
    const Token next_token = p_par.scanner.next_token();
    if (!next_token.is_string())
    {
        log.warn("Plane.read_scope: String expected at '" + p_par.scanner.get_scope_identifier() + "'");
        return false;
    }
    const std::string net_name = next_token.string_value;
    p_par.scanner.set_scope_identifier(net_name);
    // Cadence Allegro cuts out the pins on power planes, which leads to
    // performance problems when dividing a conduction area into convex pieces.
    const bool skip_window_scopes = equals_ignore_case(p_par.host_cad.value_or(""), "allegro");
    std::optional<Shape::ReadAreaScopeResult> conduction_area =
        Shape::read_area_scope(p_par.scanner, p_par.layer_structure.get(), skip_window_scopes);
    if (!conduction_area)
    {
        return false;
    }
    p_par.plane_list.push_back(ReadScopeParameter::PlaneInfo{ std::move(*conduction_area), net_name });
    return true;
}


void Plane::write_scope(WriteScopeParameter& p_par, const board::ConductionArea& p_conduction)
{
    const int net_count = p_conduction.net_count();
    if (net_count != 1)
    {
        logger::FRLogger::instance().warn("Plane.write_scope: unexpected net count at '" + p_conduction.get_name() + "'");
        return;
    }
    const std::string net_name = p_par.board->get_rules().get_nets().get(p_conduction.get_net_nos()[0])->get_name();
    const std::shared_ptr<geometry::planar::Area> curr_area = p_conduction.get_area();
    const int layer_index = p_conduction.get_layer();
    const auto& board_layer = p_par.board->get_layer_structure().get_layer(layer_index);
    auto plane_layer = std::make_shared<Layer>(board_layer->name, layer_index, board_layer->is_signal);
    const AreaBoundary area = split_area(*curr_area);
    p_par.file.start_scope();
    p_par.file << "plane ";
    p_par.identifier_type.write(net_name, p_par.file.stream());
    if (std::unique_ptr<Shape> dsn_shape = p_par.coordinate_transform.board_to_dsn(*area.boundary, plane_layer))
    {
        dsn_shape->write_scope(p_par.file, p_par.identifier_type);
    }
    for (const geometry::planar::Shape* hole : area.holes)
    {
        std::unique_ptr<Shape> dsn_hole = p_par.coordinate_transform.board_to_dsn(*hole, plane_layer);
        dsn_hole->write_hole_scope(p_par.file, p_par.identifier_type);
    }
    p_par.file.end_scope();
}

} // namespace freerouting::designforms::specctra::parser
