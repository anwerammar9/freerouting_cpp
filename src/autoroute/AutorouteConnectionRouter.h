#pragma once

#include <cstdint>
#include <map>
#include <optional>

#include "autoroute/AutorouteAttemptResult.h"
#include "board/ItemSet.h"

namespace freerouting::board {
class Item;
}

namespace freerouting::autoroute {

class AutorouteControl;
class BatchAutorouter;

/**
 * Executes one autoroute connection, including necked retry and strict-DRC recovery.
 * Port of Java app.freerouting.autoroute.pipeline.AutorouteConnectionRouter.
 */
class AutorouteConnectionRouter {
public:
    explicit AutorouteConnectionRouter(BatchAutorouter* router);

    /**
     * Routes item for routeNetNo. Ripped items are collected in ripped_item_list.
     * Port of Java AutorouteConnectionRouter.route (lines 30-167).
     */
    AutorouteAttemptResult route(
        board::Item* item,
        int route_net_no,
        board::ItemSet& ripped_item_list,
        std::map<board::Item*, int>& ripup_costs,
        int ripup_pass_no);

private:
    static constexpr int TIME_LIMIT_TO_PREVENT_ENDLESS_LOOP = 1000;

    BatchAutorouter* router_;

    /**
     * Retries the connection at a narrower trace width (neck width from settings).
     * Returns nullopt when not applicable or retry failed.
     * Port of Java AutorouteConnectionRouter.retryConnectionNecked (lines 168-247).
     */
    std::optional<AutorouteAttemptResult> retry_connection_necked(
        int route_net_no,
        const AutorouteControl& original_control,
        int via_costs,
        const board::ItemSet& route_start_set,
        const board::ItemSet& route_dest_set,
        board::ItemSet& ripped_item_list,
        std::map<board::Item*, int>& ripup_costs,
        int ripup_pass_no,
        int64_t time_limit_ms);

    /**
     * Strict-DRC check after routing: removes new items that violate clearance.
     * Returns nullopt when the connection is clean (keep it); result when it was ripped.
     * Port of Java AutorouteConnectionRouter.applyStrictDrcAfterRoute (lines 249-270).
     */
    std::optional<AutorouteAttemptResult> apply_strict_drc_after_route(
        int route_net_no,
        int max_item_id_before,
        int ripup_pass_no);
};

} // namespace freerouting::autoroute
