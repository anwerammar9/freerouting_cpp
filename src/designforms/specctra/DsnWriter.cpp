#include "designforms/specctra/DsnWriter.h"

#include "board/Communication.h"
#include "board/RoutingBoard.h"
#include "board/Unit.h"
#include "datastructures/IndentFileWriter.h"
#include "designforms/specctra/parser/CoordinateTransform.h"
#include "designforms/specctra/parser/Library.h"
#include "designforms/specctra/parser/Network.h"
#include "designforms/specctra/parser/Parser.h"
#include "designforms/specctra/parser/PartLibrary.h"
#include "designforms/specctra/parser/Placement.h"
#include "designforms/specctra/parser/Resolution.h"
#include "designforms/specctra/parser/Structure.h"
#include "designforms/specctra/parser/Wiring.h"
#include "designforms/specctra/parser/WriteScopeParameter.h"

namespace freerouting::designforms::specctra {

namespace {

/** Java parser.Unit.writeScope: (unit mil|inch|mm|um). */
void write_unit_scope(datastructures::IndentFileWriter& p_file, board::Unit p_unit)
{
    p_file.new_line();
    p_file << "(unit ";
    p_file << board::UnitHelper::to_string(p_unit);
    p_file << ")";
}

/** Java DsnWriter.writePcbScope. */
void write_pcb_scope(board::RoutingBoard& p_board, datastructures::IndentFileWriter& p_output_file,
    const std::string& p_design_name, bool p_compat_mode)
{
    const board::Communication& communication = *p_board.communication();
    // Java board.communication.coordinateTransform (the C++ Communication keeps its three numbers).
    const parser::CoordinateTransform transform(communication.get_transform_scale_factor(),
        communication.get_transform_base_x(), communication.get_transform_base_y());
    parser::WriteScopeParameter write_scope_param(&p_board, nullptr, p_output_file,
        communication.get_parser_info().string_quote, transform, p_compat_mode);

    p_output_file.start_scope(false);
    p_output_file << "pcb ";
    write_scope_param.identifier_type.write(p_design_name, p_output_file.stream());

    parser::Parser::write_scope(
        write_scope_param.file, communication.get_parser_info(), write_scope_param.identifier_type, false);

    parser::Resolution::write_scope(p_output_file, communication);
    write_unit_scope(p_output_file, communication.get_unit());
    parser::Structure::write_scope(write_scope_param);
    parser::Placement::write_scope(write_scope_param);
    parser::Library::write_scope(write_scope_param);
    parser::PartLibrary::write_scope(write_scope_param);
    parser::Network::write_scope(write_scope_param);
    parser::Wiring::write_scope(write_scope_param);

    p_output_file.end_scope();
}

} // namespace

void DsnWriter::write(board::RoutingBoard& p_board, std::ostream& p_out, const std::string& p_design_name,
    bool p_compat_mode)
{
    datastructures::IndentFileWriter output_file(p_out);
    write_pcb_scope(p_board, output_file, p_design_name, p_compat_mode);
    p_out.flush();
}

} // namespace freerouting::designforms::specctra
