// Java-parity oracle test for the T306 settings source ladder: default < json < dsn < ses < env < cli.
// tests/data/expected/settings/full_ladder.json is produced by running the Java 2.1.0 jar over the
// same inputs, so this test proves the C++ merge order and precedence match the real Java
// implementation end to end (metadata from an actual DSN file included). Regenerate with:
//   java -cp "$JAR:tools/java_ref/build" SettingsMergeOracle
//       tests/data/expected/settings/full_ladder.json tests/data/Issue187-processor.Z80.dsn
//       tests/data/settings_sources/ladder_input.json
//       --env FREEROUTING__ROUTER__AUTOROUTER__MAX_PASSES=102 --env FREEROUTING__ROUTER__SCORING__VIA_COSTS=112
//       --env FREEROUTING__ROUTER__FANOUT__MAX_PASSES=203 --env FREEROUTING__ROUTER__OPTIMIZER__MAX_PASSES=304
//       --arg --router.max_threads=4 --arg --router.autorouter.max_threads=5
//       --arg --router.optimizer.max_threads=3 --arg --router.autorouter.max_passes=103

#include <gtest/gtest.h>

#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "designforms/specctra/BoardReadResult.h"
#include "designforms/specctra/DsnReader.h"
#include "designforms/specctra/RulesReader.h"
#include "settings/Json.h"
#include "settings/RouterSettings.h"
#include "settings/SettingsMerger.h"
#include "settings/sources/DefaultSettings.h"
#include "settings/sources/SettingsSources.h"

namespace freerouting::settings::sources {
namespace {

std::string test_data(const std::string& p_relative)
{
    return std::string(FREEROUTING_TEST_DATA_DIR) + "/" + p_relative;
}

/** Compares the curated fields SettingsMergeOracle.java prints with the merged C++ settings. */
void expect_matches_oracle(const RouterSettings& merged, const std::string& p_expected_json)
{
    // The same effective settings, as computed by the Java jar for the same scenario.
    RouterSettings expected;
    settings_apply_json(expected, Json::parse_file(test_data(p_expected_json)));

    auto expect_equal = [](const char* p_name, const std::optional<int>& p_actual,
                           const std::optional<int>& p_expected) {
        ASSERT_EQ(p_expected.has_value(), p_actual.has_value()) << p_name;
        if (p_expected && p_actual)
        {
            EXPECT_EQ(*p_expected, *p_actual) << p_name;
        }
    };
    auto expect_equal_bool = [](const char* p_name, const std::optional<bool>& p_actual,
                                const std::optional<bool>& p_expected) {
        ASSERT_EQ(p_expected.has_value(), p_actual.has_value()) << p_name;
        if (p_expected && p_actual)
        {
            EXPECT_EQ(*p_expected, *p_actual) << p_name;
        }
    };
    auto expect_equal_string = [](const char* p_name, const std::optional<std::string>& p_actual,
                                  const std::optional<std::string>& p_expected) {
        ASSERT_EQ(p_expected.has_value(), p_actual.has_value()) << p_name;
        if (p_expected && p_actual)
        {
            EXPECT_EQ(*p_expected, *p_actual) << p_name;
        }
    };

    // Top-level RouterSettings fields.
    expect_equal("max_threads", merged.max_threads, expected.max_threads);
    expect_equal_bool("strict_drc", merged.strict_drc, expected.strict_drc);
    expect_equal_bool("vias_allowed", merged.vias_allowed, expected.vias_allowed);
    expect_equal_string("job_timeout_string", merged.job_timeout_string, expected.job_timeout_string);

    // autorouter: enabled from the DSN, max_passes CLI > env > json, max_threads CLI only.
    expect_equal_bool("autorouter.enabled", merged.autorouter.enabled, expected.autorouter.enabled);
    expect_equal("autorouter.max_passes", merged.autorouter.max_passes, expected.autorouter.max_passes);
    expect_equal("autorouter.max_threads", merged.autorouter.max_threads, expected.autorouter.max_threads);

    // optimizer: enabled from the DSN postroute flag (the json says false), max_passes from the env,
    // max_threads from the CLI.
    expect_equal_bool("optimizer.enabled", merged.optimizer.enabled, expected.optimizer.enabled);
    expect_equal("optimizer.max_passes", merged.optimizer.max_passes, expected.optimizer.max_passes);
    expect_equal("optimizer.max_threads", merged.optimizer.max_threads, expected.optimizer.max_threads);

    // fanout: enabled and max_passes only come from the json and the env (the DSN "(fanout off)" is
    // ignored, like in Java).
    expect_equal_bool("fanout.enabled", merged.fanout.enabled, expected.fanout.enabled);
    expect_equal("fanout.max_passes", merged.fanout.max_passes, expected.fanout.max_passes);

    // scoring: via_costs env > DSN > json, the other two from the DSN (json has start_ripup_costs 113).
    expect_equal("scoring.via_costs", merged.scoring.via_costs, expected.scoring.via_costs);
    expect_equal("scoring.plane_via_costs", merged.scoring.plane_via_costs, expected.scoring.plane_via_costs);
    expect_equal("scoring.start_ripup_costs", merged.scoring.start_ripup_costs,
                 expected.scoring.start_ripup_costs);
}

/** Java SettingsMergeOracle scenario: a curated set of int/bool/string fields from every source. */
TEST(SettingsMergeOracleTest, FullLadderMatchesJavaOracle)
{
    std::ifstream dsn_file(test_data("Issue187-processor.Z80.dsn"));
    ASSERT_TRUE(dsn_file.is_open());
    designforms::specctra::BoardReadResult read_result = designforms::specctra::DsnReader::read_metadata(dsn_file);
    auto* success = std::get_if<designforms::specctra::board_read_result::Success>(&read_result);
    ASSERT_NE(nullptr, success);
    ASSERT_TRUE(success->metadata.has_value());
    EXPECT_NE(nullptr, success->metadata->router_settings);

    std::vector<std::shared_ptr<SettingsSource>> sources{
            std::make_shared<DefaultSettings>(), std::make_shared<JsonFileSettings>(test_data("settings_sources/ladder_input.json")),
            std::make_shared<DsnFileSettings>(success->metadata->router_settings, success->metadata->layer_count,
                                              "Issue187-processor.Z80.dsn"),
            std::make_shared<EnvironmentVariablesSource>(std::map<std::string, std::string>{
                    {"FREEROUTING__ROUTER__AUTOROUTER__MAX_PASSES", "102"},
                    {"FREEROUTING__ROUTER__SCORING__VIA_COSTS", "112"},
                    {"FREEROUTING__ROUTER__FANOUT__MAX_PASSES", "203"},
                    {"FREEROUTING__ROUTER__OPTIMIZER__MAX_PASSES", "304"}}),
            std::make_shared<CliSettings>(std::vector<std::string>{"--router.max_threads=4",
                                                                   "--router.autorouter.max_threads=5",
                                                                   "--router.optimizer.max_threads=3",
                                                                   "--router.autorouter.max_passes=103"})};

    const RouterSettings merged = SettingsMerger(sources).merge();
    expect_matches_oracle(merged, "expected/settings/full_ladder.json");
}

// T306a: the RULES file source (40) between the DSN (20) and the environment (55). Regenerate with:
//   java -cp "$JAR:tools/java_ref/build" SettingsMergeOracle tests/data/expected/settings/rules_ladder.json
//       tests/data/Issue107-freq_teiler_200kHz_kicad.dsn tests/data/settings_sources/ladder_input.json
//       --env FREEROUTING__ROUTER__SCORING__PLANE_VIA_COSTS=9 --arg --router.max_threads=4
//       --arg --router.autorouter.max_threads=5 --arg --router.optimizer.max_threads=3
//       --arg --router.autorouter.max_passes=103 --rules tests/data/Issue107-freq_teiler_200kHz_kicad.rules
// The RULES file sets via_costs 50, start_ripup_costs 100 and postroute on over the json and the DSN;
// the environment's plane_via_costs 9 wins over its 5.
TEST(SettingsMergeOracleTest, RulesFileLadderMatchesJavaOracle)
{
    std::ifstream dsn_file(test_data("Issue107-freq_teiler_200kHz_kicad.dsn"));
    ASSERT_TRUE(dsn_file.is_open());
    designforms::specctra::BoardReadResult read_result = designforms::specctra::DsnReader::read_metadata(dsn_file);
    auto* success = std::get_if<designforms::specctra::board_read_result::Success>(&read_result);
    ASSERT_NE(nullptr, success);
    ASSERT_TRUE(success->metadata.has_value());
    std::ifstream rules_file(test_data("Issue107-freq_teiler_200kHz_kicad.rules"), std::ios::binary);
    ASSERT_TRUE(rules_file.is_open());
    std::shared_ptr<RouterSettings> rules_settings = designforms::specctra::RulesReader::read_router_settings(rules_file);
    ASSERT_NE(nullptr, rules_settings);

    std::vector<std::shared_ptr<SettingsSource>> sources{
            std::make_shared<DefaultSettings>(), std::make_shared<JsonFileSettings>(test_data("settings_sources/ladder_input.json")),
            std::make_shared<DsnFileSettings>(success->metadata->router_settings, success->metadata->layer_count,
                                              "Issue107-freq_teiler_200kHz_kicad.dsn"),
            std::make_shared<RulesFileSettings>(rules_settings, "Issue107-freq_teiler_200kHz_kicad.rules"),
            std::make_shared<EnvironmentVariablesSource>(std::map<std::string, std::string>{
                    {"FREEROUTING__ROUTER__SCORING__PLANE_VIA_COSTS", "9"}}),
            std::make_shared<CliSettings>(std::vector<std::string>{"--router.max_threads=4",
                                                                   "--router.autorouter.max_threads=5",
                                                                   "--router.optimizer.max_threads=3",
                                                                   "--router.autorouter.max_passes=103"})};
    const RouterSettings merged = SettingsMerger(sources).merge();
    expect_matches_oracle(merged, "expected/settings/rules_ladder.json");
}

} // namespace
} // namespace freerouting::settings::sources
