#pragma once

#include <istream>
#include <vector>

#include "designforms/specctra/SesImportSummary.h"
#include "designforms/specctra/parser/Layer.h"

namespace freerouting {

namespace board {
class RoutingBoard;
}

namespace designforms::specctra {

namespace parser {
class IJFlexScanner;
}

/**
 * Reads a Specctra session (.ses) file and imports its routing data (wires and vias) into a
 * board. Port of Java io.specctra.SesReader (the Fusion script export
 * saveSpecctraSessionSesAsFusionScriptScr is out of scope).
 */
class SesReader
{
public:
    /**
     * Reads a SES stream and imports the wires and vias of its (routes (network_out ...)) scope
     * into p_board as USER_FIXED items. Java SesReader.read.
     *
     * Throws std::runtime_error (Java IOException) if the stream does not start with a
     * "(session <name>" header, or if the lexer fails.
     */
    static SesImportSummary read(std::istream& p_input, board::RoutingBoard& p_board);

    /** Java parser.LayerStructure(board LayerStructure): one DSN layer per board layer. */
    static parser::LayerStructure layer_structure_of(const board::RoutingBoard& p_board);

private:
    SesReader(parser::IJFlexScanner& p_scanner, board::RoutingBoard& p_board, double p_scale_denominator);

    void process_session_scope();
    void process_routes_scope();
    void process_network_scope();
    void process_net_scope();
    bool process_wire_scope(const std::vector<int>& p_net_numbers);
    bool process_via_scope(const std::vector<int>& p_net_numbers);

    parser::IJFlexScanner& scanner_;
    board::RoutingBoard& board_;
    const parser::LayerStructure specctra_layer_structure_;
    const double session_file_scale_denominator_;
    int wires_imported_ = 0;
    int vias_imported_ = 0;
    int errors_encountered_ = 0;
};

} // namespace designforms::specctra
} // namespace freerouting
