// Port of Java app.freerouting.autoroute.pipeline.AutoroutePassRunner.runSingleThread
// (lines 160-345). Multi-thread path (runMultiThread) is not ported — headless uses
// single-thread only. BoardStatistics, boardUpdatedEvent, and RoutingFailureLog
// (shared_ptr mismatch) are skipped; routing correctness is unaffected.

#include "autoroute/AutoroutePassRunner.h"

#include <map>
#include <string>
#include <vector>

#include "autoroute/AutorouteAttemptResult.h"
#include "autoroute/AutorouteAttemptState.h"
#include "autoroute/BatchAutorouter.h"
#include "board/ConductionArea.h"
#include "board/Item.h"
#include "board/ItemSet.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/Via.h"
#include "datastructures/Stoppable.h"
#include "drc/DesignRulesChecker.h"
#include "logger/FRLogger.h"
#include "rules/Net.h"
#include "settings/ProfileSettings.h"
#include "settings/RouterSettings.h"

namespace freerouting::autoroute {

namespace {

// Port of the item type name in Java BatchAutorouter.getImpactedPoints()/log*: the Java code logs
// `item.getClass().getSimpleName()`. The concrete C++ types carry the same names for the item
// kinds the router logs.
std::string item_simple_name(const board::Item* item)
{
    if (dynamic_cast<const board::PolylineTrace*>(item) != nullptr) return "PolylineTrace";
    if (dynamic_cast<const board::Pin*>(item) != nullptr) return "Pin";
    if (dynamic_cast<const board::Via*>(item) != nullptr) return "Via";
    if (dynamic_cast<const board::ConductionArea*>(item) != nullptr) return "ConductionArea";
    return "Item";
}

// Port of Java AutoroutePassRunner.logRippedItems (lines 370-404).
void log_ripped_items(board::Item* current_item, int net_index, const board::ItemSet& ripped_item_list,
                      const std::map<board::Item*, int>& ripped_item_costs)
{
    for (board::Item* ripped_item : ripped_item_list)
    {
        std::string ripped_nets;
        for (int net_ix = 0; net_ix < ripped_item->net_count(); ++net_ix)
        {
            if (net_ix > 0) ripped_nets += '|';
            ripped_nets += std::to_string(ripped_item->get_net_no(net_ix));
        }
        auto cost_it = ripped_item_costs.find(ripped_item);
        const int ripup_cost = cost_it != ripped_item_costs.end() ? cost_it->second : -1;

        std::string message = "source_item=" + std::to_string(current_item->get_id())
                              + ", source_net=" + std::to_string(current_item->get_net_no(net_index))
                              + ", ripped_id=" + std::to_string(ripped_item->get_id())
                              + ", ripped_type=" + item_simple_name(ripped_item)
                              + ", ripped_net_count=" + std::to_string(ripped_item->net_count())
                              + ", ripped_nets=" + ripped_nets
                              + ", ripupCost=" + std::to_string(ripup_cost);
        std::string impacted = "Net #" + std::to_string(current_item->get_net_no(net_index))
                               + ",Item #" + std::to_string(current_item->get_id());
        logger::FRLogger::instance().trace("BatchAutorouter.autoroute_pass", "compare_trace_ripped_item",
                                           message, impacted);
    }
}

// Port of Java AutoroutePassRunner.logTraceRouteComparison (lines 406-446). The Java
// `getImpactedPoints(currentItem)` argument only feeds the in-memory TraceEvent (DebugControl);
// the C++ logger has no equivalent and the formatted log line ignores it.
void log_trace_route_comparison(board::RoutingBoard* board, board::Item* current_item, int net_index,
                                const AutorouteAttemptResult& result, const board::ItemSet& ripped_item_list,
                                int net_items_before)
{
    drc::DesignRulesChecker inner_drc(board, settings::DesignRulesCheckerSettings{});
    inner_drc.calculate_all_incompletes();
    const int temp_incomplete = inner_drc.get_incomplete_count();
    const int temp_net_incomplete = inner_drc.get_incomplete_count(current_item->get_net_no(net_index));
    const int net_items_after =
        static_cast<int>(board->get_connectable_items(current_item->get_net_no(net_index)).size());
    const int max_item_id = board->get_max_generated_id();

    std::string message = "Routing " + item_simple_name(current_item)
                          + " -> result=" + to_string(result.state)
                          + ", details=" + result.details
                          + ", incompletes=" + std::to_string(temp_incomplete)
                          + ", netIncomplete=" + std::to_string(temp_net_incomplete)
                          + ", ripped=" + std::to_string(ripped_item_list.size())
                          + ", netItems=" + std::to_string(net_items_before)
                          + "->" + std::to_string(net_items_after)
                          + ", maxItemId=" + std::to_string(max_item_id);
    std::string impacted = "Net #" + std::to_string(current_item->get_net_no(net_index))
                           + ",Item #" + std::to_string(current_item->get_id())
                           + ",Type=" + item_simple_name(current_item);
    logger::FRLogger::instance().trace("BatchAutorouter.autoroute_pass", "compare_trace_route_item", message,
                                       impacted);
}

} // namespace

// Port of Java AutoroutePassRunner.logIncompleteDetails (lines 347-368).
void log_incomplete_details(int pass_no, int items_to_go_count, drc::DesignRulesChecker& drc,
                            board::RoutingBoard* board)
{
    const int incomplete_count = drc.get_incomplete_count();
    if (incomplete_count <= 0)
    {
        return;
    }
    logger::FRLogger::instance().debug(
        "Pass #" + std::to_string(pass_no) + ": " + std::to_string(incomplete_count)
        + " incompletes across " + std::to_string(items_to_go_count) + " items to route");

    const rules::Nets& nets = board->get_rules().get_nets();
    for (int net_no = 1; net_no <= nets.max_net_no(); ++net_no)
    {
        const int net_incompletes = drc.get_incomplete_count(net_no);
        if (net_incompletes > 0)
        {
            rules::Net* net = nets.get(net_no);
            const std::string net_name =
                net != nullptr ? net->get_name() : "net#" + std::to_string(net_no);
            logger::FRLogger::instance().debug("  Net '" + net_name + "' has "
                                               + std::to_string(net_incompletes)
                                               + " incomplete(s)");
        }
    }
}

// Port of Java AutoroutePassRunner.logTailRemoval (lines 527-534).
void log_tail_removal(int pass_no, int incomplete_count, bool before)
{
    logger::FRLogger::instance().trace(
        "BatchAutorouter.autoroute_pass", "compare_trace_remove_tails",
        "Incompletes " + std::string(before ? "before" : "after")
            + " remove_tails=" + std::to_string(incomplete_count),
        "Autorouter pass #" + std::to_string(pass_no));
}

// Port of the failure message built in Java AutoroutePassRunner.runSingleThread
// (lines 283-295).
std::string failed_to_route_message(int pass_no, const std::string& item_type_name,
                                    const std::string& net_name, int items_remaining,
                                    int failure_count, AutorouteAttemptState state)
{
    return "Pass #" + std::to_string(pass_no) + ": Failed to route " + item_type_name
           + " on net '" + net_name + "' (" + std::to_string(items_remaining)
           + " items remaining, " + std::to_string(failure_count)
           + " failures). State: " + to_string(state);
}

AutoroutePassRunner::AutoroutePassRunner(BatchAutorouter* router)
    : router_(router)
{
}

bool AutoroutePassRunner::run_single_thread(int pass_no)
{
    try
    {
        board::RoutingBoard* board = router_->get_board();
        if (board == nullptr)
        {
            router_->set_air_line(std::nullopt);
            return false;
        }

        // Java: List<Item> autorouteItemList = router.getAutorouteItems(router.board)
        std::vector<board::Item*> autoroute_item_list =
            router_->get_autoroute_items_for_pass(board);

        if (autoroute_item_list.empty())
        {
            router_->set_air_line(std::nullopt);
            return false;
        }

        int items_to_go_count = static_cast<int>(autoroute_item_list.size());
        int ripped_item_count = 0;
        int not_routed = 0;
        int routed = 0;
        int skipped = 0;

        // Java: DesignRulesChecker tempDrc = new DesignRulesChecker(board, null);
        //       tempDrc.calculateAllIncompletes();
        //       routerCounters.incompleteCount = tempDrc.getIncompleteCount();
        //       logIncompleteDetails(passNo, itemsToGoCount, routerCounters, tempDrc);
        // The C++ does not fire the board-updated event that makes Java keep the count, so the
        // DRC is only calculated when the DEBUG line can actually be written.
        if (logger::FRLogger::instance().current_level() <= logger::LogLevel::Debug)
        {
            drc::DesignRulesChecker temp_drc(board, settings::DesignRulesCheckerSettings{});
            temp_drc.calculate_all_incompletes();
            log_incomplete_details(pass_no, items_to_go_count, temp_drc, board);
        }

        for (board::Item* current_item : autoroute_item_list)
        {
            datastructures::Stoppable* thread = router_->get_thread();
            if (thread != nullptr && thread->is_stop_requested()) break;

            for (int i = 0; i < current_item->net_count(); ++i)
            {
                if (thread != nullptr && thread->is_stop_requested()) break;

                // Java: maxItems limit check
                settings::RouterSettings* settings = router_->get_settings();
                if (settings != nullptr
                    && settings->autorouter.max_items.has_value()
                    && settings->autorouter.max_items.value() > 0
                    && router_->get_total_items_routed() >= settings->autorouter.max_items.value())
                {
                    logger::FRLogger::instance().info(
                        "Max items limit reached ("
                            + std::to_string(settings->autorouter.max_items.value())
                            + "). Stopping auto-router.");
                    if (thread != nullptr) thread->request_stop();
                    break;
                }

                router_->increment_total_items_routed();
                board->start_marking_changed_area();

                board::ItemSet ripped_item_list;
                std::map<board::Item*, int> ripped_item_costs;
                int route_net_no = current_item->get_net_no(i);
                // Java: netItemsBefore = board.getConnectableItems(net).size()
                const int net_items_before =
                    static_cast<int>(board->get_connectable_items(route_net_no).size());

                // Java: router.autorouteItem(...)
                AutorouteAttemptResult autorouter_result = router_->autoroute_item(
                    current_item,
                    route_net_no,
                    ripped_item_list,
                    ripped_item_costs,
                    pass_no);

                // Java: logRippedItems(...) then logTraceRouteComparison(...) behind the trace gate
                log_ripped_items(current_item, i, ripped_item_list, ripped_item_costs);
                if (logger::FRLogger::instance().is_granular_trace_enabled())
                {
                    log_trace_route_comparison(board, current_item, i, autorouter_result,
                                               ripped_item_list, net_items_before);
                }

                if (autorouter_result.state == AutorouteAttemptState::ROUTED)
                {
                    ++routed;
                }
                else if (autorouter_result.state == AutorouteAttemptState::ALREADY_CONNECTED
                         || autorouter_result.state == AutorouteAttemptState::NO_UNCONNECTED_NETS
                         || autorouter_result.state == AutorouteAttemptState::CONNECTED_TO_PLANE)
                {
                    ++skipped;
                }
                else
                {
                    rules::Net* net = board->get_rules().get_nets().get(route_net_no);
                    std::string net_name =
                        net != nullptr ? net->get_name() : "net#" + std::to_string(route_net_no);

                    // Java: router.board.failureLog.recordFailure(currentItem, passNo, ...)
                    // Skipped — RoutingFailureLog uses shared_ptr<Item>; raw-ptr mismatch (T4xx)

                    logger::FRLogger::instance().debug(
                        "Autorouter " + autorouter_result.details);

                    // Java: failureCount = router.board.failureLog.getFailureCount(currentItem),
                    // recorded by failureLog.recordFailure above. RoutingBoard has no failure_log_
                    // field in the C++ yet, so failure_count stays 0 and the `failureCount >= 3`
                    // branch cannot fire (logging only; it does not affect the routing result).
                    const int failure_count = 0;
                    if (items_to_go_count <= 5 || failure_count >= 3)
                    {
                        logger::FRLogger::instance().debug(failed_to_route_message(
                            pass_no, item_simple_name(current_item), net_name, items_to_go_count,
                            failure_count, autorouter_result.state));
                    }
                    ++not_routed;
                }

                --items_to_go_count;
                ripped_item_count += static_cast<int>(ripped_item_list.size());
            }
        }

        // Java: logTailRemoval + removeTails
        int incomplete_before_tails = router_->calculate_incomplete_count();
        log_tail_removal(pass_no, incomplete_before_tails, true);

        if (router_->is_remove_unconnected_vias())
        {
            router_->remove_tails(board::Item::StopConnectionOption::NONE);
        }
        else
        {
            router_->remove_tails(board::Item::StopConnectionOption::FANOUT_VIA);
        }

        int incomplete_after_tails = router_->calculate_incomplete_count();
        log_tail_removal(pass_no, incomplete_after_tails, false);

        logger::FRLogger::instance().info(
            "Pass #" + std::to_string(pass_no)
                + " done: routed=" + std::to_string(routed)
                + " skipped=" + std::to_string(skipped)
                + " failed=" + std::to_string(not_routed)
                + " ripped=" + std::to_string(ripped_item_count)
                + " incomplete=" + std::to_string(incomplete_after_tails));

        router_->set_air_line(std::nullopt);

        // Java: return routed > 0 || notRouted > 0
        return routed > 0 || not_routed > 0;
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().error(
            "Error during auto-routing pass: " + std::string(e.what()));
        router_->set_air_line(std::nullopt);
        return false;
    }
}

} // namespace freerouting::autoroute
