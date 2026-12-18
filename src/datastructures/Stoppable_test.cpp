#include "datastructures/Stoppable.h"

#include <gtest/gtest.h>

namespace freerouting::datastructures {

TEST(StoppableTest, InitiallyNotStopped)
{
    Stoppable s;
    EXPECT_FALSE(s.is_stop_requested());
}

TEST(StoppableTest, RequestStopSetsFlag)
{
    Stoppable s;
    s.request_stop();
    EXPECT_TRUE(s.is_stop_requested());
}

TEST(StoppableTest, MultipleRequestsIdempotent)
{
    Stoppable s;
    s.request_stop();
    s.request_stop();
    EXPECT_TRUE(s.is_stop_requested());
}

// Java StoppableThread: StopRequestState NONE / AUTO_ROUTER_ONLY / ALL.
TEST(StoppableTest, AutoRouterStopDoesNotStopEverything)
{
    Stoppable s;
    s.request_stop_auto_router();
    EXPECT_TRUE(s.is_stop_auto_router_requested());
    EXPECT_FALSE(s.is_stop_requested());
}

TEST(StoppableTest, FullStopAlsoStopsTheAutoRouter)
{
    Stoppable s;
    EXPECT_FALSE(s.is_stop_auto_router_requested());
    s.request_stop();
    EXPECT_TRUE(s.is_stop_auto_router_requested());
}

TEST(StoppableTest, AutoRouterStopDoesNotDowngradeAFullStop)
{
    Stoppable s;
    s.request_stop();
    s.request_stop_auto_router();
    EXPECT_TRUE(s.is_stop_requested());
}

TEST(StoppableTest, FullStopUpgradesAnAutoRouterStop)
{
    Stoppable s;
    s.request_stop_auto_router();
    s.request_stop();
    EXPECT_TRUE(s.is_stop_requested());
}

} // namespace freerouting::datastructures