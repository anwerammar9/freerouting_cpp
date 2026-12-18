#include "settings/sources/SettingsSources.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "settings/SettingsMerger.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::settings::sources {
namespace {

TEST(CliSettingsTest, SetsOnlyTheGivenRouterFields)
{
    CliSettings cli({"-de", "board.dsn", "-do", "board.ses", "-mp", "5", "-mt", "3", "--router.optimizer.enabled=false"});
    const RouterSettings& s = *cli.get_settings();
    // Java: -mp -> router.max_passes -> autorouter.max_passes (no clamping here).
    EXPECT_EQ(s.autorouter.max_passes.value_or(-1), 5);
    // Java: -mt -> router.max_threads -> the top-level maxThreads (not the optimizer's).
    EXPECT_EQ(s.max_threads.value_or(-1), 3);
    EXPECT_FALSE(s.optimizer.max_threads.has_value());
    EXPECT_FALSE(s.optimizer.enabled.value_or(true));
    // Java: -de + -do force the router on.
    EXPECT_TRUE(s.autorouter.enabled.value_or(false));
    // Untouched fields stay null.
    EXPECT_FALSE(s.fanout.enabled.has_value());
    EXPECT_FALSE(s.scoring.via_costs.has_value());
}

TEST(CliSettingsTest, ExplicitRouterEnabledWinsOverBatchMode)
{
    CliSettings cli({"-de", "board.dsn", "-do", "board.ses", "--router.enabled=false"});
    EXPECT_FALSE(cli.get_settings()->autorouter.enabled.value_or(true));
}

TEST(CliSettingsTest, ImprovementThresholdAndScoringVersionAliases)
{
    CliSettings cli({"-oit", "0.025", "--scoring-version=v1"});
    const RouterSettings& s = *cli.get_settings();
    EXPECT_FLOAT_EQ(s.optimizer.optimization_improvement_threshold.value_or(-1.0f), 2.5f);
    EXPECT_EQ(s.router_scoring.version.value(), RouterScoringVersion::V1_LEGACY);
    EXPECT_EQ(s.optimizer_scoring.version.value(), OptimizerScoringVersion::V1_LEGACY);
}

TEST(EnvironmentVariablesSourceTest, RouterVariablesOnly)
{
    EnvironmentVariablesSource env({{"FREEROUTING__ROUTER__OPTIMIZER__ENABLED", "false"},
                                    {"freerouting__router__max_passes", "12"},
                                    {"FREEROUTING__LOGGING__CONSOLE__LEVEL", "DEBUG"},
                                    {"PATH", "/usr/bin"}});
    const RouterSettings& s = *env.get_settings();
    EXPECT_FALSE(s.optimizer.enabled.value_or(true));
    // The deprecated flat key maps onto autorouter.max_passes.
    EXPECT_EQ(s.autorouter.max_passes.value_or(-1), 12);
    EXPECT_EQ(env.get_parsed_count(), 2);
}

TEST(JsonFileSettingsTest, ReadsTheRouterObjectWithLegacyKeysAndLayers)
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "freerouting_sources_test.json";
    std::ofstream(path.string()) << R"({"router": {"max_passes": 9, "optimizer": {"max_passes": 4},
        "layers": [{"routable": true}, {"routable": false}]}, "logging": {}})";
    JsonFileSettings json(path.string());
    const RouterSettings& s = *json.get_settings();
    EXPECT_EQ(s.autorouter.max_passes.value_or(-1), 9);
    EXPECT_EQ(s.optimizer.max_passes.value_or(-1), 4);
    ASSERT_TRUE(s.layers.has_value());
    ASSERT_EQ(s.layers->size(), 2u);
    EXPECT_FALSE(s.layers->at(1).routable.value_or(true));
    std::filesystem::remove(path);

    // A missing file contributes nothing.
    JsonFileSettings missing((std::filesystem::temp_directory_path() / "does_not_exist_freerouting.json").string());
    EXPECT_FALSE(missing.get_settings()->autorouter.max_passes.has_value());
}

TEST(DsnFileSettingsTest, SeedsTheLayerArraysFromTheLayerCount)
{
    auto extracted = std::make_shared<RouterSettings>();
    extracted->scoring.via_costs = 33;
    DsnFileSettings dsn(extracted, 4, "board.dsn");
    EXPECT_EQ(dsn.get_settings()->scoring.via_costs.value_or(-1), 33);
    EXPECT_EQ(dsn.get_settings()->get_layer_count(), 4);

    DsnFileSettings empty(nullptr, 2, "board.dsn");
    EXPECT_EQ(empty.get_settings()->get_layer_count(), 2);
    EXPECT_FALSE(empty.get_settings()->scoring.via_costs.has_value());
}

// Java priority order: Default 0 < json 10 < DSN 20 < environment 55 < CLI 60.
TEST(SettingsSourcesMergeTest, HigherPriorityWins)
{
    auto dsn_settings = std::make_shared<RouterSettings>();
    dsn_settings->scoring.via_costs = 33;
    dsn_settings->autorouter.max_passes = 7;
    SettingsMerger merger(std::vector<std::shared_ptr<SettingsSource>>{
        std::make_shared<CliSettings>(std::vector<std::string>{"-mp", "5"}),
        std::make_shared<DefaultSettings>(),
        std::make_shared<EnvironmentVariablesSource>(std::map<std::string, std::string>{
            {"FREEROUTING__ROUTER__SCORING__VIA_COSTS", "44"}}),
        std::make_shared<DsnFileSettings>(dsn_settings, 2, "board.dsn")});
    const RouterSettings merged = merger.merge();
    EXPECT_EQ(merged.autorouter.max_passes.value_or(-1), 5);   // CLI over DSN
    EXPECT_EQ(merged.scoring.via_costs.value_or(-1), 44);      // environment over DSN
    EXPECT_TRUE(merged.fanout.enabled.value_or(false));        // from DefaultSettings
}

// Full ladder including the SES placeholder (Java SesFileSettings contributes nothing; the file
// carries no router settings) and the not-yet-ported RULES slot between SES and the environment.
TEST(SettingsSourcesMergeTest, FullLadderWithSesPlaceholder)
{
    auto dsn_settings = std::make_shared<RouterSettings>();
    dsn_settings->scoring.via_costs = 33;
    dsn_settings->strict_drc = true;
    std::ofstream((std::filesystem::temp_directory_path() / "freerouting_sources_ladder.json").string())
            << R"({"router": {"scoring": {"via_costs": 11}, "max_threads": 7}, "logging": {}})";
    SettingsMerger merger(std::vector<std::shared_ptr<SettingsSource>>{
            std::make_shared<JsonFileSettings>(
                    (std::filesystem::temp_directory_path() / "freerouting_sources_ladder.json").string()),
            std::make_shared<DsnFileSettings>(dsn_settings, 2, "board.dsn"),
            std::make_shared<SesFileSettings>("board.ses"),
            std::make_shared<EnvironmentVariablesSource>(std::map<std::string, std::string>{
                    {"FREEROUTING__ROUTER__SCORING__VIA_COSTS", "44"}}),
            std::make_shared<CliSettings>(std::vector<std::string>{"--router.scoring.via_costs=55"}),
            std::make_shared<DefaultSettings>()});
    const RouterSettings merged = merger.merge();
    EXPECT_EQ(merged.scoring.via_costs.value_or(-1), 55); // CLI over environment over DSN over json
    EXPECT_TRUE(merged.strict_drc.value_or(false));       // DSN over json (json has no strict_drc)
    EXPECT_EQ(merged.max_threads.value_or(-1), 7);        // json (the CLI does not set it)
    EXPECT_EQ(merged.get_layer_count(), 2);               // DSN layer count, not disturbed by SES
    std::filesystem::remove(std::filesystem::temp_directory_path() / "freerouting_sources_ladder.json");
}

// T306a: RulesFileSettings (40) sits between SES (30) and the environment (55); ApiSettings (70) wins.
TEST(RulesFileSettingsTest, RulesOverDsnAndApiOverEverything)
{
    auto dsn_settings = std::make_shared<RouterSettings>();
    dsn_settings->scoring.via_costs = 33;
    dsn_settings->scoring.plane_via_costs = 3;
    dsn_settings->autorouter.max_passes = 7;
    auto rules_settings = std::make_shared<RouterSettings>();
    rules_settings->scoring.via_costs = 50;
    rules_settings->scoring.plane_via_costs = 5;
    auto api_settings = std::make_shared<RouterSettings>();
    api_settings->scoring.via_costs = 90;
    RulesFileSettings rules(rules_settings, "board.rules");
    EXPECT_EQ(rules.get_priority(), 40);
    EXPECT_EQ(rules.get_source_name(), "RULES file: board.rules");
    SettingsMerger merger(std::vector<std::shared_ptr<SettingsSource>>{
        std::make_shared<ApiSettings>(api_settings),
        std::make_shared<RulesFileSettings>(rules_settings, "board.rules"),
        std::make_shared<DsnFileSettings>(dsn_settings, 2, "board.dsn"),
        std::make_shared<DefaultSettings>()});
    const RouterSettings merged = merger.merge();
    EXPECT_EQ(merged.scoring.via_costs.value_or(-1), 90);      // API over RULES
    EXPECT_EQ(merged.scoring.plane_via_costs.value_or(-1), 5); // RULES over DSN
    EXPECT_EQ(merged.autorouter.max_passes.value_or(-1), 7);   // DSN (RULES does not set it)
}

TEST(RulesFileSettingsTest, NullSettingsContributeNothing)
{
    RulesFileSettings rules(nullptr, "missing.rules");
    EXPECT_FALSE(rules.get_settings()->scoring.via_costs.has_value());
    ApiSettings api(nullptr);
    EXPECT_EQ(api.get_priority(), 70);
    EXPECT_FALSE(api.get_settings()->autorouter.max_passes.has_value());
}

} // namespace
} // namespace freerouting::settings::sources
