#include "settings/GlobalSettings.h"
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace freerouting::settings {

class GlobalSettingsCliTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Reset static user data path for clean tests
        GlobalSettings::reset_for_testing();
    }

    std::vector<std::string> split_args(const std::string& p_cmd) {
        std::vector<std::string> args;
        std::stringstream ss(p_cmd);
        std::string arg;
        while (ss >> arg) {
            args.push_back(arg);
        }
        return args;
    }
};

// Test -de flag with DSN file
TEST_F(GlobalSettingsCliTest, DeFlagSingleDsn) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-de board.dsn"));
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
    // Java parity: "-de" does not touch autorouter.enabled; getRunRouter() defaults to true.
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.has_value());
    EXPECT_TRUE(settings.router_settings.get_run_router());
}

// Test -de flag with multiple files (DSN + RULES)
TEST_F(GlobalSettingsCliTest, DeFlagDsnAndRules) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-de board.dsn rules.rules"));
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
    EXPECT_EQ(settings.initial_rules_file, "rules.rules");
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.has_value());
}

// Test -de flag with + concatenation
TEST_F(GlobalSettingsCliTest, DeFlagConcatenation) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-de board.dsn+rules.rules"));
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
    EXPECT_EQ(settings.initial_rules_file, "rules.rules");
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.has_value());
}

// Test -de with .json file as DSN (when no DSN yet)
TEST_F(GlobalSettingsCliTest, DeFlagJsonAsDsn) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-de board.json"));
    EXPECT_EQ(settings.initial_input_file, "board.json");
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.has_value());
}

// Test -de with .json file as session (when DSN already present)
TEST_F(GlobalSettingsCliTest, DeFlagJsonAsSession) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-de board.dsn session.json"));
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
    EXPECT_EQ(settings.design_session_filename, "session.json");
}

// Test -do flag single output
TEST_F(GlobalSettingsCliTest, DoFlagSingleOutput) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-do output.ses"));
    EXPECT_EQ(settings.initial_output_file, "output.ses");
}

// Test -do flag multiple outputs
TEST_F(GlobalSettingsCliTest, DoFlagMultipleOutputs) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-do out1.ses out2.ses out3.ses"));
    EXPECT_EQ(settings.initial_output_file, "out1.ses");
    EXPECT_EQ(settings.additional_output_files.size(), 2);
    EXPECT_EQ(settings.additional_output_files[0], "out2.ses");
    EXPECT_EQ(settings.additional_output_files[1], "out3.ses");
}

// Test -do flag with + concatenation
TEST_F(GlobalSettingsCliTest, DoFlagConcatenation) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-do out1.ses+out2.ses"));
    EXPECT_EQ(settings.initial_output_file, "out1.ses");
    EXPECT_EQ(settings.additional_output_files.size(), 1);
    EXPECT_EQ(settings.additional_output_files[0], "out2.ses");
}

// Test -dr flag
TEST_F(GlobalSettingsCliTest, DrFlag) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-dr rules.rules"));
    EXPECT_EQ(settings.initial_rules_file, "rules.rules");
}

// Test -drc flag (must be before -dr)
TEST_F(GlobalSettingsCliTest, DrcFlag) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-drc"));
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.value_or(true));
    EXPECT_TRUE(settings.drc_settings.enabled);
}

// Test -drc with report file
TEST_F(GlobalSettingsCliTest, DrcFlagWithReport) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-drc report.json"));
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.value_or(true));
    EXPECT_TRUE(settings.drc_settings.enabled);
    EXPECT_EQ(settings.drc_report_file, "report.json");
}

// Test -mp flag (max passes) - decimal
TEST_F(GlobalSettingsCliTest, MpFlagDecimal) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-mp 100"));
    EXPECT_EQ(settings.router_settings.autorouter.max_passes.value_or(-1), 100);
}

// Test -mp flag - hex
TEST_F(GlobalSettingsCliTest, MpFlagHex) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-mp 0x10"));
    EXPECT_EQ(settings.router_settings.autorouter.max_passes.value_or(-1), 16);
}

// Test -mp flag - octal
TEST_F(GlobalSettingsCliTest, MpFlagOctal) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-mp 010"));
    EXPECT_EQ(settings.router_settings.autorouter.max_passes.value_or(-1), 8);
}

// Test -mp flag clamping (0..9999, 0 = unlimited) - clamping happens in short flags and validate(), not generic setter
TEST_F(GlobalSettingsCliTest, MpFlagClamping) {
    GlobalSettings settings;
    // Generic setter does NOT clamp (Java parity: setValue sets raw value)
    settings.apply_command_line_arguments(split_args("--router.autorouter.max_passes=-5"));
    EXPECT_EQ(settings.router_settings.autorouter.max_passes.value_or(-1), -5);
    
    // But short flag DOES clamp
    settings.apply_command_line_arguments(split_args("-mp 10000"));
    EXPECT_EQ(settings.router_settings.autorouter.max_passes.value_or(-1), 9999);

    settings.apply_command_line_arguments(split_args("-mp 0"));
    EXPECT_EQ(settings.router_settings.autorouter.max_passes.value_or(-1), 0); // 0 = unlimited
    
    // validate() also clamps
    settings.router_settings.autorouter.max_passes = -10;
    settings.router_settings.validate();
    EXPECT_EQ(settings.router_settings.autorouter.max_passes.value_or(-1), 0);
}

// Test -mt flag (max threads for optimizer) - decimal
TEST_F(GlobalSettingsCliTest, MtFlagDecimal) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-mt 4"));
    EXPECT_EQ(settings.router_settings.optimizer.max_threads.value_or(-1), 4);
}

// Test -mt flag - hex
TEST_F(GlobalSettingsCliTest, MtFlagHex) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-mt 0x10"));
    EXPECT_EQ(settings.router_settings.optimizer.max_threads.value_or(-1), 16);
}

// Test -mt flag clamping (0..1024) - clamping happens in short flags and validate(), not generic setter
TEST_F(GlobalSettingsCliTest, MtFlagClamping) {
    GlobalSettings settings;
    // Generic setter does NOT clamp (Java parity: setValue sets raw value)
    settings.apply_command_line_arguments(split_args("--router.optimizer.max_threads=-5"));
    EXPECT_EQ(settings.router_settings.optimizer.max_threads.value_or(-1), -5);

    // But short flag DOES clamp
    settings.apply_command_line_arguments(split_args("-mt 2000"));
    EXPECT_EQ(settings.router_settings.optimizer.max_threads.value_or(-1), 1024);
    
    // validate() also clamps max_threads (via normalize_max_threads)
    settings.router_settings.max_threads = -10;
    settings.router_settings.validate();
    EXPECT_EQ(settings.router_settings.max_threads.value_or(-1), settings.router_settings.default_max_threads());
}

// Test -mt sets ONLY optimizer.max_threads, not autorouter.max_threads
TEST_F(GlobalSettingsCliTest, MtFlagSetsOnlyOptimizer) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-mt 8"));
    EXPECT_EQ(settings.router_settings.optimizer.max_threads.value_or(-1), 8);
    // autorouter.max_threads should NOT be set by -mt
    EXPECT_FALSE(settings.router_settings.autorouter.max_threads.has_value());
}

// Test -oit flag (improvement threshold) - values 0..1 multiplied by 100
TEST_F(GlobalSettingsCliTest, OitFlagMultiplied) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-oit 0.025")); // 2.5%
    EXPECT_EQ(settings.router_settings.optimizer.optimization_improvement_threshold.value_or(-1), 2.5f);
}

TEST_F(GlobalSettingsCliTest, OitFlagAlreadyPercent) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-oit 2.5")); // already in percent
    EXPECT_EQ(settings.router_settings.optimizer.optimization_improvement_threshold.value_or(-1), 2.5f);
}

// Test -us flag (board update strategy) - always GLOBAL_OPTIMAL
TEST_F(GlobalSettingsCliTest, UsFlag) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-us greedy"));
    EXPECT_EQ(settings.router_settings.optimizer.board_update_strategy.value(),
              autoroute::BoardUpdateStrategy::GLOBAL_OPTIMAL);

    settings.apply_command_line_arguments(split_args("-us hybrid"));
    EXPECT_EQ(settings.router_settings.optimizer.board_update_strategy.value(),
              autoroute::BoardUpdateStrategy::GLOBAL_OPTIMAL);
}

// Test -is flag (item selection strategy)
TEST_F(GlobalSettingsCliTest, IsFlagPrioritized) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-is prioritized"));
    EXPECT_EQ(settings.router_settings.optimizer.item_selection_strategy.value(),
              autoroute::ItemSelectionStrategy::PRIORITIZED);

    settings.apply_command_line_arguments(split_args("-is prio"));
    EXPECT_EQ(settings.router_settings.optimizer.item_selection_strategy.value(),
              autoroute::ItemSelectionStrategy::PRIORITIZED);
}

TEST_F(GlobalSettingsCliTest, IsFlagSequential) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-is sequential"));
    EXPECT_EQ(settings.router_settings.optimizer.item_selection_strategy.value(),
              autoroute::ItemSelectionStrategy::SEQUENTIAL);

    settings.apply_command_line_arguments(split_args("-is random"));
    EXPECT_EQ(settings.router_settings.optimizer.item_selection_strategy.value(),
              autoroute::ItemSelectionStrategy::SEQUENTIAL);
}

// Test -inc flag (ignore net classes)
TEST_F(GlobalSettingsCliTest, IncFlag) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-inc net1,net2,net3"));
    ASSERT_TRUE(settings.router_settings.autorouter.ignore_net_classes.has_value());
    EXPECT_EQ(settings.router_settings.autorouter.ignore_net_classes.value().size(), 3);
    EXPECT_EQ(settings.router_settings.autorouter.ignore_net_classes.value()[0], "net1");
    EXPECT_EQ(settings.router_settings.autorouter.ignore_net_classes.value()[1], "net2");
    EXPECT_EQ(settings.router_settings.autorouter.ignore_net_classes.value()[2], "net3");
}

// Test -dl flag (disable FILE logging only)
TEST_F(GlobalSettingsCliTest, DlFlag) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-dl"));
    EXPECT_FALSE(settings.logging.file.enabled);
}

// Test -ll flag (log level, upper-cased)
TEST_F(GlobalSettingsCliTest, LlFlagUpperCases) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-ll debug"));
    EXPECT_EQ(settings.logging.console.level.value_or(""), "DEBUG");
}

// Test -da flag (disable analytics)
TEST_F(GlobalSettingsCliTest, DaFlag) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-da"));
    EXPECT_TRUE(settings.usage_and_diagnostic_data.disable_analytics);
}

// Test -host flag
TEST_F(GlobalSettingsCliTest, HostFlag) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-host myhost"));
    EXPECT_EQ(settings.runtime_environment.host, "myhost");
}

// Test -l flag (locale - accept and ignore)
TEST_F(GlobalSettingsCliTest, LFlagAcceptsArg) {
    GlobalSettings settings;
    // Should not crash
    settings.apply_command_line_arguments(split_args("-l en_US"));
}

// Test --property=value generic setter
TEST_F(GlobalSettingsCliTest, GenericPropertySetter) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.autorouter.max_passes=50"));
    EXPECT_EQ(settings.router_settings.autorouter.max_passes.value_or(-1), 50);
}

TEST_F(GlobalSettingsCliTest, GenericPropertySetterRouterOptimizer) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.optimizer.max_passes=200"));
    EXPECT_EQ(settings.router_settings.optimizer.max_passes.value_or(-1), 200);
}

TEST_F(GlobalSettingsCliTest, GenericPropertySetterRouterFanout) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.fanout.enabled=false"));
    EXPECT_FALSE(settings.router_settings.fanout.enabled.value_or(true));
}

TEST_F(GlobalSettingsCliTest, GenericPropertySetterRouterStrictDrc) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.strict_drc=true"));
    EXPECT_TRUE(settings.router_settings.strict_drc.value_or(false));
}

TEST_F(GlobalSettingsCliTest, GenericPropertySetterRouterResultJson) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.result_json=result.json"));
    EXPECT_EQ(settings.router_settings.result_json_path.value_or(""), "result.json");
}

TEST_F(GlobalSettingsCliTest, GenericPropertySetterRouterJobTimeout) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.job_timeout=01:30:00"));
    EXPECT_EQ(settings.router_settings.job_timeout_string.value_or(""), "01:30:00");
}

TEST_F(GlobalSettingsCliTest, GenericPropertySetterRouterOptimizerTimeout) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.optimizer.timeout=05:00:00"));
    EXPECT_EQ(settings.router_settings.optimizer.timeout_string.value_or(""), "05:00:00");
}

TEST_F(GlobalSettingsCliTest, GenericPropertySetterRouterOptimizerEnabled) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.optimizer.enabled=true"));
    EXPECT_TRUE(settings.router_settings.optimizer.enabled.value_or(false));
}

TEST_F(GlobalSettingsCliTest, GenericPropertySetterRouterScoring) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.scoring.via_costs=5"));
    EXPECT_EQ(settings.router_settings.scoring.via_costs.value_or(-1), 5);
}

// Test --user_data_path in command line (handled in Freerouting::main() before apply_command_line_arguments)
TEST_F(GlobalSettingsCliTest, UserDataPathInArgs) {
    GlobalSettings settings;
    // apply_command_line_arguments explicitly ignores --user_data_path (handled earlier in main)
    settings.apply_command_line_arguments(split_args("--user_data_path=/tmp/mydata"));
    // The path is NOT set by apply_command_line_arguments
    // This test verifies it's ignored (not treated as unknown)
    EXPECT_NE(settings.get_user_data_path(), "/tmp/mydata"); // Still default
}

// Test -help, --help, -h flags
TEST_F(GlobalSettingsCliTest, HelpFlags) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-help"));
    EXPECT_TRUE(settings.show_help_option);

    settings.apply_command_line_arguments(split_args("--help"));
    EXPECT_TRUE(settings.show_help_option);

    settings.apply_command_line_arguments(split_args("-h"));
    EXPECT_TRUE(settings.show_help_option);
}

// Test that args containing "help" but not matching help patterns don't trigger help
// Java: exact -help/--help/-h OR args starting with -help (single dash)
// --helpful=value goes to property setter (starts with --)
// -helper matches startsWith("-help") and triggers help
TEST_F(GlobalSettingsCliTest, HelpNotTriggeredBySubstring) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--helpful=value"));
    // --helpful=value starts with --, goes to property setter
    EXPECT_FALSE(settings.show_help_option);

    // -helper starts with -help, triggers help (Java parity)
    settings.apply_command_line_arguments(split_args("-helper"));
    EXPECT_TRUE(settings.show_help_option);
}

// Test -drc before -dr (order matters)
TEST_F(GlobalSettingsCliTest, DrcBeforeDr) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-drc -dr rules.rules"));
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.value_or(true));
    EXPECT_TRUE(settings.drc_settings.enabled);
    EXPECT_EQ(settings.initial_rules_file, "rules.rules");
}

// Java parity: neither "-de" nor "-do" switches the autorouter on; a "-drc" that came first stays
// in effect (Freerouting.java decides the CLI mode from the input/report file names instead).
TEST_F(GlobalSettingsCliTest, DeAndDoDoNotForceRouterOn) {
    GlobalSettings settings;
    settings.router_settings.autorouter.enabled = false;
    settings.apply_command_line_arguments(split_args("-de board.dsn -do output.ses"));
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.value_or(true));
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
    EXPECT_EQ(settings.initial_output_file, "output.ses");
}

TEST_F(GlobalSettingsCliTest, DrcThenDeKeepsTheRouterOff) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-drc -de board.dsn"));
    EXPECT_FALSE(settings.router_settings.autorouter.enabled.value_or(true));
    EXPECT_TRUE(settings.drc_settings.enabled);
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
}

// Test debug settings via --debug.xxx
TEST_F(GlobalSettingsCliTest, DebugEnableDetailedLogging) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--debug.enable_detailed_logging=true"));
    EXPECT_TRUE(settings.debug_settings.enable_detailed_logging);
}

TEST_F(GlobalSettingsCliTest, DebugSingleStepExecution) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--debug.single_step_execution=true"));
    EXPECT_TRUE(settings.debug_settings.single_step_execution);
}

TEST_F(GlobalSettingsCliTest, DebugTraceInsertionDelay) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--debug.trace_insertion_delay=100"));
    EXPECT_EQ(settings.debug_settings.trace_insertion_delay, 100);
}

TEST_F(GlobalSettingsCliTest, DebugFilterByNet) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--debug.filter_by_net=net1,net2,net3"));
    ASSERT_EQ(settings.debug_settings.filter_by_net.size(), 3);
    EXPECT_EQ(settings.debug_settings.filter_by_net[0], "net1");
    EXPECT_EQ(settings.debug_settings.filter_by_net[1], "net2");
    EXPECT_EQ(settings.debug_settings.filter_by_net[2], "net3");
}

// Test unknown argument warning
TEST_F(GlobalSettingsCliTest, UnknownArgumentWarns) {
    GlobalSettings settings;
    // Just verify it doesn't crash and logs warning
    settings.apply_command_line_arguments(split_args("--unknown_flag=value"));
}

// Test exception handling per argument
TEST_F(GlobalSettingsCliTest, ExceptionPerArgument) {
    GlobalSettings settings;
    // Invalid number for -mp should not crash the whole parser
    settings.apply_command_line_arguments(split_args("-mp not_a_number -de board.dsn"));
    EXPECT_EQ(settings.initial_input_file, "board.dsn"); // -de should still work
}

// ---------------------------------------------------------------------------------------------
// Benchmark / compare-board arguments (Java 550-580)
// ---------------------------------------------------------------------------------------------

TEST_F(GlobalSettingsCliTest, CalculateBenchmarkScoresFlag) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--calculate-benchmark-scores"));
    EXPECT_TRUE(settings.calculate_benchmark_scores);
    EXPECT_FALSE(settings.show_help_option);
}

TEST_F(GlobalSettingsCliTest, BenchmarkScoresInputAndOutput) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(
        split_args("--calculate-benchmark-scores.input=in.json "
                   "--calculate-benchmark-scores.output=out.json"));
    EXPECT_TRUE(settings.calculate_benchmark_scores);
    EXPECT_EQ(settings.benchmark_scores_input, "in.json");
    EXPECT_EQ(settings.benchmark_scores_output, "out.json");
}

// Java parity: plain --input=/--output= fill the same fields but do not switch the mode on.
TEST_F(GlobalSettingsCliTest, PlainInputOutputDoNotEnableBenchmarkScores) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--input=in.json --output=out.json"));
    EXPECT_FALSE(settings.calculate_benchmark_scores);
    EXPECT_EQ(settings.benchmark_scores_input, "in.json");
    EXPECT_EQ(settings.benchmark_scores_output, "out.json");
}

TEST_F(GlobalSettingsCliTest, CompareBoards) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--compare-boards=a.dsn,b.dsn"));
    EXPECT_EQ(settings.compare_file1, "a.dsn");
    EXPECT_EQ(settings.compare_file2, "b.dsn");
}

// Java parity: anything but exactly two file names leaves both fields untouched.
TEST_F(GlobalSettingsCliTest, CompareBoardsNeedsExactlyTwoFiles) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--compare-boards=a.dsn,b.dsn,c.dsn"));
    EXPECT_TRUE(settings.compare_file1.empty());
    EXPECT_TRUE(settings.compare_file2.empty());

    settings.apply_command_line_arguments(split_args("--compare-boards=a.dsn"));
    EXPECT_TRUE(settings.compare_file1.empty());
    EXPECT_TRUE(settings.compare_file2.empty());
}

// ---------------------------------------------------------------------------------------------
// isMultiFileConcatenation (Java 961-996)
// ---------------------------------------------------------------------------------------------

TEST_F(GlobalSettingsCliTest, IsMultiFileConcatenation) {
    const auto& de = GlobalSettings::de_valid_extensions();
    const auto& dsn_out = GlobalSettings::do_valid_extensions();

    EXPECT_TRUE(GlobalSettings::is_multi_file_concatenation("file1.dsn+file2.rules", de));
    EXPECT_TRUE(GlobalSettings::is_multi_file_concatenation("out.ses+out.kicad_pcb", dsn_out));

    // No '+' at all.
    EXPECT_FALSE(GlobalSettings::is_multi_file_concatenation("board.dsn", de));
    // A '+' inside one file name, not a list: the parts have no (valid) extension.
    EXPECT_FALSE(GlobalSettings::is_multi_file_concatenation("board+rev1.dsn", de));
    EXPECT_FALSE(GlobalSettings::is_multi_file_concatenation("mechkeys_MF68+10--unrouted.ses", de));
    // "board.v1" has an extension, but ".v1" is not a valid design extension.
    EXPECT_FALSE(GlobalSettings::is_multi_file_concatenation("board.v1+final.dsn", de));
    // An empty or extension-less part fails.
    EXPECT_FALSE(GlobalSettings::is_multi_file_concatenation("a.dsn+", de));
    EXPECT_FALSE(GlobalSettings::is_multi_file_concatenation("a.dsn+b", de));
    // A directory separator after the last dot is not an extension.
    EXPECT_FALSE(GlobalSettings::is_multi_file_concatenation("a.dsn+dir.d/b", de));
    // The extension set is honoured: .kicad_pcb is an output, not a design input.
    EXPECT_FALSE(GlobalSettings::is_multi_file_concatenation("out.ses+out.kicad_pcb", de));
    // Without an extension set any extension is accepted (Java passes null).
    EXPECT_TRUE(GlobalSettings::is_multi_file_concatenation("a.foo+b.bar"));
}

// Java parity: an argument that names an existing file is never split on '+'.
TEST_F(GlobalSettingsCliTest, DeFlagKeepsAnExistingPathContainingAPlus) {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "freerouting_cli_test";
    std::filesystem::create_directories(directory);
    const std::filesystem::path design = directory / "board+rev1.dsn";
    std::ofstream(design.string()) << "(pcb)";

    GlobalSettings settings;
    settings.apply_command_line_arguments({"-de", design.string()});
    EXPECT_EQ(settings.initial_input_file, design.string());

    std::filesystem::remove(design);
}

// ---------------------------------------------------------------------------------------------
// Flags whose value argument is missing or starts with '-'
// ---------------------------------------------------------------------------------------------

TEST_F(GlobalSettingsCliTest, FlagsWithoutAValueLeaveTheSettingsUntouched) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(
        split_args("-de -do -dr -mp -mt -oit -us -is -inc -host -ll"));
    EXPECT_TRUE(settings.initial_input_file.empty());
    EXPECT_TRUE(settings.initial_output_file.empty());
    EXPECT_TRUE(settings.initial_rules_file.empty());
    EXPECT_FALSE(settings.router_settings.autorouter.max_passes.has_value());
    EXPECT_FALSE(settings.router_settings.optimizer.max_threads.has_value());
    EXPECT_FALSE(settings.router_settings.optimizer.optimization_improvement_threshold.has_value());
    EXPECT_FALSE(settings.router_settings.optimizer.board_update_strategy.has_value());
    EXPECT_FALSE(settings.router_settings.optimizer.item_selection_strategy.has_value());
    EXPECT_FALSE(settings.router_settings.autorouter.ignore_net_classes.has_value());
    // The Java defaults ("N/A" host, "INFO" console level) are still in place.
    EXPECT_EQ(settings.runtime_environment.host, "N/A");
    EXPECT_EQ(settings.logging.console.level.value_or(""), "INFO");
}

// Java parity: a malformed -mp value throws inside Integer.decode, so the argument index is not
// advanced and the value is re-read as the next (unknown) argument.
TEST_F(GlobalSettingsCliTest, MalformedMpValueLeavesMaxPassesUnset) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-mp not_a_number -de board.dsn"));
    EXPECT_FALSE(settings.router_settings.autorouter.max_passes.has_value());
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
}

// Java parity: a malformed -oit value is caught locally, so the argument IS consumed.
TEST_F(GlobalSettingsCliTest, MalformedOitValueIsConsumed) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-oit not_a_number -de board.dsn"));
    EXPECT_FALSE(settings.router_settings.optimizer.optimization_improvement_threshold.has_value());
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
}

// ---------------------------------------------------------------------------------------------
// Locale, GUI-only flags and flags with no Java counterpart
// ---------------------------------------------------------------------------------------------

TEST_F(GlobalSettingsCliTest, LocaleMapping) {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"en_US", "en"},   {"de", "de"},      {"zh-TW", "zh_TW"}, {"zh_CN", "zh_CN"},
        {"pt_BR", "pt_BR"}, {"pt", "pt_PT"},  {"fr_FR", "fr"},    {"hi", "hi_IN"},
    };
    for (const auto& [argument, expected] : cases) {
        GlobalSettings settings;
        settings.apply_command_line_arguments({"-l", argument});
        EXPECT_EQ(settings.current_locale, expected) << "locale argument: " << argument;
    }

    // Java parity: an unknown locale leaves currentLocale as it was.
    GlobalSettings untouched;
    untouched.apply_command_line_arguments({"-l", "xx_YY"});
    EXPECT_TRUE(untouched.current_locale.empty());

    // "-l" must match exactly; "-ll" is the log level.
    GlobalSettings log_level;
    log_level.apply_command_line_arguments({"-ll", "debug"});
    EXPECT_TRUE(log_level.current_locale.empty());
    EXPECT_EQ(log_level.logging.console.level.value_or(""), "DEBUG");
}

// GUI-only flags are accepted and consume their value without changing any ported setting.
TEST_F(GlobalSettingsCliTest, GuiOnlyFlagsConsumeTheirValue) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-di /designs -dct 30 -de board.dsn"));
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
}

// Java has no "-hr" flag (the C++ port used to swallow it and its value).
TEST_F(GlobalSettingsCliTest, HrIsAnUnknownArgument) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("-hr 0.3 -de board.dsn"));
    EXPECT_EQ(settings.initial_input_file, "board.dsn");
}

// ---------------------------------------------------------------------------------------------
// Generic setter and debug settings details
// ---------------------------------------------------------------------------------------------

// Java splits with limit 2, so the value may contain further '=' characters.
TEST_F(GlobalSettingsCliTest, GenericPropertySetterKeepsEqualsInTheValue) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.result_json=a=b=c"));
    EXPECT_EQ(settings.router_settings.result_json_path.value_or(""), "a=b=c");
}

// Java warns for a "--" argument without '=' (but stays silent for a bare --user_data_path).
TEST_F(GlobalSettingsCliTest, GenericSetterWithoutAValueIsUnknown) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--router.strict_drc --user_data_path"));
    EXPECT_FALSE(settings.router_settings.strict_drc.has_value());
}

// Java Boolean.parseBoolean: only a case-insensitive "true" is true, "1" is not.
TEST_F(GlobalSettingsCliTest, DebugBooleansFollowBooleanParseBoolean) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--debug.enable_detailed_logging=TRUE"));
    EXPECT_TRUE(settings.debug_settings.enable_detailed_logging);

    settings.apply_command_line_arguments(split_args("--debug.enable_detailed_logging=1"));
    EXPECT_FALSE(settings.debug_settings.enable_detailed_logging);
}

// Java adds to the filterByNet set, trims and lower-cases, and never stores a duplicate.
TEST_F(GlobalSettingsCliTest, DebugFilterByNetAccumulates) {
    GlobalSettings settings;
    settings.apply_command_line_arguments(split_args("--debug.filter_by_net=NET1,net2"));
    settings.apply_command_line_arguments({"--debug.filter_by_net= Net2 , net3 "});
    ASSERT_EQ(settings.debug_settings.filter_by_net.size(), 3u);
    EXPECT_EQ(settings.debug_settings.filter_by_net[0], "net1");
    EXPECT_EQ(settings.debug_settings.filter_by_net[1], "net2");
    EXPECT_EQ(settings.debug_settings.filter_by_net[2], "net3");
}

} // namespace freerouting::settings