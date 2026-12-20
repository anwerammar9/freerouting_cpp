#include "designforms/specctra/RulesWriter.h"

#include "board/AngleRestriction.h"
#include "board/BoardLibrary.h"
#include "board/Communication.h"
#include "board/Padstack.h"
#include "board/Padstacks.h"
#include "board/RoutingBoard.h"
#include "datastructures/IndentFileWriter.h"
#include "designforms/specctra/parser/AutorouteSettings.h"
#include "designforms/specctra/parser/CoordinateTransform.h"
#include "designforms/specctra/parser/Library.h"
#include "designforms/specctra/parser/Network.h"
#include "designforms/specctra/parser/Rule.h"
#include "designforms/specctra/parser/Structure.h"
#include "designforms/specctra/parser/WriteScopeParameter.h"
#include "rules/BoardRules.h"
#include "settings/RouterSettings.h"

namespace freerouting::designforms::specctra {

namespace {

/** Java has one AngleRestriction enum; the C++ BoardRules keeps its own (see RulesReader.cpp). */
board::AngleRestriction to_board_angle_restriction(rules::AngleRestriction p_angle)
{
    switch (p_angle)
    {
    case rules::AngleRestriction::RIGHT:
        return board::AngleRestriction::NINETY_DEGREE;
    case rules::AngleRestriction::FORTY_FIVE:
        return board::AngleRestriction::FORTYFIVE_DEGREE;
    default:
        return board::AngleRestriction::NONE;
    }
}

/** Java RulesWriter.writeRules. */
void write_rules(parser::WriteScopeParameter& p_par, board::RoutingBoard& p_board, const std::string& p_design_name)
{
    p_par.file.start_scope();
    p_par.file << "rules PCB ";
    p_par.file << p_design_name;
    parser::Structure::write_snap_angle(
        p_par.file, to_board_angle_restriction(p_board.get_rules().get_trace_angle_restriction()));
    if (p_par.autoroute_settings != nullptr)
    {
        parser::AutorouteSettings::write_scope(
            p_par.file, *p_par.autoroute_settings, p_board.get_layer_structure(), p_par.identifier_type);
    }
    // write the default rule using 0 as default layer
    parser::Rule::write_default_rule(p_par, 0);
    // write the via padstacks
    const board::Padstacks& padstacks = p_board.library().padstacks();
    for (int i = 1; i <= padstacks.count(); ++i)
    {
        const board::Padstack* curr_padstack = padstacks.get(i);
        if (p_board.library().get_via_padstack(curr_padstack->get_name()) != nullptr)
        {
            parser::Library::write_padstack_scope(p_par, *curr_padstack);
        }
    }
    parser::Network::write_via_infos(p_board.get_rules(), p_par.file, p_par.identifier_type);
    parser::Network::write_via_rules(p_board.get_rules(), p_par.file, p_par.identifier_type);
    parser::Network::write_net_classes(p_par);
    p_par.file.end_scope();
}

} // namespace

void RulesWriter::write(board::RoutingBoard& p_board, std::ostream& p_out, const std::string& p_design_name)
{
    write(p_board, nullptr, p_out, p_design_name);
}

void RulesWriter::write(board::RoutingBoard& p_board, settings::RouterSettings* p_settings, std::ostream& p_out,
    const std::string& p_design_name)
{
    datastructures::IndentFileWriter output_file(p_out);
    const board::Communication& communication = *p_board.communication();
    // Java board.communication.coordinateTransform (the C++ Communication keeps its three numbers).
    const parser::CoordinateTransform transform(communication.get_transform_scale_factor(),
        communication.get_transform_base_x(), communication.get_transform_base_y());
    parser::WriteScopeParameter scope_parameter(
        &p_board, p_settings, output_file, communication.get_parser_info().string_quote, transform, false);
    write_rules(scope_parameter, p_board, p_design_name);
    p_out.flush();
}

} // namespace freerouting::designforms::specctra
