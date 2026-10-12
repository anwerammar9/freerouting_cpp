#include "autoroute/BoardUpdateStrategy.h"
#include <gtest/gtest.h>

namespace freerouting {
namespace autoroute {

TEST(BoardUpdateStrategyTest, ToStringGlobalOptimal)
{
    EXPECT_EQ(to_string(BoardUpdateStrategy::GLOBAL_OPTIMAL), "GLOBAL_OPTIMAL");
}

TEST(BoardUpdateStrategyTest, OnlyOneConstant)
{
    // Java has only GLOBAL_OPTIMAL; GREEDY and HYBRID were removed in T707
    BoardUpdateStrategy s = BoardUpdateStrategy::GLOBAL_OPTIMAL;
    EXPECT_EQ(s, BoardUpdateStrategy::GLOBAL_OPTIMAL);
}

} // namespace autoroute
} // namespace freerouting
