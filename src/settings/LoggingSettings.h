#pragma once

// Mirrors Java settings/LoggingSettings.java (console + file logging configuration). JSON name
// "logging" inside GlobalSettings.

#include <optional>
#include <string>
#include <vector>

#include "settings/SettingsFieldTable.h"

namespace freerouting::settings {

/** Java LoggingSettings.ConsoleLoggingSettings. */
struct ConsoleLoggingSettings
{
    /** Java `boolean enabled = true` (JSON "enabled"). */
    bool enabled = true;
    /** Java `String level = "INFO"` (JSON "level"). */
    std::optional<std::string> level = std::string("INFO");

    std::string to_string() const;
};

int copy_fields(const ConsoleLoggingSettings& p_source, ConsoleLoggingSettings& p_target);

template <>
const std::vector<SettingsField<ConsoleLoggingSettings>>& settings_fields<ConsoleLoggingSettings>();

/** Java LoggingSettings.FileLoggingSettings. */
struct FileLoggingSettings
{
    /** Java `boolean enabled = true` (JSON "enabled"). */
    bool enabled = true;
    /** Java `String level = "INFO"` (JSON "level"). */
    std::optional<std::string> level = std::string("INFO");
    /** Java `String location` (JSON "location"); null until the CLI resolves the log path. */
    std::optional<std::string> location;

    std::string to_string() const;
};

int copy_fields(const FileLoggingSettings& p_source, FileLoggingSettings& p_target);

template <>
const std::vector<SettingsField<FileLoggingSettings>>& settings_fields<FileLoggingSettings>();

/** Java settings/LoggingSettings.java; JSON name "logging" inside GlobalSettings. */
struct LoggingSettings
{
    /** JSON "console". */
    ConsoleLoggingSettings console;
    /** JSON "file". */
    FileLoggingSettings file;

    std::string to_string() const;
};

int copy_fields(const LoggingSettings& p_source, LoggingSettings& p_target);

template <>
const std::vector<SettingsField<LoggingSettings>>& settings_fields<LoggingSettings>();

} // namespace freerouting::settings
