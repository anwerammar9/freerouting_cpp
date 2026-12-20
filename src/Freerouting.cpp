#include "Freerouting.h"
#include "management/SessionManager.h"
#include "management/HeadlessBoardManager.h"
#include "management/BoardLoader.h"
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

/** Java new RulesFileSettings(new ByteArrayInputStream(p_data), p_filename). */
std::shared_ptr<settings::sources::RulesFileSettings> rules_file_settings(
    const std::string& p_data, const std::string& p_filename)
{
    std::istringstream in(p_data);
    std::shared_ptr<settings::RouterSettings> extracted =
        designforms::specctra::RulesReader::read_router_settings(in);
    if (extracted != nullptr) {
        logger::FRLogger::instance().debug("Loaded router settings from RULES file: " + p_filename);
    }
    return std::make_shared<settings::sources::RulesFileSettings>(extracted, p_filename);
}

/** Java UUID.randomUUID().toString() (version 4). */
std::string generate_uuid()
{
    std::random_device device;
    std::mt19937 generator(device());
    std::uniform_int_distribution<uint32_t> distribution(0, 0xFFFFFFFF);

    auto hex8 = [&](uint32_t p_value) {
        std::ostringstream oss;
        oss << std::hex << std::setfill('0') << std::setw(8) << p_value;
        return oss.str();
    };
    auto hex4 = [&](uint32_t p_value) {
        std::ostringstream oss;
        oss << std::hex << std::setfill('0') << std::setw(4) << (p_value & 0xFFFF);
        return oss.str();
    };

    const uint32_t time_low = distribution(generator);
    const uint32_t time_mid = distribution(generator) & 0xFFFF;
    const uint32_t time_hi = (distribution(generator) & 0x0FFF) | 0x4000; // Version 4
    const uint32_t clock_seq = (distribution(generator) & 0x3FFF) | 0x8000; // Variant 1
    const uint32_t node1 = distribution(generator);
    const uint32_t node2 = distribution(generator);

    std::ostringstream oss;
    oss << hex8(time_low) << "-" << hex4(time_mid) << "-" << hex4(time_hi) << "-" << hex4(clock_seq)
        << "-" << hex8(node1) << hex8(node2).substr(0, 4);
    return oss.str();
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
        std::string user_id;
        if (globalSettings) {
            user_id = globalSettings->get_user_profile_settings().user_id.value_or("");
        }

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

    // Create a new routing job
    core::RoutingJob routingJob(cli_session->get_id());

    try {
        routingJob.set_input(globalSettings.initial_input_file);
    } catch (const std::exception& e) {
        logger::FRLogger::instance().error("Couldn't load the input file '" + globalSettings.initial_input_file + "': " + e.what());
        // Java initializeCli aborts here (routingJob.input == null) with exit code 1.
        logger::FRLogger::instance().warn(
            "Couldn't read the input file '" + globalSettings.initial_input_file + "', aborting.");
        globalSettings.cli_exit_code = 1;
        return false;
    }

    // Java: cliSession.addJob(routingJob). The C++ Session has no job list yet (T709).

    // Delete existing output file if it exists
    fs::path output_path(globalSettings.initial_output_file);
    if (fs::exists(output_path)) {
        std::error_code ec;
        fs::remove(output_path, ec);
        if (ec) {
            logger::FRLogger::instance().warn("Couldn't delete the file '" + globalSettings.initial_output_file + "'");
        }
    }

    routingJob.try_to_set_output_file(globalSettings.initial_output_file);

    // Java initializeCli: clone the merger prototype, add the DSN source of the input file (and the
    // RULES source, T204a), and merge into the job's router settings.
    std::shared_ptr<settings::sources::DsnFileSettings> dsn_settings_source;
    settings::SettingsMerger settings_merger = globalSettings.settings_merger_prototype != nullptr
        ? globalSettings.settings_merger_prototype->clone()
        : settings::SettingsMerger(std::vector<std::shared_ptr<settings::SettingsSource>>{
              std::make_shared<settings::sources::DefaultSettings>()});
    dsn_settings_source = dsn_file_settings(globalSettings.initial_input_file);
    settings_merger.add_or_replace_source(dsn_settings_source);
    // Java routingJob.setRules(initialRulesFile): the file content, if the file exists.
    std::optional<std::string> job_rules_data;
    std::string job_rules_filename;
    if (!globalSettings.initial_rules_file.empty()) {
        job_rules_data = read_file_if_exists(globalSettings.initial_rules_file);
        if (job_rules_data.has_value()) {
            job_rules_filename = fs::path(globalSettings.initial_rules_file).filename().string();
            settings_merger.add_or_replace_source(rules_file_settings(*job_rules_data, job_rules_filename));
        }
    }
    routingJob.router_settings = settings_merger.merge();
    routingJob.drc_settings = globalSettings.get_drc_settings();
    routingJob.set_state(core::RoutingJobState::READY_TO_START);

    // Load the board from the input file (Java: HeadlessBoardManager.loadFromSpecctraDsn).
    management::HeadlessBoardManager board_manager(&routingJob);
    if (!load_board(board_manager, routingJob, globalSettings.initial_input_file)) {
        logger::FRLogger::instance().error("Failed to load board for routing");
        return false;
    }

    // The layer count, the board-specific optimizations and the clearance/plane overrides were
    // applied by HeadlessBoardManager::apply_router_settings_for_loaded_board during the load.

    // Java RoutingJobScheduler after the load: merge again (the prototype, the DSN source, the RULES
    // file and the job's settings as ApiSettings on top), apply the RULES file to the board and the
    // settings, then the board-specific optimizations. The RULES file is the job's (-dr), else the
    // CLI file if it exists by now, else <input dir>/<input name>.rules.
    {
        std::optional<std::string> rules_data;
        std::string rules_filename;
        if (job_rules_data.has_value()) {
            rules_data = job_rules_data;
            rules_filename = job_rules_filename;
        } else if (!globalSettings.initial_rules_file.empty()) {
            rules_data = read_file_if_exists(globalSettings.initial_rules_file);
            rules_filename = fs::path(globalSettings.initial_rules_file).filename().string();
        } else {
            const fs::path input_path(globalSettings.initial_input_file);
            const fs::path adjacent = input_path.parent_path() / (input_path.stem().string() + ".rules");
            rules_data = read_file_if_exists(adjacent.string());
            rules_filename = adjacent.filename().string();
        }

        settings::SettingsMerger scheduler_merger = globalSettings.settings_merger_prototype != nullptr
            ? globalSettings.settings_merger_prototype->clone()
            : settings::SettingsMerger(std::vector<std::shared_ptr<settings::SettingsSource>>{
                  std::make_shared<settings::sources::DefaultSettings>()});
        if (dsn_settings_source != nullptr) {
            scheduler_merger.add_or_replace_source(dsn_settings_source);
        }
        if (rules_data.has_value()) {
            scheduler_merger.add_or_replace_source(rules_file_settings(*rules_data, rules_filename));
        }
        scheduler_merger.add_or_replace_source(std::make_shared<settings::sources::ApiSettings>(
            std::make_shared<settings::RouterSettings>(routingJob.router_settings)));
        routingJob.router_settings = scheduler_merger.merge();

        if (rules_data.has_value() && routingJob.board != nullptr) {
            // Java uses job.name, the input file name without its extension.
            std::istringstream rules_stream(*rules_data);
            designforms::specctra::RulesReader::read(rules_stream,
                fs::path(globalSettings.initial_input_file).stem().string(), *routingJob.board,
                &routingJob.router_settings);
        }
        routingJob.router_settings.apply_board_specific_optimizations(*routingJob.board);
    }

    routingJob.set_state(core::RoutingJobState::RUNNING);

    // Java runs the job on a RoutingJobSchedulerActionThread (job.thread): its monitor stops the job at
    // --router.job_timeout. Here the pipeline runs on this thread between start() and finish().
    datastructures::Stoppable job_thread;
    management::RoutingJobSchedulerActionThread job_action(routingJob, job_thread);
    job_action.start();

    // Java RoutingPipeline.createForHeadless(job).run(): the routing stage (batch loop with the
    // fanout pre-pass) and the optimization stage; both publish their final board into job.board.
    std::unique_ptr<autoroute::RoutingPipeline> pipeline =
        autoroute::RoutingPipeline::create_for_headless(routingJob, &job_thread);
    pipeline->run();
    job_action.finish();
    // The session is written from the job's final board (Java SesWriter on job.board).
    board_manager.replace_routing_board(routingJob.board);

    const int final_incomplete = autoroute::BatchOptimizer::calculate_incomplete_count(routingJob.board.get());
    logger::FRLogger::instance().info(
        "Routing completed. Incomplete connections: " + std::to_string(final_incomplete));

    // Write the resulting routes into the output SES file. Java writes the session with the job
    // name, the input file name without extension.
    const std::string design_name = fs::path(globalSettings.initial_input_file).stem().string();
    bool output_written = false;
    {
        std::ofstream ses_stream(globalSettings.initial_output_file, std::ios::binary);
        output_written = ses_stream.is_open()
            && board_manager.save_as_specctra_session_ses(ses_stream, design_name);
    }
    if (output_written) {
        logger::FRLogger::instance().info("Output file: " + globalSettings.initial_output_file);
    } else {
        // Java logs the failure and still writes the additional "-do" files.
        logger::FRLogger::instance().error("Failed to write SES output file");
    }

    // Java writeCliOutputIfAvailable: every "-do" file beyond the first is generated by
    // MultiOutputGenerator (only SES in 2.1); a format it does not produce is skipped silently.
    if (routingJob.board != nullptr) {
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
                output_written = true; // Java anyWritten: an additional file counts as output
                logger::FRLogger::instance().info("Successfully saved additional output file '"
                    + fs::absolute(add_path).string() + "' (" + std::to_string(fs::file_size(add_path))
                    + " bytes).");
            } catch (const std::exception& ex) {
                logger::FRLogger::instance().error(
                    "Failed to write additional output file '" + add_path_str + "': " + ex.what());
            }
        }
    }

    if (!output_written) {
        // Java computeCliExitCode: no output written means exit code 1.
        globalSettings.cli_exit_code = 1;
        return false;
    }

    // Java computeCliExitCode: COMPLETED/TIMED_OUT with an output file written is a success.
    globalSettings.cli_exit_code = (routingJob.get_state() == core::RoutingJobState::COMPLETED
                                       || routingJob.get_state() == core::RoutingJobState::TIMED_OUT)
        ? 0
        : 1;

    return true;
}

bool Freerouting::load_board(management::HeadlessBoardManager& p_board_manager, core::RoutingJob& p_job,
                             const std::string& p_input_file)
{
    std::ifstream dsn_stream(p_input_file, std::ios::binary);
    if (!dsn_stream.good()) {
        logger::FRLogger::instance().error("Couldn't open the input file '" + p_input_file + "'");
        return false;
    }
    p_board_manager.load_from_specctra_dsn(dsn_stream, fs::path(p_input_file).filename().string());
    p_job.board = p_board_manager.get_shared_routing_board();
    return p_job.board != nullptr;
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