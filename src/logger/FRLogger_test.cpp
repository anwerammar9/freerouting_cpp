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

} // namespace
} // namespace freerouting::logger
