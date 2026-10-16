#include "datastructures/Timespan.h"

#include <gtest/gtest.h>

namespace freerouting::datastructures {

TEST(TimespanTest, ConvertsToTheIsoDurationFormatLikeJava)
{
    EXPECT_EQ(convert_from_timespan_to_duration_format("12:00:00"), "PT12H00M00S");
    EXPECT_EQ(convert_from_timespan_to_duration_format("05:30"), "PT05M30S");
    EXPECT_EQ(convert_from_timespan_to_duration_format("90"), "PT90S");
    // Java split(":") drops trailing empty parts; four parts produce just "PT".
    EXPECT_EQ(convert_from_timespan_to_duration_format("1:"), "PT1S");
    EXPECT_EQ(convert_from_timespan_to_duration_format("1:2:3:4"), "PT");
}

TEST(TimespanTest, ParsesHoursMinutesAndSeconds)
{
    EXPECT_EQ(parse_timespan_string("12:00:00"), 43200);
    EXPECT_EQ(parse_timespan_string("01:30:00"), 5400);
    EXPECT_EQ(parse_timespan_string("05:30"), 330);
    EXPECT_EQ(parse_timespan_string("90"), 90);
    EXPECT_EQ(parse_timespan_string("0"), 0);
    // Fractions are allowed on the seconds only; getSeconds() floors.
    EXPECT_EQ(parse_timespan_string("1.9"), 1);
    EXPECT_EQ(parse_timespan_string("-1.5"), -2);
    EXPECT_EQ(parse_timespan_string("-30"), -30);
}

TEST(TimespanTest, RejectsWhatDurationParseRejects)
{
    EXPECT_FALSE(parse_timespan_string("").has_value());
    EXPECT_FALSE(parse_timespan_string("   ").has_value());
    EXPECT_FALSE(parse_timespan_string("abc").has_value());
    EXPECT_FALSE(parse_timespan_string("1.5:00:00").has_value());
    EXPECT_FALSE(parse_timespan_string("1:2:3:4").has_value());
    // The old C++ optimizer helper read "30s" / "2m" as unit suffixes; Java does not.
    EXPECT_FALSE(parse_timespan_string("30s").has_value());
    EXPECT_FALSE(parse_timespan_string("2m").has_value());
}

} // namespace freerouting::datastructures
