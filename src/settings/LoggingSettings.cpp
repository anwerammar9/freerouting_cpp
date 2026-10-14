#include "settings/LoggingSettings.h"

namespace freerouting::settings {

// -------------------------------------------------------------------------------------------
// ConsoleLoggingSettings
// -------------------------------------------------------------------------------------------

std::string ConsoleLoggingSettings::to_string() const
{
    return "ConsoleLoggingSettings";
}

int copy_fields(const ConsoleLoggingSettings& p_source, ConsoleLoggingSettings& p_target)
{
    int changed = 0;
    changed += copy_primitive_field(p_source.enabled, p_target.enabled);
    changed += copy_boxed_field(p_source.level, p_target.level);
    return changed;
}

template <>
const std::vector<SettingsField<ConsoleLoggingSettings>>& settings_fields<ConsoleLoggingSettings>()
{
    using S = ConsoleLoggingSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_plain_leaf_field("enabled", "enabled", &S::enabled),
        settings_leaf_field("level", "level", &S::level),
    };
    return fields;
}

// -------------------------------------------------------------------------------------------
// FileLoggingSettings
// -------------------------------------------------------------------------------------------

std::string FileLoggingSettings::to_string() const
{
    return "FileLoggingSettings";
}

int copy_fields(const FileLoggingSettings& p_source, FileLoggingSettings& p_target)
{
    int changed = 0;
    changed += copy_primitive_field(p_source.enabled, p_target.enabled);
    changed += copy_boxed_field(p_source.level, p_target.level);
    changed += copy_boxed_field(p_source.location, p_target.location);
    return changed;
}

template <>
const std::vector<SettingsField<FileLoggingSettings>>& settings_fields<FileLoggingSettings>()
{
    using S = FileLoggingSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_plain_leaf_field("enabled", "enabled", &S::enabled),
        settings_leaf_field("level", "level", &S::level),
        settings_leaf_field("location", "location", &S::location),
    };
    return fields;
}

// -------------------------------------------------------------------------------------------
// LoggingSettings
// -------------------------------------------------------------------------------------------

std::string LoggingSettings::to_string() const
{
    return "LoggingSettings";
}

int copy_fields(const LoggingSettings& p_source, LoggingSettings& p_target)
{
    int changed = 0;
    changed += copy_fields(p_source.console, p_target.console);
    changed += copy_fields(p_source.file, p_target.file);
    return changed;
}

template <>
const std::vector<SettingsField<LoggingSettings>>& settings_fields<LoggingSettings>()
{
    using S = LoggingSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_object_field("console", "console", &S::console),
        settings_object_field("file", "file", &S::file),
    };
    return fields;
}

} // namespace freerouting::settings
