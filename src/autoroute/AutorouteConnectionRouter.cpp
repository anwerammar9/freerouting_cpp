// Port of Java app.freerouting.autoroute.pipeline.AutorouteConnectionRouter.
// route() (lines 30-167), retryConnectionNecked() (168-247),
// applyStrictDrcAfterRoute() (249-270).

#include "autoroute/AutorouteConnectionRouter.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "autoroute/AutorouteAirlineCalculator.h"
#include "autoroute/AutorouteAttemptState.h"
#include "autoroute/AutorouteControl.h"
#include "autoroute/AutorouteEngine.h"
#include "autoroute/BatchAutorouter.h"
#include "board/ConductionArea.h"
#include "board/Communication.h"
#include "board/Item.h"
#include "board/ItemSet.h"
#include "board/RoutingBoard.h"
#include "board/Unit.h"
#include "datastructures/TimeLimit.h"
#include "logger/FRLogger.h"
#include "rules/Net.h"
#include "settings/RouterSettings.h"

namespace freerouting::autoroute {

AutorouteConnectionRouter::AutorouteConnectionRouter(BatchAutorouter* router)
    : router_(router)
{
}

AutorouteAttemptResult AutorouteConnectionRouter::route(
    board::Item* item,
    int route_net_no,
    board::ItemSet& ripped_item_list,
    std::map<board::Item*, int>& ripup_costs,
    int ripup_pass_no)
{
    try
    {
        board::RoutingBoard* board = router_->get_board();
        settings::RouterSettings* settings = router_->get_settings();

        rules::Net* route_net = board->get_rules().get_nets().get(route_net_no);
        bool contains_plane = route_net != nullptr && route_net->contains_plane();
        int current_via_costs =
            contains_plane ? settings->get_plane_via_costs() : settings->get_via_costs();

        AutorouteControl autoroute_ctrl(
            board, route_net_no, settings, current_via_costs, router_->get_trace_costs());
        autoroute_ctrl.ripup_allowed = true;
        autoroute_ctrl.ripup_costs = router_->get_start_ripup_costs() * ripup_pass_no;
        autoroute_ctrl.remove_unconnected_vias = router_->is_remove_unconnected_vias();

        board::ItemSet unconnected_set = item->get_unconnected_set(route_net_no);
        if (unconnected_set.empty())
        {
            return AutorouteAttemptResult(AutorouteAttemptState::NO_UNCONNECTED_NETS);
        }

        board::ItemSet connected_set = item->get_connected_set(route_net_no);
        board::ItemSet route_start_set;
        board::ItemSet route_dest_set;

        if (contains_plane)
        {
            for (board::Item* current_item : connected_set)
            {
                if (dynamic_cast<board::ConductionArea*>(current_item) != nullptr)
                {
                    return AutorouteAttemptResult(AutorouteAttemptState::CONNECTED_TO_PLANE);
                }
            }
            route_start_set = connected_set;
            route_dest_set = unconnected_set;
        }
        else
        {
            route_start_set = unconnected_set;
            route_dest_set = connected_set;
        }

        router_->set_air_line(
            AutorouteAirlineCalculator::calculate_airline(route_start_set, route_dest_set));

        double max_milliseconds = 100000.0 * std::pow(2.0, ripup_pass_no - 1);
        max_milliseconds = std::min(max_milliseconds, static_cast<double>(INT32_MAX));
        auto time_limit_ms = static_cast<int64_t>(max_milliseconds);

        AutorouteEngine autoroute_engine(
            board,
            autoroute_ctrl.trace_clearance_class_no,
            router_->is_retain_autoroute_database());
        autoroute_engine.set_stoppable(router_->get_thread());
        autoroute_engine.init_connection(route_net_no, router_->get_thread(), time_limit_ms);

        int max_item_id_before_route = board->get_max_generated_id();

        // Board snapshot for strict-DRC rollback (needs T420 deep_copy — skipped until then).
        // Java: byte[] strictDrcBoardSnapshot = isStrictPass ? router.board.serialize(false) : null;

        logger::FRLogger::instance().trace(
            "compare_trace_opt_changed_area_before net=" + std::to_string(route_net_no)
                + ", maxItemId=" + std::to_string(board->get_max_generated_id()));

        AutorouteAttemptResult autoroute_result = autoroute_engine.autoroute_connection(
            route_start_set, route_dest_set, autoroute_ctrl, &ripped_item_list, &ripup_costs);

        if (autoroute_result.state == AutorouteAttemptState::ROUTED)
        {
            int max_item_id_before_opt = board->get_max_generated_id();
            logger::FRLogger::instance().trace(
                "compare_trace_opt_changed_area_before net=" + std::to_string(route_net_no)
                    + ", maxItemId=" + std::to_string(max_item_id_before_opt));

            board->opt_changed_area(
                {},
                nullptr,
                router_->get_trace_pull_tight_accuracy(),
                &autoroute_ctrl.trace_costs,
                router_->get_thread(),
                nullptr,
                TIME_LIMIT_TO_PREVENT_ENDLESS_LOOP);

            int max_item_id_after_opt = board->get_max_generated_id();
            logger::FRLogger::instance().trace(
                "compare_trace_opt_changed_area_after net=" + std::to_string(route_net_no)
                    + ", maxItemId=" + std::to_string(max_item_id_after_opt)
                    + ", delta=" + std::to_string(max_item_id_after_opt - max_item_id_before_opt));
        }

        if ((autoroute_result.state == AutorouteAttemptState::FAILED
                || autoroute_result.state == AutorouteAttemptState::INSERT_ERROR)
            && settings->get_neck_width_um() > 0.0)
        {
            auto necked_result = retry_connection_necked(
                route_net_no,
                autoroute_ctrl,
                current_via_costs,
                route_start_set,
                route_dest_set,
                ripped_item_list,
                ripup_costs,
                ripup_pass_no,
                time_limit_ms);
            if (necked_result.has_value())
            {
                auto strict_result =
                    apply_strict_drc_after_route(route_net_no, max_item_id_before_route, ripup_pass_no);
                if (strict_result.has_value())
                {
                    return *strict_result;
                }
                return *necked_result;
            }
        }

        if (autoroute_result.state == AutorouteAttemptState::ROUTED)
        {
            auto strict_result =
                apply_strict_drc_after_route(route_net_no, max_item_id_before_route, ripup_pass_no);
            if (strict_result.has_value())
            {
                return *strict_result;
            }
        }

        return autoroute_result;
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().error(
            "Error during routing passes: " + std::string(e.what()));
        return AutorouteAttemptResult(AutorouteAttemptState::FAILED);
    }
}

std::optional<AutorouteAttemptResult> AutorouteConnectionRouter::retry_connection_necked(
    int route_net_no,
    const AutorouteControl& original_control,
    int via_costs,
    const board::ItemSet& route_start_set,
    const board::ItemSet& route_dest_set,
    board::ItemSet& ripped_item_list,
    std::map<board::Item*, int>& ripup_costs,
    int ripup_pass_no,
    int64_t time_limit_ms)
{
    board::RoutingBoard* board = router_->get_board();
    settings::RouterSettings* settings = router_->get_settings();
    board::Communication* comm = board->communication();

    int board_resolution = std::max(1, comm != nullptr ? comm->get_resolution() : 1);
    board::Unit comm_unit = comm != nullptr ? comm->get_unit() : board::Unit::MIL;

    // Java: Unit.scale(getNeckWidthUm() * boardResolution, Unit.UM, communication.unit)
    double scaled = board::UnitHelper::scale(
        settings->get_neck_width_um() * board_resolution,
        board::Unit::UM,
        comm_unit);
    int neck_width = static_cast<int>(std::round(scaled));
    int neck_half_width = std::max(1, neck_width / 2);

    // Check whether any active layer is wider than the neck width
    bool narrower_somewhere = false;
    for (int i = 0; i < original_control.layer_count; i++)
    {
        if (original_control.layer_active[i]
            && original_control.trace_half_width[i] > neck_half_width)
        {
            narrower_somewhere = true;
            break;
        }
    }
    if (!narrower_somewhere)
    {
        return std::nullopt;
    }

    AutorouteControl neck_ctrl(
        board, route_net_no, settings, via_costs, router_->get_trace_costs());
    neck_ctrl.ripup_allowed = true;
    neck_ctrl.ripup_costs = router_->get_start_ripup_costs() * ripup_pass_no;
    neck_ctrl.remove_unconnected_vias = router_->is_remove_unconnected_vias();

    for (int i = 0; i < neck_ctrl.layer_count; i++)
    {
        int compensation =
            neck_ctrl.compensated_trace_half_width[i] - neck_ctrl.trace_half_width[i];
        neck_ctrl.trace_half_width[i] =
            std::min(neck_ctrl.trace_half_width[i], neck_half_width);
        neck_ctrl.compensated_trace_half_width[i] =
            neck_ctrl.trace_half_width[i] + compensation;
    }

    AutorouteEngine neck_engine(
        board,
        neck_ctrl.trace_clearance_class_no,
        router_->is_retain_autoroute_database());
    neck_engine.set_stoppable(router_->get_thread());
    neck_engine.init_connection(route_net_no, router_->get_thread(), time_limit_ms);

    AutorouteAttemptResult neck_result = neck_engine.autoroute_connection(
        route_start_set, route_dest_set, neck_ctrl, &ripped_item_list, &ripup_costs);

    if (neck_result.state != AutorouteAttemptState::ROUTED)
    {
        return std::nullopt;
    }

    board->opt_changed_area(
        {},
        nullptr,
        router_->get_trace_pull_tight_accuracy(),
        &neck_ctrl.trace_costs,
        router_->get_thread(),
        nullptr,
        TIME_LIMIT_TO_PREVENT_ENDLESS_LOOP);

    rules::Net* route_net = board->get_rules().get_nets().get(route_net_no);
    logger::FRLogger::instance().info(
        "Necked retry routed net '"
            + (route_net != nullptr ? route_net->get_name() : "#" + std::to_string(route_net_no))
            + "' at " + std::to_string(settings->get_neck_width_um())
            + " um trace width.");

    return neck_result;
}

std::optional<AutorouteAttemptResult> AutorouteConnectionRouter::apply_strict_drc_after_route(
    int route_net_no,
    int max_item_id_before,
    int ripup_pass_no)
{
    bool is_strict_pass = router_->get_settings()->is_strict_drc() || ripup_pass_no >= 3;
    if (!is_strict_pass)
    {
        return std::nullopt;
    }

    auto rejection = BatchAutorouter::enforce_strict_drc(
        router_->get_board(), route_net_no, max_item_id_before);

    if (rejection.has_value())
    {
        logger::FRLogger::instance().trace(
            "AutorouteConnectionRouter.apply_strict_drc: strict_drc_rejection"
                + std::string(", pass=") + std::to_string(ripup_pass_no)
                + ", net=" + std::to_string(route_net_no)
                + ", reason=" + rejection->details);
        // Board snapshot restore (full rollback) needs T420 deep_copy — skipped until then.
        // Java: if (boardSnapshotBeforeRoute != null) router.board = deserialize(snapshot);
    }

    return rejection;
}

} // namespace freerouting::autoroute
