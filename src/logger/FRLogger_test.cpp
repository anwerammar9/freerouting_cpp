#include "logger/FRLogger.h"

#include <gtest/gtest.h>

#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace freerouting::logger {
namespace {

// T618 (TSan on Issue558): the optimizer workers log concurrently, and the console timestamp used
// std::localtime, whose result buffer is shared by all threads. Every line must keep a well-formed
// "[yyyy-MM-dd HH:mm:ss.SSS]" stamp; the build-tsan run of this test reports the race if it comes back.
TEST(FRLoggerTest, ConcurrentLinesKeepTheirTimestamp)
{
    FRLogger& logger = FRLogger::instance();
    logger.enable_logging();
    logger.set_log_level(LogLevel::Info);

    constexpr int kThreads = 8;
    constexpr int kLinesPerThread = 50;
    testing::internal::CaptureStdout();
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t)
    {
        threads.emplace_back([&logger, t] {
            for (int i = 0; i < kLinesPerThread; ++i)
            {
                logger.info("worker " + std::to_string(t) + " line " + std::to_string(i));
            }
        });
    }
    for (std::thread& thread : threads)
    {
        thread.join();
    }
    const std::string output = testing::internal::GetCapturedStdout();
    logger.clear_entries();

    const std::regex line_pattern(R"(\[\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3}\] INFO : worker \d+ line \d+)");
    std::istringstream lines(output);
    std::string line;
    int count = 0;
    while (std::getline(lines, line))
    {
        EXPECT_TRUE(std::regex_match(line, line_pattern)) << line;
        ++count;
    }
    EXPECT_EQ(count, kThreads * kLinesPerThread);
}

// T610b: FR_TRACE builds its message only when TRACE logging is on (the maze search built ~10^8 unused
// strings per board); with TRACE on it writes like trace().
TEST(FRLoggerTest, FrTraceEvaluatesItsMessageOnlyWhenTraceIsOn)
{
    FRLogger& logger = FRLogger::instance();
    logger.enable_logging();
    int built = 0;
    auto message = [&built] {
        ++built;
        return std::string("maze step");
    };

    logger.set_log_level(LogLevel::Info);
    EXPECT_FALSE(logger.is_trace_enabled());
    FR_TRACE(message());
    EXPECT_EQ(built, 0);

    logger.set_log_level(LogLevel::Trace);
    EXPECT_TRUE(logger.is_trace_enabled());
    testing::internal::CaptureStdout();
    FR_TRACE(message());
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_EQ(built, 1);
    EXPECT_NE(output.find("maze step"), std::string::npos) << output;

    logger.disable_logging();
    EXPECT_FALSE(logger.is_trace_enabled());
    FR_TRACE(message());
    EXPECT_EQ(built, 1);

    logger.enable_logging();
    logger.set_log_level(LogLevel::Info);
    logger.clear_entries();
}


// Java FRLogger.trace(method, operation, message, impactedItems, impactedPoints) (T625b): the
// DebugControl check decides whether the event reaches the trace event listeners.
class FakeDebugHook final : public TraceDebugHook
{
public:
    bool is_interested(std::string_view p_items) const override { return p_items.find("Net #1") != std::string_view::npos; }
    bool check(std::string_view p_operation, std::string_view) override
    {
        ++checks;
        return p_operation == "insert_trace";
    }
    int checks = 0;
};

class RecordingListener final : public TraceEventListener
{
public:
    void on_trace_event(const TraceEvent& p_event) override { events.push_back(p_event); }
    std::vector<TraceEvent> events;
};

TEST(FRLoggerTest, GranularTracePublishesInterestingEventsToListeners)
{
    FRLogger& logger = FRLogger::instance();
    FakeDebugHook hook;
    RecordingListener listener;
    logger.set_trace_debug_hook(&hook);
    logger.add_trace_event_listener(&listener);

    EXPECT_TRUE(logger.trace("Inserter", "insert_trace", "done", "Net #1,Trace #5"));
    EXPECT_FALSE(logger.trace("Inserter", "remove_trace", "done", "Net #1"));
    ASSERT_EQ(listener.events.size(), 1u);
    EXPECT_EQ(listener.events[0].get_method(), "Inserter");
    EXPECT_EQ(listener.events[0].get_operation(), "insert_trace");
    EXPECT_EQ(listener.events[0].get_message(), "done");
    EXPECT_EQ(listener.events[0].get_impacted_items(), "Net #1,Trace #5");
    EXPECT_TRUE(listener.events[0].get_impacted_points().empty());

    logger.remove_trace_event_listener(&listener);
    EXPECT_TRUE(logger.trace("Inserter", "insert_trace", "again", "Net #1"));
    EXPECT_EQ(listener.events.size(), 1u);
    EXPECT_EQ(hook.checks, 3); // Java asks DebugControl.check whatever the log level

    logger.set_trace_debug_hook(nullptr);
    EXPECT_FALSE(logger.trace("Inserter", "insert_trace", "no hook", "Net #1"));
}

TEST(FRLoggerTest, GranularTraceLinesAreFilteredByTheDebugHook)
{
    FRLogger& logger = FRLogger::instance();
    FakeDebugHook hook;
    logger.enable_logging();
    logger.set_log_level(LogLevel::Trace);
    logger.set_granular_trace_enabled(true);
    logger.set_trace_debug_hook(&hook);

    testing::internal::CaptureStdout();
    logger.trace("M", "op", "kept", "Net #1");
    logger.trace("M", "op", "dropped", "Net #2");
    logger.trace("M", "op", "no items", "");
    const std::string output = testing::internal::GetCapturedStdout();

    logger.set_trace_debug_hook(nullptr);
    logger.set_granular_trace_enabled(false);
    logger.set_log_level(LogLevel::Info);

    EXPECT_NE(output.find("[M] [op] kept: Net #1"), std::string::npos);
    EXPECT_EQ(output.find("dropped"), std::string::npos);
    EXPECT_NE(output.find("[M] [op] no items: "), std::string::npos);
}

TEST(FRLoggerTest, FrTraceRunsWhileDebugChecksAreActive)
{
    FRLogger& logger = FRLogger::instance();
    FakeDebugHook hook;
    logger.set_log_level(LogLevel::Info);
    logger.set_trace_debug_hook(&hook);

    FR_TRACE("M", "insert_trace", "off", "Net #1");
    EXPECT_EQ(hook.checks, 0);
    logger.set_debug_checks_active(true);
    FR_TRACE("M", "insert_trace", "on", "Net #1");
    EXPECT_EQ(hook.checks, 1);

    logger.set_debug_checks_active(false);
    logger.set_trace_debug_hook(nullptr);
}

} // namespace
} // namespace freerouting::logger
