#pragma once

// Non-router settings structs that hang off GlobalSettings. Mirrors the Java classes
// settings/UserProfileSettings.java, DesignRulesCheckerSettings.java, FeatureFlagsSettings.java,
// StatisticsSettings.java and UsageAndDiagnosticDataSettings.java. Fields are std::optional where
// the Java field is a boxed type or a String (null = "not present in this JSON / source"); plain
// primitives stay plain and use copy_primitive_field on load (Java ReflectionUtil.copyFields
// suppresses primitive values equal to their Java default).

#include <optional>
#include <string>
#include <vector>

#include "settings/SettingsFieldTable.h"

namespace freerouting::settings {

/** Java settings/UserProfileSettings.java; JSON name "profile" inside GlobalSettings. */
struct UserProfileSettings
{
    /** Java `String userId` (JSON "id"); null until Freerouting.main assigns a UUID. */
    std::optional<std::string> user_id;
    /** Java `String userEmail = ""` (JSON "email"). */
    std::optional<std::string> user_email = std::string("");
    /** Java `Boolean isTelemetryAllowed = true` (JSON "allow_telemetry"). */
    std::optional<bool> is_telemetry_allowed = true;
    /** Java `Boolean isContactAllowed = true` (JSON "allow_contact"). */
    std::optional<bool> is_contact_allowed = true;

    std::string to_string() const;
};

/** Java ReflectionUtil.copyFields(source, target) for UserProfileSettings. */
int copy_fields(const UserProfileSettings& p_source, UserProfileSettings& p_target);

template <>
const std::vector<SettingsField<UserProfileSettings>>& settings_fields<UserProfileSettings>();

/** Java settings/DesignRulesCheckerSettings.java; JSON name "drc" inside GlobalSettings. */
struct DesignRulesCheckerSettings
{
    /** Java transient boolean: copied by copyFields but never serialized. JSON "enabled". */
    bool enabled = false;
    /** Java `boolean includeWarnings = true` (JSON "include_warnings"). */
    bool include_warnings = true;
    /** Java `boolean includeErrors = true` (JSON "include_errors"). */
    bool include_errors = true;

    /** Java DesignRulesCheckerSettings.clone(). */
    DesignRulesCheckerSettings clone() const { return *this; }

    std::string to_string() const;
};

int copy_fields(const DesignRulesCheckerSettings& p_source, DesignRulesCheckerSettings& p_target);

template <>
const std::vector<SettingsField<DesignRulesCheckerSettings>>& settings_fields<DesignRulesCheckerSettings>();

/** Java settings/FeatureFlagsSettings.java; JSON name "feature_flags" inside GlobalSettings. */
struct FeatureFlagsSettings
{
    /** Java `boolean multiThreading` (JSON "multi_threading"). */
    bool multi_threading = false;
    /** Java `boolean inspectionMode` (JSON "inspection_mode"). */
    bool inspection_mode = false;
    /** Java `boolean otherMenu` (JSON "other_menu", alternate "otherMenu"). */
    bool other_menu = false;
    /** Java `boolean saveJobs` (JSON "save_jobs"). */
    bool save_jobs = false;

    std::string to_string() const;
};

int copy_fields(const FeatureFlagsSettings& p_source, FeatureFlagsSettings& p_target);

template <>
const std::vector<SettingsField<FeatureFlagsSettings>>& settings_fields<FeatureFlagsSettings>();

/** Java settings/StatisticsSettings.java; JSON name "statistics" inside GlobalSettings. */
struct StatisticsSettings
{
    /** Java `String startTime`; the constructor records the current local time. JSON "start_time". */
    std::optional<std::string> start_time;
    /** Java `String endTime`; null until the first counter change. JSON "end_time". */
    std::optional<std::string> end_time;
    /** Java `Integer sessionsTotal = 0` (JSON "sessions_total"). */
    std::optional<int> sessions_total = 0;
    /** Java `Integer jobsStarted = 0` (JSON "jobs_started"). */
    std::optional<int> jobs_started = 0;
    /** Java `Integer jobsCompleted = 0` (JSON "jobs_completed"). */
    std::optional<int> jobs_completed = 0;

    /** Java StatisticsSettings(): sets start_time to "yyyy-MM-dd HH:mm:ss" (system time zone). */
    StatisticsSettings();

    /** Java incrementSessionsTotal(). */
    void increment_sessions_total();
    /** Java incrementJobsStarted(). */
    void increment_jobs_started();
    /** Java incrementJobsCompleted(). */
    void increment_jobs_completed();

    /** Java private setEndTime(). */
    void set_end_time();

    std::string to_string() const;
};

int copy_fields(const StatisticsSettings& p_source, StatisticsSettings& p_target);

template <>
const std::vector<SettingsField<StatisticsSettings>>& settings_fields<StatisticsSettings>();

/** Java settings/UsageAndDiagnosticDataSettings.java; JSON "usage_and_diagnostic_data". */
struct UsageAndDiagnosticDataSettings
{
    /** Java `boolean disableAnalytics` (JSON "disable_analytics"). */
    bool disable_analytics = false;
    /** Java transient `String bigqueryServiceAccountKey` (JSON "bigquery_service_account_key"). */
    std::optional<std::string> bigquery_service_account_key;
    /**
     * Java transient `String loggerKey = TextManager.generateRandomAlphanumericString(32)`.
     * The constructor fills a random 32-character alphanumeric key (never serialized).
     */
    std::optional<std::string> logger_key;
    /** Java `boolean trackWindowChanged` (JSON "track_window_changed"). */
    bool track_window_changed = false;
    /** Java `boolean trackButtonClicked` (JSON "track_button_clicked"). */
    bool track_button_clicked = false;

    /** Java UsageAndDiagnosticDataSettings(): generates loggerKey. */
    UsageAndDiagnosticDataSettings();

    std::string to_string() const;
};

int copy_fields(const UsageAndDiagnosticDataSettings& p_source, UsageAndDiagnosticDataSettings& p_target);

template <>
const std::vector<SettingsField<UsageAndDiagnosticDataSettings>>& settings_fields<UsageAndDiagnosticDataSettings>();

} // namespace freerouting::settings
