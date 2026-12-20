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

namespace freerouting {
namespace logger {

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
    void trace(std::string_view method, std::string_view operation, std::string_view message,
               std::string_view impacted_items);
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
};

} // namespace logger
} // namespace freerouting

// Convenience macros
#define FR_LOG_TRACE(msg) freerouting::logger::FRLogger::instance().trace(msg)

// trace() whose arguments are only evaluated when TRACE logging is on (T610b: the maze search built ~100 million
// message strings per board that nobody wrote). The arguments must not have side effects.
#define FR_TRACE(...)                                                                                                  \
    do                                                                                                                 \
    {                                                                                                                  \
        auto& fr_trace_logger_ = freerouting::logger::FRLogger::instance();                                           \
        if (fr_trace_logger_.is_trace_enabled())                                                                       \
        {                                                                                                              \
            fr_trace_logger_.trace(__VA_ARGS__);                                                                       \
        }                                                                                                              \
    } while (0)
#define FR_LOG_DEBUG(msg) freerouting::logger::FRLogger::instance().debug(msg)
#define FR_LOG_INFO(msg) freerouting::logger::FRLogger::instance().info(msg)
#define FR_LOG_WARN(msg) freerouting::logger::FRLogger::instance().warn(msg)
#define FR_LOG_ERROR(msg) freerouting::logger::FRLogger::instance().error(msg)

// trace(...) whose arguments (usually a concatenated message) are only evaluated when trace
// output is on: the routing loops trace a lot, and building the strings cost ~5 % of the run time.
#define FR_TRACE(...)                                                                    \
    do                                                                                   \
    {                                                                                    \
        if (::freerouting::logger::FRLogger::instance().trace_enabled())                 \
            ::freerouting::logger::FRLogger::instance().trace(__VA_ARGS__);              \
    } while (0)

#define FR_TRACE_ENTRY(id) freerouting::logger::FRLogger::instance().trace_entry(id)
#define FR_TRACE_EXIT(id) freerouting::logger::FRLogger::instance().trace_exit(id)