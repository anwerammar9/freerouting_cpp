#pragma once

// Port of app.freerouting.debug.DebugControl: pausing, stepping, fast forward and the per-event delay
// of the routing engine, driven by the DebugSettings (single_step_execution, trace_insertion_delay,
// filter_by_net, operation_filters). FRLogger::trace(method, operation, message, items, points)
// asks it whether a trace event is interesting (logger::TraceDebugHook).
//
// Java reads Freerouting.globalSettings.debugSettings; the C++ instance is given the settings with
// set_settings() (Freerouting::main does it). With no settings, check() returns false like Java's
// null check, and is_interested() permits every net.

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "logger/FRLogger.h"
#include "settings/DebugSettings.h"

namespace freerouting::debug {

class DebugControl final : public logger::TraceDebugHook
{
public:
    /** Java DebugControl.DebugStateListener: notified when execution is paused or resumed. */
    class DebugStateListener
    {
    public:
        virtual ~DebugStateListener() = default;
        virtual void on_debug_state_changed(bool p_is_paused) = 0;
    };

    /** Java getInstance(). */
    static DebugControl& instance();

    /**
     * C++ only: the settings Java reads from Freerouting.globalSettings.debugSettings (nullptr for
     * Java's null). Also installs this instance as the FRLogger trace hook and tells FRLogger
     * whether the 4-argument trace calls have to run even with TRACE logging off: Java check()
     * returns false at once unless single stepping or a delay is on. The settings must outlive the
     * instance or be replaced before they die; call set_settings again after changing them.
     */
    void set_settings(const settings::DebugSettings* p_settings);
    const settings::DebugSettings* get_settings() const { return settings_.load(); }

    /** Java addDebugStateListener. The listener is not owned. */
    void add_debug_state_listener(DebugStateListener* p_listener);

    /** Java reset(): starts paused when single stepping is enabled. */
    void reset();
    /** Java resetDebugState(): leaves fast forward and clears the step history. */
    void reset_debug_state();
    /** Java convertToFastForward(): when paused, run until the net number changes. */
    void convert_to_fast_forward();
    /** Java shouldContinueRewind(targetNetNo). */
    bool should_continue_rewind(int p_target_net_no);
    /** Java popLastStepNet(): -1 when there is no step. */
    int pop_last_step_net();
    /** Java peekLastStepNet(): -1 when there is no step. */
    int peek_last_step_net();

    /** Java isInterested(impactedItems): the net of "Net #N" passes the net filter. */
    bool is_interested(std::string_view p_impacted_items) const override;

    /** Java check(operation, impactedItems). */
    bool check(std::string_view p_operation, std::string_view p_impacted_items) override;

    /**
     * Java check(operation, netNumber, netName): filters, sleeps trace_insertion_delay ms and, when
     * single stepping, blocks while paused. p_operation / p_net_name std::nullopt for Java null.
     */
    bool check(const std::optional<std::string_view>& p_operation, int p_net_number,
               const std::optional<std::string>& p_net_name);

    /** Java pause(). */
    void pause();
    /** Java resume() (Play). */
    void resume();
    /** Java next(): a single step; only has an effect when paused. */
    void next();
    /** Java isPaused(). */
    bool is_paused() const { return is_paused_.load(); }

    /** Java getNetNumber(impactedItems): the number after the first "Net #", or -1. */
    static int get_net_number(std::string_view p_impacted_items);

private:
    DebugControl() = default;

    void notify_listeners();
    bool is_interested_in_operation(std::string_view p_operation) const;

    std::atomic<const settings::DebugSettings*> settings_{nullptr};

    std::atomic<bool> is_paused_{false};
    std::atomic<bool> should_step_{false};
    std::atomic<bool> is_fast_forwarding_{false};

    // Java's java.util.Stack is synchronized; history_mutex_ stands in for it.
    std::vector<int> step_net_history_;
    std::mutex history_mutex_;

    std::mutex lock_;
    std::condition_variable lock_cv_;

    std::vector<DebugStateListener*> listeners_;
    std::mutex listeners_mutex_;

    std::atomic<int> current_net_number_{-1};
};

} // namespace freerouting::debug
