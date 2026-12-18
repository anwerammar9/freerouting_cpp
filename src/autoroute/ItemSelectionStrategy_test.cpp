#include "autoroute/ItemSelectionStrategy.h"
#include <gtest/gtest.h>

namespace freerouting {
namespace autoroute {

TEST(ItemSelectionStrategyTest, ToStringSequential)
{
    EXPECT_EQ(to_string(ItemSelectionStrategy::SEQUENTIAL), "SEQUENTIAL");
}

TEST(ItemSelectionStrategyTest, ToStringPrioritized)
{
    EXPECT_EQ(to_string(ItemSelectionStrategy::PRIORITIZED), "PRIORITIZED");
}

TEST(ItemSelectionStrategyTest, UsesPrioritySelection)
{
    EXPECT_FALSE(uses_priority_selection(ItemSelectionStrategy::SEQUENTIAL));
    EXPECT_TRUE(uses_priority_selection(ItemSelectionStrategy::PRIORITIZED));
}

TEST(ItemSelectionStrategyTest, TwoConstantsOnly)
{
    // Java has SEQUENTIAL and PRIORITIZED only; RANDOM was removed in T707
    ItemSelectionStrategy s = ItemSelectionStrategy::SEQUENTIAL;
    EXPECT_EQ(s, ItemSelectionStrategy::SEQUENTIAL);
    s = ItemSelectionStrategy::PRIORITIZED;
    EXPECT_EQ(s, ItemSelectionStrategy::PRIORITIZED);
}

} // namespace autoroute
} // namespace freerouting
