#pragma once

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "logger/TraceEventListener.h"

namespace freerouting {
namespace logger {

/**
 * C++ only: what FRLogger.trace(method, operation, ...) asks of debug.DebugControl (Java calls
 * DebugControl.getInstance() directly; the debug library sits above the logger, so it registers
 * itself here instead).
 */
class TraceDebugHook
{
public:
    virtual ~TraceDebugHook() = default;
    /** Java DebugControl.isInterested(impactedItems). */
    virtual bool is_interested(std::string_view p_impacted_items) const = 0;
    /** Java DebugControl.check(operation, impactedItems). */
    virtual bool check(std::string_view p_operation, std::string_view p_impacted_items) = 0;
};

enum class LogLevel
{
    Trace,
    Debug,
    Info,
    Warn,
    Error
};

struct LogEntry
{
    std::chrono::steady_clock::time_point timestamp;
    LogLevel level;
    std::string message;
    std::optional<std::string> topic;
    std::optional<std::string> exception;
};

class FRLogger
{
public:
    static FRLogger& instance();

    void set_log_level(LogLevel level);
    void set_log_level(std::string_view level_str);
    void disable_logging();
    void enable_logging();

    void trace(std::string_view msg);
    /**
     * Java trace(method, operation, message, impactedItems, impactedPoints): writes
     * "[method] [operation] message: items" when granular tracing is on and the items are empty or
     * interest DebugControl, then asks DebugControl.check and hands an interesting event to the
     * trace event listeners. Returns whether the event was interesting.
     */
    bool trace(std::string_view method, std::string_view operation, std::string_view message,
               std::string_view impacted_items, const TraceEvent::Points& impacted_points = {});

    /** Java addTraceEventListener. The listener is not owned. */
    void add_trace_event_listener(TraceEventListener* p_listener);
    /** Java removeTraceEventListener (removes the first registration, like List.remove). */
    void remove_trace_event_listener(TraceEventListener* p_listener);

    /** C++ only: the DebugControl that trace() consults (nullptr: none, check() is false). */
    void set_trace_debug_hook(TraceDebugHook* p_hook) { trace_debug_hook_.store(p_hook); }
    /**
     * C++ only: true while DebugControl.check can return true (single stepping or a delay). FR_TRACE
     * then calls trace() even when TRACE output is off, as Java always does.
     */
    void set_debug_checks_active(bool p_active) { debug_checks_active_.store(p_active); }
    bool debug_checks_active() const { return debug_checks_active_.load(std::memory_order_relaxed); }
    void debug(std::string_view msg);
    void info(std::string_view msg);
    void warn(std::string_view msg);
    void error(std::string_view msg);
    void set_granular_trace_enabled(bool enabled);
    bool is_granular_trace_enabled() const;

    void trace_entry(std::string_view perf_id);
    double trace_exit(std::string_view perf_id);

    bool is_enabled() const;
    /** True when trace() would write: lets hot code skip building the message (FR_TRACE). */
    bool trace_enabled() const
    {
        return enabled_.load(std::memory_order_relaxed)
            && log_level_.load(std::memory_order_relaxed) <= LogLevel::Trace;
    }
    LogLevel current_level() const;

    /** True when a trace() message would be written (logging on and level TRACE). Cheap: two relaxed loads. */
    bool is_trace_enabled() const
    {
        return enabled_.load(std::memory_order_relaxed)
            && log_level_.load(std::memory_order_relaxed) == LogLevel::Trace;
    }

    const std::vector<LogEntry>& entries() const;
    void clear_entries();

    static std::string format_duration(double total_seconds);
    static std::string format_score(float score, int incomplete, int violations);

private:
    FRLogger() = default;

    void log(LogLevel level, std::string_view msg);

    std::string get_timestamp() const;
    std::string level_to_string(LogLevel level) const;

    std::atomic<bool> enabled_{true};
    std::atomic<LogLevel> log_level_{LogLevel::Info};
    std::atomic<bool> granular_trace_enabled_{false};

    std::unordered_map<int64_t, std::chrono::steady_clock::time_point> perf_data_;
    mutable std::mutex perf_mutex_;

    std::vector<LogEntry> entries_;
    mutable std::mutex entries_mutex_;

    std::atomic<TraceDebugHook*> trace_debug_hook_{nullptr};
    std::atomic<bool> debug_checks_active_{false};
    // Java CopyOnWriteArrayList: trace() publishes to a copy taken under the mutex.
    std::vector<TraceEventListener*> trace_event_listeners_;
    mutable std::mutex trace_event_listeners_mutex_;
};

} // namespace logger
} // namespace freerouting

// Convenience macros
#define FR_LOG_TRACE(msg) freerouting::logger::FRLogger::instance().trace(msg)

#define FR_LOG_DEBUG(msg) freerouting::logger::FRLogger::instance().debug(msg)
#define FR_LOG_INFO(msg) freerouting::logger::FRLogger::instance().info(msg)
#define FR_LOG_WARN(msg) freerouting::logger::FRLogger::instance().warn(msg)
#define FR_LOG_ERROR(msg) freerouting::logger::FRLogger::instance().error(msg)

// trace(...) whose arguments (usually a concatenated message) are only evaluated when trace
// output is on or DebugControl can act on the event: the routing loops trace a lot, and building
// the strings cost ~5 % of the run time (T610b). The arguments must not have side effects.
#define FR_TRACE(...)                                                                    \
    do                                                                                   \
    {                                                                                    \
        auto& fr_trace_logger_ = ::freerouting::logger::FRLogger::instance();            \
        if (fr_trace_logger_.trace_enabled() || fr_trace_logger_.debug_checks_active())  \
            fr_trace_logger_.trace(__VA_ARGS__);                                         \
    } while (0)

#define FR_TRACE_ENTRY(id) freerouting::logger::FRLogger::instance().trace_entry(id)
#define FR_TRACE_EXIT(id) freerouting::logger::FRLogger::instance().trace_exit(id)