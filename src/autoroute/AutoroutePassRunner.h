#pragma once

#include <string>

#include "autoroute/AutorouteAttemptState.h"

namespace freerouting {

namespace board {
class RoutingBoard;
}
namespace drc {
class DesignRulesChecker;
}

namespace autoroute {

class BatchAutorouter;

/**
 * Port of Java AutoroutePassRunner.logIncompleteDetails (lines 347-368): writes the
 * "Pass #N: X incompletes across Y items to route" DEBUG line plus one line per net
 * that still has incompletes. Writes nothing when the incomplete count is 0 (Java
 * returns early there). The caller supplies the already calculated DRC, like Java's
 * tempDrc argument.
 */
void log_incomplete_details(int pass_no, int items_to_go_count, drc::DesignRulesChecker& drc,
                            board::RoutingBoard* board);

/**
 * Port of Java AutoroutePassRunner.logTailRemoval (lines 527-534): the
 * compare_trace_remove_tails record written before (before = true) / after the
 * remove_tails step of a pass.
 */
void log_tail_removal(int pass_no, int incomplete_count, bool before);

/**
 * Port of the failure message built in Java AutoroutePassRunner.runSingleThread
 * (lines 283-295).
 */
std::string failed_to_route_message(int pass_no, const std::string& item_type_name,
                                    const std::string& net_name, int items_remaining,
                                    int failure_count, AutorouteAttemptState state);

/**
 * Executes one single-threaded autoroute pass over all board items.
 * Port of Java app.freerouting.autoroute.pipeline.AutoroutePassRunner.runSingleThread
 * (lines 160-345).
 */
class AutoroutePassRunner {
public:
    explicit AutoroutePassRunner(BatchAutorouter* router);

    /**
     * Runs one ripup pass. Returns true if any item was routed or failed (progress was made),
     * false if the item list was empty (nothing to do).
     * Port of Java AutoroutePassRunner.runSingleThread (lines 160-345).
     */
    bool run_single_thread(int pass_no);

private:
    BatchAutorouter* router_;
};

} // namespace autoroute
} // namespace freerouting
