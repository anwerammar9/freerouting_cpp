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
#include "board/Item.h"
#include "board/ItemSet.h"
#include "board/RoutingBoard.h"
#include "datastructures/Stoppable.h"
#include "logger/FRLogger.h"
#include "rules/Net.h"
#include "settings/RouterSettings.h"

namespace freerouting::autoroute {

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

        logger::FRLogger::instance().info(
            "Pass #" + std::to_string(pass_no)
                + ": " + std::to_string(items_to_go_count) + " items queued");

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

                // Java: router.autorouteItem(...)
                AutorouteAttemptResult autorouter_result = router_->autoroute_item(
                    current_item,
                    route_net_no,
                    ripped_item_list,
                    ripped_item_costs,
                    pass_no);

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

                    if (items_to_go_count <= 5)
                    {
                        logger::FRLogger::instance().debug(
                            "Pass #" + std::to_string(pass_no)
                                + ": Failed to route "
                                + net_name
                                + " (" + std::to_string(items_to_go_count)
                                + " items remaining). State: "
                                + std::to_string(static_cast<int>(autorouter_result.state)));
                    }
                    ++not_routed;
                }

                --items_to_go_count;
                ripped_item_count += static_cast<int>(ripped_item_list.size());
            }
        }

        // Java: logTailRemoval + removeTails
        int incomplete_before_tails = router_->calculate_incomplete_count();
        logger::FRLogger::instance().debug(
            "Pass #" + std::to_string(pass_no)
                + ": tail removal start, incomplete=" + std::to_string(incomplete_before_tails));

        if (router_->is_remove_unconnected_vias())
        {
            router_->remove_tails(board::Item::StopConnectionOption::NONE);
        }
        else
        {
            router_->remove_tails(board::Item::StopConnectionOption::FANOUT_VIA);
        }

        int incomplete_after_tails = router_->calculate_incomplete_count();
        logger::FRLogger::instance().debug(
            "Pass #" + std::to_string(pass_no)
                + ": tail removal done, incomplete=" + std::to_string(incomplete_after_tails));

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
