#pragma once

#include <memory>
#include <vector>

#include "settings/RouterSettings.h"
#include "settings/SettingsSource.h"

namespace freerouting::settings {

/**
 * Merges RouterSettings from multiple sources into one resolved instance. Mirrors Java
 * settings/SettingsMerger.java: sources are sorted by ascending priority, the first non-null
 * source provides the (cloned) base, every later source is applied with
 * RouterSettings::apply_new_values_from, and the result is validated. Registering a source whose
 * concrete class already exists replaces it.
 *
 * Java parity: addOrReplaceSources also replaces when the existing source's class is a supertype
 * of the new source's class (so a WorkspaceSettings can replace a GuiSettingsSource placeholder).
 * Those types are GUI-only and out of scope here, so only the exact-class rule is ported.
 */
class SettingsMerger
{
public:
    SettingsMerger() = default;
    explicit SettingsMerger(std::vector<std::shared_ptr<SettingsSource>> p_sources);

    void add_or_replace_source(std::shared_ptr<SettingsSource> p_source);
    void add_or_replace_sources(const std::vector<std::shared_ptr<SettingsSource>>& p_sources);

    const std::vector<std::shared_ptr<SettingsSource>>& sources() const { return sources_; }

    /** Merges the sources in priority order (Java merge()). */
    RouterSettings merge() const;

    /** Java clone(): a new merger with the same (shared) source objects. */
    SettingsMerger clone() const { return SettingsMerger(sources_); }

private:
    std::vector<std::shared_ptr<SettingsSource>> sources_;
};

} // namespace freerouting::settings
