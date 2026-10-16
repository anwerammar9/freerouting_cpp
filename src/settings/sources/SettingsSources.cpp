#include "settings/sources/SettingsSources.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <stdexcept>

#include "logger/FRLogger.h"
#include "settings/GlobalSettings.h"
#include "settings/Json.h"
#include "settings/LegacyRouterSettingsBridge.h"
#include "settings/SettingsFieldTable.h"

#if defined(_WIN32)
#define FR_SOURCES_ENVIRON _environ
#else
#include <unistd.h>
#define FR_SOURCES_ENVIRON environ
#endif

namespace freerouting::settings::sources {

namespace {

std::string to_lower(std::string p_text)
{
    std::transform(p_text.begin(), p_text.end(), p_text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return p_text;
}

std::string to_upper(std::string p_text)
{
    std::transform(p_text.begin(), p_text.end(), p_text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return p_text;
}

std::string java_trim(const std::string& p_text)
{
    std::size_t begin = 0;
    std::size_t end = p_text.size();
    while (begin < end && static_cast<unsigned char>(p_text[begin]) <= ' ') ++begin;
    while (end > begin && static_cast<unsigned char>(p_text[end - 1]) <= ' ') --end;
    return p_text.substr(begin, end - begin);
}

/** Java Float.toString for the improvement threshold rewrite (enough for the CLI values). */
std::string java_float_text(float p_value)
{
    std::string text = std::to_string(p_value);
    // std::to_string prints 6 decimals; trim to Java's shortest form with at least one decimal.
    while (text.size() > 1 && text.back() == '0' && text[text.size() - 2] != '.')
    {
        text.pop_back();
    }
    return text;
}

/** Java CliSettings.mapFlagToProperty. */
std::string map_flag_to_property(const std::string& p_flag)
{
    if (p_flag == "mp") return "router.max_passes";
    if (p_flag == "mt") return "router.max_threads";
    if (p_flag == "oit") return "router.optimizer.improvement_threshold";
    if (p_flag == "router-scoring-version") return "router.scoring.version";
    if (p_flag == "optimizer-scoring-version") return "optimizer.scoring.version";
    if (p_flag == "scoring-version") return "scoring-version";
    return {};
}

} // namespace

// ---------------------------------------------------------------------------------------------
// CliSettings
// ---------------------------------------------------------------------------------------------

CliSettings::CliSettings(const std::vector<std::string>& p_args)
{
    RouterSettings& settings = *settings_;
    bool has_design_input_argument = false;
    bool has_design_output_argument = false;
    bool has_explicit_router_enabled_argument = false;
    for (std::size_t i = 0; i < p_args.size(); ++i)
    {
        const std::string& arg = p_args[i];
        if (arg.starts_with("--"))
        {
            if (arg.find('=') != std::string::npos)
            {
                const std::string body = arg.substr(2);
                const std::size_t separator = body.find('=');
                const std::string property_name = body.substr(0, separator);
                const std::string value = body.substr(separator + 1);
                if (property_name == "router.enabled" || property_name == "router.autorouter.enabled")
                {
                    has_explicit_router_enabled_argument = true;
                }
                if (property_name == "scoring-version")
                {
                    apply_router_setting(settings, "router.scoring.version", value);
                    apply_router_setting(settings, "optimizer.scoring.version", value);
                }
                else if (property_name.starts_with("router.") || property_name.starts_with("optimizer.")
                         || property_name == "router-scoring-version" || property_name == "optimizer-scoring-version")
                {
                    std::string normalized_property = property_name;
                    if (property_name == "router-scoring-version")
                    {
                        normalized_property = "router.scoring.version";
                    }
                    else if (property_name == "optimizer-scoring-version")
                    {
                        normalized_property = "optimizer.scoring.version";
                    }
                    apply_router_setting(settings, normalized_property, value);
                }
            }
        }
        else if (arg.starts_with("-"))
        {
            const std::string flag = arg.substr(1);
            std::string value;
            if (i + 1 < p_args.size() && !p_args[i + 1].starts_with("-"))
            {
                value = p_args[++i];
            }
            if (flag == "de")
            {
                has_design_input_argument = true;
            }
            else if (flag == "do")
            {
                has_design_output_argument = true;
            }
            if (flag == "oit")
            {
                logger::FRLogger::instance().warn(
                    "The '-oit' command-line flag is deprecated; use '--router.optimizer.improvement_threshold' "
                    "instead.");
            }
            const std::string property_name = map_flag_to_property(flag);
            if (!property_name.empty()
                && (property_name.starts_with("router.") || property_name.starts_with("optimizer.")
                    || property_name == "scoring-version"))
            {
                apply_router_setting(settings, property_name, value);
            }
        }
    }
    // Legacy batch invocation (-de ... -do ...) is expected to route immediately: force the router
    // on unless --router.enabled / --router.autorouter.enabled was given explicitly.
    if (has_design_input_argument && has_design_output_argument && !has_explicit_router_enabled_argument)
    {
        settings.autorouter.enabled = true;
        logger::FRLogger::instance().debug(
            "Applied CLI router setting: router.autorouter.enabled = true (implicit from -de/-do batch mode)");
    }
}

void CliSettings::apply_router_setting(RouterSettings& p_settings, const std::string& p_property_name,
                                       std::string p_value)
{
    try
    {
        if (p_property_name == "scoring-version")
        {
            apply_router_setting(p_settings, "router.scoring.version", p_value);
            apply_router_setting(p_settings, "optimizer.scoring.version", p_value);
            return;
        }
        std::string field_path =
            p_property_name.starts_with("router.") ? p_property_name.substr(7) : p_property_name;
        if (field_path == "scoring.version")
        {
            field_path = "routerScoring.version";
        }
        else if (p_property_name == "optimizer.scoring.version")
        {
            field_path = "optimizerScoring.version";
        }
        else if (p_property_name.starts_with("router."))
        {
            const std::string relative = p_property_name.substr(std::string("router.").length());
            const std::string canonical = LegacyRouterSettingsBridge::canonical_cli_path(relative);
            if (LegacyRouterSettingsBridge::is_deprecated_flat_autorouter_path(relative))
            {
                LegacyRouterSettingsBridge::warn_deprecated_path("router." + relative, "router." + canonical);
            }
            field_path = canonical;
        }
        if (field_path.ends_with(".version"))
        {
            const std::string lower = to_lower(java_trim(p_value));
            if (lower == "v1" || lower == "legacy")
            {
                p_value = "V1_LEGACY";
            }
            else if (lower == "v2" || lower == "continuous")
            {
                p_value = field_path.starts_with("optimizer") ? "V2_LOWER_BOUND" : "V2_CONTINUOUS";
            }
            else if (lower == "lower_bound" || lower == "lower-bound")
            {
                p_value = "V2_LOWER_BOUND";
            }
        }
        if (p_property_name == "router.optimizer.improvement_threshold" || field_path.ends_with("improvement_threshold")
            || field_path.ends_with("optimizationImprovementThreshold"))
        {
            try
            {
                std::size_t consumed = 0;
                const std::string trimmed = java_trim(p_value);
                const float parsed = std::stof(trimmed, &consumed);
                if (consumed == trimmed.size() && parsed > 0.0f && parsed < 1.0f)
                {
                    p_value = java_float_text(parsed * 100.0f);
                }
            }
            catch (const std::exception&)
            {
                // Fall back to the raw string value if parsing as float fails.
            }
        }
        set_field_value(p_settings, field_path, p_value);
        parsed_arguments_[p_property_name] = p_value;
        logger::FRLogger::instance().debug("Applied CLI router setting: " + p_property_name + " = " + p_value);
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().warn("Failed to apply CLI router setting: " + p_property_name + ": " + e.what());
    }
}

// ---------------------------------------------------------------------------------------------
// JsonFileSettings
// ---------------------------------------------------------------------------------------------

JsonFileSettings::JsonFileSettings()
    : JsonFileSettings((std::filesystem::path(GlobalSettings::get_user_data_path()) / "freerouting.json").string())
{
}

JsonFileSettings::JsonFileSettings(const std::string& p_json_file_path)
{
    if (!std::filesystem::exists(p_json_file_path))
    {
        logger::FRLogger::instance().debug("JSON settings file not found: " + p_json_file_path);
        return;
    }
    try
    {
        const Json root = Json::parse_file(p_json_file_path);
        const Json* router_element = root.find("router");
        if (router_element != nullptr && router_element->is_object())
        {
            // Java RouterSettingsTypeAdapterFactory.read: the delegate adapter, the legacy flat keys,
            // and the transient layers array read explicitly.
            RouterSettings loaded;
            settings_apply_json(loaded, *router_element);
            LegacyRouterSettingsBridge::absorb_legacy_json(*router_element, loaded);
            if (const Json* layers = router_element->find("layers"); layers != nullptr && layers->is_array())
            {
                std::vector<LayerSettings> layer_settings;
                for (const Json& element : layers->as_array())
                {
                    LayerSettings layer;
                    if (element.is_object())
                    {
                        settings_apply_json(layer, element);
                    }
                    layer_settings.push_back(layer);
                }
                loaded.layers = layer_settings;
            }
            *settings_ = loaded;
            logger::FRLogger::instance().debug("Loaded router settings from: " + p_json_file_path);
        }
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().warn("Failed to parse JSON settings file: " + p_json_file_path + ": " + e.what());
        *settings_ = RouterSettings();
    }
}

// ---------------------------------------------------------------------------------------------
// EnvironmentVariablesSource
// ---------------------------------------------------------------------------------------------

namespace {

std::map<std::string, std::string> process_environment()
{
    std::map<std::string, std::string> result;
    char** environment = FR_SOURCES_ENVIRON;
    if (environment == nullptr)
    {
        return result;
    }
    for (char** entry = environment; *entry != nullptr; ++entry)
    {
        const std::string variable(*entry);
        const std::size_t separator = variable.find('=');
        if (separator != std::string::npos)
        {
            result[variable.substr(0, separator)] = variable.substr(separator + 1);
        }
    }
    return result;
}

} // namespace

EnvironmentVariablesSource::EnvironmentVariablesSource()
    : EnvironmentVariablesSource(process_environment())
{
}

EnvironmentVariablesSource::EnvironmentVariablesSource(const std::map<std::string, std::string>& p_environment)
{
    static const std::string prefix = "FREEROUTING__ROUTER__";
    int parsed_count = 0;
    // Java iterates a HashMap; the order only affects which of two conflicting variables wins.
    for (const auto& [raw_key, value] : p_environment)
    {
        const std::string uppercase_key = to_upper(raw_key);
        if (!uppercase_key.starts_with(prefix))
        {
            continue;
        }
        std::string property_path = uppercase_key.substr(prefix.length());
        for (std::size_t pos = property_path.find("__"); pos != std::string::npos; pos = property_path.find("__", pos + 1))
        {
            property_path.replace(pos, 2, ".");
        }
        const std::string canonical = LegacyRouterSettingsBridge::canonical_cli_path(property_path);
        if (LegacyRouterSettingsBridge::is_deprecated_flat_autorouter_path(property_path))
        {
            std::string new_name;
            for (char c : canonical)
            {
                new_name += (c == '.') ? std::string("__") : std::string(1, c);
            }
            LegacyRouterSettingsBridge::warn_deprecated_path(raw_key, prefix + to_upper(new_name));
        }
        try
        {
            set_field_value(*settings_, canonical, value);
            parsed_variables_[raw_key] = value;
            ++parsed_count;
            logger::FRLogger::instance().debug("Parsed environment variable: " + raw_key + " -> " + canonical + " = "
                                               + value);
        }
        catch (const std::exception& e)
        {
            const std::string message = e.what();
            if (message.starts_with("No field found"))
            {
                logger::FRLogger::instance().warn("Unknown router setting in environment variable: " + raw_key
                                                  + " (property: " + canonical + ")");
            }
            else
            {
                logger::FRLogger::instance().warn("Failed to parse environment variable: " + raw_key + " = " + value
                                                  + ": " + message);
            }
        }
    }
    if (parsed_count > 0)
    {
        logger::FRLogger::instance().info("Parsed " + std::to_string(parsed_count)
                                          + " router setting(s) from environment variables");
    }
    else
    {
        logger::FRLogger::instance().debug("No router settings found in environment variables");
    }
}

// ---------------------------------------------------------------------------------------------
// DsnFileSettings
// ---------------------------------------------------------------------------------------------

DsnFileSettings::DsnFileSettings(std::shared_ptr<RouterSettings> p_extracted_settings, int p_layer_count,
                                 const std::string& p_filename)
    : filename_(p_filename)
{
    // Start with whatever the DSN's autoroute block provided (or a blank slate).
    settings_ = p_extracted_settings != nullptr ? std::make_shared<RouterSettings>(*p_extracted_settings)
                                                : std::make_shared<RouterSettings>();
    // Always seed the layer arrays from the actual DSN layer count.
    if (p_layer_count > 0 && settings_->get_layer_count() == 0)
    {
        settings_->set_layer_count(p_layer_count);
    }
    logger::FRLogger::instance().debug("Loaded router settings from DSN file: " + p_filename + " ("
                                       + std::to_string(p_layer_count) + " layers)");
}

} // namespace freerouting::settings::sources
