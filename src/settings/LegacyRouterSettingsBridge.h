#pragma once

// Port of Java settings/LegacyRouterSettingsBridge.java: maps the deprecated flat autorouter keys
// ("router.max_passes", ...) onto their nested "router.autorouter.*" paths.

#include <string>

namespace freerouting::settings {

class Json;
class RouterSettings;

class LegacyRouterSettingsBridge
{
public:
    /** Java canonicalCliPath: "max_passes" -> "autorouter.max_passes"; the path is lower-cased. */
    static std::string canonical_cli_path(const std::string& p_router_relative_path);

    /** Java isDeprecatedFlatAutorouterPath. */
    static bool is_deprecated_flat_autorouter_path(const std::string& p_router_relative_path);

    /** Java warnDeprecatedPath. */
    static void warn_deprecated_path(const std::string& p_old_path, const std::string& p_new_path);

    /**
     * Java absorbLegacyJson: copies flat keys of a "router" JSON object into the autorouter
     * settings where those are still null.
     */
    static void absorb_legacy_json(const Json& p_json, RouterSettings& p_settings);
};

} // namespace freerouting::settings
