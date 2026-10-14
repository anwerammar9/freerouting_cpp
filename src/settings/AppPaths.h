#pragma once

// Mirrors Java settings/AppPaths.java: platform-standard application directories (config / data /
// logs / cache) following OS conventions (Windows AppData, macOS Library, Linux XDG). The only part
// the headless CLI needs is the user-data (config) path plus the legacy-temp migration.

#include <functional>
#include <optional>
#include <string>

namespace freerouting::settings {

class AppPaths
{
public:
    /** Environment lookup (Java Map<String,String>.get); nullopt when unset. */
    using EnvGetter = std::function<std::optional<std::string>(const std::string&)>;

    AppPaths() = delete;

    /** The process environment as an EnvGetter (std::getenv). */
    static EnvGetter process_environment();

    /** Java System.getProperty("os.name") without any vendor suffix. */
    static std::string platform_os_name();
    /** Java System.getProperty("user.home"). */
    static std::string user_home_directory();

    /** Java AppPaths.getDefaultUserDataPath() (where freerouting.json lives). */
    static std::string get_default_user_data_path();
    /** Java AppPaths.getDefaultDataDirectory(). */
    static std::string get_default_data_directory();
    /** Java AppPaths.getDefaultLogDirectory(). */
    static std::string get_default_log_directory();
    /** Java AppPaths.getDefaultCacheDirectory(). */
    static std::string get_default_cache_directory();
    /** Java AppPaths.getLegacyTempDirectory() = <tmpdir>/freerouting. */
    static std::string get_legacy_temp_directory();

    /** Java AppPaths.resolveConfigDirectory(osName, userHome, env). */
    static std::string resolve_config_directory(const std::string& p_os_name,
                                                const std::string& p_user_home, const EnvGetter& p_env);
    /** Java AppPaths.resolveDataDirectory(osName, userHome, env). */
    static std::string resolve_data_directory(const std::string& p_os_name,
                                              const std::string& p_user_home, const EnvGetter& p_env);
    /** Java AppPaths.resolveLogDirectory(osName, userHome, env). */
    static std::string resolve_log_directory(const std::string& p_os_name,
                                             const std::string& p_user_home, const EnvGetter& p_env);
    /** Java AppPaths.resolveCacheDirectory(osName, userHome, env). */
    static std::string resolve_cache_directory(const std::string& p_os_name,
                                               const std::string& p_user_home, const EnvGetter& p_env);

    /**
     * Java AppPaths.migrateLegacyDirectory(legacyDir, targetDir): copies freerouting.json
     * (and the legacy data folder) from the old temp dir to the standard user-data path, then
     * best-effort cleans the legacy directory up. Returns true when a migration happened.
     */
    static bool migrate_legacy_directory(const std::string& p_legacy_dir, const std::string& p_target_dir);

    /** Java AppPaths.safeCleanupLegacyDirectory: best-effort recursive delete, never throws. */
    static void safe_cleanup_legacy_directory(const std::string& p_legacy_dir);
};

} // namespace freerouting::settings
