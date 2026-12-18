#include "settings/SettingsFieldTable.h"
#include "settings/Json.h"
#include "settings/RouterSettings.h"
#include "settings/sources/DefaultSettings.h"

#include <gtest/gtest.h>

namespace freerouting::settings {

TEST(SettingsFieldTableTest, SnakeToLowerCamel)
{
    EXPECT_EQ(snake_to_lower_camel("max_passes"), "maxPasses");
    EXPECT_EQ(snake_to_lower_camel("MAX_PASSES"), "maxPasses");
    EXPECT_EQ(snake_to_lower_camel("maxPasses"), "maxPasses");
    EXPECT_EQ(snake_to_lower_camel("max_consecutive_failures_pass1"), "maxConsecutiveFailuresPass1");
}

TEST(SettingsFieldTableTest, SplitPropertyPath)
{
    EXPECT_EQ(split_property_path("router.optimizer.max_passes"),
              (std::vector<std::string>{"router", "optimizer", "max_passes"}));
    EXPECT_EQ(split_property_path("optimizer:max-passes"),
              (std::vector<std::string>{"optimizer", "max", "passes"}));
}

TEST(SettingsFieldTableTest, JavaNumberParsing)
{
    EXPECT_EQ(parse_java_integer<int>("42"), 42);
    EXPECT_EQ(parse_java_integer<int>("-7"), -7);
    EXPECT_EQ(parse_java_integer<int>("+7"), 7);
    EXPECT_THROW(parse_java_integer<int>(" 7"), std::invalid_argument);
    EXPECT_THROW(parse_java_integer<int>("7.0"), std::invalid_argument);
    EXPECT_THROW(parse_java_integer<int>(""), std::invalid_argument);

    EXPECT_DOUBLE_EQ(parse_java_floating<double>(" 2.5 "), 2.5);
    EXPECT_DOUBLE_EQ(parse_java_floating<double>("1e3"), 1000.0);
    EXPECT_DOUBLE_EQ(parse_java_floating<double>("3d"), 3.0);
    EXPECT_THROW(parse_java_floating<double>("abc"), std::invalid_argument);

    EXPECT_TRUE(parse_java_boolean("1"));
    EXPECT_TRUE(parse_java_boolean("TRUE"));
    EXPECT_FALSE(parse_java_boolean("0"));
    EXPECT_FALSE(parse_java_boolean("yes")); // Boolean.parseBoolean
}

TEST(SettingsFieldTableTest, FloatingFormatting)
{
    EXPECT_EQ(format_java_floating(1.0), "1.0");
    EXPECT_EQ(format_java_floating(2.5), "2.5");
    EXPECT_EQ(format_java_floating(0.6F), "0.6");
}

TEST(SettingsFieldTableTest, StringArrayParsingDropsTrailingEmptyTokens)
{
    using Converter = SettingsValueConverter<std::vector<std::string>>;
    EXPECT_TRUE(Converter::parse("  ").empty());
    EXPECT_EQ(Converter::parse("a, ,b,,"), (std::vector<std::string>{"a", "", "b"}));
}

// ---------------------------------------------------------------------------------------------
// Field-table driven JSON (T303)
// ---------------------------------------------------------------------------------------------

TEST(SettingsFieldTableTest, RouterSettingsJsonRoundTrip)
{
    RouterSettings original = sources::DefaultSettings::create_settings();
    original.autorouter.max_passes = 7;
    original.optimizer.max_threads = 4;
    original.strict_drc = true;
    original.job_timeout_string = "02:30:00";

    const Json json = settings_to_json(original);
    ASSERT_TRUE(json.is_object());

    // Apply to a fresh (all-null) instance: only the keys present in the JSON are set.
    RouterSettings restored;
    settings_apply_json(restored, Json::parse(json.dump()));

    EXPECT_EQ(restored.get_max_passes(), 7);
    ASSERT_TRUE(restored.optimizer.max_threads.has_value());
    EXPECT_EQ(*restored.optimizer.max_threads, 4);
    EXPECT_TRUE(restored.is_strict_drc());
    ASSERT_TRUE(restored.job_timeout_string.has_value());
    EXPECT_EQ(*restored.job_timeout_string, "02:30:00");

    // Serialising the restored object reproduces the exact same JSON text.
    EXPECT_EQ(settings_to_json(restored).dump(), json.dump());
}

TEST(SettingsFieldTableTest, JsonSkipsTransientAndUnsetFields)
{
    RouterSettings settings; // every boxed field is unset
    const Json json = settings_to_json(settings);
    ASSERT_TRUE(json.is_object());

    // Java `transient` fields (layers and the per-layer arrays) are never written.
    EXPECT_EQ(json.find("layers"), nullptr);
    // Unset boxed fields are omitted, like Gson with serializeNulls=false.
    EXPECT_EQ(json.find("strict_drc"), nullptr);
    EXPECT_EQ(json.find("result_json"), nullptr);
    // Nested objects are always present (Java constructs them in the field initialisers).
    EXPECT_NE(json.find("autorouter"), nullptr);
    EXPECT_NE(json.find("optimizer"), nullptr);
    EXPECT_NE(json.find("scoring"), nullptr);
}

TEST(SettingsFieldTableTest, ApplyJsonIgnoresUnknownAndTransientKeys)
{
    RouterSettings settings;
    const Json json = Json::parse(R"({"strict_drc": true, "layers": [1, 2], "not_a_field": 5})");
    EXPECT_NO_THROW(settings_apply_json(settings, json));
    EXPECT_TRUE(settings.is_strict_drc());
    // The transient "layers" key is ignored, not applied.
    EXPECT_FALSE(settings.layers.has_value());
}

} // namespace freerouting::settings
