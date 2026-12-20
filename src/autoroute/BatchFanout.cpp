#include "autoroute/BatchFanout.h"

#include <chrono>
#include <cstdio>
#include <limits>

#include "autoroute/AutorouteAttemptResult.h"
#include "autoroute/AutorouteAttemptState.h"
#include "autoroute/BatchAutorouter.h"
#include "board/Communication.h"
#include "board/Component.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "board/Unit.h"
#include "datastructures/Stoppable.h"
#include "datastructures/TimeLimit.h"
#include "datastructures/Timespan.h"
#include "logger/FRLogger.h"
#include "rules/BoardRules.h"
#include "rules/Net.h"
#include "rules/NetClass.h"
#include "rules/ViaRule.h"
#include "settings/RouterSettings.h"

namespace freerouting::autoroute {

namespace {

/** Java System.currentTimeMillis(). */
int64_t current_time_millis()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string format_percentage(double p_value)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.1f", p_value);
    return buffer;
}

std::string pin_point_text(const board::Pin* p_pin)
{
    return p_pin->get_center().to_string();
}

} // namespace

// ---------------------------------------------------------------------------------------------
// Inner classes (Java BatchFanout.Component and Component.Pin)
// ---------------------------------------------------------------------------------------------

struct BatchFanout::SortedPin
{
    board::Pin* board_pin = nullptr;
    double distance_to_component_center = 0.0;
    double distance_to_closest_on_net = 0.0;
    int surroundings_density = 0;
};

struct BatchFanout::SortedComponent
{
    board::Component* board_component = nullptr;
    int smd_pin_count = 0;
    /** The center of gravity of all SMD pins of this component. */
    geometry::planar::FloatPoint gravity_center_of_smd_pins;
    std::string pin_sorting_order;
    /** Java SortedSet<Pin> ordered by Pin.compareTo. */
    std::vector<SortedPin> smd_pins;
};

namespace {

/** Java Component.Pin.compareTo. */
int compare_pins(const std::string& p_order, const BatchFanout* /*unused*/, double p_dist_center_1,
                 double p_dist_center_2, double p_closest_1, double p_closest_2, int p_density_1,
                 int p_density_2, int p_pin_index_1, int p_pin_index_2)
{
    int result = 0;
    if (p_order == "inner_first")
    {
        const double delta_dist = p_dist_center_1 - p_dist_center_2;
        if (delta_dist > 0)
        {
            result = 1;
        }
        else if (delta_dist < 0)
        {
            result = -1;
        }
    }
    else if (p_order == "outer_first")
    {
        const double delta_dist = p_dist_center_1 - p_dist_center_2;
        if (delta_dist > 0)
        {
            result = -1;
        }
        else if (delta_dist < 0)
        {
            result = 1;
        }
    }
    else if (p_order == "distanceToClosestOnNet")
    {
        const double delta = p_closest_1 - p_closest_2;
        if (delta > 0)
        {
            result = 1;
        }
        else if (delta < 0)
        {
            result = -1;
        }
    }
    else if (p_order == "surroundingsDensity")
    {
        const int delta = p_density_2 - p_density_1; // densest first
        if (delta > 0)
        {
            result = 1;
        }
        else if (delta < 0)
        {
            result = -1;
        }
    }
    if (result == 0)
    {
        result = p_pin_index_1 - p_pin_index_2;
    }
    return result;
}

} // namespace

// ---------------------------------------------------------------------------------------------
// EscapeStatistics
// ---------------------------------------------------------------------------------------------

BatchFanout::EscapeStatistics BatchFanout::EscapeStatistics::from_board_statistics(
    const core::scoring::BoardStatistics& p_stats)
{
    EscapeStatistics result;
    result.total_smd_pins = p_stats.fanout_total_smd_pins();
    result.escaped_count = p_stats.fanout_escaped_count();
    result.escaped_percentage = result.total_smd_pins > 0
        ? (result.escaped_count * 100.0) / result.total_smd_pins
        : 0.0;
    return result;
}

std::string BatchFanout::EscapeStatistics::to_string() const
{
    return std::to_string(escaped_count) + "/" + std::to_string(total_smd_pins) + " ("
        + format_percentage(escaped_percentage) + "%)";
}

// ---------------------------------------------------------------------------------------------
// Construction (Java 35-80)
// ---------------------------------------------------------------------------------------------

BatchFanout::BatchFanout(board::RoutingBoard* p_board, settings::RouterSettings* p_settings,
                         datastructures::Stoppable* p_thread)
    : thread_(p_thread)
    , routing_board_(p_board)
    , settings_(p_settings)
{
    const std::string sorting_order = p_settings->fanout.pin_sorting_order.value_or("outer_first");
    // Filter out SMD pins that belong to no net — they don't need fanout and would inflate total
    // pin counts and escape statistics.
    std::vector<board::Pin*> board_smd_pin_list_with_nets;
    for (board::Pin* pin : routing_board_->get_smd_pins())
    {
        if (pin->net_count() > 0)
        {
            board_smd_pin_list_with_nets.push_back(pin);
        }
    }
    const std::vector<board::Pin*> all_board_pins = routing_board_->get_pins();
    const double resolution = routing_board_->communication() != nullptr
        ? routing_board_->communication()->get_resolution(board::Unit::UM)
        : 1.0;
    const double max_dist = 20000.0 * resolution; // 20.0 mm in coordinate units

    const board::Components* components = routing_board_->components();
    const int component_count = components != nullptr ? components->component_count() : 0;
    for (int i = 1; i <= component_count; ++i)
    {
        board::Component* current_board_component = components->get(i);
        if (current_board_component == nullptr)
        {
            continue;
        }
        SortedComponent component;
        component.board_component = current_board_component;
        component.pin_sorting_order = sorting_order;

        // Calculate the center of gravity of all SMD pins of this component.
        std::vector<board::Pin*> current_pin_list;
        const int component_id = current_board_component->get_id();
        for (board::Pin* current_board_pin : board_smd_pin_list_with_nets)
        {
            if (current_board_pin->get_component_no() == component_id)
            {
                current_pin_list.push_back(current_board_pin);
            }
        }
        double x = 0;
        double y = 0;
        for (board::Pin* current_pin : current_pin_list)
        {
            const geometry::planar::FloatPoint current_point = current_pin->get_center().to_float();
            x += current_point.x;
            y += current_point.y;
        }
        component.smd_pin_count = static_cast<int>(current_pin_list.size());
        if (component.smd_pin_count > 0)
        {
            x /= component.smd_pin_count;
            y /= component.smd_pin_count;
        }
        component.gravity_center_of_smd_pins = geometry::planar::FloatPoint(x, y);

        // Calculate the sorted SMD pins of this component.
        for (board::Pin* current_board_pin : current_pin_list)
        {
            SortedPin pin;
            pin.board_pin = current_board_pin;
            const geometry::planar::FloatPoint pin_location = current_board_pin->get_center().to_float();
            pin.distance_to_component_center = pin_location.distance(component.gravity_center_of_smd_pins);

            double min_distance = std::numeric_limits<double>::max();
            const int net_number = current_board_pin->net_count() > 0 ? current_board_pin->get_net_no(0) : 0;
            if (net_number > 0)
            {
                for (board::Pin* other_pin : all_board_pins)
                {
                    if (other_pin != current_board_pin && other_pin->contains_net(net_number))
                    {
                        const double dist = pin_location.distance(other_pin->get_center().to_float());
                        if (dist < min_distance)
                        {
                            min_distance = dist;
                        }
                    }
                }
            }
            pin.distance_to_closest_on_net = min_distance;

            int density = 0;
            for (board::Pin* other_pin : board_smd_pin_list_with_nets)
            {
                if (other_pin != current_board_pin
                    && pin_location.distance(other_pin->get_center().to_float()) <= max_dist)
                {
                    ++density;
                }
            }
            pin.surroundings_density = density;

            // Java TreeSet.add: an element comparing equal to an existing one is not added.
            auto position = component.smd_pins.begin();
            bool duplicate = false;
            for (; position != component.smd_pins.end(); ++position)
            {
                const int cmp = compare_pins(sorting_order, this, pin.distance_to_component_center,
                                             position->distance_to_component_center,
                                             pin.distance_to_closest_on_net, position->distance_to_closest_on_net,
                                             pin.surroundings_density, position->surroundings_density,
                                             pin.board_pin->get_pin_no(), position->board_pin->get_pin_no());
                if (cmp == 0)
                {
                    duplicate = true;
                    break;
                }
                if (cmp < 0)
                {
                    break;
                }
            }
            if (!duplicate)
            {
                component.smd_pins.insert(position, pin);
            }
        }

        if (component.smd_pin_count > 0)
        {
            // Java Component.compareTo: more SMD pins first, then the smaller component id.
            auto position = sorted_components_.begin();
            bool duplicate = false;
            for (; position != sorted_components_.end(); ++position)
            {
                int cmp;
                const int compare_value = component.smd_pin_count - position->smd_pin_count;
                if (compare_value > 0)
                {
                    cmp = -1;
                }
                else if (compare_value < 0)
                {
                    cmp = 1;
                }
                else
                {
                    cmp = component.board_component->get_id() - position->board_component->get_id();
                }
                if (cmp == 0)
                {
                    duplicate = true;
                    break;
                }
                if (cmp < 0)
                {
                    break;
                }
            }
            if (!duplicate)
            {
                sorted_components_.insert(position, std::move(component));
            }
        }
    }

    int pin_count = 0;
    int already_connected = 0;
    for (const SortedComponent& component : sorted_components_)
    {
        pin_count += component.smd_pin_count;
        for (const SortedPin& pin : component.smd_pins)
        {
            // A pin is already connected if its unconnected set is empty — same logic as
            // RoutingBoard::fanout().
            const int net_number = pin.board_pin->get_net_no(0);
            if (pin.board_pin->get_unconnected_set(net_number).empty())
            {
                ++already_connected;
            }
        }
    }
    total_smd_pin_count_ = pin_count;
    already_connected_pin_count_ = already_connected;
}

// ---------------------------------------------------------------------------------------------
// fanoutBoard (Java 81-165)
// ---------------------------------------------------------------------------------------------

BatchFanout::FanoutRunSummary BatchFanout::fanout_board(board::RoutingBoard* p_board,
                                                        settings::RouterSettings* p_settings,
                                                        datastructures::Stoppable* p_thread,
                                                        const FanoutProgressListener& p_progress_listener)
{
    BatchFanout fanout_instance(p_board, p_settings, p_thread);
    const int64_t fanout_start = current_time_millis();
    if (p_settings->fanout.timeout_string)
    {
        const auto timeout_seconds = datastructures::parse_timespan_string(*p_settings->fanout.timeout_string);
        if (timeout_seconds)
        {
            fanout_instance.deadline_ms_ = fanout_start + *timeout_seconds * 1000;
        }
    }
    const int max_passes = p_settings->fanout.max_passes.value_or(20);
    constexpr int stagnation_pass_limit = 3;
    int completed_passes = 0;
    long long previous_board_state = std::numeric_limits<long long>::min();
    int identical_passes = 0;
    uint64_t last_board_hash = p_board->state_hash();
    for (int i = 0; i < max_passes; ++i)
    {
        if (fanout_instance.deadline_ms_ && current_time_millis() >= *fanout_instance.deadline_ms_)
        {
            fanout_instance.is_timed_out_ = true;
            logger::FRLogger::instance().info("Fanout stage timed out before starting pass #" + std::to_string(i + 1));
            break;
        }
        if (p_settings->fanout.max_items && *p_settings->fanout.max_items > 0
            && fanout_instance.total_items_fanouted >= *p_settings->fanout.max_items)
        {
            break;
        }
        const int routed_count = fanout_instance.fanout_pass(i, p_progress_listener);
        ++completed_passes;
        if (routed_count == 0)
        {
            break;
        }
        // Oscillation detector: a fanout cycle where pins keep ripping each other's escapes
        // alternates between two board states while the per-pass outcome repeats exactly.
        const long long board_state =
            (static_cast<long long>(routed_count) << 32) ^ static_cast<long long>(p_board->get_vias().size());
        if (board_state == previous_board_state)
        {
            ++identical_passes;
            if (identical_passes >= stagnation_pass_limit)
            {
                logger::FRLogger::instance().info("Fanout stopped after " + std::to_string(completed_passes)
                                                  + " passes: no progress for " + std::to_string(stagnation_pass_limit)
                                                  + " consecutive passes.");
                break;
            }
        }
        else
        {
            identical_passes = 0;
            previous_board_state = board_state;
        }
        if (fanout_instance.is_timed_out_)
        {
            break;
        }
        // Java compares BasicBoard.getHash() strings; the C++ board state hash plays that role.
        const uint64_t current_board_hash = p_board->state_hash();
        if (current_board_hash == last_board_hash)
        {
            break;
        }
        last_board_hash = current_board_hash;
    }
    core::scoring::BoardStatistics stats(p_board, "", false); // Java: (board, null, false)
    FanoutRunSummary summary;
    summary.completed_pass_count = completed_passes;
    summary.total_duration_millis = std::max<int64_t>(0, current_time_millis() - fanout_start);
    summary.escape_statistics = EscapeStatistics::from_board_statistics(stats);
    summary.is_timed_out = fanout_instance.is_timed_out_;
    return summary;
}

// ---------------------------------------------------------------------------------------------
// fanoutPass (Java 166-527)
// ---------------------------------------------------------------------------------------------

int BatchFanout::fanout_pass(int p_pass_no, const FanoutProgressListener& p_progress_listener)
{
    logger::FRLogger& log = logger::FRLogger::instance();
    const int64_t pass_start = current_time_millis();
    int pins_to_go = total_smd_pin_count_;
    int routed_count = 0;
    int not_routed_count = 0;
    int insert_error_count = 0;
    const int vias_before_pass = static_cast<int>(routing_board_->get_vias().size());
    const int ripup_costs = settings_->get_start_ripup_costs() * (p_pass_no + 1);

    const long long base_millis_per_pin = settings_->fanout.max_milliseconds_per_pin.value_or(10000LL);
    const bool ripup_allowed = settings_->fanout.ripup_allowed.value_or(true);
    // Negative ripup costs signal "no ripup" to RoutingBoard::fanout().
    const int effective_ripup_costs = ripup_allowed ? ripup_costs : -1;

    log.trace("BatchFanout.fanout_pass", "pass_start",
              "pass=" + std::to_string(p_pass_no + 1) + ", totalPins=" + std::to_string(total_smd_pin_count_)
                  + ", alreadyConnected=" + std::to_string(already_connected_pin_count_)
                  + ", pinsToFanout=" + std::to_string(total_smd_pin_count_ - already_connected_pin_count_)
                  + ", ripupCosts=" + std::to_string(effective_ripup_costs)
                  + ", baseMillisPerPin=" + std::to_string(base_millis_per_pin),
              "");

    last_progress_update_ms_ = 0; // Java progressThrottler.reset()
    // Java builds these statistics unconditionally; they are only consumed by the listener.
    std::optional<core::scoring::BoardStatistics> progress_stats;
    if (p_progress_listener)
    {
        progress_stats.emplace(routing_board_);
    }
    EscapeStatistics initial_escape;
    initial_escape.total_smd_pins = total_smd_pin_count_;
    publish_progress(p_progress_listener, p_pass_no, ripup_costs, pins_to_go, routed_count, not_routed_count,
                     insert_error_count, 0, initial_escape, false, pass_start,
                     progress_stats ? &*progress_stats : nullptr);

    bool max_limit_reached = false;
    int already_connected_count = 0;
    for (const SortedComponent& current_component : sorted_components_)
    {
        for (const SortedPin& current_pin : current_component.smd_pins)
        {
            if (settings_->fanout.max_items && *settings_->fanout.max_items > 0
                && total_items_fanouted >= *settings_->fanout.max_items)
            {
                log.info("Max items limit reached (" + std::to_string(*settings_->fanout.max_items)
                         + "). Stopping fanout.");
                max_limit_reached = true;
                break;
            }
            // Java: new TimeLimit((int) maxMilliseconds); the double -> int cast saturates.
            const double max_milliseconds = static_cast<double>(base_millis_per_pin) * (p_pass_no + 1);
            const int64_t time_limit_ms = max_milliseconds >= static_cast<double>(std::numeric_limits<int>::max())
                ? std::numeric_limits<int>::max()
                : static_cast<int64_t>(static_cast<int>(max_milliseconds));
            datastructures::TimeLimit time_limit(time_limit_ms);
            board::Pin* board_pin = current_pin.board_pin;
            const std::string full_pin_name =
                current_component.board_component->get_name() + "-" + board_pin->name().value_or("null");
            const int net_number = board_pin->get_net_no(0);
            const int target_count = static_cast<int>(board_pin->get_unconnected_set(net_number).size());

            const rules::Net* net = routing_board_->get_rules().get_nets().get(net_number);
            if (net != nullptr)
            {
                const rules::NetClass* net_class = net->get_net_class();
                const rules::ViaRule* via_rule = net_class != nullptr ? net_class->get_via_rule() : nullptr;
                const rules::ViaRule* first_board_via_rule = routing_board_->get_rules().get_default_via_rule();
                const bool has_board_vias = first_board_via_rule != nullptr && first_board_via_rule->via_count() > 0;
                const bool fallback_allowed = settings_->fanout.fallback_to_board_vias.value_or(false) && has_board_vias;
                const bool can_use_vias = (via_rule != nullptr && via_rule->via_count() > 0) || fallback_allowed;
                if (!can_use_vias)
                {
                    log.debug("BatchFanout: skipping pin " + full_pin_name
                              + " because its net class has no vias defined and fallback is disabled/unavailable.");
                    --pins_to_go;
                    continue;
                }
            }

            log.trace("BatchFanout.fanout_pass", "pin_start",
                      "pin=" + full_pin_name + ", net=" + std::to_string(net_number) + ", targetCount="
                          + std::to_string(target_count) + ", center=" + pin_point_text(board_pin)
                          + ", layer=" + std::to_string(board_pin->first_layer()) + ", pass="
                          + std::to_string(p_pass_no + 1),
                      full_pin_name);

            const int max_item_id_before_fanout = routing_board_->get_max_generated_id();
            routing_board_->start_marking_changed_area();
            const auto pin_start = std::chrono::steady_clock::now();
            AutorouteAttemptResult current_result =
                routing_board_->fanout(board_pin, settings_, effective_ripup_costs, thread_, &time_limit);
            const long long pin_duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                                  std::chrono::steady_clock::now() - pin_start)
                                                  .count();

            if (current_result.state == AutorouteAttemptState::ROUTED)
            {
                const std::optional<AutorouteAttemptResult> fanout_drc_rejection =
                    BatchAutorouter::enforce_strict_drc(routing_board_, net_number, max_item_id_before_fanout);
                if (fanout_drc_rejection)
                {
                    log.trace("BatchFanout.fanout_pass", "fanout_via_reverted",
                              "pin=" + full_pin_name + ", net=" + std::to_string(net_number) + ", reason="
                                  + fanout_drc_rejection->details,
                              full_pin_name);
                    current_result = *fanout_drc_rejection;
                }
            }

            const std::string detail_text = current_result.details.empty() ? "no detail" : current_result.details;
            switch (current_result.state)
            {
                case AutorouteAttemptState::ROUTED:
                    ++routed_count;
                    ++total_items_fanouted;
                    log.trace("BatchFanout.fanout_pass", "pin_routed",
                              "pin=" + full_pin_name + ", net=" + std::to_string(net_number) + ", durationMs="
                                  + std::to_string(pin_duration_ms) + ", targetCount=" + std::to_string(target_count),
                              full_pin_name);
                    break;
                case AutorouteAttemptState::ALREADY_CONNECTED:
                    ++already_connected_count;
                    log.trace("BatchFanout.fanout_pass", "pin_already_connected",
                              "pin=" + full_pin_name + ", net=" + std::to_string(net_number) + ", targetCount="
                                  + std::to_string(target_count) + ", detail=" + current_result.details,
                              full_pin_name);
                    break;
                case AutorouteAttemptState::FAILED:
                    ++not_routed_count;
                    ++total_items_fanouted;
                    log.trace("BatchFanout.fanout_pass", "pin_failed",
                              "pin=" + full_pin_name + ", net=" + std::to_string(net_number) + ", targetCount="
                                  + std::to_string(target_count) + ", durationMs=" + std::to_string(pin_duration_ms)
                                  + ", detail=" + detail_text,
                              full_pin_name);
                    break;
                case AutorouteAttemptState::INSERT_ERROR:
                    ++insert_error_count;
                    ++total_items_fanouted;
                    log.trace("BatchFanout.fanout_pass", "pin_insert_error",
                              "pin=" + full_pin_name + ", net=" + std::to_string(net_number) + ", detail=" + detail_text,
                              full_pin_name);
                    break;
                case AutorouteAttemptState::NO_UNCONNECTED_NETS:
                    log.trace("BatchFanout.fanout_pass", "pin_no_unconnected_nets",
                              "pin=" + full_pin_name + ", net=" + std::to_string(net_number) + ", detail="
                                  + current_result.details,
                              full_pin_name);
                    break;
                default:
                    log.trace("BatchFanout.fanout_pass", "pin_other_state",
                              "pin=" + full_pin_name + ", net=" + std::to_string(net_number) + ", state="
                                  + std::to_string(static_cast<int>(current_result.state)) + ", detail="
                                  + current_result.details,
                              full_pin_name);
                    break;
            }
            --pins_to_go;
            const int extra_vias_this_pass =
                std::max(0, static_cast<int>(routing_board_->get_vias().size()) - vias_before_pass);
            maybe_publish_progress(p_progress_listener, p_pass_no, ripup_costs, pins_to_go, routed_count,
                                   not_routed_count, insert_error_count, extra_vias_this_pass, false, pass_start,
                                   progress_stats ? &*progress_stats : nullptr);
            const bool timed_out = deadline_ms_ && current_time_millis() >= *deadline_ms_;
            if (timed_out)
            {
                log.info("Fanout stage timed out.");
                is_timed_out_ = true;
            }
            if (timed_out || (thread_ != nullptr && thread_->is_stop_auto_router_requested())) // Java 442
            {
                core::scoring::BoardStatistics pass_stats(routing_board_, "", false);
                publish_progress(p_progress_listener, p_pass_no, ripup_costs, pins_to_go, routed_count,
                                 not_routed_count, insert_error_count, extra_vias_this_pass,
                                 EscapeStatistics::from_board_statistics(pass_stats), true, pass_start, &pass_stats);
                return routed_count;
            }
        }
        if (max_limit_reached)
        {
            break;
        }
    }
    const int extra_vias_this_pass = std::max(0, static_cast<int>(routing_board_->get_vias().size()) - vias_before_pass);
    extra_vias_total_ += extra_vias_this_pass;
    core::scoring::BoardStatistics pass_stats(routing_board_, "", false);
    const EscapeStatistics escape_stats = EscapeStatistics::from_board_statistics(pass_stats);

    const int64_t pass_duration_ms = current_time_millis() - pass_start;
    log.trace("BatchFanout.fanout_pass", "pass_end",
              "pass=" + std::to_string(p_pass_no + 1) + ", durationMs=" + std::to_string(pass_duration_ms)
                  + ", routed=" + std::to_string(routed_count) + ", notRouted=" + std::to_string(not_routed_count)
                  + ", insertErrors=" + std::to_string(insert_error_count) + ", alreadyConnected="
                  + std::to_string(already_connected_count) + ", escaped=" + std::to_string(escape_stats.escaped_count)
                  + "/" + std::to_string(escape_stats.total_smd_pins) + " ("
                  + format_percentage(escape_stats.escaped_percentage) + "%)",
              "");

    if (!p_progress_listener)
    {
        log.info("fanout pass: " + std::to_string(p_pass_no + 1) + ", routed: " + std::to_string(routed_count)
                 + ", not routed: " + std::to_string(not_routed_count) + ", errors: "
                 + std::to_string(insert_error_count) + ", extra vias: +" + std::to_string(extra_vias_this_pass)
                 + ", escaped SMD pins: " + std::to_string(escape_stats.escaped_count) + "/"
                 + std::to_string(escape_stats.total_smd_pins) + " ("
                 + format_percentage(escape_stats.escaped_percentage) + "%)");
    }
    last_not_routed_count_ = not_routed_count;
    publish_progress(p_progress_listener, p_pass_no, ripup_costs, pins_to_go, routed_count, not_routed_count,
                     insert_error_count, extra_vias_this_pass, escape_stats, true, pass_start, &pass_stats);
    return routed_count;
}

// ---------------------------------------------------------------------------------------------
// Progress publishing (Java 528-599)
// ---------------------------------------------------------------------------------------------

void BatchFanout::maybe_publish_progress(const FanoutProgressListener& p_listener, int p_pass_no,
                                         int p_ripup_costs, int p_pins_to_go, int p_routed_count,
                                         int p_not_routed_count, int p_insert_error_count,
                                         int p_extra_vias_this_pass, bool p_pass_completed, int64_t p_pass_start,
                                         core::scoring::BoardStatistics* p_progress_stats)
{
    // Java ProgressThrottler(1000).shouldUpdate().
    bool should_update = false;
    const int64_t now = current_time_millis();
    if (last_progress_update_ms_ == 0 || now - last_progress_update_ms_ >= 1000)
    {
        last_progress_update_ms_ = now;
        should_update = true;
    }
    if (p_pass_completed || should_update)
    {
        // Mid-pass interim updates use a lightweight empty escape statistics placeholder.
        EscapeStatistics interim_escape;
        interim_escape.total_smd_pins = total_smd_pin_count_;
        if (p_progress_stats != nullptr)
        {
            p_progress_stats->set_via_and_trace_total_counts(static_cast<int>(routing_board_->get_vias().size()),
                                                            static_cast<int>(routing_board_->get_traces().size()));
        }
        publish_progress(p_listener, p_pass_no, p_ripup_costs, p_pins_to_go, p_routed_count, p_not_routed_count,
                         p_insert_error_count, p_extra_vias_this_pass, interim_escape, p_pass_completed, p_pass_start,
                         p_progress_stats);
    }
}

void BatchFanout::publish_progress(const FanoutProgressListener& p_listener, int p_pass_no, int p_ripup_costs,
                                   int p_pins_to_go, int p_routed_count, int p_not_routed_count,
                                   int p_insert_error_count, int p_extra_vias_this_pass,
                                   const EscapeStatistics& p_escape_statistics, bool p_pass_completed,
                                   int64_t p_pass_start, const core::scoring::BoardStatistics* p_board_statistics)
{
    if (!p_listener)
    {
        return;
    }
    FanoutPassStatus status;
    status.pass_no = p_pass_no + 1;
    status.ripup_costs = p_ripup_costs;
    status.total_pins = total_smd_pin_count_;
    status.pins_to_go = p_pins_to_go;
    status.routed_count = p_routed_count;
    status.not_routed_count = p_not_routed_count;
    status.insert_error_count = p_insert_error_count;
    status.extra_vias_this_pass = p_extra_vias_this_pass;
    status.extra_vias_total = extra_vias_total_ + p_extra_vias_this_pass;
    status.pass_duration_millis = std::max<int64_t>(0, current_time_millis() - p_pass_start);
    status.board_statistics = p_board_statistics;
    status.pass_completed = p_pass_completed;
    status.escape_statistics = p_escape_statistics;
    p_listener(status);
}

} // namespace freerouting::autoroute
