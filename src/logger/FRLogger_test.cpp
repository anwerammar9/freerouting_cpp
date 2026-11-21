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

} // namespace
} // namespace freerouting::logger
