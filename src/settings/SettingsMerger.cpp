#include "settings/SettingsMerger.h"

#include <algorithm>
#include <typeinfo>

#include "logger/FRLogger.h"

namespace freerouting::settings {

SettingsMerger::SettingsMerger(std::vector<std::shared_ptr<SettingsSource>> p_sources)
{
    add_or_replace_sources(p_sources);
}

void SettingsMerger::add_or_replace_source(std::shared_ptr<SettingsSource> p_source)
{
    if (!p_source)
    {
        return;
    }
    for (auto& existing : sources_)
    {
        // Java: existingSource.getClass().equals(newSource.getClass())
        if (existing && typeid(*existing) == typeid(*p_source))
        {
            existing = std::move(p_source);
            return;
        }
    }
    sources_.push_back(std::move(p_source));
}

void SettingsMerger::add_or_replace_sources(const std::vector<std::shared_ptr<SettingsSource>>& p_sources)
{
    for (const auto& source : p_sources)
    {
        add_or_replace_source(source);
    }
}

RouterSettings SettingsMerger::merge() const
{
    if (sources_.empty())
    {
        logger::FRLogger::instance().warn("No settings sources provided, using defaults");
        return RouterSettings();
    }

    // Sort sources by priority (lowest to highest). std::stable_sort keeps the registration order
    // for equal priorities, like Java's List.sort (TimSort).
    std::vector<std::shared_ptr<SettingsSource>> sorted = sources_;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const std::shared_ptr<SettingsSource>& a, const std::shared_ptr<SettingsSource>& b) {
                         return a->get_priority() < b->get_priority();
                     });

    logger::FRLogger::instance().debug("Merging settings from " + std::to_string(sorted.size()) + " sources:");

    RouterSettings merged_settings;
    bool has_base = false;
    for (const auto& source : sorted)
    {
        std::shared_ptr<RouterSettings> source_settings = source->get_settings();
        if (!source_settings)
        {
            logger::FRLogger::instance().debug(
                "  - " + source->get_source_name() + " (priority "
                + std::to_string(source->get_priority()) + "): no settings");
            continue;
        }

        if (!has_base)
        {
            merged_settings = source_settings->clone();
            has_base = true;
            logger::FRLogger::instance().debug(
                "  - " + source->get_source_name() + " (priority "
                + std::to_string(source->get_priority()) + "): base settings");
        }
        else
        {
            const int fields_changed = merged_settings.apply_new_values_from(*source_settings);
            logger::FRLogger::instance().debug(
                "  - " + source->get_source_name() + " (priority "
                + std::to_string(source->get_priority()) + "): " + std::to_string(fields_changed)
                + " fields changed");
        }
    }

    if (!has_base)
    {
        logger::FRLogger::instance().warn("No valid settings found in any source, using defaults");
        merged_settings = RouterSettings();
    }

    merged_settings.validate();
    logger::FRLogger::instance().debug(
        "Settings merged successfully from " + std::to_string(sorted.size()) + " source(s)");
    return merged_settings;
}

} // namespace freerouting::settings
