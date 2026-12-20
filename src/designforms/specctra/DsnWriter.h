#pragma once

#include <ostream>
#include <string>

namespace freerouting::board {
class RoutingBoard;
}

namespace freerouting::designforms::specctra {

/**
 * Serialises a board to the Specctra DSN format. Port of Java io.specctra.DsnWriter.
 *
 * C++ deviation: Java takes a BasicBoard; the C++ library, components and communication live on RoutingBoard.
 */
class DsnWriter
{
public:
    DsnWriter() = delete;

    /**
     * Writes p_board to p_out in DSN format; the stream is flushed, not closed. p_design_name goes into the
     * (pcb ...) header. If p_compat_mode is true, only standard Specctra scopes are written (wires as
     * polygon paths). Java DsnWriter.write.
     */
    static void write(board::RoutingBoard& p_board, std::ostream& p_out, const std::string& p_design_name,
        bool p_compat_mode);
};

} // namespace freerouting::designforms::specctra
