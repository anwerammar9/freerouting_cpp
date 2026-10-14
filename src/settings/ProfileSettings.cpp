#include "settings/ProfileSettings.h"

#include <ctime>
#include <random>

namespace freerouting::settings {

namespace {

/** Java StatisticsSettings date pattern "yyyy-MM-dd HH:mm:ss" in the system time zone. */
std::string format_local_timestamp()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
    return buffer;
}

/** Java TextManager.generateRandomAlphanumericString(length) over [0-9A-Za-z]. */
std::string generate_random_alphanumeric(int p_length)
{
    static constexpr char kAlphabet[] =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    std::random_device device;
    std::mt19937 generator(device());
    std::uniform_int_distribution<int> distribution(0, static_cast<int>(sizeof(kAlphabet)) - 2);
    std::string result;
    result.reserve(static_cast<std::size_t>(p_length));
    for (int i = 0; i < p_length; ++i)
    {
        result += kAlphabet[distribution(generator)];
    }
    return result;
}

} // namespace

// -------------------------------------------------------------------------------------------
// UserProfileSettings
// -------------------------------------------------------------------------------------------

std::string UserProfileSettings::to_string() const
{
    return "UserProfileSettings";
}

int copy_fields(const UserProfileSettings& p_source, UserProfileSettings& p_target)
{
    int changed = 0;
    changed += copy_boxed_field(p_source.user_id, p_target.user_id);
    changed += copy_boxed_field(p_source.user_email, p_target.user_email);
    changed += copy_boxed_field(p_source.is_telemetry_allowed, p_target.is_telemetry_allowed);
    changed += copy_boxed_field(p_source.is_contact_allowed, p_target.is_contact_allowed);
    return changed;
}

template <>
const std::vector<SettingsField<UserProfileSettings>>& settings_fields<UserProfileSettings>()
{
    using S = UserProfileSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_leaf_field("userId", "id", &S::user_id),
        settings_leaf_field("userEmail", "email", &S::user_email),
        settings_leaf_field("isTelemetryAllowed", "allow_telemetry", &S::is_telemetry_allowed),
        settings_leaf_field("isContactAllowed", "allow_contact", &S::is_contact_allowed),
    };
    return fields;
}

// -------------------------------------------------------------------------------------------
// DesignRulesCheckerSettings
// -------------------------------------------------------------------------------------------

std::string DesignRulesCheckerSettings::to_string() const
{
    return "DesignRulesCheckerSettings";
}

int copy_fields(const DesignRulesCheckerSettings& p_source, DesignRulesCheckerSettings& p_target)
{
    int changed = 0;
    // Java parity: `enabled` is transient but public, so copyFields copies it (primitive default
    // suppression applies: only a true value is copied).
    changed += copy_primitive_field(p_source.enabled, p_target.enabled);
    changed += copy_primitive_field(p_source.include_warnings, p_target.include_warnings);
    changed += copy_primitive_field(p_source.include_errors, p_target.include_errors);
    return changed;
}

template <>
const std::vector<SettingsField<DesignRulesCheckerSettings>>& settings_fields<DesignRulesCheckerSettings>()
{
    using S = DesignRulesCheckerSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_transient(settings_plain_leaf_field("enabled", "enabled", &S::enabled)),
        settings_plain_leaf_field("includeWarnings", "include_warnings", &S::include_warnings),
        settings_plain_leaf_field("includeErrors", "include_errors", &S::include_errors),
    };
    return fields;
}

// -------------------------------------------------------------------------------------------
// FeatureFlagsSettings
// -------------------------------------------------------------------------------------------

std::string FeatureFlagsSettings::to_string() const
{
    return "FeatureFlagsSettings";
}

int copy_fields(const FeatureFlagsSettings& p_source, FeatureFlagsSettings& p_target)
{
    int changed = 0;
    changed += copy_primitive_field(p_source.multi_threading, p_target.multi_threading);
    changed += copy_primitive_field(p_source.inspection_mode, p_target.inspection_mode);
    changed += copy_primitive_field(p_source.other_menu, p_target.other_menu);
    changed += copy_primitive_field(p_source.save_jobs, p_target.save_jobs);
    return changed;
}

template <>
const std::vector<SettingsField<FeatureFlagsSettings>>& settings_fields<FeatureFlagsSettings>()
{
    using S = FeatureFlagsSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_plain_leaf_field("multiThreading", "multi_threading", &S::multi_threading),
        settings_plain_leaf_field("inspectionMode", "inspection_mode", &S::inspection_mode),
        settings_plain_leaf_field("otherMenu", "other_menu", &S::other_menu, {"otherMenu"}),
        settings_plain_leaf_field("saveJobs", "save_jobs", &S::save_jobs),
    };
    return fields;
}

// -------------------------------------------------------------------------------------------
// StatisticsSettings
// -------------------------------------------------------------------------------------------

StatisticsSettings::StatisticsSettings()
{
    // Java records the start timestamp in the constructor.
    start_time = format_local_timestamp();
}

void StatisticsSettings::set_end_time()
{
    end_time = format_local_timestamp();
}

void StatisticsSettings::increment_sessions_total()
{
    sessions_total = sessions_total.value_or(0) + 1;
    set_end_time();
}

void StatisticsSettings::increment_jobs_started()
{
    jobs_started = jobs_started.value_or(0) + 1;
    set_end_time();
}

void StatisticsSettings::increment_jobs_completed()
{
    jobs_completed = jobs_completed.value_or(0) + 1;
    set_end_time();
}

std::string StatisticsSettings::to_string() const
{
    return "StatisticsSettings";
}

int copy_fields(const StatisticsSettings& p_source, StatisticsSettings& p_target)
{
    int changed = 0;
    changed += copy_boxed_field(p_source.start_time, p_target.start_time);
    changed += copy_boxed_field(p_source.end_time, p_target.end_time);
    changed += copy_boxed_field(p_source.sessions_total, p_target.sessions_total);
    changed += copy_boxed_field(p_source.jobs_started, p_target.jobs_started);
    changed += copy_boxed_field(p_source.jobs_completed, p_target.jobs_completed);
    return changed;
}

template <>
const std::vector<SettingsField<StatisticsSettings>>& settings_fields<StatisticsSettings>()
{
    using S = StatisticsSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_leaf_field("startTime", "start_time", &S::start_time),
        settings_leaf_field("endTime", "end_time", &S::end_time),
        settings_leaf_field("sessionsTotal", "sessions_total", &S::sessions_total),
        settings_leaf_field("jobsStarted", "jobs_started", &S::jobs_started),
        settings_leaf_field("jobsCompleted", "jobs_completed", &S::jobs_completed),
    };
    return fields;
}

// -------------------------------------------------------------------------------------------
// UsageAndDiagnosticDataSettings
// -------------------------------------------------------------------------------------------

UsageAndDiagnosticDataSettings::UsageAndDiagnosticDataSettings()
{
    logger_key = generate_random_alphanumeric(32);
}

std::string UsageAndDiagnosticDataSettings::to_string() const
{
    return "UsageAndDiagnosticDataSettings";
}

int copy_fields(const UsageAndDiagnosticDataSettings& p_source, UsageAndDiagnosticDataSettings& p_target)
{
    int changed = 0;
    changed += copy_primitive_field(p_source.disable_analytics, p_target.disable_analytics);
    changed += copy_boxed_field(p_source.bigquery_service_account_key, p_target.bigquery_service_account_key);
    changed += copy_boxed_field(p_source.logger_key, p_target.logger_key);
    changed += copy_primitive_field(p_source.track_window_changed, p_target.track_window_changed);
    changed += copy_primitive_field(p_source.track_button_clicked, p_target.track_button_clicked);
    return changed;
}

template <>
const std::vector<SettingsField<UsageAndDiagnosticDataSettings>>&
settings_fields<UsageAndDiagnosticDataSettings>()
{
    using S = UsageAndDiagnosticDataSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_plain_leaf_field("disableAnalytics", "disable_analytics", &S::disable_analytics),
        settings_transient(settings_leaf_field("bigqueryServiceAccountKey", "bigquery_service_account_key",
                                               &S::bigquery_service_account_key)),
        settings_transient(settings_leaf_field("loggerKey", "logger_key", &S::logger_key)),
        settings_plain_leaf_field("trackWindowChanged", "track_window_changed", &S::track_window_changed),
        settings_plain_leaf_field("trackButtonClicked", "track_button_clicked", &S::track_button_clicked),
    };
    return fields;
}

} // namespace freerouting::settings
