#include "settings/AppPaths.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

#include "logger/FRLogger.h"

namespace fs = std::filesystem;

namespace freerouting::settings {

namespace {

constexpr const char* kAppDirName = "freerouting";

bool is_blank(const std::string& p_text)
{
    return std::all_of(p_text.begin(), p_text.end(),
                       [](unsigned char c) { return std::isspace(c) != 0; });
}

std::string lower(std::string p_text)
{
    std::transform(p_text.begin(), p_text.end(), p_text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return p_text;
}

/** Java System.getProperty("java.io.tmpdir"). */
std::string process_temp_directory()
{
    for (const char* name : {"TMPDIR", "TEMP", "TMP"})
    {
        if (const char* value = std::getenv(name); value != nullptr && *value != '\0')
        {
            return value;
        }
    }
    return "/tmp";
}

std::string join(const std::string& p_first, const std::string& p_second)
{
    return (fs::path(p_first) / p_second).string();
}

} // namespace

AppPaths::EnvGetter AppPaths::process_environment()
{
    return [](const std::string& p_name) -> std::optional<std::string> {
        if (const char* value = std::getenv(p_name.c_str()); value != nullptr)
        {
            return std::string(value);
        }
        return std::nullopt;
    };
}

std::string AppPaths::platform_os_name()
{
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "Mac OS X";
#else
    return "Linux";
#endif
}

std::string AppPaths::user_home_directory()
{
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
    {
        return home;
    }
    // Java's user.home is %USERPROFILE% on Windows.
    if (const char* user_profile = std::getenv("USERPROFILE"); user_profile != nullptr && *user_profile != '\0')
    {
        return user_profile;
    }
    return ".";
}

std::string AppPaths::get_default_user_data_path()
{
    return resolve_config_directory(platform_os_name(), user_home_directory(), process_environment());
}

std::string AppPaths::get_default_data_directory()
{
    return resolve_data_directory(platform_os_name(), user_home_directory(), process_environment());
}

std::string AppPaths::get_default_log_directory()
{
    return resolve_log_directory(platform_os_name(), user_home_directory(), process_environment());
}

std::string AppPaths::get_default_cache_directory()
{
    return resolve_cache_directory(platform_os_name(), user_home_directory(), process_environment());
}

std::string AppPaths::get_legacy_temp_directory()
{
    return join(process_temp_directory(), kAppDirName);
}

std::string AppPaths::resolve_config_directory(const std::string& p_os_name,
                                               const std::string& p_user_home, const EnvGetter& p_env)
{
    const std::string os = lower(p_os_name);
    if (os.find("win") != std::string::npos)
    {
        const auto app_data = p_env("APPDATA");
        if (app_data && !is_blank(*app_data))
        {
            return join(*app_data, kAppDirName);
        }
        return (fs::path(p_user_home) / "AppData" / "Roaming" / kAppDirName).string();
    }
    if (os.find("mac") != std::string::npos || os.find("darwin") != std::string::npos)
    {
        return (fs::path(p_user_home) / "Library" / "Application Support" / kAppDirName).string();
    }
    const auto xdg_config = p_env("XDG_CONFIG_HOME");
    if (xdg_config && !is_blank(*xdg_config))
    {
        return join(*xdg_config, kAppDirName);
    }
    return (fs::path(p_user_home) / ".config" / kAppDirName).string();
}

std::string AppPaths::resolve_data_directory(const std::string& p_os_name,
                                             const std::string& p_user_home, const EnvGetter& p_env)
{
    const std::string os = lower(p_os_name);
    if (os.find("win") != std::string::npos)
    {
        const auto app_data = p_env("APPDATA");
        if (app_data && !is_blank(*app_data))
        {
            return (fs::path(*app_data) / kAppDirName / "data").string();
        }
        return (fs::path(p_user_home) / "AppData" / "Roaming" / kAppDirName / "data").string();
    }
    if (os.find("mac") != std::string::npos || os.find("darwin") != std::string::npos)
    {
        return (fs::path(p_user_home) / "Library" / "Application Support" / kAppDirName / "data").string();
    }
    const auto xdg_data = p_env("XDG_DATA_HOME");
    if (xdg_data && !is_blank(*xdg_data))
    {
        return join(*xdg_data, kAppDirName);
    }
    return (fs::path(p_user_home) / ".local" / "share" / kAppDirName).string();
}

std::string AppPaths::resolve_log_directory(const std::string& p_os_name,
                                            const std::string& p_user_home, const EnvGetter& p_env)
{
    const std::string os = lower(p_os_name);
    if (os.find("win") != std::string::npos)
    {
        const auto local_app_data = p_env("LOCALAPPDATA");
        if (local_app_data && !is_blank(*local_app_data))
        {
            return (fs::path(*local_app_data) / kAppDirName / "logs").string();
        }
        return (fs::path(p_user_home) / "AppData" / "Local" / kAppDirName / "logs").string();
    }
    if (os.find("mac") != std::string::npos || os.find("darwin") != std::string::npos)
    {
        return (fs::path(p_user_home) / "Library" / "Logs" / kAppDirName).string();
    }
    const auto xdg_state = p_env("XDG_STATE_HOME");
    if (xdg_state && !is_blank(*xdg_state))
    {
        return (fs::path(*xdg_state) / kAppDirName / "logs").string();
    }
    return (fs::path(p_user_home) / ".local" / "state" / kAppDirName / "logs").string();
}

std::string AppPaths::resolve_cache_directory(const std::string& p_os_name,
                                              const std::string& p_user_home, const EnvGetter& p_env)
{
    const std::string os = lower(p_os_name);
    if (os.find("win") != std::string::npos)
    {
        const auto local_app_data = p_env("LOCALAPPDATA");
        if (local_app_data && !is_blank(*local_app_data))
        {
            return (fs::path(*local_app_data) / kAppDirName / "cache").string();
        }
        return (fs::path(p_user_home) / "AppData" / "Local" / kAppDirName / "cache").string();
    }
    if (os.find("mac") != std::string::npos || os.find("darwin") != std::string::npos)
    {
        return (fs::path(p_user_home) / "Library" / "Caches" / kAppDirName).string();
    }
    const auto xdg_cache = p_env("XDG_CACHE_HOME");
    if (xdg_cache && !is_blank(*xdg_cache))
    {
        return join(*xdg_cache, kAppDirName);
    }
    return (fs::path(p_user_home) / ".cache" / kAppDirName).string();
}

void AppPaths::safe_cleanup_legacy_directory(const std::string& p_legacy_dir)
{
    if (p_legacy_dir.empty() || !fs::exists(p_legacy_dir))
    {
        return;
    }
    std::error_code error;
    fs::remove_all(p_legacy_dir, error);
    // Java parity: DirectoryNotEmptyException / AccessDeniedException are swallowed silently; other
    // I/O errors are logged at debug level. remove_all's error_code covers both cases here.
}

bool AppPaths::migrate_legacy_directory(const std::string& p_legacy_dir, const std::string& p_target_dir)
{
    if (p_legacy_dir.empty() || p_target_dir.empty() || p_legacy_dir == p_target_dir)
    {
        return false;
    }

    const std::string legacy_config = join(p_legacy_dir, "freerouting.json");
    const std::string target_config = join(p_target_dir, "freerouting.json");

    if (!fs::exists(legacy_config) || fs::exists(target_config))
    {
        return false;
    }

    try
    {
        fs::create_directories(p_target_dir);
        fs::copy_file(legacy_config, target_config, fs::copy_options::overwrite_existing);
        logger::FRLogger::instance().info(
            "Migrated configuration from legacy temporary location '" + legacy_config + "' to '"
            + target_config + "'.");

        const std::string legacy_data = join(p_legacy_dir, "data");
        const std::string target_data = join(p_target_dir, "data");
        if (fs::exists(legacy_data) && !fs::exists(target_data))
        {
            try
            {
                fs::copy(legacy_data, target_data,
                         fs::copy_options::recursive | fs::copy_options::overwrite_existing);
            }
            catch (const std::exception& e)
            {
                logger::FRLogger::instance().warn(
                    "Could not copy legacy data directory to '" + target_data + "': " + e.what());
            }
        }

        safe_cleanup_legacy_directory(p_legacy_dir);
        return true;
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().warn(
            "Failed to migrate legacy settings from '" + legacy_config + "': " + e.what());
        return false;
    }
}

} // namespace freerouting::settings
