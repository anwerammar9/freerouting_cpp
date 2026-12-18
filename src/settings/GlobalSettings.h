#pragma once

// Mirrors Java settings/GlobalSettings.java: the aggregate settings object that is persisted to
// <user_data_path>/freerouting.json. Only the headless/CLI-relevant fields are ported; the GUI,
// API-server, MCP-server and network sections of the Java class are omitted (they are ignored when
// loading and not written when saving). The static user-data path handling, the JSON load/save, the
// environment-variable application and the version handling follow the Java code.

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "settings/DebugSettings.h"
#include "settings/LoggingSettings.h"
#include "settings/ProfileSettings.h"
#include "settings/RouterSettings.h"
#include "settings/RuntimeEnvironment.h"
#include "settings/SettingsMerger.h"

namespace freerouting::settings {

class GlobalSettings
{
public:
    GlobalSettings() = default;

    // ---- Java public fields, in Java declaration order (ported subset) ----
    /** Java transient RuntimeEnvironment. Never serialized. */
    RuntimeEnvironment runtime_environment;
    /** JSON "profile". */
    UserProfileSettings user_profile_settings;
    /** JSON "router" (the legacy serialization bridge). */
    RouterSettings router_settings;
    /** JSON "drc". */
    DesignRulesCheckerSettings drc_settings;
    /** JSON "usage_and_diagnostic_data". */
    UsageAndDiagnosticDataSettings usage_and_diagnostic_data;
    /** JSON "feature_flags". */
    FeatureFlagsSettings feature_flags;
    /** JSON "statistics". */
    StatisticsSettings statistics;
    /** JSON "logging". */
    LoggingSettings logging;
    /** Java transient DebugSettings (never serialized). JSON name "debug". */
    DebugSettings debug_settings;
    /** JSON "version". Java has a null-by-default String field. */
    std::optional<std::string> version;

    // ---- transient headless fields (Java declares these transient as well) ----
    bool show_help_option = false;
    std::string initial_input_file;
    std::string initial_output_file;
    std::vector<std::string> additional_output_files;
    std::string initial_rules_file;
    std::string design_session_filename;
    /**
     * C++-only transient field carrying the DRC report path from "-drc <file>". Java keeps a
     * transient BoardFileDetails (drcReportFile) on GlobalSettings; the headless port only needs the
     * file name until the DRC report writer (T701) lands.
     */
    std::string drc_report_file;
    /**
     * Java transient `SettingsMerger settingsMergerProtype`: the sources that do not change at
     * runtime (DefaultSettings, freerouting.json, CLI, environment); each job clones it and adds
     * its DSN (and RULES) source.
     */
    std::shared_ptr<SettingsMerger> settings_merger_prototype;
    /** Java transient `int cliExitCode`. */
    int cli_exit_code = 0;
    /** Java transient `boolean calculateBenchmarkScores` (--calculate-benchmark-scores). */
    bool calculate_benchmark_scores = false;
    /** Java transient `String benchmarkScoresInput`. */
    std::string benchmark_scores_input;
    /** Java transient `String benchmarkScoresOutput`. */
    std::string benchmark_scores_output;
    /** Java transient `String compareFile1` (--compare-boards=a,b). */
    std::string compare_file1;
    /** Java transient `String compareFile2`. */
    std::string compare_file2;
    /**
     * Java transient `Locale currentLocale`, held as the Java `Locale.toString()` text ("en",
     * "de", "zh_TW", ...). Java defaults to the JVM default locale; the headless port starts empty
     * and only "-l <locale>" with a recognised prefix changes it.
     */
    std::string current_locale;

    // ---- accessors kept for the existing call sites ----
    RuntimeEnvironment& get_runtime_environment() { return runtime_environment; }
    RouterSettings& get_router_settings() { return router_settings; }
    DesignRulesCheckerSettings& get_drc_settings() { return drc_settings; }
    UserProfileSettings& get_user_profile_settings() { return user_profile_settings; }
    FeatureFlagsSettings& get_feature_flags() { return feature_flags; }
    UsageAndDiagnosticDataSettings& get_usage_and_diagnostic_data() { return usage_and_diagnostic_data; }
    LoggingSettings& get_logging() { return logging; }
    StatisticsSettings& get_statistics() { return statistics; }
    DebugSettings& get_debug_settings() { return debug_settings; }

    /** Java reads the `version` field; a null value reads as the empty string. */
    std::string get_version() const { return version.value_or(""); }
    /** Sets the `version` field (null clears it). */
    void set_version(std::optional<std::string> p_version) { version = std::move(p_version); }

    /** Java GlobalSettings.supportedLanguages (private final transient). */
    static const std::vector<std::string>& supported_languages();

    // ---- "-de" / "-do" multi-file concatenation (Java isMultiFileConcatenation 961-996) ----

    /** Java GlobalSettings.DE_VALID_EXTENSIONS. */
    static const std::vector<std::string>& de_valid_extensions();

    /** Java GlobalSettings.DO_VALID_EXTENSIONS. */
    static const std::vector<std::string>& do_valid_extensions();

    /**
     * Java isMultiFileConcatenation(rawArg, validExtensions): true when the argument is a
     * '+'-separated list of file names that all carry one of p_valid_extensions, rather than a
     * single path that merely contains a '+'. An empty p_valid_extensions accepts any extension
     * (Java passes null).
     */
    static bool is_multi_file_concatenation(const std::string& p_raw_arg,
                                            const std::vector<std::string>& p_valid_extensions);

    /** Java isMultiFileConcatenation(rawArg): any valid extension. */
    static bool is_multi_file_concatenation(const std::string& p_raw_arg);

    // ---- static user-data path (Java declares these static) ----
    /** Java getUserDataPath(): the directory freerouting.json lives in. */
    static std::string get_user_data_path();
    /** Java setUserDataPath(): no-op once the path has been locked. */
    static void set_user_data_path(const std::string& p_path);
    /** Java lockUserDataPath(). */
    static void lock_user_data_path();
    /** True once lockUserDataPath() has been called. */
    static bool is_user_data_path_locked();
    /** Java getConfigurationFilePath() = <user_data_path>/freerouting.json. */
    static std::string get_configuration_file_path();
    /** Java resetForTesting(): clears the lock and restores the default path. For tests only. */
    static void reset_for_testing();

    /** Java getReleaseSafeVersion(): FREEROUTING_VERSION without a "-SNAPSHOT" suffix. */
    static std::string get_release_safe_version();
    /** Java compareVersionStrings(v1, v2): dot-separated numeric compare with string fallback. */
    static int compare_version_strings(const std::string& p_v1, const std::string& p_v2);

    /**
     * Java GlobalSettings.load(). Reads <user_data_path>/freerouting.json, applies it to a fresh
     * default instance with ReflectionUtil.copyFields (so explicitly-default primitive values are
     * suppressed, exactly like Java), stamps the release-safe version and re-saves when it changed.
     * Returns nullptr when the file is missing (first run) or cannot be parsed (corrupt); Java
     * throws for the missing file and returns null for a corrupt one, both of which the caller
     * treats as "start with defaults".
     */
    static std::unique_ptr<GlobalSettings> load();

    /**
     * Gson-equivalent write of this object to p_path (parent directories are created). Does not
     * stamp the version; used by tests and by callers that manage the path themselves.
     */
    bool save_to_file(const std::string& p_path) const;
    /** Gson-equivalent read of p_path into this object; returns false on I/O or parse errors. */
    bool load_from_file(const std::string& p_path);

    /** Java saveAsJson(): writes to the configuration file with the release-safe version stamped. */
    static bool save_as_json(const GlobalSettings& p_settings);

    /** Java setDefaultValue(propertyName, newValue): load, set, save. */
    static bool set_default_value(const std::string& p_property_name, const std::string& p_new_value);

    /**
     * Java setValue(propertyName, newValue): sets a nested field from text via the field table
     * ("router.max_passes", "feature_flags.multi_threading", ...). Returns false when the property
     * is unknown or the value cannot be parsed.
     */
    bool set_value(const std::string& p_property_name, const std::string& p_new_value);

    /**
     * Java applyNonRouterEnvironmentVariables(): applies every FREEROUTING__* variable (lower-cased
     * with "__" turned into ".") except the router.* ones, which the EnvironmentVariablesSource
     * handles (T306).
     */
    void apply_non_router_environment_variables();

    /**
     * Java applyCommandLineArguments(args). NOTE: full CLI parity is T304; this is the interim
     * parser already used by the CLI.
     */
    void apply_command_line_arguments(const std::vector<std::string>& args);

    std::string to_string() const;
};

/** Java ReflectionUtil.copyFields(source, target) for GlobalSettings. */
int copy_fields(const GlobalSettings& p_source, GlobalSettings& p_target);

template <>
const std::vector<SettingsField<GlobalSettings>>& settings_fields<GlobalSettings>();

} // namespace freerouting::settings
