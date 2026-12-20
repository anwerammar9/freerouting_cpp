#include "datastructures/IdGenerator.h"

#include <gtest/gtest.h>

namespace freerouting::datastructures {
namespace {

/** The smallest implementation of the interface: a counter, as the Java callers expect. */
class CountingIdGenerator : public IdGenerator
{
public:
    int new_id() override { return ++last_; }
    int max_generated_id() const override { return last_; }

private:
    int last_ = 0;
};

TEST(IdGeneratorTest, CallersSeeNewIdsThroughTheInterface)
{
    CountingIdGenerator counter;
    IdGenerator& generator = counter;
    EXPECT_EQ(generator.max_generated_id(), 0);
    EXPECT_EQ(generator.new_id(), 1);
    EXPECT_EQ(generator.new_id(), 2);
    EXPECT_EQ(generator.max_generated_id(), 2);
}

} // namespace
} // namespace freerouting::datastructures
