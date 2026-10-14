#include "settings/GlobalSettings.h"

#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

namespace freerouting::settings {

namespace {

namespace fs = std::filesystem;

/** A fresh sub-directory under the gtest temp dir; keeps each test's files isolated. */
std::string unique_directory()
{
    // A process-local counter is not enough: repeated runs (and the parallel ctest workers) would
    // reuse "<tmp>/global_settings_test_1" and find a freerouting.json left by an earlier run.
    static std::mt19937_64 generator(std::random_device{}());
    std::uniform_int_distribution<unsigned long long> distribution;
    const fs::path directory =
        fs::path(::testing::TempDir()) / ("global_settings_test_" + std::to_string(distribution(generator)));
    fs::create_directories(directory);
    return directory.string();
}

std::string unique_path(const std::string& p_file_name)
{
    return (fs::path(unique_directory()) / p_file_name).string();
}

void write_text_file(const std::string& p_path, const std::string& p_text)
{
    fs::create_directories(fs::path(p_path).parent_path());
    std::ofstream output(p_path, std::ios::binary | std::ios::trunc);
    output << p_text;
}

std::string read_text_file(const std::string& p_path)
{
    std::ifstream input(p_path, std::ios::binary);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

/**
 * A freerouting.json written by the Java 2.1.0 jar (its own saveAsJson / setDefaultValue code
 * path), captured verbatim. The router values were set through Java's
 * GlobalSettings.setDefaultValue("router.autorouter.max_passes", "7") etc. so this file exercises
 * the @SerializedName spellings ("max_passes", "max_threads", "strict_drc", "job_timeout") and the
 * sections the C++ port does not model (gui/api_server/mcp_server/network), which must be ignored
 * on load.
 */
constexpr const char* kJavaProducedConfig = R"JSON({
  "profile": {
    "id": "074f30e2-28fa-4395-a700-1af5636980aa",
    "email": "",
    "allow_telemetry": true,
    "allow_contact": true
  },
  "gui": {
    "enabled": true,
    "input_directory": "",
    "dialog_confirmation_timeout": 5,
    "show_routing_summary": true
  },
  "router": {
    "autorouter": {
      "max_passes": 7
    },
    "fanout": {},
    "strict_drc": true,
    "job_timeout": "01:30:00",
    "optimizer": {
      "max_threads": 4
    },
    "scoring": {},
    "router_scoring": {},
    "optimizer_scoring": {}
  },
  "drc": {
    "include_warnings": true,
    "include_errors": true
  },
  "usage_and_diagnostic_data": {
    "disable_analytics": false,
    "track_window_changed": false,
    "track_button_clicked": false
  },
  "feature_flags": {
    "multi_threading": false,
    "inspection_mode": false,
    "other_menu": false,
    "save_jobs": false
  },
  "api_server": {
    "enabled": false,
    "http_allowed": true,
    "endpoints": [
      "http://127.0.0.1:37864"
    ],
    "authentication": {
      "enabled": true,
      "providers": "",
      "google_sheets": {}
    },
    "cors_origins": "",
    "rate_limit": {
      "enabled": false,
      "requests_per_window": 120,
      "window_seconds": 60
    }
  },
  "mcp_server": {
    "enabled": false,
    "stdio": false,
    "http_allowed": true,
    "endpoints": [
      "http://127.0.0.1:37964"
    ],
    "authentication": {
      "enabled": true,
      "providers": "",
      "google_sheets": {}
    },
    "cors_origins": "",
    "rate_limit": {
      "enabled": false,
      "requests_per_window": 120,
      "window_seconds": 60
    },
    "target_api_base_url": "http://127.0.0.1:37864"
  },
  "statistics": {
    "start_time": "2026-10-14 21:45:38",
    "sessions_total": 0,
    "jobs_started": 0,
    "jobs_completed": 0
  },
  "logging": {
    "console": {
      "enabled": true,
      "level": "INFO"
    },
    "file": {
      "enabled": true,
      "level": "INFO",
      "location": "/tmp/java_udp3/freerouting.log"
    }
  },
  "network": {},
  "version": "2.1.0"
}
)JSON";

} // namespace

// ---------------------------------------------------------------------------------------------
// Round trip through the file, i.e. save_to_file -> load_from_file (T303b "done when").
// ---------------------------------------------------------------------------------------------

TEST(GlobalSettingsTest, FileRoundTripPreservesValues)
{
    GlobalSettings original;
    original.user_profile_settings.user_email = std::string("parity@freerouting.test");
    original.user_profile_settings.is_telemetry_allowed = false;
    original.router_settings.autorouter.algorithm = std::string("freerouting");
    original.router_settings.autorouter.max_passes = 7;
    original.router_settings.optimizer.max_threads = 4;
    original.router_settings.strict_drc = true;
    original.router_settings.job_timeout_string = std::string("01:30:00");
    original.drc_settings.include_warnings = false;
    original.feature_flags.multi_threading = true;
    original.usage_and_diagnostic_data.disable_analytics = true;
    original.statistics.sessions_total = 3;
    original.statistics.jobs_started = 2;
    original.logging.console.level = std::string("DEBUG");
    original.logging.file.location = std::string("/tmp/round-trip.log");
    original.version = std::string("2.1.0");

    const std::string path = unique_path("round_trip.json");
    ASSERT_TRUE(original.save_to_file(path));

    GlobalSettings restored;
    ASSERT_TRUE(restored.load_from_file(path));

    // Every serialised field must survive the round trip, so the two JSON renderings are equal.
    EXPECT_EQ(settings_to_json(restored).dump(), settings_to_json(original).dump());

    // Spot checks so the test also documents the concrete values.
    EXPECT_EQ(restored.get_version(), "2.1.0");
    EXPECT_EQ(restored.router_settings.get_max_passes(), 7);
    ASSERT_TRUE(restored.router_settings.optimizer.max_threads.has_value());
    EXPECT_EQ(*restored.router_settings.optimizer.max_threads, 4);
    EXPECT_TRUE(restored.router_settings.is_strict_drc());
    ASSERT_TRUE(restored.router_settings.job_timeout_string.has_value());
    EXPECT_EQ(*restored.router_settings.job_timeout_string, "01:30:00");
    EXPECT_FALSE(restored.drc_settings.include_warnings);
    EXPECT_TRUE(restored.feature_flags.multi_threading);
    ASSERT_TRUE(restored.statistics.sessions_total.has_value());
    EXPECT_EQ(*restored.statistics.sessions_total, 3);
    ASSERT_TRUE(restored.logging.console.level.has_value());
    EXPECT_EQ(*restored.logging.console.level, "DEBUG");
}

// ---------------------------------------------------------------------------------------------
// A config produced by the Java jar loads with the same effective router settings (T303b).
// ---------------------------------------------------------------------------------------------

TEST(GlobalSettingsTest, JavaProducedConfigLoadsRouterSettings)
{
    const std::string path = unique_path("freerouting.json");
    write_text_file(path, kJavaProducedConfig);

    GlobalSettings loaded;
    ASSERT_TRUE(loaded.load_from_file(path));

    // Effective router settings as Java's own getters would report them.
    EXPECT_EQ(loaded.router_settings.get_max_passes(), 7);
    ASSERT_TRUE(loaded.router_settings.optimizer.max_threads.has_value());
    EXPECT_EQ(*loaded.router_settings.optimizer.max_threads, 4);
    EXPECT_TRUE(loaded.router_settings.is_strict_drc());
    ASSERT_TRUE(loaded.router_settings.job_timeout_string.has_value());
    EXPECT_EQ(*loaded.router_settings.job_timeout_string, "01:30:00");

    // The non-router sections the C++ port models.
    EXPECT_EQ(loaded.get_version(), "2.1.0");
    ASSERT_TRUE(loaded.user_profile_settings.user_email.has_value());
    EXPECT_EQ(*loaded.user_profile_settings.user_email, "");
    EXPECT_TRUE(loaded.drc_settings.include_warnings);
    EXPECT_TRUE(loaded.drc_settings.include_errors);
    EXPECT_FALSE(loaded.feature_flags.multi_threading);
    ASSERT_TRUE(loaded.logging.console.level.has_value());
    EXPECT_EQ(*loaded.logging.console.level, "INFO");
    ASSERT_TRUE(loaded.logging.file.location.has_value());
    EXPECT_EQ(*loaded.logging.file.location, "/tmp/java_udp3/freerouting.log");

    // Sections the C++ port does not model (gui/api_server/mcp_server/network) are ignored, so the
    // unmodelled DRC "enabled" transient stays at its fresh default.
    EXPECT_FALSE(loaded.drc_settings.enabled);

    // Re-saving the Java config yields the same effective settings, i.e. nothing is lost for the
    // fields the C++ port owns.
    const std::string re_saved_path = unique_path("re_saved.json");
    ASSERT_TRUE(loaded.save_to_file(re_saved_path));
    GlobalSettings reloaded;
    ASSERT_TRUE(reloaded.load_from_file(re_saved_path));
    EXPECT_EQ(reloaded.router_settings.get_max_passes(), 7);
    ASSERT_TRUE(reloaded.router_settings.optimizer.max_threads.has_value());
    EXPECT_EQ(*reloaded.router_settings.optimizer.max_threads, 4);
    EXPECT_TRUE(reloaded.router_settings.is_strict_drc());
    ASSERT_TRUE(reloaded.router_settings.job_timeout_string.has_value());
    EXPECT_EQ(*reloaded.router_settings.job_timeout_string, "01:30:00");
}

// ---------------------------------------------------------------------------------------------
// The production entry point GlobalSettings::load() reads <user_data_path>/freerouting.json.
// ---------------------------------------------------------------------------------------------

TEST(GlobalSettingsTest, LoadUsesConfigurationFilePath)
{
    const std::string directory = unique_directory();
    write_text_file((fs::path(directory) / "freerouting.json").string(), kJavaProducedConfig);

    GlobalSettings::reset_for_testing();
    GlobalSettings::set_user_data_path(directory);
    ASSERT_EQ(GlobalSettings::get_configuration_file_path(),
              (fs::path(directory) / "freerouting.json").string());

    const std::unique_ptr<GlobalSettings> loaded = GlobalSettings::load();
    GlobalSettings::reset_for_testing();

    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->get_version(), "2.1.0");
    EXPECT_EQ(loaded->router_settings.get_max_passes(), 7);
    ASSERT_TRUE(loaded->router_settings.optimizer.max_threads.has_value());
    EXPECT_EQ(*loaded->router_settings.optimizer.max_threads, 4);
    EXPECT_TRUE(loaded->router_settings.is_strict_drc());
    ASSERT_TRUE(loaded->router_settings.job_timeout_string.has_value());
    EXPECT_EQ(*loaded->router_settings.job_timeout_string, "01:30:00");
}

TEST(GlobalSettingsTest, LoadReturnsNullWhenConfigFileIsMissing)
{
    const std::string directory = unique_directory();

    GlobalSettings::reset_for_testing();
    GlobalSettings::set_user_data_path(directory);
    EXPECT_FALSE(GlobalSettings::is_user_data_path_locked());
    EXPECT_EQ(GlobalSettings::get_user_data_path(), directory);
    EXPECT_EQ(GlobalSettings::get_configuration_file_path(),
              (fs::path(directory) / "freerouting.json").string());
    const std::unique_ptr<GlobalSettings> loaded = GlobalSettings::load();
    GlobalSettings::reset_for_testing();

    // Java throws for the missing file; the headless port returns null, which the caller treats
    // the same way (start with defaults).
    EXPECT_EQ(loaded, nullptr);
}

// ---------------------------------------------------------------------------------------------
// Gson semantics for the written file: transient/unmodelled fields are skipped, 2-space style.
// ---------------------------------------------------------------------------------------------
TEST(GlobalSettingsTest, SaveOmitsTransientAndUnmodelledFields)
{
    GlobalSettings settings;
    settings.debug_settings.enable_detailed_logging = true;
    settings.debug_settings.trace_insertion_delay = 9;

    const std::string path = unique_path("saved.json");
    ASSERT_TRUE(settings.save_to_file(path));
    const std::string text = read_text_file(path);

    ASSERT_FALSE(text.empty());
    // Gson default style: two-space indent, no trailing newline.
    EXPECT_TRUE(text.starts_with("{\n  \"profile\": {"));
    EXPECT_NE(text.back(), '\n');

    // Java `transient` fields are never written.
    EXPECT_EQ(text.find("\"debug\""), std::string::npos);
    EXPECT_EQ(text.find("runtimeEnvironment"), std::string::npos);
    EXPECT_EQ(text.find("logger_key"), std::string::npos);
    // Sections of GlobalSettings that the headless port does not model.
    EXPECT_EQ(text.find("\"gui\""), std::string::npos);
    EXPECT_EQ(text.find("api_server"), std::string::npos);
    EXPECT_EQ(text.find("mcp_server"), std::string::npos);
    EXPECT_EQ(text.find("\"network\""), std::string::npos);

    // Empty nested objects still appear, exactly like the Java writer: "autorouter": {}.
    EXPECT_NE(text.find("\"autorouter\": {}"), std::string::npos);
    // An unset boxed field (the fresh GlobalSettings has version == null) is omitted.
    EXPECT_EQ(text.find("\"version\""), std::string::npos);
}

} // namespace freerouting::settings
