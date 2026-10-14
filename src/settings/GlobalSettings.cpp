#include "settings/GlobalSettings.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <optional>
#include <sstream>

#include "constants/Constants.h"
#include "logger/FRLogger.h"
#include "settings/AppPaths.h"
#include "settings/Json.h"

#if defined(_WIN32)
#define FR_ENVIRON _environ
#else
#include <unistd.h>
#define FR_ENVIRON environ
#endif

namespace fs = std::filesystem;

namespace freerouting::settings {

namespace {

/** Java GlobalSettings.configurationFilePath, derived from userDataPath. */
std::string& user_data_path_storage()
{
    static std::string path = AppPaths::get_default_user_data_path();
    return path;
}

bool& user_data_path_locked_storage()
{
    static bool locked = false;
    return locked;
}

std::string lowercase(std::string p_text)
{
    std::transform(p_text.begin(), p_text.end(), p_text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return p_text;
}

/** Java String.replace("__", "."). */
void replace_all(std::string& p_text, const std::string& p_from, const std::string& p_to)
{
    std::size_t pos = 0;
    while ((pos = p_text.find(p_from, pos)) != std::string::npos)
    {
        p_text.replace(pos, p_from.size(), p_to);
        pos += p_to.size();
    }
}

/** Parses one dot-separated version part like Integer.parseInt; std::nullopt on failure. */
std::optional<int> parse_version_part(const std::string& p_part)
{
    if (p_part.empty())
    {
        return std::nullopt;
    }
    std::size_t index = 0;
    if (p_part[0] == '+' || p_part[0] == '-')
    {
        index = 1;
    }
    if (index >= p_part.size())
    {
        return std::nullopt;
    }
    for (std::size_t i = index; i < p_part.size(); ++i)
    {
        if (!std::isdigit(static_cast<unsigned char>(p_part[i])))
        {
            return std::nullopt;
        }
    }
    try
    {
        return std::stoi(p_part);
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

} // namespace

// -------------------------------------------------------------------------------------------
// Static state
// -------------------------------------------------------------------------------------------

const std::vector<std::string>& GlobalSettings::supported_languages()
{
    static const std::vector<std::string> languages = {
        "en", "de", "zh", "zh_TW", "hi", "es", "it", "fr", "ar", "bn", "ru", "pt", "pt_BR", "ja", "ko",
        "pl", "nl", "tr", "vi", "id", "uk", "cs", "hu", "th", "sv", "ro", "ca", "da", "el", "fi", "he",
        "hr", "lt", "nb", "sk", "sl",
    };
    return languages;
}

std::string GlobalSettings::get_user_data_path()
{
    return user_data_path_storage();
}

void GlobalSettings::set_user_data_path(const std::string& p_path)
{
    if (!user_data_path_locked_storage())
    {
        user_data_path_storage() = p_path;
    }
}

void GlobalSettings::lock_user_data_path()
{
    user_data_path_locked_storage() = true;
}

bool GlobalSettings::is_user_data_path_locked()
{
    return user_data_path_locked_storage();
}

std::string GlobalSettings::get_configuration_file_path()
{
    return (fs::path(user_data_path_storage()) / "freerouting.json").string();
}

void GlobalSettings::reset_for_testing()
{
    user_data_path_locked_storage() = false;
    user_data_path_storage() = AppPaths::get_default_user_data_path();
}

std::string GlobalSettings::get_release_safe_version()
{
    const std::string value(constants::FREEROUTING_VERSION);
    const std::size_t snapshot = value.find("-SNAPSHOT");
    return snapshot == std::string::npos ? value : value.substr(0, snapshot);
}

int GlobalSettings::compare_version_strings(const std::string& p_v1, const std::string& p_v2)
{
    const std::vector<std::string> parts1 = field_table_detail::java_split(p_v1, '.');
    const std::vector<std::string> parts2 = field_table_detail::java_split(p_v2, '.');
    const std::size_t length = std::max(parts1.size(), parts2.size());
    for (std::size_t i = 0; i < length; ++i)
    {
        const std::string s1 = i < parts1.size() ? parts1[i] : "";
        const std::string s2 = i < parts2.size() ? parts2[i] : "";
        const std::optional<int> n1 = parse_version_part(s1);
        const std::optional<int> n2 = parse_version_part(s2);
        if (n1 && n2)
        {
            if (*n1 != *n2)
            {
                return *n1 < *n2 ? -1 : 1;
            }
            continue;
        }
        // Java parity: on a NumberFormatException the two parts are compared as strings and the
        // loop continues to the next part when they are equal.
        if (s1 != s2)
        {
            return s1 < s2 ? -1 : 1;
        }
    }
    return 0;
}

// -------------------------------------------------------------------------------------------
// JSON load / save
// -------------------------------------------------------------------------------------------

bool GlobalSettings::save_to_file(const std::string& p_path) const
{
    try
    {
        const fs::path path(p_path);
        if (path.has_parent_path())
        {
            fs::create_directories(path.parent_path());
        }
        std::ofstream output(p_path, std::ios::binary | std::ios::trunc);
        if (!output.is_open())
        {
            return false;
        }
        // Gson writes no trailing newline.
        output << settings_to_json(*this).dump();
        return output.good();
    }
    catch (const std::exception&)
    {
        return false;
    }
}

bool GlobalSettings::load_from_file(const std::string& p_path)
{
    try
    {
        const Json json = Json::parse_file(p_path);
        settings_apply_json(*this, json);
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

bool GlobalSettings::save_as_json(const GlobalSettings& p_settings)
{
    GlobalSettings copy = p_settings;
    copy.version = get_release_safe_version();

    const std::string config_path = get_configuration_file_path();
    try
    {
        const fs::path path(config_path);
        const fs::path parent = path.parent_path();
        if (!parent.empty())
        {
            fs::create_directories(parent);
            // Java: best-effort owner-only permissions on the user-data directory.
            std::error_code permission_error;
            fs::permissions(parent, fs::perms::owner_all, fs::perm_options::replace, permission_error);
        }
        std::ofstream output(config_path, std::ios::binary | std::ios::trunc);
        if (!output.is_open())
        {
            return false;
        }
        output << settings_to_json(copy).dump();
        const bool ok = output.good();
        output.close();

        // Java: best-effort owner read/write only on the settings file.
        std::error_code permission_error;
        fs::permissions(config_path, fs::perms::owner_read | fs::perms::owner_write,
                        fs::perm_options::replace, permission_error);
        return ok;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

std::unique_ptr<GlobalSettings> GlobalSettings::load()
{
    const std::string config_path = get_configuration_file_path();

    if (!fs::exists(config_path))
    {
        // Java: on first run, migrate a legacy <tmpdir>/freerouting config into the standard path.
        if (get_user_data_path() == AppPaths::get_default_user_data_path())
        {
            AppPaths::migrate_legacy_directory(AppPaths::get_legacy_temp_directory(), get_user_data_path());
        }
        if (!fs::exists(config_path))
        {
            return nullptr;
        }
    }

    Json json;
    try
    {
        json = Json::parse_file(config_path);
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().warn(
            "freerouting.json at '" + config_path
            + "' is corrupt or cannot be parsed - starting with default settings. Delete the file or "
              "fix its JSON content manually to suppress this message. Parse error: "
            + e.what());
        return nullptr;
    }

    auto loaded = std::make_unique<GlobalSettings>();
    try
    {
        settings_apply_json(*loaded, json);
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().warn(
            "freerouting.json at '" + config_path
            + "' is corrupt or cannot be parsed - starting with default settings. Parse error: "
            + e.what());
        return nullptr;
    }

    // Read the stored version directly from the JSON so a missing "version" key can be told apart
    // from an empty one (Java's loadedSettings.version is null in that case).
    std::optional<std::string> file_version;
    if (const Json* value = json.find("version"); value != nullptr && value->is_string())
    {
        file_version = value->as_string();
    }

    const std::string current_version = get_release_safe_version();
    if (!file_version)
    {
        logger::FRLogger::instance().warn(
            "freerouting.json at '" + config_path
            + "' has no version field (very old config file). Some settings may not be available and "
              "have been reset to their defaults. The file will be re-saved with the current version ("
            + current_version + ").");
    }
    else
    {
        const int comparison = compare_version_strings(*file_version, current_version);
        if (comparison < 0)
        {
            logger::FRLogger::instance().warn(
                "freerouting.json at '" + config_path
                + "' was written by an older version of Freerouting (file: " + *file_version
                + ", current: " + current_version
                + ") - re-saving configuration with the updated version string.");
        }
        else if (comparison > 0)
        {
            logger::FRLogger::instance().warn(
                "freerouting.json at '" + config_path
                + "' was written by a newer version of Freerouting (file: " + *file_version
                + ", current: " + current_version
                + "). Some settings from the newer version may not be understood or may be ignored.");
        }
    }

    GlobalSettings defaults;
    copy_fields(*loaded, defaults);
    defaults.version = current_version;

    if (current_version != file_version.value_or(""))
    {
        save_as_json(defaults);
    }

    return std::make_unique<GlobalSettings>(std::move(defaults));
}

bool GlobalSettings::set_default_value(const std::string& p_property_name, const std::string& p_new_value)
{
    try
    {
        std::unique_ptr<GlobalSettings> settings = load();
        if (!settings)
        {
            // Java: load() throws (missing file) or returns null (corrupt) and setDefaultValue then
            // returns false.
            return false;
        }
        settings->set_value(p_property_name, p_new_value);
        return save_as_json(*settings);
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().error(
            "Failed to save property value for: " + p_property_name + " (" + e.what() + ")");
        return false;
    }
}

bool GlobalSettings::set_value(const std::string& p_property_name, const std::string& p_new_value)
{
    try
    {
        set_field_value(*this, p_property_name, p_new_value);
        return true;
    }
    catch (const std::invalid_argument& e)
    {
        if (std::string(e.what()).starts_with("No field found"))
        {
            logger::FRLogger::instance().warn("Unknown settings property: " + p_property_name);
        }
        else
        {
            logger::FRLogger::instance().error("Failed to set property value for: " + p_property_name);
        }
        return false;
    }
    catch (const std::exception&)
    {
        logger::FRLogger::instance().error("Failed to set property value for: " + p_property_name);
        return false;
    }
}

// -------------------------------------------------------------------------------------------
// Environment variables and command line
// -------------------------------------------------------------------------------------------

void GlobalSettings::apply_non_router_environment_variables()
{
    char** environment = FR_ENVIRON;
    if (environment == nullptr)
    {
        return;
    }
    for (char** entry = environment; *entry != nullptr; ++entry)
    {
        const std::string variable(*entry);
        const std::size_t separator = variable.find('=');
        if (separator == std::string::npos)
        {
            continue;
        }
        const std::string key = variable.substr(0, separator);
        const std::string value = variable.substr(separator + 1);
        if (!key.starts_with("FREEROUTING__"))
        {
            continue;
        }
        std::string property_name = lowercase(key.substr(std::string("FREEROUTING__").length()));
        replace_all(property_name, "__", ".");
        // Java: router settings are handled by EnvironmentVariablesSource (T306).
        if (property_name.starts_with("router."))
        {
            continue;
        }
        set_value(property_name, value);
    }
}

void GlobalSettings::apply_command_line_arguments(const std::vector<std::string>& args)
{
    for (size_t i = 0; i < args.size(); ++i)
    {
        try
        {
            const std::string& arg = args[i];

            if (arg == "--help" || arg == "-help" || arg == "-h" || arg == "--h" || arg.find("help") != std::string::npos) {
                show_help_option = true;
            } else if (arg.starts_with("--")) {
                // --property=value format
                auto eq_pos = arg.find('=');
                if (eq_pos != std::string::npos && arg.substr(2, eq_pos - 2) != "user_data_path") {
                    std::string property_name = arg.substr(2, eq_pos - 2);
                    std::string value = arg.substr(eq_pos + 1);
                    // TODO(T304): route through set_value() like Java's applyCommandLineArguments.
                    logger::FRLogger::instance().debug("CLI setting: " + property_name + "=" + value);
                }
            } else if (arg.starts_with("-de")) {
                // Design file(s) - can be DSN, SES, and/or RULES files
                bool has_dsn = false;
                bool has_ses = false;
                bool has_rules = false;

                size_t j = i + 1;
                while (j < args.size() && !args[j].starts_with("-")) {
                    std::string file = args[j];
                    std::string lower_file = file;
                    std::transform(lower_file.begin(), lower_file.end(), lower_file.begin(),
                                   [](unsigned char c) { return std::tolower(c); });

                    if (lower_file.ends_with(".dsn")) {
                        if (has_dsn) {
                            logger::FRLogger::instance().warn("Multiple DSN files provided in -de argument. Only the last one will be used.");
                        }
                        initial_input_file = file;
                        has_dsn = true;
                    } else if (lower_file.ends_with(".ses")) {
                        if (has_ses) {
                            logger::FRLogger::instance().warn("Multiple SES files provided in -de argument. Only the last one will be used.");
                        }
                        design_session_filename = file;
                        has_ses = true;
                    } else if (lower_file.ends_with(".rules")) {
                        if (has_rules) {
                            logger::FRLogger::instance().warn("Multiple RULES files provided in -de argument. Only the last one will be used.");
                        }
                        initial_rules_file = file;
                        has_rules = true;
                    } else {
                        logger::FRLogger::instance().warn("Unknown file type in -de argument: " + file + ". Expected .dsn, .ses, or .rules");
                    }
                    j++;
                }
                i = j - 1;

            } else if (arg.starts_with("-di")) {
                // Design directory - ignored in headless mode
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    i++;
                }
            } else if (arg.starts_with("-do")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    initial_output_file = args[i + 1];
                    i++;
                }
            } else if (arg.starts_with("-drc")) {
                // DRC-only mode
                router_settings.set_enabled(false);
                drc_settings.enabled = true;
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    drc_report_file = args[i + 1];
                    i++;
                }
            } else if (arg.starts_with("-dr")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    initial_rules_file = args[i + 1];
                    i++;
                }
            } else if (arg.starts_with("-mp")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    int max_passes = std::stoi(args[i + 1]);
                    if (max_passes < 1) max_passes = 1;
                    if (max_passes > 99998) max_passes = 99998;
                    router_settings.set_max_passes(max_passes);
                    i++;
                }
            } else if (arg.starts_with("-mt")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    int max_threads = std::stoi(args[i + 1]);
                    if (max_threads <= 0) max_threads = 0;
                    if (max_threads > 1024) max_threads = 1024;
                    router_settings.set_max_threads(max_threads);
                    i++;
                }
            } else if (arg.starts_with("-oit")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    float threshold = std::stof(args[i + 1]) / 100.0f;
                    if (threshold <= 0.0f) threshold = 0.0f;
                    // TODO: set optimizer improvement threshold
                    i++;
                }
            } else if (arg.starts_with("-us")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    // TODO: set board update strategy (global/hybrid/greedy)
                    i++;
                }
            } else if (arg.starts_with("-is")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    // TODO: set item selection strategy (sequential/random/prioritized)
                    i++;
                }
            } else if (arg.starts_with("-hr")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    // TODO: set hybrid ratio
                    i++;
                }
            } else if (arg == "-l") {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    // TODO: set locale
                    i++;
                }
            } else if (arg.starts_with("-dl")) {
                // Java: -dl disables file logging (logging.file.enabled = false).
                logging.file.enabled = false;
            } else if (arg.starts_with("-da")) {
                usage_and_diagnostic_data.disable_analytics = true;
            } else if (arg.starts_with("-host")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    runtime_environment.host = args[i + 1];
                    i++;
                }
            } else if (arg.starts_with("-inc")) {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    // TODO: set ignore net classes
                    i++;
                }
            } else if (arg.starts_with("-dct")) {
                // Dialog confirmation timeout - ignored in headless mode
                if (i + 1 < args.size() && !args[i + 1].starts_with("-")) {
                    i++;
                }
            } else if (arg == "-ll") {
                if (i + 1 < args.size()) {
                    logging.console.level = args[i + 1];
                    logger::FRLogger::instance().set_log_level(args[i + 1]);
                    i++;
                }
            } else {
                if (arg != "-h" && arg != "--help") {
                    logger::FRLogger::instance().warn("Unknown command line argument: " + arg);
                }
            }
        } catch (const std::exception& e) {
            logger::FRLogger::instance().error("There was a problem parsing the '" + args[i] + "' parameter: " + std::string(e.what()));
        }
    }
}

// -------------------------------------------------------------------------------------------
// copy_fields / field table / to_string
// -------------------------------------------------------------------------------------------

int copy_fields(const GlobalSettings& p_source, GlobalSettings& p_target)
{
    // Java ReflectionUtil.copyFields descends into every non-null public object field and copies
    // every non-null (and, for primitives, non-default) leaf. Only the ported subset is handled;
    // runtimeEnvironment is transient but still non-null and thus recursed into by Java, yet its
    // fields are never read from JSON (Gson skips transient fields), so copying it is a no-op.
    int changed = 0;
    changed += copy_fields(p_source.user_profile_settings, p_target.user_profile_settings);
    changed += copy_fields(p_source.router_settings, p_target.router_settings);
    changed += copy_fields(p_source.drc_settings, p_target.drc_settings);
    changed += copy_fields(p_source.usage_and_diagnostic_data, p_target.usage_and_diagnostic_data);
    changed += copy_fields(p_source.feature_flags, p_target.feature_flags);
    changed += copy_fields(p_source.statistics, p_target.statistics);
    changed += copy_fields(p_source.logging, p_target.logging);
    changed += copy_fields(p_source.debug_settings, p_target.debug_settings);
    changed += copy_boxed_field(p_source.version, p_target.version);
    return changed;
}

template <>
const std::vector<SettingsField<GlobalSettings>>& settings_fields<GlobalSettings>()
{
    using S = GlobalSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_object_field("userProfileSettings", "profile", &S::user_profile_settings),
        settings_object_field("routerSettings", "router", &S::router_settings),
        settings_object_field("drcSettings", "drc", &S::drc_settings),
        settings_object_field("usageAndDiagnosticData", "usage_and_diagnostic_data",
                              &S::usage_and_diagnostic_data),
        settings_object_field("featureFlags", "feature_flags", &S::feature_flags),
        settings_object_field("statistics", "statistics", &S::statistics),
        settings_object_field("logging", "logging", &S::logging),
        settings_transient(settings_object_field("debugSettings", "debug", &S::debug_settings)),
        settings_leaf_field("version", "version", &S::version),
    };
    return fields;
}

std::string GlobalSettings::to_string() const
{
    return "GlobalSettings";
}

} // namespace freerouting::settings
