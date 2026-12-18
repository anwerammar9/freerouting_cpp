#include "settings/Json.h"

#include <gtest/gtest.h>

#include <string>

namespace freerouting::settings {

TEST(JsonTest, ParsesScalars)
{
    EXPECT_TRUE(Json::parse("null").is_null());
    EXPECT_TRUE(Json::parse("true").as_bool());
    EXPECT_FALSE(Json::parse("false").as_bool());
    EXPECT_EQ(Json::parse("42").as_long(), 42);
    EXPECT_EQ(Json::parse("-7").as_long(), -7);
    EXPECT_DOUBLE_EQ(Json::parse("2.5").as_double(), 2.5);
    EXPECT_DOUBLE_EQ(Json::parse("1e3").as_double(), 1000.0);
    EXPECT_EQ(Json::parse("\"hi\"").as_string(), "hi");
}

TEST(JsonTest, ParsesStringsWithEscapes)
{
    const Json value = Json::parse("\"a\\\"b\\\\c\\n\\t\\u0041\"");
    EXPECT_EQ(value.as_string(), "a\"b\\c\n\tA");
}

TEST(JsonTest, ParsesObjectsAndArrays)
{
    const Json value = Json::parse(R"({"a": 1, "b": [true, null, "x"], "c": {"d": 2.5}})");
    ASSERT_TRUE(value.is_object());
    ASSERT_EQ(value.size(), 3u);
    EXPECT_EQ(value.find("a")->as_long(), 1);
    const Json* b = value.find("b");
    ASSERT_NE(b, nullptr);
    ASSERT_TRUE(b->is_array());
    ASSERT_EQ(b->size(), 3u);
    EXPECT_TRUE((*b)[0].as_bool());
    EXPECT_TRUE((*b)[1].is_null());
    EXPECT_EQ((*b)[2].as_string(), "x");
    EXPECT_DOUBLE_EQ(value.find("c")->find("d")->as_double(), 2.5);
    EXPECT_EQ(value.find("missing"), nullptr);
}

TEST(JsonTest, RejectsMalformedInput)
{
    EXPECT_THROW(Json::parse("{"), JsonParseError);
    EXPECT_THROW(Json::parse("{\"a\":}"), JsonParseError);
    EXPECT_THROW(Json::parse("[1,]"), JsonParseError);
    EXPECT_THROW(Json::parse("tru"), JsonParseError);
    EXPECT_THROW(Json::parse("01 trailing"), JsonParseError);
    EXPECT_THROW(Json::parse(""), JsonParseError);
}

TEST(JsonTest, PreservesObjectKeyOrder)
{
    const Json value = Json::parse(R"({"z": 1, "a": 2, "m": 3})");
    const auto& members = value.as_object();
    ASSERT_EQ(members.size(), 3u);
    EXPECT_EQ(members[0].first, "z");
    EXPECT_EQ(members[1].first, "a");
    EXPECT_EQ(members[2].first, "m");
}

TEST(JsonTest, ParserKeepsNumberTextSoIntegersStayIntegers)
{
    EXPECT_EQ(Json::parse("7").number_text(), "7");
    EXPECT_EQ(Json::parse("1.0").number_text(), "1.0");
    EXPECT_EQ(Json::parse("-0.25e2").number_text(), "-0.25e2");
}

TEST(JsonTest, PrettyWriterUsesGsonStyle)
{
    Json object = Json::object();
    object["router"] = Json::object();
    object["router"]["max_passes"] = 9;
    object["router"]["enabled"] = true;
    object["list"] = Json::array();
    object["list"].push_back(1);
    object["list"].push_back(2);

    const std::string expected =
        "{\n"
        "  \"router\": {\n"
        "    \"max_passes\": 9,\n"
        "    \"enabled\": true\n"
        "  },\n"
        "  \"list\": [\n"
        "    1,\n"
        "    2\n"
        "  ]\n"
        "}";
    EXPECT_EQ(object.dump(), expected);
    EXPECT_EQ(Json::object().dump(), "{}");
    EXPECT_EQ(Json::array().dump(), "[]");
}

TEST(JsonTest, CompactWriterHasNoWhitespace)
{
    const Json value = Json::parse(R"({ "a" : [ 1, 2 ] })");
    EXPECT_EQ(value.compact(), "{\"a\":[1,2]}");
}

TEST(JsonTest, RoundTripsThroughText)
{
    const std::string text = R"({"a":[{"b":"x\ny"},null,false],"c":-1.5})";
    const Json first = Json::parse(text);
    const Json second = Json::parse(first.dump());
    EXPECT_EQ(first.compact(), second.compact());
    EXPECT_EQ(first.dump(), second.dump());
}

TEST(JsonTest, EscapesControlCharactersOnWrite)
{
    Json value = std::string("tab\there\nand \"quotes\"");
    EXPECT_EQ(value.dump(), "\"tab\\there\\nand \\\"quotes\\\"\"");
}

} // namespace freerouting::settings
