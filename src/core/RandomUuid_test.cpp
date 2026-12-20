#include "core/RandomUuid.h"

#include <gtest/gtest.h>

#include <regex>
#include <set>

namespace freerouting::core {
namespace {

TEST(RandomUuidTest, IsAVersion4UuidString)
{
    const std::regex pattern("[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}");
    std::set<std::string> seen;
    for (int i = 0; i < 200; ++i)
    {
        const std::string uuid = random_uuid();
        EXPECT_TRUE(std::regex_match(uuid, pattern)) << uuid;
        seen.insert(uuid);
    }
    EXPECT_EQ(seen.size(), 200u);
}

TEST(RandomUuidTest, ShortCodeIsTheFirstSixCharactersInUpperCase)
{
    EXPECT_EQ(uuid_short_code("3fa85f64-5717-4562-b3fc-2c963f66afa6"), "3FA85F");
}

} // namespace
} // namespace freerouting::core
