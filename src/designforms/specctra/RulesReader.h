#pragma once

#include <istream>
#include <memory>
#include <string>

namespace freerouting::board {
class RoutingBoard;
}

namespace freerouting::settings {
class RouterSettings;
}

namespace freerouting::designforms::specctra {

/**
 * Reads a Specctra RULES file ("(rules PCB <design> ...)", written by RulesWriter) and applies it
 * to a loaded board. Port of Java io.specctra.RulesReader.
 */
class RulesReader
{
public:
    RulesReader() = delete;

    /**
     * Applies the rules in p_input to p_board: width and clearance rules (global and per layer),
     * padstacks, via infos, via rules, net classes and the snap angle. An autoroute_settings scope
     * is merged into p_target_settings with apply_new_values_from, if p_target_settings is given.
     * A design name that differs from p_design_name only logs a warning. Returns false on a
     * missing header or an unexpected end of file. Java RulesReader.read.
     */
    static bool read(std::istream& p_input, const std::string& p_design_name, board::RoutingBoard& p_board,
        settings::RouterSettings* p_target_settings = nullptr);

    /**
     * Reads only the autoroute_settings scope, without a board. The layers are the names of the
     * layer and layer_rule scopes of the file (F.Cu and B.Cu if there are none). nullptr if the file
     * is empty, has no valid header or no autoroute_settings scope. Java RulesReader.readRouterSettings.
     */
    static std::shared_ptr<settings::RouterSettings> read_router_settings(std::istream& p_input);
};

} // namespace freerouting::designforms::specctra
