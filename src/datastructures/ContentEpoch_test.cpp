#include "datastructures/ContentEpoch.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <set>
#include <thread>
#include <vector>

using freerouting::datastructures::next_content_epoch;

TEST(ContentEpochTest, NeverZeroAndStrictlyIncreasingPerThread)
{
    std::uint64_t prev = next_content_epoch();
    EXPECT_NE(prev, 0u);
    for (int i = 0; i < 200000; ++i) // crosses several blocks
    {
        const std::uint64_t curr = next_content_epoch();
        EXPECT_GT(curr, prev);
        prev = curr;
    }
}

TEST(ContentEpochTest, UniqueAcrossThreads)
{
    constexpr int kThreads = 4;
    constexpr int kPerThread = 100000;
    std::vector<std::vector<std::uint64_t>> drawn(kThreads);
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t)
    {
        threads.emplace_back([&drawn, t] {
            drawn[t].reserve(kPerThread);
            for (int i = 0; i < kPerThread; ++i)
            {
                drawn[t].push_back(next_content_epoch());
            }
        });
    }
    for (std::thread& thread : threads)
    {
        thread.join();
    }
    std::set<std::uint64_t> all;
    for (const auto& numbers : drawn)
    {
        all.insert(numbers.begin(), numbers.end());
    }
    EXPECT_EQ(all.size(), static_cast<std::size_t>(kThreads * kPerThread));
}
