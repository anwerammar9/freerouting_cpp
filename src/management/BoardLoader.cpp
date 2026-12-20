#include "management/BoardLoader.h"

#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

#include "core/RoutingJob.h"
#include "logger/FRLogger.h"
#include "management/HeadlessBoardManager.h"

namespace freerouting::management {

bool BoardLoader::load_board_if_needed(core::RoutingJob& p_job)
{
    if (p_job.board != nullptr)
    {
        return true;
    }

    auto& frlogger = logger::FRLogger::instance();
    const std::string& input_file = p_job.get_input_file();
    std::ifstream input(input_file, std::ios::binary);
    if (input_file.empty() || !input.good())
    {
        frlogger.error("Cannot load board: job has no input");
        return false;
    }
    const std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());

    // Java RoutingJob.setInputFromFile: the format from the content, the extension as the fallback.
    core::FileFormat format = core::RoutingJob::get_file_format(content);
    if (format == core::FileFormat::UNKNOWN)
    {
        format = core::RoutingJob::get_file_format_from_path(input_file);
    }

    if (format != core::FileFormat::DSN && format != core::FileFormat::KICAD_DESIGN_JSON)
    {
        frlogger.error("Cannot load board: only DSN and JSON formats are supported, got " + core::to_string(format));
        return false;
    }

    try
    {
        if (format == core::FileFormat::KICAD_DESIGN_JSON)
        {
            // Java HeadlessBoardManager.loadFromKiCadJson; the KiCad reader is out of scope (io/kicad).
            frlogger.error("Failed to load board: the KiCad design JSON reader is not ported");
            return false;
        }
        HeadlessBoardManager board_manager(&p_job);
        std::istringstream dsn_stream(content);
        board_manager.load_from_specctra_dsn(dsn_stream, std::filesystem::path(input_file).filename().string());
        p_job.board = board_manager.get_shared_routing_board();
        return p_job.board != nullptr;
    }
    catch (const std::exception& e)
    {
        frlogger.error(std::string("Failed to load board: ") + e.what());
        return false;
    }
}

} // namespace freerouting::management
