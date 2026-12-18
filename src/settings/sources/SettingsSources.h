#pragma once

// Ports of the Java settings/sources classes besides DefaultSettings: the router settings each
// source contributes to the SettingsMerger (null fields = "not set by this source").
// Priorities as in Java: Default 0 < freerouting.json 10 < DSN 20 < SES 30 < RULES 40 <
// environment 55 < CLI 60. RulesFileSettings needs the RULES reader (T204a) and is not ported yet.

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "settings/RouterSettings.h"
#include "settings/SettingsSource.h"

namespace freerouting::settings::sources {

/** Java CliSettings: the router-related command line arguments (priority 60). */
class CliSettings : public SettingsSource
{
public:
    explicit CliSettings(const std::vector<std::string>& p_args);

    std::shared_ptr<RouterSettings> get_settings() override { return settings_; }
    std::string get_source_name() const override { return "CLI Arguments"; }
    int get_priority() const override { return 60; }

    /** Java getParsedArguments: property name -> applied value. */
    const std::map<std::string, std::string>& get_parsed_arguments() const { return parsed_arguments_; }

private:
    void apply_router_setting(RouterSettings& p_settings, const std::string& p_property_name, std::string p_value);

    std::shared_ptr<RouterSettings> settings_ = std::make_shared<RouterSettings>();
    std::map<std::string, std::string> parsed_arguments_;
};

/** Java JsonFileSettings: the "router" object of <user_data_path>/freerouting.json (priority 10). */
class JsonFileSettings : public SettingsSource
{
public:
    /** Java JsonFileSettings(): GlobalSettings.getUserDataPath()/freerouting.json. */
    JsonFileSettings();
    explicit JsonFileSettings(const std::string& p_json_file_path);

    std::shared_ptr<RouterSettings> get_settings() override { return settings_; }
    std::string get_source_name() const override { return "freerouting.json"; }
    int get_priority() const override { return 10; }

private:
    std::shared_ptr<RouterSettings> settings_ = std::make_shared<RouterSettings>();
};

/** Java EnvironmentVariablesSource: FREEROUTING__ROUTER__<PATH> variables (priority 55). */
class EnvironmentVariablesSource : public SettingsSource
{
public:
    /** Java EnvironmentVariablesSource(): the process environment. */
    EnvironmentVariablesSource();
    explicit EnvironmentVariablesSource(const std::map<std::string, std::string>& p_environment);

    std::shared_ptr<RouterSettings> get_settings() override { return settings_; }
    std::string get_source_name() const override { return "Environment Variables"; }
    int get_priority() const override { return 55; }

    const std::map<std::string, std::string>& get_parsed_variables() const { return parsed_variables_; }
    int get_parsed_count() const { return static_cast<int>(parsed_variables_.size()); }

private:
    std::shared_ptr<RouterSettings> settings_ = std::make_shared<RouterSettings>();
    std::map<std::string, std::string> parsed_variables_;
};

/**
 * Java DsnFileSettings (priority 20): the (autoroute_settings ...) of the DSN structure, with the
 * layer arrays seeded from the DSN layer count. The settings library cannot depend on the DSN
 * reader, so the caller passes what DsnReader::read_metadata returned.
 */
class DsnFileSettings : public SettingsSource
{
public:
    DsnFileSettings(std::shared_ptr<RouterSettings> p_extracted_settings, int p_layer_count,
                    const std::string& p_filename);

    std::shared_ptr<RouterSettings> get_settings() override { return settings_; }
    std::string get_source_name() const override { return "DSN file: " + filename_; }
    int get_priority() const override { return 20; }

private:
    std::shared_ptr<RouterSettings> settings_;
    std::string filename_;
};

/** Java SesFileSettings (priority 30): a structural placeholder, SES files carry no router settings. */
class SesFileSettings : public SettingsSource
{
public:
    explicit SesFileSettings(const std::string& p_file_name) : file_name_(p_file_name) {}

    std::shared_ptr<RouterSettings> get_settings() override { return settings_; }
    std::string get_source_name() const override { return "SES file: " + file_name_; }
    int get_priority() const override { return 30; }

private:
    std::shared_ptr<RouterSettings> settings_ = std::make_shared<RouterSettings>();
    std::string file_name_;
};

/**
 * Java RulesFileSettings (priority 40): the (autoroute_settings ...) of a RULES file. The settings
 * library cannot depend on the RULES reader, so the caller passes what
 * designforms::specctra::RulesReader::read_router_settings returned (nullptr: Java's empty
 * RouterSettings for a file without the scope or that cannot be read).
 */
class RulesFileSettings : public SettingsSource
{
public:
    RulesFileSettings(std::shared_ptr<RouterSettings> p_extracted_settings, const std::string& p_file_name)
        : settings_(p_extracted_settings != nullptr ? std::move(p_extracted_settings)
                                                    : std::make_shared<RouterSettings>())
        , file_name_(p_file_name)
    {
    }

    std::shared_ptr<RouterSettings> get_settings() override { return settings_; }
    std::string get_source_name() const override { return "RULES file: " + file_name_; }
    int get_priority() const override { return 40; }

private:
    std::shared_ptr<RouterSettings> settings_;
    std::string file_name_;
};

/**
 * Java ApiSettings (priority 70, the highest): settings given through the API. RoutingJobScheduler
 * also wraps the job's current settings in it so they win over the DSN and RULES sources when it
 * merges again after the board load. (settings/sources/ApiSettings.java: the API module is not in
 * the .md tree; the class is 30 lines.)
 */
class ApiSettings : public SettingsSource
{
public:
    explicit ApiSettings(std::shared_ptr<RouterSettings> p_settings)
        : settings_(p_settings != nullptr ? std::move(p_settings) : std::make_shared<RouterSettings>())
    {
    }

    std::shared_ptr<RouterSettings> get_settings() override { return settings_; }
    std::string get_source_name() const override { return "API Settings"; }
    int get_priority() const override { return 70; }

private:
    std::shared_ptr<RouterSettings> settings_;
};

} // namespace freerouting::settings::sources
