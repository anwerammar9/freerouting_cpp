#pragma once

#include <optional>
#include <string>

#include "core/FileFormat.h"

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::management {

/**
 * Composite multi-file input (primary design + optional rules + optional session), assembled into a fully
 * configured RoutingBoard and merged RouterSettings. Mirrors Java management/CompositeBoardInput. Java byte[]
 * data is a std::string here; an absent (Java null) value is std::nullopt.
 */
class CompositeBoardInput
{
public:
    CompositeBoardInput() = default;

    /** Java setDesign(byte[], String): the format from the content, else from the file name. */
    CompositeBoardInput& set_design(std::optional<std::string> p_data, std::optional<std::string> p_filename);
    /** Java setDesign(File): reads the file when it exists. Throws std::runtime_error when it cannot be read. */
    CompositeBoardInput& set_design_file(const std::string& p_path);

    /** Java setRules(byte[], String). */
    CompositeBoardInput& set_rules(std::optional<std::string> p_data, std::optional<std::string> p_filename);
    /** Java setRules(File). */
    CompositeBoardInput& set_rules_file(const std::string& p_path);

    /** Java setSession(byte[], String): the format from the content, else from the file name. */
    CompositeBoardInput& set_session(std::optional<std::string> p_data, std::optional<std::string> p_filename);
    /** Java setSession(File). */
    CompositeBoardInput& set_session_file(const std::string& p_path);

    const std::optional<std::string>& get_design_data() const { return design_data_; }
    const std::optional<std::string>& get_design_filename() const { return design_filename_; }
    core::FileFormat get_design_format() const { return design_format_; }
    const std::optional<std::string>& get_rules_data() const { return rules_data_; }
    const std::optional<std::string>& get_rules_filename() const { return rules_filename_; }
    const std::optional<std::string>& get_session_data() const { return session_data_; }
    const std::optional<std::string>& get_session_filename() const { return session_filename_; }
    core::FileFormat get_session_format() const { return session_format_; }

    /**
     * Java assembleBoard(job): loads the design into job.board, merges the settings (the global prototype, DSN,
     * rules, the job's own settings as API source), applies the rules to the board and settings and imports the
     * initial session. Throws std::invalid_argument / std::runtime_error like Java's exceptions. A KiCad design
     * JSON is rejected and a KiCad JSON session is not imported: the KiCad JSON reader is out of scope.
     */
    void assemble_board(core::RoutingJob& p_job) const;

private:
    std::optional<std::string> design_data_;
    std::optional<std::string> design_filename_;
    core::FileFormat design_format_ = core::FileFormat::UNKNOWN;

    std::optional<std::string> rules_data_;
    std::optional<std::string> rules_filename_;

    std::optional<std::string> session_data_;
    std::optional<std::string> session_filename_;
    core::FileFormat session_format_ = core::FileFormat::UNKNOWN;
};

} // namespace freerouting::management
