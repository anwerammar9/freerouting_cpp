#pragma once

#include <string>
#include <memory>
#include <vector>

#include "constants/Constants.h"
#include "logger/FRLogger.h"
#include "core/RoutingJob.h"
#include "settings/GlobalSettings.h"

namespace freerouting {

class Freerouting
{
public:
    static constexpr const char* WEB_URL = "https://www.freerouting.app";
    static std::string VERSION_NUMBER_STRING;

    static std::unique_ptr<settings::GlobalSettings> globalSettings;

    static int main(const std::vector<std::string>& args);

private:
    static bool InitializeCLI(settings::GlobalSettings& globalSettings);
    static bool InitializeDRC(settings::GlobalSettings& globalSettings);
    /** Java writeCliOutputIfAvailable: the job's output and the extra "-do" files; true when any was written. */
    static bool write_cli_output_if_available(settings::GlobalSettings& globalSettings,
                                              const core::RoutingJob& routingJob);
    /** Java compareBoardFiles: loads both boards, prints the BoardComparator report; true when equal. */
    static bool compare_board_files(const std::string& file1Path, const std::string& file2Path);
    /** Java writeCliResultManifestIfRequested: the --router.result_json manifest (RoutingResultManifest). */
    static void write_cli_result_manifest_if_requested(const settings::GlobalSettings& globalSettings,
                                                       const core::RoutingJob& routingJob, bool outputWritten,
                                                       int exitCode);
    static void ShutdownApplication();
    static void print_help();


    /**
     * `--dump-board-counts <dsn> [out.json] [--omit-items]`: loads the DSN with DsnReader and prints
     * the board-count JSON of the Java oracle harness (tools/java_ref/BoardCounts.java) to out.json,
     * or to stdout after a `===JSON===` marker line. Returns the process exit code.
     */
    static int dump_board_counts(const std::vector<std::string>& args);

    /**
     * `--write-ses <dsn> <out.ses>`: loads the DSN with DsnReader and writes its session file without
     * routing (the C++ counterpart of DsnReader.readBoard + SesWriter.write). Returns the exit code.
     */
    static int write_ses_without_routing(const std::vector<std::string>& args);
};

} // namespace freerouting