#include "core/ProgressThrottler.h"

#include <gtest/gtest.h>

#include <cstdint>

namespace freerouting::core {
namespace {

TEST(ProgressThrottlerTest, FirstCallPassesThenOncePerInterval)
{
    std::int64_t now = 50000;
    ProgressThrottler throttler(1000, [&now] { return now; });
    EXPECT_TRUE(throttler.should_update());
    now += 999;
    EXPECT_FALSE(throttler.should_update());
    now += 1;
    EXPECT_TRUE(throttler.should_update()); // exactly the interval: Java >=
    now += 500;
    EXPECT_FALSE(throttler.should_update());
    now += 2000;
    EXPECT_TRUE(throttler.should_update());
}

TEST(ProgressThrottlerTest, ResetLetsTheNextCallPass)
{
    std::int64_t now = 50000;
    ProgressThrottler throttler(1000, [&now] { return now; });
    EXPECT_TRUE(throttler.should_update());
    now += 10;
    EXPECT_FALSE(throttler.should_update());
    throttler.reset();
    EXPECT_TRUE(throttler.should_update());
}

TEST(ProgressThrottlerTest, SystemClockConstructorPassesTheFirstCall)
{
    ProgressThrottler throttler(60000);
    EXPECT_TRUE(throttler.should_update());
    EXPECT_FALSE(throttler.should_update());
}

} // namespace
} // namespace freerouting::core
