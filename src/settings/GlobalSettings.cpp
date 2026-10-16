#include "settings/GlobalSettings.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <stdexcept>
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

std::string uppercase(std::string p_text)
{
    std::transform(p_text.begin(), p_text.end(), p_text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return p_text;
}

/** Java String.trim(): drops leading/trailing characters <= ' '. */
std::string trim(const std::string& p_text)
{
    std::size_t begin = 0;
    std::size_t end = p_text.size();
    while (begin < end && static_cast<unsigned char>(p_text[begin]) <= ' ')
    {
        ++begin;
    }
    while (end > begin && static_cast<unsigned char>(p_text[end - 1]) <= ' ')
    {
        --end;
    }
    return p_text.substr(begin, end - begin);
}

/**
 * Java String.split(regex) semantics for a single-character separator: trailing empty strings are
 * removed (limit 0), inner empty strings are kept. With p_keep_trailing_empty the Java limit -1
 * behaviour is used instead.
 */
std::vector<std::string> java_split(const std::string& p_text, char p_separator,
                                    bool p_keep_trailing_empty = false)
{
    std::vector<std::string> parts;
    std::size_t begin = 0;
    while (true)
    {
        const std::size_t pos = p_text.find(p_separator, begin);
        if (pos == std::string::npos)
        {
            parts.push_back(p_text.substr(begin));
            break;
        }
        parts.push_back(p_text.substr(begin, pos - begin));
        begin = pos + 1;
    }
    if (!p_keep_trailing_empty)
    {
        while (!parts.empty() && parts.back().empty())
        {
            parts.pop_back();
        }
    }
    return parts;
}

/** Java Boolean.parseBoolean: true only for a case-insensitive "true". */
bool parse_boolean(const std::string& p_text)
{
    return lowercase(p_text) == "true";
}

/**
 * Java Integer.decode: optional sign, then 0x/0X/# for hexadecimal, a leading 0 for octal, decimal
 * otherwise. Throws std::invalid_argument/std::out_of_range like NumberFormatException does, so the
 * caller leaves the setting untouched and the argument index unchanged (Java parity).
 */
int integer_decode(const std::string& p_text)
{
    std::string text = p_text;
    bool negative = false;
    if (!text.empty() && (text[0] == '-' || text[0] == '+'))
    {
        negative = text[0] == '-';
        text = text.substr(1);
    }
    int base = 10;
    if (text.starts_with("0x") || text.starts_with("0X"))
    {
        base = 16;
        text = text.substr(2);
    }
    else if (text.starts_with("#"))
    {
        base = 16;
        text = text.substr(1);
    }
    else if (text.size() > 1 && text[0] == '0')
    {
        base = 8;
        text = text.substr(1);
    }
    if (text.empty())
    {
        throw std::invalid_argument("integer_decode: \"" + p_text + "\"");
    }
    std::size_t consumed = 0;
    const long long value = std::stoll(text, &consumed, base);
    if (consumed != text.size())
    {
        throw std::invalid_argument("integer_decode: \"" + p_text + "\"");
    }
    const long long signed_value = negative ? -value : value;
    if (signed_value < std::numeric_limits<int>::min() || signed_value > std::numeric_limits<int>::max())
    {
        throw std::out_of_range("integer_decode: \"" + p_text + "\"");
    }
    return static_cast<int>(signed_value);
}

/**
 * Java `-l <locale>` mapping (GlobalSettings 796-876), reduced to the resolved `Locale.toString()`
 * text. An unrecognised prefix leaves the locale unchanged, exactly like the Java if/else chain.
 */
std::optional<std::string> locale_for(const std::string& p_locale_string)
{
    // Order matters: Java tests "zh_tw" before "zh" and "pt_br" before "pt".
    static const std::vector<std::pair<std::string, std::string>> mapping = {
        {"en", "en"},       {"de", "de"},       {"zh_tw", "zh_TW"}, {"zh", "zh_CN"},
        {"hi", "hi_IN"},    {"es", "es_ES"},    {"it", "it_IT"},    {"fr", "fr"},
        {"ar", "ar_EG"},    {"bn", "bn_BD"},    {"ru", "ru_RU"},    {"pt_br", "pt_BR"},
        {"pt", "pt_PT"},    {"ja", "ja"},       {"ko", "ko"},       {"pl", "pl_PL"},
        {"nl", "nl_NL"},    {"tr", "tr_TR"},    {"vi", "vi_VN"},    {"id", "id_ID"},
        {"uk", "uk_UA"},    {"cs", "cs_CZ"},    {"hu", "hu_HU"},    {"th", "th_TH"},
        {"sv", "sv_SE"},    {"ro", "ro_RO"},    {"ca", "ca_ES"},    {"da", "da_DK"},
        {"el", "el_GR"},    {"fi", "fi_FI"},    {"he", "he_IL"},    {"hr", "hr_HR"},
        {"lt", "lt_LT"},    {"nb", "nb_NO"},    {"sk", "sk_SK"},    {"sl", "sl_SI"},
    };
    for (const auto& [prefix, locale] : mapping)
    {
        if (p_locale_string.starts_with(prefix))
        {
            return locale;
        }
    }
    return std::nullopt;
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

const std::vector<std::string>& GlobalSettings::de_valid_extensions()
{
    static const std::vector<std::string> extensions = {".dsn", ".json", ".ses", ".rules"};
    return extensions;
}

const std::vector<std::string>& GlobalSettings::do_valid_extensions()
{
    static const std::vector<std::string> extensions = {".ses",  ".dsn", ".scr",  ".rules",
                                                        ".json", ".drc", ".frb",  ".kicad_pcb"};
    return extensions;
}

bool GlobalSettings::is_multi_file_concatenation(const std::string& p_raw_arg,
                                                 const std::vector<std::string>& p_valid_extensions)
{
    if (p_raw_arg.find('+') == std::string::npos)
    {
        return false;
    }
    // Java splits with limit -1, so trailing empty parts are kept and make the check fail.
    const std::vector<std::string> parts = java_split(p_raw_arg, '+', true);
    if (parts.size() < 2)
    {
        return false;
    }
    for (const std::string& part : parts)
    {
        const std::string trimmed = trim(part);
        if (trimmed.empty())
        {
            return false;
        }
        // Each file in a '+' concatenation must have a file extension.
        const std::size_t last_slash_fwd = trimmed.find_last_of('/');
        const std::size_t last_slash_back = trimmed.find_last_of('\\');
        const long long last_slash = std::max(
            last_slash_fwd == std::string::npos ? -1LL : static_cast<long long>(last_slash_fwd),
            last_slash_back == std::string::npos ? -1LL : static_cast<long long>(last_slash_back));
        const std::size_t last_dot_pos = trimmed.find_last_of('.');
        const long long last_dot =
            last_dot_pos == std::string::npos ? -1LL : static_cast<long long>(last_dot_pos);
        if (last_dot <= last_slash || last_dot == static_cast<long long>(trimmed.size()) - 1)
        {
            return false;
        }
        const std::string extension = lowercase(trimmed.substr(static_cast<std::size_t>(last_dot)));
        if (!p_valid_extensions.empty()
            && std::find(p_valid_extensions.begin(), p_valid_extensions.end(), extension)
                   == p_valid_extensions.end())
        {
            return false;
        }
    }
    return true;
}

bool GlobalSettings::is_multi_file_concatenation(const std::string& p_raw_arg)
{
    static const std::vector<std::string> any;
    return is_multi_file_concatenation(p_raw_arg, any);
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
    // Faithful port of Java GlobalSettings.applyCommandLineArguments (541-919). The branch order is
    // part of the contract: "-de" before "-di"/"-do", "-drc" before "-dr", "-dl"/"-da" after "-dr".
    for (std::size_t i = 0; i < args.size(); ++i)
    {
        try
        {
            const std::string& arg = args[i];
            const std::string lower_arg = lowercase(arg);

            if (lower_arg == "-help" || lower_arg == "--help" || lower_arg == "-h")
            {
                show_help_option = true;
                continue;
            }
            if (lower_arg == "--calculate-benchmark-scores")
            {
                calculate_benchmark_scores = true;
                continue;
            }
            if (arg.starts_with("--calculate-benchmark-scores.input="))
            {
                benchmark_scores_input =
                    trim(arg.substr(std::string("--calculate-benchmark-scores.input=").length()));
                calculate_benchmark_scores = true;
                continue;
            }
            if (arg.starts_with("--calculate-benchmark-scores.output="))
            {
                benchmark_scores_output =
                    trim(arg.substr(std::string("--calculate-benchmark-scores.output=").length()));
                calculate_benchmark_scores = true;
                continue;
            }
            if (arg.starts_with("--input="))
            {
                benchmark_scores_input = trim(arg.substr(std::string("--input=").length()));
                continue;
            }
            if (arg.starts_with("--output="))
            {
                benchmark_scores_output = trim(arg.substr(std::string("--output=").length()));
                continue;
            }
            if (arg.starts_with("--compare-boards="))
            {
                const std::vector<std::string> files =
                    java_split(arg.substr(std::string("--compare-boards=").length()), ',');
                if (files.size() == 2)
                {
                    compare_file1 = trim(files[0]);
                    compare_file2 = trim(files[1]);
                }
                continue;
            }
            if (arg.starts_with("--"))
            {
                // A general settings value setter. Java splits with limit 2, so a value may contain
                // further '=' characters (URLs with a query string).
                const std::string body = arg.substr(2);
                const std::size_t separator = body.find('=');
                const std::string property_name =
                    separator == std::string::npos ? body : body.substr(0, separator);
                if (separator != std::string::npos && property_name != "user_data_path")
                {
                    const std::string value = body.substr(separator + 1);
                    if (property_name.starts_with("debug."))
                    {
                        // Java handles the debug settings directly, not through setValue.
                        if (property_name == "debug.enable_detailed_logging")
                        {
                            debug_settings.enable_detailed_logging = parse_boolean(value);
                        }
                        else if (property_name == "debug.single_step_execution")
                        {
                            debug_settings.single_step_execution = parse_boolean(value);
                        }
                        else if (property_name == "debug.trace_insertion_delay")
                        {
                            debug_settings.trace_insertion_delay = std::stoi(value);
                        }
                        else if (property_name == "debug.filter_by_net")
                        {
                            // Java adds to the existing Set<String> instead of replacing it.
                            for (const std::string& net : java_split(value, ','))
                            {
                                const std::string normalized = lowercase(trim(net));
                                if (std::find(debug_settings.filter_by_net.begin(),
                                              debug_settings.filter_by_net.end(), normalized)
                                    == debug_settings.filter_by_net.end())
                                {
                                    debug_settings.filter_by_net.push_back(normalized);
                                }
                            }
                        }
                    }
                    else
                    {
                        set_value(property_name, value);
                    }
                }
                else if (property_name != "user_data_path")
                {
                    logger::FRLogger::instance().warn("Unknown command line argument: " + arg);
                }
            }
            else if (arg.starts_with("-de"))
            {
                // The design file(s) are provided - can be DSN, JSON, SES and/or RULES files.
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    std::vector<std::string> files;
                    std::size_t j = i + 1;
                    while (j < args.size() && !args[j].starts_with("-"))
                    {
                        const std::string raw_arg = trim(args[j]);
                        if (fs::exists(fs::path(raw_arg)))
                        {
                            // A path that exists is taken as-is, even when it contains a '+'.
                            files.push_back(raw_arg);
                        }
                        else if (is_multi_file_concatenation(raw_arg, de_valid_extensions()))
                        {
                            // Legacy concatenation, e.g. file1.dsn+file2.rules.
                            for (const std::string& part : java_split(raw_arg, '+'))
                            {
                                if (!trim(part).empty())
                                {
                                    files.push_back(trim(part));
                                }
                            }
                        }
                        else
                        {
                            files.push_back(raw_arg);
                        }
                        ++j;
                    }

                    // Only one file of each type is used; a duplicate warns and the last one wins.
                    bool has_dsn = false;
                    bool has_ses = false;
                    bool has_rules = false;

                    for (const std::string& raw_file : files)
                    {
                        const std::string file = trim(raw_file);
                        if (file.empty())
                        {
                            continue;
                        }
                        const std::string lower_file = lowercase(file);
                        if (lower_file.ends_with(".dsn"))
                        {
                            if (has_dsn)
                            {
                                logger::FRLogger::instance().warn(
                                    "Multiple DSN files provided in -de argument. Only the last one "
                                    "will be used.");
                            }
                            initial_input_file = file;
                            has_dsn = true;
                        }
                        else if (lower_file.ends_with(".json"))
                        {
                            if (!has_dsn)
                            {
                                initial_input_file = file;
                                has_dsn = true;
                            }
                            else
                            {
                                if (has_ses)
                                {
                                    logger::FRLogger::instance().warn(
                                        "Multiple session files (SES/JSON) provided in -de argument. "
                                        "Only the last one will be used.");
                                }
                                design_session_filename = file;
                                has_ses = true;
                            }
                        }
                        else if (lower_file.ends_with(".ses"))
                        {
                            if (has_ses)
                            {
                                logger::FRLogger::instance().warn(
                                    "Multiple SES files provided in -de argument. Only the last one "
                                    "will be used.");
                            }
                            design_session_filename = file;
                            has_ses = true;
                        }
                        else if (lower_file.ends_with(".rules"))
                        {
                            if (has_rules)
                            {
                                logger::FRLogger::instance().warn(
                                    "Multiple RULES files provided in -de argument. Only the last "
                                    "one will be used.");
                            }
                            initial_rules_file = file;
                            has_rules = true;
                        }
                        else
                        {
                            logger::FRLogger::instance().warn(
                                "Unknown file type in -de argument: " + file
                                + ". Expected .dsn, .json, .ses, or .rules");
                        }
                    }

                    i = j - 1;
                }
            }
            else if (arg.starts_with("-di"))
            {
                // Java stores guiSettings.inputDirectory; the headless port has no GUI settings.
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    ++i;
                }
            }
            else if (arg.starts_with("-do"))
            {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    std::vector<std::string> out_files;
                    std::size_t j = i + 1;
                    while (j < args.size() && !args[j].starts_with("-"))
                    {
                        const std::string raw_arg = trim(args[j]);
                        if (is_multi_file_concatenation(raw_arg, do_valid_extensions()))
                        {
                            for (const std::string& part : java_split(raw_arg, '+'))
                            {
                                if (!trim(part).empty())
                                {
                                    out_files.push_back(trim(part));
                                }
                            }
                        }
                        else if (!raw_arg.empty())
                        {
                            out_files.push_back(raw_arg);
                        }
                        ++j;
                    }
                    if (!out_files.empty())
                    {
                        if (initial_output_file.empty())
                        {
                            initial_output_file = out_files[0];
                            for (std::size_t k = 1; k < out_files.size(); ++k)
                            {
                                additional_output_files.push_back(out_files[k]);
                            }
                        }
                        else
                        {
                            additional_output_files.insert(additional_output_files.end(),
                                                           out_files.begin(), out_files.end());
                        }
                    }
                    i = j - 1;
                }
            }
            else if (arg.starts_with("-drc"))
            {
                // DRC-only mode (must be checked before -dr).
                router_settings.autorouter.enabled = false;
                drc_settings.enabled = true;
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    drc_report_file = args[i + 1];
                    ++i;
                }
            }
            else if (arg.starts_with("-dr"))
            {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    initial_rules_file = args[i + 1];
                    ++i;
                }
            }
            else if (arg.starts_with("-mp"))
            {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    // Java warns that -mp / --router.max_passes is deprecated in favour of
                    // --router.autorouter.max_passes.
                    logger::FRLogger::instance().warn(
                        "The '-mp / --router.max_passes' setting is deprecated, use "
                        "'--router.autorouter.max_passes' instead.");
                    // Integer.decode throws on a malformed value; the outer catch then logs and the
                    // value is re-read as the next argument (Java parity: i is not advanced).
                    int max_passes = integer_decode(args[i + 1]);
                    if (max_passes < 0)
                    {
                        max_passes = 0;
                    }
                    if (max_passes > 9999)
                    {
                        max_passes = 9999;
                    }
                    // Java parity: 0 is allowed and means no limit.
                    router_settings.autorouter.max_passes = max_passes;
                    ++i;
                }
            }
            else if (arg.starts_with("-mt"))
            {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    // Java parity: this sets optimizer.maxThreads only, not the autorouter threads.
                    int max_threads = integer_decode(args[i + 1]);
                    if (max_threads < 0)
                    {
                        max_threads = 0;
                    }
                    if (max_threads > 1024)
                    {
                        max_threads = 1024;
                    }
                    router_settings.optimizer.max_threads = max_threads;
                    ++i;
                }
            }
            else if (arg.starts_with("-oit"))
            {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    try
                    {
                        const float value = std::stof(args[i + 1]);
                        router_settings.optimizer.optimization_improvement_threshold =
                            (value > 0.0f && value < 1.0f) ? value * 100.0f : value;
                    }
                    catch (const std::exception&)
                    {
                        // Java catches NumberFormatException here and keeps the existing setting.
                    }
                    ++i;
                }
            }
            else if (arg.starts_with("-us"))
            {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    // Java parity: the value is ignored, GLOBAL_OPTIMAL is always set.
                    router_settings.optimizer.board_update_strategy =
                        autoroute::BoardUpdateStrategy::GLOBAL_OPTIMAL;
                    ++i;
                }
            }
            else if (arg.starts_with("-is"))
            {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    const std::string op = trim(lowercase(args[i + 1]));
                    router_settings.optimizer.item_selection_strategy =
                        op.starts_with("prio") ? autoroute::ItemSelectionStrategy::PRIORITIZED
                                               : autoroute::ItemSelectionStrategy::SEQUENTIAL;
                    ++i;
                }
            }
            else if (arg == "-l")
            {
                std::string locale_string;
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    locale_string = lowercase(args[i + 1]);
                    replace_all(locale_string, "-", "_");
                    ++i;
                }
                // Java leaves currentLocale untouched when nothing matches.
                if (const auto locale = locale_for(locale_string))
                {
                    current_locale = *locale;
                }
            }
            else if (arg.starts_with("-dl"))
            {
                // Java parity: this disables the file log only, the console log is untouched.
                logging.file.enabled = false;
            }
            else if (arg.starts_with("-da"))
            {
                usage_and_diagnostic_data.disable_analytics = true;
            }
            else if (arg.starts_with("-host"))
            {
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    runtime_environment.host = trim(args[i + 1]);
                    ++i;
                }
            }
            else if (arg.starts_with("-help"))
            {
                show_help_option = true;
            }
            else if (arg.starts_with("-inc"))
            {
                // Ignore net class(es).
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    logger::FRLogger::instance().warn(
                        "The '-inc / --router.ignore_net_classes' setting is deprecated, use "
                        "'--router.autorouter.ignore_net_classes' instead.");
                    router_settings.autorouter.ignore_net_classes = java_split(args[i + 1], ',');
                    ++i;
                }
            }
            else if (arg.starts_with("-dct"))
            {
                // Java stores guiSettings.dialogConfirmationTimeout; no GUI in the headless port.
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    (void)std::stoi(args[i + 1]);
                    ++i;
                }
            }
            else if (arg.starts_with("-ll"))
            {
                // The console log level from the command line.
                if (i + 1 < args.size() && !args[i + 1].starts_with("-"))
                {
                    const std::string level = uppercase(args[i + 1]);
                    logging.console.level = level;
                    logger::FRLogger::instance().set_log_level(level);
                    ++i;
                }
            }
            else
            {
                logger::FRLogger::instance().warn("Unknown command line argument: " + arg);
            }
        }
        catch (const std::exception& e)
        {
            logger::FRLogger::instance().error("There was a problem parsing the '" + args[i]
                                               + "' parameter: " + std::string(e.what()));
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
