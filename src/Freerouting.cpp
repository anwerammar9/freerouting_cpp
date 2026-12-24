#include "Freerouting.h"
#include "management/SessionManager.h"
#include "management/HeadlessBoardManager.h"
#include "management/BoardLoader.h"
#include "management/RoutingJobScheduler.h"
#include "core/scoring/BenchmarkScoreCalculator.h"
#include <cctype>
#include <variant>
#include "core/RoutingResultManifest.h"
#include "board/BoardComparator.h"
#include "designforms/specctra/DsnReader.h"
#include "management/RoutingJobSchedulerActionThread.h"
#include "datastructures/Stoppable.h"
#include "board/RoutingBoard.h"
#include "autoroute/BatchAutorouter.h"
#include "autoroute/AutorouteBatchLoop.h"
#include "autoroute/BatchOptimizer.h"
#include "autoroute/RoutingPipeline.h"
#include "designforms/specctra/DsnReader.h"
#include "settings/SettingsMerger.h"
#include "settings/sources/SettingsSources.h"
#include "designforms/specctra/BoardCountsDump.h"
#include "designforms/specctra/DsnReader.h"
#include "designforms/specctra/RulesReader.h"
#include "designforms/specctra/SesReader.h"
#include "core/scoring/BoardStatistics.h"
#include "drc/DrcReport.h"
#include "drc/DesignRulesChecker.h"
#include "designforms/specctra/SessionWriter.h"
#include "designforms/MultiOutputGenerator.h"
#include "settings/AppPaths.h"
#include "settings/sources/DefaultSettings.h"
#include "debug/DebugControl.h"
#include "core/RandomUuid.h"

#include <iostream>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <thread>
#include <climits>
#include <cstdlib>
#include <algorithm>
#include <iomanip>
#include <optional>
#include <random>
#include <sstream>

namespace fs = std::filesystem;

namespace freerouting {

namespace {

/** The bytes of p_path, or nullopt if it does not exist (Java File.exists + Files.readAllBytes). */
std::optional<std::string> read_file_if_exists(const std::string& p_path)
{
    std::error_code ec;
    if (!fs::exists(p_path, ec)) {
        return std::nullopt;
    }
    std::ifstream in(p_path, std::ios::binary);
    if (!in) {
        logger::FRLogger::instance().warn("Failed to read rules file: " + p_path);
        return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

/** Java new DsnFileSettings(input data, input file name): the DSN metadata's router settings. */
std::shared_ptr<settings::sources::DsnFileSettings> dsn_file_settings(const std::string& p_input_file)
{
    std::ifstream metadata_stream(p_input_file, std::ios::binary);
    const designforms::specctra::BoardReadResult metadata_result =
        designforms::specctra::DsnReader::read_metadata(metadata_stream);
    std::shared_ptr<settings::RouterSettings> extracted;
    int layer_count = 0;
    if (const auto* success = std::get_if<designforms::specctra::board_read_result::Success>(&metadata_result);
        success != nullptr && success->metadata.has_value())
    {
        extracted = success->metadata->router_settings;
        layer_count = success->metadata->layer_count;
    }
    return std::make_shared<settings::sources::DsnFileSettings>(
        extracted, layer_count, fs::path(p_input_file).filename().string());
}

} // namespace

std::string Freerouting::VERSION_NUMBER_STRING = std::string("v") +
    std::string(constants::FREEROUTING_VERSION.data()) +
    " (build-date: " + std::string(constants::FREEROUTING_BUILD_DATE.data()) + ")";

std::unique_ptr<settings::GlobalSettings> Freerouting::globalSettings = nullptr;

int Freerouting::main(const std::vector<std::string>& args)
{
    FR_TRACE_ENTRY("MainApplication.main()");

    if (!args.empty() && args[0] == "--dump-board-counts") {
        return dump_board_counts(args);
    }
    if (!args.empty() && args[0] == "--write-ses") {
        return write_ses_without_routing(args);
    }

    // Determine the user data directory
    fs::path userdata_path;

    // Default: use temp directory + "freerouting"
    const char* tmpdir = std::getenv("TMPDIR");
    if (!tmpdir) tmpdir = std::getenv("TEMP");
    if (!tmpdir) tmpdir = std::getenv("TMP");
    if (!tmpdir) tmpdir = "/tmp";
    userdata_path = fs::path(tmpdir) / "freerouting";

    // Override from environment variable
    const char* env_user_data = std::getenv("FREEROUTING__USER_DATA_PATH");
    if (env_user_data) {
        userdata_path = fs::path(env_user_data);
    }

    // Override from command line --user_data_path=
    for (const auto& arg : args) {
        if (arg.starts_with("--user_data_path=")) {
            userdata_path = fs::path(arg.substr(std::string("--user_data_path=").length()));
            break;
        }
    }

    // Create directory if it doesn't exist
    if (!fs::exists(userdata_path)) {
        std::error_code ec;
        fs::create_directories(userdata_path, ec);
        if (ec) {
            logger::FRLogger::instance().warn("Could not create user data directory: " + userdata_path.string());
        }
    }

    // User data path will be set on globalSettings instance after it's created

    // Handle logging arguments early (Java Freerouting.main 1167-1206 pre-parses them before the
    // settings exist). Java parity: "-dl" switches off the FILE log only, which the C++ logger does
    // not have, so it must not silence the console here; GlobalSettings records
    // logging.file.enabled = false for it.
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg.starts_with("--logging.console.enabled=")) {
            const std::string value = arg.substr(std::string("--logging.console.enabled=").length());
            if (value != "true" && value != "TRUE" && value != "True") {
                logger::FRLogger::instance().disable_logging();
            }
        } else if (arg.starts_with("--logging.console.level=")) {
            logger::FRLogger::instance().set_log_level(
                arg.substr(std::string("--logging.console.level=").length()));
        } else if (arg == "-ll" && i + 1 < args.size()) {
            logger::FRLogger::instance().set_log_level(args[i + 1]);
        }
    }
    // Detailed trace logging
    for (const auto& arg : args) {
        if (arg.starts_with("--debug.enable_detailed_logging=")) {
            std::string val = arg.substr(std::string("--debug.enable_detailed_logging=").length());
            if (val == "true" || val == "1") {
                logger::FRLogger::instance().set_log_level("TRACE");
                logger::FRLogger::instance().set_granular_trace_enabled(true);
            }
            break;
        }
    }

    logger::FRLogger::instance().info("Freerouting " + VERSION_NUMBER_STRING);

    // Try to load existing settings
    try {
        auto loaded = settings::GlobalSettings::load();
        if (loaded) {
            globalSettings = std::move(loaded);
            logger::FRLogger::instance().debug("Settings were loaded from freerouting.json");
        }
    } catch (...) {
        // Ignore errors during settings load
    }

    // If settings are null or version mismatch, create fresh settings
    if (!globalSettings || globalSettings->get_version() != std::string(constants::FREEROUTING_VERSION)) {
        // Java: keep the user id of the loaded settings, a new random UUID when there were none.
        std::string user_id = globalSettings
            ? globalSettings->get_user_profile_settings().user_id.value_or("")
            : core::random_uuid();

        globalSettings = std::make_unique<settings::GlobalSettings>();
        if (!user_id.empty()) {
            globalSettings->get_user_profile_settings().user_id = user_id;
        }
        globalSettings->set_version(std::string(constants::FREEROUTING_VERSION));

        try {
            settings::GlobalSettings::save_as_json(*globalSettings);
        } catch (...) {
            // Ignore errors during settings save
        }
    }

    // C++ only: earlier C++ builds saved freerouting.json without a user id (Java always has one), and
    // RoutingJobScheduler.enqueueJob rejects a session without it.
    if (!globalSettings->get_user_profile_settings().user_id.has_value()
        || globalSettings->get_user_profile_settings().user_id->empty()) {
        globalSettings->get_user_profile_settings().user_id = core::random_uuid();
    }

    // Set user data path on the instance
    if (fs::exists(userdata_path)) {
        globalSettings->set_user_data_path(userdata_path.string());
    }
    globalSettings->lock_user_data_path();

    globalSettings->apply_non_router_environment_variables();

    // Populate runtime environment
    auto& runtime_env = globalSettings->get_runtime_environment();
    runtime_env.freerouting_version = std::string(constants::FREEROUTING_VERSION) + "," +
        std::string(constants::FREEROUTING_BUILD_DATE);
    runtime_env.app_started_at = std::chrono::system_clock::now();
    runtime_env.command_line_arguments = [&args]() {
        std::string joined;
        for (size_t i = 0; i < args.size(); ++i) {
            if (i > 0) joined += " ";
            joined += args[i];
        }
        return joined;
    }();

    // Architecture info (C++ equivalent of os.name, os.arch, os.version)
#if defined(_WIN32)
    runtime_env.architecture = "Windows";
#elif defined(__linux__)
    runtime_env.architecture = "Linux";
#elif defined(__APPLE__)
    runtime_env.architecture = "macOS";
#else
    runtime_env.architecture = "Unknown";
#endif

#ifdef __x86_64__
    runtime_env.architecture += ",x86_64";
#elif defined(__aarch64__)
    runtime_env.architecture += ",aarch64";
#elif defined(__arm__)
    runtime_env.architecture += ",arm";
#endif

    runtime_env.java = "C++20"; // No JVM in C++ build
    runtime_env.system_language = "en"; // TODO: Get actual system locale
    runtime_env.cpu_cores = static_cast<int>(std::thread::hardware_concurrency());

    // RAM estimation - approximate via total memory (platform-specific)
    long ram_mb = 0;
#ifdef __linux__
    std::ifstream meminfo("/proc/meminfo");
    std::string line;
    while (std::getline(meminfo, line)) {
        if (line.starts_with("MemTotal:")) {
            long kb = 0;
            if (sscanf(line.c_str(), "MemTotal: %ld kB", &kb) == 1) {
                ram_mb = kb / 1024;
            }
            break;
        }
    }
#endif
    runtime_env.ram = static_cast<int>(ram_mb);

    logger::FRLogger::instance().debug("Version: " + runtime_env.freerouting_version);
    logger::FRLogger::instance().debug("Command line arguments: '" + runtime_env.command_line_arguments + "'");
    logger::FRLogger::instance().debug("Architecture: " + runtime_env.architecture);
    logger::FRLogger::instance().debug("Runtime: " + runtime_env.java);
    logger::FRLogger::instance().debug("System Language: " + runtime_env.system_language);
    logger::FRLogger::instance().debug("Hardware: " + std::to_string(runtime_env.cpu_cores) + " CPU cores," +
        std::to_string(runtime_env.ram) + " MB RAM");

    // Apply command line arguments to settings
    globalSettings->apply_command_line_arguments(args);
    // Java DebugControl reads Freerouting.globalSettings.debugSettings on every check.
    debug::DebugControl::instance().set_settings(&globalSettings->debug_settings);
    // Java RoutingJobScheduler reads Freerouting.globalSettings too.
    management::RoutingJobScheduler::instance().set_global_settings(globalSettings.get());

    // Java Freerouting.main: --compare-boards=a,b compares the two boards and exits.
    if (!globalSettings->compare_file1.empty() && !globalSettings->compare_file2.empty()) {
        const bool success = compare_board_files(globalSettings->compare_file1, globalSettings->compare_file2);
        return success ? 0 : 1;
    }

    // Java Freerouting.main: --calculate-benchmark-scores runs the bulk score recalculation and exits.
    if (globalSettings->calculate_benchmark_scores) {
        if (globalSettings->benchmark_scores_input.empty() || globalSettings->benchmark_scores_output.empty()) {
            logger::FRLogger::instance().error(
                "Both --input=<path> and --output=<path> must be specified with --calculate-benchmark-scores");
            return 1;
        }
        return core::scoring::BenchmarkScoreCalculator::run(globalSettings->benchmark_scores_input,
                                                           globalSettings->benchmark_scores_output);
    }

    // Handle help option
    if (globalSettings->show_help_option) {
        print_help();
        return 0;
    }

    // Java Freerouting.main: the settings merger prototype from the sources that do not change at
    // runtime; each CLI job clones it and adds the DSN source of its input file.
    globalSettings->settings_merger_prototype = std::make_shared<settings::SettingsMerger>(
        std::vector<std::shared_ptr<settings::SettingsSource>>{
            std::make_shared<settings::sources::DefaultSettings>(),
            std::make_shared<settings::sources::JsonFileSettings>(),
            std::make_shared<settings::sources::CliSettings>(args),
            std::make_shared<settings::sources::EnvironmentVariablesSource>()});

    // Run CLI or DRC mode. Java parity (Freerouting.main 1645-1652): the DRC path is taken when a
    // DRC report file was given, not merely when "-drc" enabled the DRC settings — "-drc" without a
    // file name runs the normal CLI path with the autorouter switched off.
    bool cli_result;
    if (!globalSettings->drc_report_file.empty()) {
        cli_result = InitializeDRC(*globalSettings);
    } else {
        cli_result = InitializeCLI(*globalSettings);
    }

    if (!cli_result) {
        ShutdownApplication();
        FR_TRACE_EXIT("MainApplication.main()");
        return 1;
    }

    ShutdownApplication();
    FR_TRACE_EXIT("MainApplication.main()");
    // Java: System.exit(globalSettings.cliExitCode), set by computeCliExitCode.
    return globalSettings->cli_exit_code;
}

bool Freerouting::InitializeCLI(settings::GlobalSettings& globalSettings)
{
    if (globalSettings.initial_input_file.empty() || globalSettings.initial_output_file.empty()) {
        logger::FRLogger::instance().error(
            "Both an input file and an output file must be specified with command line arguments if you are running in CLI mode.");
        return false;
    }

    // Start a new Freerouting session
    auto cli_session = management::SessionManager::instance().create_session(
        globalSettings.get_user_profile_settings().user_id.value_or(""),
        "Freerouting/" + globalSettings.get_version());

    // Create a new routing job (Java new RoutingJob(cliSession.id)).
    std::shared_ptr<core::RoutingJob> routingJob = core::RoutingJob::for_session(cli_session->get_id());

    // Load the input file
    try {
        routingJob->set_input(globalSettings.initial_input_file);
    } catch (const std::exception& e) {
        logger::FRLogger::instance().error("Couldn't load the input file '" + globalSettings.initial_input_file + "': " + e.what());
    }
    if (!routingJob->input.has_value()) {
        // Java initializeCli aborts here (routingJob.input == null) with exit code 1.
        logger::FRLogger::instance().warn(
            "Couldn't read the input file '" + globalSettings.initial_input_file + "', aborting.");
        globalSettings.cli_exit_code = 1;
        return false;
    }

    // Java cliSession.addJob(routingJob) = RoutingJobScheduler.enqueueJob (the job is QUEUED; the scheduler
    // starts it once it is READY_TO_START below).
    cli_session->add_job(routingJob);
    management::RoutingJobScheduler& scheduler = management::RoutingJobScheduler::instance();
    try {
        scheduler.enqueue_job(routingJob);
    } catch (const std::exception& e) {
        logger::FRLogger::instance().error(std::string("Couldn't enqueue the routing job: ") + e.what());
        globalSettings.cli_exit_code = 1;
        return false;
    }

    // Delete existing output file if it exists
    fs::path output_path(globalSettings.initial_output_file);
    if (fs::exists(output_path)) {
        std::error_code ec;
        fs::remove(output_path, ec);
        if (ec) {
            logger::FRLogger::instance().warn("Couldn't delete the file '" + globalSettings.initial_output_file + "'");
        }
    }

    routingJob->try_to_set_output_file(globalSettings.initial_output_file);

    // Java initializeCli: clone the merger prototype, add the DSN source of the input file and the RULES
    // source of the job's rules file, and merge into the job's router settings.
    settings::SettingsMerger settings_merger = globalSettings.settings_merger_prototype != nullptr
        ? globalSettings.settings_merger_prototype->clone()
        : settings::SettingsMerger(std::vector<std::shared_ptr<settings::SettingsSource>>{
              std::make_shared<settings::sources::DefaultSettings>()});
    settings_merger.add_or_replace_source(management::RoutingJobScheduler::dsn_file_settings(
        routingJob->input->data.value_or(""), routingJob->input->filename));
    if (!globalSettings.initial_rules_file.empty()) {
        routingJob->set_rules(globalSettings.initial_rules_file);
        if (routingJob->rules.has_value() && routingJob->rules->data.has_value()) {
            settings_merger.add_or_replace_source(management::RoutingJobScheduler::rules_file_settings(
                *routingJob->rules->data, routingJob->rules->filename));
        }
    }
    routingJob->router_settings = settings_merger.merge();
    routingJob->drc_settings = globalSettings.get_drc_settings();
    routingJob->set_state(core::RoutingJobState::READY_TO_START);

    // Wait for the RoutingJobScheduler to finish the job (success, timeout, cancel, or error). Java polls every
    // 500 ms; 100 ms here (the same states, a shorter wait). INVALID also ends the wait: Java would wait forever
    // for a job the scheduler rejected (an input whose content has no known format).
    const auto is_cli_terminal_state = [](core::RoutingJobState p_state) {
        return p_state == core::RoutingJobState::COMPLETED || p_state == core::RoutingJobState::TERMINATED
            || p_state == core::RoutingJobState::TIMED_OUT || p_state == core::RoutingJobState::CANCELLED
            || p_state == core::RoutingJobState::INVALID;
    };
    while (!is_cli_terminal_state(routingJob->get_state())) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    // The job's thread logs "finished" before the timeout monitor may still turn COMPLETED into TIMED_OUT.
    scheduler.join_job_threads();

    if (routingJob->board != nullptr) {
        const int final_incomplete = autoroute::BatchOptimizer::calculate_incomplete_count(routingJob->board.get());
        logger::FRLogger::instance().info(
            "Routing completed. Incomplete connections: " + std::to_string(final_incomplete));
    }

    const bool output_written = write_cli_output_if_available(globalSettings, *routingJob);

    // Java computeCliExitCode: COMPLETED/TIMED_OUT with an output file written is a success.
    globalSettings.cli_exit_code = (output_written
                                    && (routingJob->get_state() == core::RoutingJobState::COMPLETED
                                        || routingJob->get_state() == core::RoutingJobState::TIMED_OUT))
        ? 0
        : 1;
    write_cli_result_manifest_if_requested(globalSettings, *routingJob, output_written, globalSettings.cli_exit_code);
    return globalSettings.cli_exit_code == 0;
}

namespace {

/**
 * Java Freerouting.loadBoardFromFile: a DSN through DsnReader.readBoard (Success or OutlineMissing); a ".json"
 * file is a KiCad design JSON, whose reader is out of scope in the C++ port (nullptr, like a failed read).
 */
std::unique_ptr<board::RoutingBoard> load_board_from_file(const std::filesystem::path& p_file)
{
    std::string lower = p_file.filename().string();
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.ends_with(".json")) {
        logger::FRLogger::instance().error("KiCad JSON boards cannot be loaded: the KiCad JSON reader is not ported.");
        return nullptr;
    }
    std::ifstream input(p_file, std::ios::binary);
    if (!input) {
        throw std::runtime_error(p_file.string() + " (cannot be read)");
    }
    designforms::specctra::BoardReadResult result =
        designforms::specctra::DsnReader::read_board(input, p_file.filename().string());
    if (auto* success = std::get_if<designforms::specctra::board_read_result::Success>(&result)) {
        return std::move(success->board);
    }
    if (auto* outline_missing = std::get_if<designforms::specctra::board_read_result::OutlineMissing>(&result)) {
        return std::move(outline_missing->board);
    }
    return nullptr;
}

} // namespace

bool Freerouting::compare_board_files(const std::string& file1Path, const std::string& file2Path)
{
    auto& log = logger::FRLogger::instance();
    log.info("Starting comparison of board files: " + file1Path + " and " + file2Path);
    try {
        std::error_code ec;
        if (!std::filesystem::exists(file1Path, ec)) {
            log.error("Comparison file 1 does not exist: " + file1Path);
            return false;
        }
        if (!std::filesystem::exists(file2Path, ec)) {
            log.error("Comparison file 2 does not exist: " + file2Path);
            return false;
        }

        const std::unique_ptr<board::RoutingBoard> board1 = load_board_from_file(file1Path);
        const std::unique_ptr<board::RoutingBoard> board2 = load_board_from_file(file2Path);
        if (board1 == nullptr || board2 == nullptr) {
            log.error("Failed to load one or both boards for comparison.");
            return false;
        }

        const board::BoardComparator::ComparisonResult result = board::BoardComparator::compare(*board1, *board2, 1e-3);

        // Java IO.println(result.report).
        std::cout << result.report << '\n' << std::flush;

        if (result.are_equal) {
            log.info("SUCCESS: Boards are identical.");
        } else {
            log.warn("WARNING: Differences detected between the loaded boards.");
        }
        return result.are_equal;
    } catch (const std::exception& e) {
        log.error(std::string("Error during board files comparison: ") + e.what());
        return false;
    }
}

void Freerouting::write_cli_result_manifest_if_requested(const settings::GlobalSettings& globalSettings,
                                                         const core::RoutingJob& routingJob, bool outputWritten,
                                                         int exitCode)
{
    const std::optional<std::string>& path = routingJob.router_settings.result_json_path;
    if (!path || path->find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
        return;
    }
    try {
        // Java passes globalSettings.runtimeEnvironment.cpuScore (RuntimeEnvironment.measureCpuScore), which the
        // C++ does not measure: cpu_score stays null and is left out of the manifest.
        const core::RoutingResultManifest manifest = core::RoutingResultManifest::from_job(
            routingJob, globalSettings.initial_input_file, outputWritten, exitCode, std::nullopt);
        core::RoutingResultManifest::write(*path, manifest);
    } catch (const std::exception&) {
        logger::FRLogger::instance().error("Couldn't write routing result manifest to '" + *path + "'");
    }
}

bool Freerouting::write_cli_output_if_available(settings::GlobalSettings& globalSettings,
                                                const core::RoutingJob& routingJob)
{
    auto& log = logger::FRLogger::instance();
    // Java writeCliOutputIfAvailable: only a finished job with an output writes anything. Java's
    // BoardFileDetails data is never null (new byte[0]), so an output without data (a DSN output, which the
    // job never fills) still writes an empty file that does not count as written.
    if (!routingJob.output.has_value()) {
        return false;
    }
    if (routingJob.get_state() != core::RoutingJobState::COMPLETED
        && routingJob.get_state() != core::RoutingJobState::TIMED_OUT) {
        return false;
    }

    bool any_written = false;
    try {
        const fs::path output_file_path(globalSettings.initial_output_file);
        log.info("Saving output file '" + fs::absolute(output_file_path).string() + "' ("
                 + core::to_string(routingJob.output->format) + ")...");
        {
            std::ofstream out(output_file_path, std::ios::binary);
            out << routingJob.output->data.value_or("");
            if (!out) {
                throw std::ios_base::failure("write failed");
            }
        }
        std::error_code ec;
        if (fs::exists(output_file_path, ec) && fs::file_size(output_file_path, ec) > 0) {
            log.info("Successfully saved output file '" + fs::absolute(output_file_path).string() + "' ("
                     + std::to_string(fs::file_size(output_file_path)) + " bytes).");
            any_written = true;
        }
    } catch (const std::exception& e) {
        log.error("Couldn't save the output file '" + globalSettings.initial_output_file + "': " + e.what());
    }

    // Every "-do" file beyond the first is generated by MultiOutputGenerator (only SES in 2.1); a format it
    // does not produce is skipped silently.
    if (routingJob.board != nullptr) {
        const std::string design_name = routingJob.get_name();
        for (const std::string& add_path_str : globalSettings.additional_output_files) {
            try {
                const fs::path add_path(add_path_str);
                core::FileFormat fmt = core::RoutingJob::get_file_format_from_path(add_path_str);
                if (fmt == core::FileFormat::UNKNOWN) {
                    std::string lower = add_path_str;
                    std::transform(lower.begin(), lower.end(), lower.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    if (lower.ends_with(".drc.json") || lower.ends_with(".drc")) {
                        fmt = core::FileFormat::DRC_JSON;
                    }
                }
                if (fmt == core::FileFormat::UNKNOWN) {
                    continue;
                }
                const auto out_result = designforms::MultiOutputGenerator::generate_outputs(
                    routingJob.board.get(), design_name, {fmt}, false);
                const auto bytes = out_result.get_file(fmt);
                if (!bytes.has_value()) {
                    continue;
                }
                if (add_path.has_parent_path()) {
                    fs::create_directories(add_path.parent_path());
                }
                {
                    std::ofstream add_stream(add_path, std::ios::binary);
                    add_stream.write(reinterpret_cast<const char*>(bytes->data()),
                                     static_cast<std::streamsize>(bytes->size()));
                    if (!add_stream) {
                        throw std::ios_base::failure("write failed");
                    }
                }
                any_written = true; // Java anyWritten: an additional file counts as output
                log.info("Successfully saved additional output file '" + fs::absolute(add_path).string() + "' ("
                         + std::to_string(fs::file_size(add_path)) + " bytes).");
            } catch (const std::exception& ex) {
                log.error("Failed to write additional output file '" + add_path_str + "': " + ex.what());
            }
        }
    }
    return any_written;
}

bool Freerouting::InitializeDRC(settings::GlobalSettings& globalSettings)
{
    if (globalSettings.initial_input_file.empty()) {
        logger::FRLogger::instance().error("An input file must be specified with -de argument in DRC mode.");
        return false;
    }

    // Start a new Freerouting session
    auto drc_session = management::SessionManager::instance().create_session(
        globalSettings.get_user_profile_settings().user_id.value_or(""),
        "Freerouting/" + globalSettings.get_version());

    // Create a new routing job (but won't route it)
    core::RoutingJob drcJob(drc_session->get_id());
    drcJob.drc_report_file = globalSettings.drc_report_file;

    try {
        logger::FRLogger::instance().info("Loading DSN file for DRC: " + globalSettings.initial_input_file);
        drcJob.set_input(globalSettings.initial_input_file);
    } catch (const std::exception& e) {
        logger::FRLogger::instance().error("Couldn't load the input file '" + globalSettings.initial_input_file + "': " + e.what());
        std::exit(1);
    }

    // Load the board without routing (Java BoardLoader.loadBoardIfNeeded).
    if (!management::BoardLoader::load_board_if_needed(drcJob)) {
        logger::FRLogger::instance().error("Failed to load board for DRC check");
        std::exit(1);
    }
    auto& log = logger::FRLogger::instance();

    // Load the rules file if specified for DRC.
    if (!globalSettings.initial_rules_file.empty()) {
        std::optional<std::string> rules_data = read_file_if_exists(globalSettings.initial_rules_file);
        if (rules_data.has_value()) {
            log.info("Loading RULES file for DRC: " + globalSettings.initial_rules_file);
            std::istringstream rules_stream(*rules_data);
            // Java uses drcJob.name, the input file name without its extension.
            designforms::specctra::RulesReader::read(rules_stream,
                fs::path(globalSettings.initial_input_file).stem().string(), *drcJob.board, &drcJob.router_settings);
            log.info("RULES file loaded for DRC successfully");
        } else {
            log.warn("RULES file for DRC not found: " + globalSettings.initial_rules_file);
        }
    }

    // Load the session file if specified for DRC (-de a.dsn b.ses).
    if (!globalSettings.design_session_filename.empty()) {
        std::error_code ec;
        const std::string& session_file = globalSettings.design_session_filename;
        if (fs::exists(session_file, ec)) {
            std::string lower = session_file;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.size() >= 5 && lower.compare(lower.size() - 5, 5, ".json") == 0) {
                // KiCad JSON sessions (KiCadJsonReader.importSession) are out of scope.
                log.error("Failed to load session file for DRC: KiCad JSON sessions are not supported");
            } else {
                log.info("Loading SES file for DRC: " + session_file);
                try {
                    std::ifstream ses_stream(session_file, std::ios::binary);
                    const designforms::specctra::SesImportSummary summary =
                        designforms::specctra::SesReader::read(ses_stream, *drcJob.board);
                    log.info("SES file loaded for DRC: " + std::to_string(summary.wires_imported) + " wires, "
                        + std::to_string(summary.vias_imported) + " vias imported"
                        + (summary.errors_encountered > 0
                                  ? " (" + std::to_string(summary.errors_encountered) + " errors)"
                                  : std::string()));
                } catch (const std::exception& e) {
                    log.error(std::string("Failed to load session file for DRC: ") + e.what());
                }
            }
        } else {
            log.warn("Session file for DRC not found: " + session_file);
        }
    }

    // Run the DRC check; the coordinate unit defaults to mm.
    drc::DesignRulesChecker drc_checker(drcJob.board.get(), globalSettings.get_drc_settings());
    const std::string source_file_name = fs::path(globalSettings.initial_input_file).filename().string();
    std::unique_ptr<drc::DrcReport> report = drc_checker.generate_report(source_file_name, "mm");

    // Final quality scores of the report, with the DSN settings merged over the prototype.
    try {
        settings::SettingsMerger settings_merger = globalSettings.settings_merger_prototype != nullptr
            ? globalSettings.settings_merger_prototype->clone()
            : settings::SettingsMerger(std::vector<std::shared_ptr<settings::SettingsSource>>{
                  std::make_shared<settings::sources::DefaultSettings>()});
        settings_merger.add_or_replace_source(dsn_file_settings(globalSettings.initial_input_file));
        const settings::RouterSettings router_settings = settings_merger.merge();
        core::scoring::BoardStatistics final_stats(drcJob.board.get());
        report->quality_score = static_cast<double>(final_stats.get_router_score(router_settings));
        report->optimizer_score = static_cast<double>(final_stats.get_optimizer_score(router_settings));
    } catch (const std::exception& e) {
        log.warn(std::string("Failed to calculate quality score for DRC report: ") + e.what());
    }

    const std::string drc_report_json = report->to_json();

    // Output the DRC report.
    if (!drcJob.drc_report_file.empty()) {
        std::error_code absolute_ec;
        const std::string output_file_name = fs::absolute(drcJob.drc_report_file, absolute_ec).string();
        std::ofstream out(output_file_name, std::ios::binary);
        if (!(out << drc_report_json)) {
            log.error("Couldn't save the DRC report to '" + output_file_name + "'");
            std::exit(1);
        }
        log.info("DRC report written to: " + output_file_name);
    } else {
        std::cout << drc_report_json << std::endl;
    }

    return true;
}

void Freerouting::ShutdownApplication()
{
    // Application is shutting down
    debug::DebugControl::instance().set_settings(nullptr);
}

int Freerouting::dump_board_counts(const std::vector<std::string>& args)
{
    if (args.size() < 2) {
        std::cerr << "Usage: freerouting --dump-board-counts <dsn> [out.json] [--omit-items]\n";
        return 2;
    }
    const std::string dsn_path = args[1];
    std::string out_path;
    bool omit_items = false;
    for (std::size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--omit-items") {
            omit_items = true;
        } else {
            out_path = args[i];
        }
    }

    std::ifstream dsn_stream(dsn_path, std::ios::binary);
    designforms::specctra::BoardReadResult result = dsn_stream.good()
        ? designforms::specctra::DsnReader::read_board(dsn_stream, fs::path(dsn_path).filename().string())
        : designforms::specctra::BoardReadResult(
              designforms::specctra::board_read_result::IoError{"cannot open " + dsn_path});
    const std::string json = designforms::specctra::BoardCountsDump::render(result, dsn_path, omit_items);

    if (!out_path.empty()) {
        std::ofstream out(out_path, std::ios::binary);
        out << json;
        return out.good() ? 0 : 1;
    }
    std::cout << "===JSON===\n" << json;
    return 0;
}

int Freerouting::write_ses_without_routing(const std::vector<std::string>& args)
{
    if (args.size() < 3) {
        std::cerr << "Usage: freerouting --write-ses <dsn> <out.ses>\n";
        return 2;
    }
    std::ifstream dsn_stream(args[1], std::ios::binary);
    if (!dsn_stream.good()) {
        std::cerr << "Cannot open " << args[1] << "\n";
        return 1;
    }
    const std::string design_name = fs::path(args[1]).filename().string();
    designforms::specctra::BoardReadResult result = designforms::specctra::DsnReader::read_board(dsn_stream, design_name);
    auto* success = std::get_if<designforms::specctra::board_read_result::Success>(&result);
    if (success == nullptr || success->board == nullptr) {
        std::cerr << "The DSN file could not be loaded\n";
        return 1;
    }
    std::ofstream out(args[2], std::ios::binary);
    designforms::specctra::SessionWriter::write(*success->board, out, design_name);
    return out.good() ? 0 : 1;
}

void Freerouting::print_help()
{
    // Java prints the "command_line_help" resource-bundle text, which is not part of the pruned
    // Java tree; the flag list below mirrors what applyCommandLineArguments actually accepts.
    std::cout << "Freerouting " << VERSION_NUMBER_STRING << "\n"
              << "Usage: freerouting [options]\n"
              << "\n"
              << "Options:\n"
              << "  -de <file...> Design file(s): .dsn/.json input, .ses session, .rules rules\n"
              << "                ('a.dsn+b.rules' concatenation is accepted)\n"
              << "  -do <file...> Output file; further files are additional output formats\n"
              << "  -dr <file>    Rules file\n"
              << "  -drc [file]   Disable the autorouter and run a DRC check (optional report file)\n"
              << "  -mp <n>       Max autorouter passes (0-9999, 0 = no limit)\n"
              << "  -mt <n>       Max optimizer threads (0-1024)\n"
              << "  -oit <f>      Optimizer improvement threshold in percent (0 < f < 1 means f*100)\n"
              << "  -us <strat>   Board update strategy (the value is ignored: GLOBAL_OPTIMAL)\n"
              << "  -is <strat>   Item selection strategy ('prio...' = PRIORITIZED, else SEQUENTIAL)\n"
              << "  -inc <list>   Ignore net classes (comma-separated)\n"
              << "  -l <locale>   Set the locale\n"
              << "  -dl           Disable the log file\n"
              << "  -ll <level>   Set the console log level\n"
              << "  -da           Disable analytics\n"
              << "  -host <host>  Set the host name reported by the runtime environment\n"
              << "  -di <dir>     Design directory (accepted and ignored: no GUI)\n"
              << "  -dct <n>      Dialog confirmation timeout (accepted and ignored: no GUI)\n"
              << "  -help, -h, --help  Show this help\n"
              << "\n"
              << "  --user_data_path=<path>  Set the user data path\n"
              << "  --<section>.<property>=<value>  Set any setting, e.g.\n"
              << "                --router.autorouter.max_passes=20, --router.optimizer.enabled=true\n"
              << std::endl;
}

} // namespace freerouting