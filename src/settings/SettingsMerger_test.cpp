#include "settings/SettingsMerger.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>

#include "settings/sources/DefaultSettings.h"

namespace freerouting::settings {

namespace {

/**
 * Test source. The template parameter makes each instantiation a distinct concrete class, which
 * add_or_replace_sources needs: Java replaces a source when its class matches, so three sources of
 * the same C++ class would collapse into one.
 */
template <int Tag>
class FakeSettingsSource : public SettingsSource
{
public:
    FakeSettingsSource(std::string p_name, int p_priority, std::shared_ptr<RouterSettings> p_settings)
        : name_(std::move(p_name))
        , priority_(p_priority)
        , settings_(std::move(p_settings))
    {
    }

    std::shared_ptr<RouterSettings> get_settings() override { return settings_; }
    std::string get_source_name() const override { return name_; }
    int get_priority() const override { return priority_; }

private:
    std::string name_;
    int priority_;
    std::shared_ptr<RouterSettings> settings_;
};

std::shared_ptr<RouterSettings> settings_setting_via_costs(int p_via_costs)
{
    auto settings = std::make_shared<RouterSettings>();
    settings->scoring.via_costs = p_via_costs;
    return settings;
}

} // namespace

TEST(SettingsMergerTest, EmptySourcesReturnDefaults)
{
    SettingsMerger merger;
    const RouterSettings merged = merger.merge();
    // Java returns a bare `new RouterSettings()` (no validate) when there are no sources.
    EXPECT_EQ(merged.get_max_passes(), 0);
    EXPECT_EQ(merged.get_via_costs(), 1);
}

TEST(SettingsMergerTest, PriorityOverlapAppliesHigherPriorityLast)
{
    auto base = std::make_shared<RouterSettings>(sources::DefaultSettings::create_settings());
    auto mid = std::make_shared<RouterSettings>();
    mid->scoring.via_costs = 77;
    auto high = std::make_shared<RouterSettings>();
    high->autorouter.max_passes = 9;

    SettingsMerger merger;
    // Register out of order on purpose: merge() must sort by priority.
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<2>>("cli", 60, high));
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<0>>("defaults", 0, base));
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<1>>("json", 10, mid));

    const RouterSettings merged = merger.merge();
    EXPECT_EQ(merged.get_via_costs(), 77);       // overridden by priority 10
    EXPECT_EQ(merged.get_plane_via_costs(), 5);  // default survives
    EXPECT_EQ(merged.get_max_passes(), 9);       // set by priority 60
    EXPECT_EQ(merged.get_start_ripup_costs(), 100);
}

TEST(SettingsMergerTest, NullSettingsSourceIsSkipped)
{
    auto empty = std::make_shared<RouterSettings>();
    empty->strict_drc = false; // all null except nothing meaningful

    auto real = std::make_shared<RouterSettings>();
    real->autorouter.max_passes = 3;

    SettingsMerger merger;
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<0>>("none", 0, nullptr));
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<1>>("real", 10, real));
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<2>>("empty", 5, empty));

    const RouterSettings merged = merger.merge();
    EXPECT_EQ(merged.get_max_passes(), 3);
    EXPECT_FALSE(merged.is_strict_drc());
}

TEST(SettingsMergerTest, AddOrReplaceUsesConcreteClass)
{
    SettingsMerger merger;
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<0>>(
        "first", 0, settings_setting_via_costs(1)));
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<0>>(
        "second", 0, settings_setting_via_costs(2)));
    // Same concrete class -> replaced, not appended.
    ASSERT_EQ(merger.sources().size(), 1u);
    EXPECT_EQ(merger.merge().get_via_costs(), 2);

    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<1>>(
        "third", 0, settings_setting_via_costs(3)));
    EXPECT_EQ(merger.sources().size(), 2u);
}

TEST(SettingsMergerTest, ValidateRunsOnMergedSettings)
{
    auto out_of_range = std::make_shared<RouterSettings>();
    out_of_range->autorouter.max_passes = 99999; // > 9999 and != INT_MAX -> reset to 0

    SettingsMerger merger;
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<0>>("bad", 0, out_of_range));
    EXPECT_EQ(merger.merge().get_max_passes(), 0);
}

TEST(SettingsMergerTest, CloneKeepsSources)
{
    SettingsMerger merger;
    merger.add_or_replace_source(std::make_shared<FakeSettingsSource<0>>(
        "defaults", 0, settings_setting_via_costs(50)));
    const SettingsMerger copy = merger.clone();
    ASSERT_EQ(copy.sources().size(), 1u);
    EXPECT_EQ(copy.merge().get_via_costs(), 50);
}

TEST(SettingsMergerTest, ConstructorFromSourceList)
{
    std::vector<std::shared_ptr<SettingsSource>> sources = {
        std::make_shared<FakeSettingsSource<0>>("defaults", 0,
                                                 std::make_shared<RouterSettings>(
                                                     sources::DefaultSettings::create_settings())),
        std::make_shared<FakeSettingsSource<1>>("cli", 60, settings_setting_via_costs(123)),
    };
    SettingsMerger merger(sources);
    EXPECT_EQ(merger.sources().size(), 2u);
    EXPECT_EQ(merger.merge().get_via_costs(), 123);
}

} // namespace freerouting::settings
