#pragma once

#include <string>

namespace freerouting::board {
class RoutingBoard;
}

namespace freerouting::autoroute {

/**
 * Formats the diagnostic report emitted when autoroute stagnates.
 * Port of Java app.freerouting.autoroute.pipeline.AutorouteUnroutedReport.
 */
class AutorouteUnroutedReport {
public:
    AutorouteUnroutedReport() = delete;

    /**
     * Returns a multi-line text report of unrouted connections grouped by net.
     * Each line has the format:
     *   Net '<name>' (N unrouted connection[s]):
     *     - ComponentA-PinA  ->  ComponentB-PinB
     * Returns "(no unrouted connections found)" when the board is fully routed.
     * Port of Java AutorouteUnroutedReport.build(RoutingBoard).
     */
    static std::string build(board::RoutingBoard* board);
};

} // namespace freerouting::autoroute
