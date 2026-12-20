#include "board/ItemIdGenerator.h"

#include <gtest/gtest.h>

namespace freerouting::board {
namespace {

TEST(ItemIdGeneratorTest, StartsAtOneAndCountsUp)
{
    ItemIdGenerator generator;
    EXPECT_EQ(generator.max_generated_id(), 0);
    for (int i = 1; i <= 100; ++i)
    {
        EXPECT_EQ(generator.new_id(), i);
    }
    EXPECT_EQ(generator.max_generated_id(), 100);
    EXPECT_EQ(generator.wrap_around_count(), 0);
}

TEST(ItemIdGeneratorTest, IsAnIdGenerator)
{
    ItemIdGenerator generator;
    datastructures::IdGenerator& as_interface = generator;
    EXPECT_EQ(as_interface.new_id(), 1);
    EXPECT_EQ(as_interface.max_generated_id(), 1);
}

// Java 2.1: newId() at MAX_ID counts a wrap and starts again at 1 (the 1.x generator only warned
// and went on past MAX_ID).
TEST(ItemIdGeneratorTest, WrapsAroundToOneAtMaxId)
{
    ItemIdGenerator generator;
    generator.set_last_generated_id(ItemIdGenerator::MAX_ID - 1);
    EXPECT_EQ(generator.new_id(), ItemIdGenerator::MAX_ID);
    EXPECT_EQ(generator.wrap_around_count(), 0);
    EXPECT_EQ(generator.new_id(), 1);
    EXPECT_EQ(generator.wrap_around_count(), 1);
    EXPECT_EQ(generator.max_generated_id(), 1);
    EXPECT_EQ(generator.new_id(), 2);
}

} // namespace
} // namespace freerouting::board
