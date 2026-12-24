#include "management/CompositeBoardInput.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"
#include "designforms/specctra/RulesReader.h"
#include "designforms/specctra/SesReader.h"
#include "logger/FRLogger.h"
#include "management/HeadlessBoardManager.h"
#include "management/RoutingJobScheduler.h"
#include "settings/GlobalSettings.h"
#include "settings/SettingsMerger.h"
#include "settings/sources/DefaultSettings.h"
#include "settings/sources/SettingsSources.h"

namespace freerouting::management {

namespace {

namespace fs = std::filesystem;
using core::FileFormat;

/** Java Files.readAllBytes; throws std::runtime_error (Java IOException) when the file cannot be read. */
std::string read_all_bytes(const fs::path& p_path)
{
    std::ifstream in(p_path, std::ios::binary);
    if (!in)
    {
        throw std::runtime_error("Cannot read " + p_path.string());
    }
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad())
    {
        throw std::runtime_error("Cannot read " + p_path.string());
    }
    return data;
}

bool file_exists(const std::string& p_path)
{
    std::error_code ec;
    return !p_path.empty() && fs::exists(p_path, ec);
}

/** Java RoutingJob.getFileFormat(data), then getFileFormat(Path.of(filename)) when still UNKNOWN. */
FileFormat detect_format(const std::string& p_data, const std::optional<std::string>& p_filename)
{
    FileFormat format = core::RoutingJob::get_file_format(p_data);
    if (format == FileFormat::UNKNOWN && p_filename)
    {
        format = core::RoutingJob::get_file_format_from_path(*p_filename);
    }
    return format;
}

bool is_blank(const std::string& p_text)
{
    return std::all_of(p_text.begin(), p_text.end(), [](unsigned char c) { return std::isspace(c) != 0; });
}

std::string to_lower(std::string p_text)
{
    std::transform(p_text.begin(), p_text.end(), p_text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return p_text;
}

} // namespace

CompositeBoardInput& CompositeBoardInput::set_design(std::optional<std::string> p_data,
                                                     std::optional<std::string> p_filename)
{
    design_data_ = std::move(p_data);
    design_filename_ = std::move(p_filename);
    if (design_data_)
    {
        design_format_ = detect_format(*design_data_, design_filename_);
    }
    return *this;
}

CompositeBoardInput& CompositeBoardInput::set_design_file(const std::string& p_path)
{
    if (file_exists(p_path))
    {
        set_design(read_all_bytes(p_path), fs::path(p_path).filename().string());
    }
    return *this;
}

CompositeBoardInput& CompositeBoardInput::set_rules(std::optional<std::string> p_data,
                                                    std::optional<std::string> p_filename)
{
    rules_data_ = std::move(p_data);
    rules_filename_ = std::move(p_filename);
    return *this;
}

CompositeBoardInput& CompositeBoardInput::set_rules_file(const std::string& p_path)
{
    if (file_exists(p_path))
    {
        set_rules(read_all_bytes(p_path), fs::path(p_path).filename().string());
    }
    return *this;
}

CompositeBoardInput& CompositeBoardInput::set_session(std::optional<std::string> p_data,
                                                      std::optional<std::string> p_filename)
{
    session_data_ = std::move(p_data);
    session_filename_ = std::move(p_filename);
    if (session_data_)
    {
        session_format_ = detect_format(*session_data_, session_filename_);
    }
    return *this;
}

CompositeBoardInput& CompositeBoardInput::set_session_file(const std::string& p_path)
{
    if (file_exists(p_path))
    {
        set_session(read_all_bytes(p_path), fs::path(p_path).filename().string());
    }
    return *this;
}

void CompositeBoardInput::assemble_board(core::RoutingJob& p_job) const
{
    auto& log = logger::FRLogger::instance();
    if (!design_data_ || design_data_->empty())
    {
        throw std::invalid_argument("CompositeBoardInput: designData is empty or not provided.");
    }

    // Set job input details
    p_job.input = core::JobFile{};
    p_job.input->set_data(*design_data_);
    p_job.input->set_filename(design_filename_ ? *design_filename_ : "design.dsn");
    p_job.input->format = design_format_;
    if (p_job.input->format == FileFormat::UNKNOWN)
    {
        p_job.input->format = FileFormat::DSN;
    }
    p_job.set_name(p_job.input->filename_without_extension());

    const bool is_dsn = p_job.input->format == FileFormat::DSN;
    const bool is_json = p_job.input->format == FileFormat::KICAD_DESIGN_JSON;

    HeadlessBoardManager board_manager(&p_job);
    if (is_dsn)
    {
        std::istringstream dsn_stream(*design_data_);
        board_manager.load_from_specctra_dsn(dsn_stream, p_job.input->filename);
    }
    else if (is_json)
    {
        // Java boardManager.loadFromKiCadJson: the KiCad JSON reader is out of scope in the C++ port.
        throw std::invalid_argument("Unsupported primary design format: KICAD_DESIGN_JSON (the KiCad JSON reader is "
                                    "not ported).");
    }
    else
    {
        throw std::invalid_argument("Unsupported primary design format: " + core::to_string(p_job.input->format)
                                    + ". Expected DSN or KICAD_DESIGN_JSON.");
    }
    p_job.board = board_manager.get_shared_routing_board();
    if (p_job.board == nullptr)
    {
        throw std::runtime_error("Failed to create routing board from design data.");
    }

    // Settings merging pipeline (Java Freerouting.globalSettings.settingsMergerProtype.clone()).
    settings::GlobalSettings* global_settings = RoutingJobScheduler::instance().get_global_settings();
    settings::SettingsMerger settings_merger = global_settings != nullptr && global_settings->settings_merger_prototype
        ? global_settings->settings_merger_prototype->clone()
        : settings::SettingsMerger(std::vector<std::shared_ptr<settings::SettingsSource>>{
              std::make_shared<settings::sources::DefaultSettings>()});
    if (is_dsn)
    {
        settings_merger.add_or_replace_source(
            RoutingJobScheduler::dsn_file_settings(*design_data_, p_job.input->filename));
    }

    // Check for rules data or auto-locate adjacent rules if not directly provided
    std::optional<std::string> effective_rules_data = rules_data_;
    std::optional<std::string> effective_rules_filename = rules_filename_;

    if (!effective_rules_data && p_job.rules && p_job.rules->data)
    {
        effective_rules_data = p_job.rules->data;
        effective_rules_filename = p_job.rules->filename;
    }
    else if (!effective_rules_data && is_dsn && !p_job.input->directory_path.empty()
             && !is_blank(p_job.input->directory_path))
    {
        std::string base_name = p_job.input->filename;
        if (const std::size_t dot = base_name.find_last_of('.'); dot != std::string::npos && dot > 0)
        {
            base_name = base_name.substr(0, dot);
        }
        const fs::path auto_rules = fs::path(p_job.input->directory_path) / (base_name + ".rules");
        std::error_code ec;
        if (fs::exists(auto_rules, ec))
        {
            try
            {
                effective_rules_data = read_all_bytes(auto_rules);
                effective_rules_filename = auto_rules.filename().string();
            }
            catch (const std::exception& e)
            {
                log.warn("Failed to read adjacent rules file: " + auto_rules.string() + ": " + e.what());
            }
        }
    }

    if (effective_rules_data)
    {
        // Java job.setRules(byte[]) then job.rules.setFilename(name).
        p_job.rules = core::JobFile{};
        p_job.rules->format = FileFormat::RULES;
        p_job.rules->set_data(*effective_rules_data);
        if (effective_rules_filename)
        {
            p_job.rules->set_filename(*effective_rules_filename);
        }
        settings_merger.add_or_replace_source(RoutingJobScheduler::rules_file_settings(
            *effective_rules_data, effective_rules_filename.value_or("")));
    }

    // API settings (from caller / job settings overrides); Java job.routerSettings is never null here.
    settings_merger.add_or_replace_source(std::make_shared<settings::sources::ApiSettings>(
        std::make_shared<settings::RouterSettings>(p_job.router_settings)));

    p_job.router_settings = settings_merger.merge();

    // Apply rules onto the board and routerSettings
    if (effective_rules_data && p_job.board != nullptr)
    {
        try
        {
            const std::string design_name = !p_job.get_name().empty() ? p_job.get_name() : "board";
            std::istringstream rules_stream(*effective_rules_data);
            designforms::specctra::RulesReader::read(rules_stream, design_name, *p_job.board, &p_job.router_settings);
        }
        catch (const std::exception& e)
        {
            log.error(std::string("Failed to apply rules from rules file onto board: ") + e.what());
        }
    }

    p_job.router_settings.apply_board_specific_optimizations(*p_job.board);

    // Import initial session (SES or KiCad JSON) if present
    std::optional<std::string> effective_session_data = session_data_;
    std::optional<std::string> effective_session_filename = session_filename_;
    FileFormat effective_session_format = session_format_;

    if (!effective_session_data && p_job.initial_session && p_job.initial_session->data)
    {
        effective_session_data = p_job.initial_session->data;
        effective_session_filename = p_job.initial_session->filename;
        effective_session_format = p_job.initial_session->format;
    }

    if (effective_session_data && !effective_session_data->empty() && p_job.board != nullptr)
    {
        try
        {
            bool is_json_session = effective_session_format == FileFormat::KICAD_SESSION_JSON
                || effective_session_format == FileFormat::KICAD_DESIGN_JSON
                || (effective_session_filename && to_lower(*effective_session_filename).ends_with(".json"));

            if (!is_json_session)
            {
                // Check payload header directly in case default extension (.ses) was supplied for JSON
                for (char b : *effective_session_data)
                {
                    if (b != ' ' && b != '\t' && b != '\r' && b != '\n')
                    {
                        if (b == '{')
                        {
                            is_json_session = true;
                        }
                        break;
                    }
                }
            }

            if (is_json_session)
            {
                log.info("Importing KiCad JSON session data onto board");
                // Java KiCadJsonReader.importSession: out of scope in the C++ port.
                throw std::runtime_error("the KiCad JSON session reader is not ported");
            }
            log.info("Importing Specctra SES session data onto board");
            std::istringstream ses_stream(*effective_session_data);
            designforms::specctra::SesReader::read(ses_stream, *p_job.board);
        }
        catch (const std::exception& e)
        {
            log.error(std::string("Failed to import session data onto board: ") + e.what());
        }
    }
}

} // namespace freerouting::management
