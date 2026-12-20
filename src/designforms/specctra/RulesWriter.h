#pragma once

#include <ostream>
#include <string>

namespace freerouting::board {
class RoutingBoard;
}

namespace freerouting::settings {
class RouterSettings;
}

namespace freerouting::designforms::specctra {

/**
 * Writes the design rules of a board to a Specctra .rules file. Port of Java io.specctra.RulesWriter.
 *
 * C++ deviation: Java takes a BasicBoard; the C++ library and communication live on RoutingBoard.
 */
class RulesWriter
{
public:
    RulesWriter() = delete;

    /**
     * Writes the design rules of p_board to p_out in Specctra rules format; the stream is flushed, not
     * closed. p_design_name goes into the (rules PCB ...) header. Java RulesWriter.write(board, out, name).
     */
    static void write(board::RoutingBoard& p_board, std::ostream& p_out, const std::string& p_design_name);

    /**
     * As write(p_board, p_out, p_design_name), and when p_settings is not null also the
     * (autoroute_settings ...) scope. Java RulesWriter.write(board, settings, out, name).
     */
    static void write(board::RoutingBoard& p_board, settings::RouterSettings* p_settings, std::ostream& p_out,
        const std::string& p_design_name);
};

} // namespace freerouting::designforms::specctra
