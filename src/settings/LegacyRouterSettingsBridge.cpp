#include "settings/LegacyRouterSettingsBridge.h"

#include <algorithm>
#include <cctype>

#include "logger/FRLogger.h"
#include "settings/Json.h"
#include "settings/RouterSettings.h"

namespace freerouting::settings {

namespace {

std::string normalize_relative_path(const std::string& p_router_relative_path)
{
    std::string path = p_router_relative_path.starts_with("router.")
        ? p_router_relative_path.substr(std::string("router.").length())
        : p_router_relative_path;
    std::transform(path.begin(), path.end(), path.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return path;
}

bool is_flat_key(const std::string& p_path)
{
    return p_path == "enabled" || p_path == "algorithm" || p_path == "max_passes" || p_path == "max_items"
        || p_path == "save_intermediate_stages" || p_path == "ignore_net_classes";
}

} // namespace

std::string LegacyRouterSettingsBridge::canonical_cli_path(const std::string& p_router_relative_path)
{
    const std::string path = normalize_relative_path(p_router_relative_path);
    return is_flat_key(path) ? "autorouter." + path : path;
}

bool LegacyRouterSettingsBridge::is_deprecated_flat_autorouter_path(const std::string& p_router_relative_path)
{
    return is_flat_key(normalize_relative_path(p_router_relative_path));
}

void LegacyRouterSettingsBridge::warn_deprecated_path(const std::string& p_old_path, const std::string& p_new_path)
{
    logger::FRLogger::instance().warn("Deprecated settings path '" + p_old_path + "'; use '" + p_new_path
                                      + "' instead. The old path will be removed in a future release.");
}

void LegacyRouterSettingsBridge::absorb_legacy_json(const Json& p_json, RouterSettings& p_settings)
{
    if (!p_json.is_object())
    {
        return;
    }
    AutorouterSettings& autorouter = p_settings.autorouter;
    bool warned = false;
    auto present = [&p_json](const char* p_key) -> const Json* {
        const Json* value = p_json.find(p_key);
        return value != nullptr && !value->is_null() ? value : nullptr;
    };
    if (!autorouter.enabled)
    {
        if (const Json* value = present("enabled"))
        {
            autorouter.enabled = value->as_bool();
            warned = true;
        }
    }
    if (!autorouter.algorithm)
    {
        if (const Json* value = present("algorithm"))
        {
            autorouter.algorithm = value->as_string();
            warned = true;
        }
    }
    if (!autorouter.max_passes)
    {
        if (const Json* value = present("max_passes"))
        {
            autorouter.max_passes = static_cast<int>(value->as_long());
            warned = true;
        }
    }
    if (!autorouter.max_items)
    {
        if (const Json* value = present("max_items"))
        {
            autorouter.max_items = static_cast<int>(value->as_long());
            warned = true;
        }
    }
    if (!autorouter.save_intermediate_stages)
    {
        if (const Json* value = present("save_intermediate_stages"))
        {
            autorouter.save_intermediate_stages = value->as_bool();
            warned = true;
        }
    }
    if (!autorouter.ignore_net_classes)
    {
        const Json* value = p_json.find("ignore_net_classes");
        if (value != nullptr && value->is_array())
        {
            std::vector<std::string> names;
            for (const Json& element : value->as_array())
            {
                // Java keeps null entries; the C++ list holds strings, so a null becomes "".
                names.push_back(element.is_null() ? std::string() : element.as_string());
            }
            autorouter.ignore_net_classes = names;
            warned = true;
        }
    }
    if (warned)
    {
        warn_deprecated_path("router.max_passes (and other flat autorouter keys)", "router.autorouter.max_passes");
    }
}

} // namespace freerouting::settings
