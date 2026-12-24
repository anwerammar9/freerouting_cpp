#include <array>
#include "core/RoutingJob.h"
#include "logger/FRLogger.h"
#include "core/RandomUuid.h"

#include <iterator>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <fstream>
#include <filesystem>

namespace freerouting {
namespace core {

namespace {

bool starts_with_ci(const std::string& p_value, const std::string& p_prefix)
{
    if (p_value.size() < p_prefix.size())
    {
        return false;
    }
    for (size_t i = 0; i < p_prefix.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(p_value[i])) !=
            std::tolower(static_cast<unsigned char>(p_prefix[i])))
        {
            return false;
        }
    }
    return true;
}

} // namespace

const std::string RoutingJob::DSN_FILE_EXTENSION = "dsn";
const std::string RoutingJob::BINARY_FILE_EXTENSION = "frb";

FileFormat RoutingJob::get_file_format(const std::string& p_content)
{
    // First, check if it is a text-based format (JSON or SCR).
    size_t first_non_ws = 0;
    while (first_non_ws < p_content.size())
    {
        char c = p_content[first_non_ws];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
        {
            break;
        }
        ++first_non_ws;
    }
    if (first_non_ws < p_content.size())
    {
        if (p_content[first_non_ws] == '{')
        {
            return FileFormat::KICAD_DESIGN_JSON;
        }
        std::string text_sample =
            p_content.substr(first_non_ws, std::min<size_t>(64, p_content.size() - first_non_ws));
        text_sample.resize(std::min<size_t>(text_sample.size(), 64));
        if (starts_with_ci(text_sample, "GRID ")
            || starts_with_ci(text_sample, "GRID;")
            || starts_with_ci(text_sample, "SET ")
            || starts_with_ci(text_sample, "LAYER ")
            || starts_with_ci(text_sample, "WIRE ")
            || starts_with_ci(text_sample, "CHANGE LAYER ")
            || starts_with_ci(text_sample, "SCRIPT")
            || starts_with_ci(text_sample, "RIPUP"))
        {
            return FileFormat::SCR;
        }
    }

    // Read the first six bytes to determine the binary file format.
    if (p_content.size() >= 6)
    {
        char buffer[6];
        for (int i = 0; i < 6; ++i)
        {
            buffer[i] = p_content[static_cast<size_t>(i)];
        }

        // Java-serialised freerouting binary files start with the magic bytes
        // 0xAC 0xED 0x00 0x05.
        if (static_cast<unsigned char>(buffer[0]) == 0xAC
            && static_cast<unsigned char>(buffer[1]) == 0xED
            && static_cast<unsigned char>(buffer[2]) == 0x00
            && static_cast<unsigned char>(buffer[3]) == 0x05)
        {
            return FileFormat::FRB;
        }

        // Skip leading carriage-return / line-feed bytes.
        while (buffer[0] == 0x0A || buffer[0] == 0x0D)
        {
            for (int i = 0; i < 5; ++i)
            {
                buffer[i] = buffer[i + 1];
            }
        }

        // DSN files start with "(pcb" or "(PCB".
        if ((static_cast<unsigned char>(buffer[0]) == 0x28
             && static_cast<unsigned char>(buffer[1]) == 0x70
             && static_cast<unsigned char>(buffer[2]) == 0x63
             && static_cast<unsigned char>(buffer[3]) == 0x62)
            || (static_cast<unsigned char>(buffer[0]) == 0x28
                && static_cast<unsigned char>(buffer[1]) == 0x50
                && static_cast<unsigned char>(buffer[2]) == 0x43
                && static_cast<unsigned char>(buffer[3]) == 0x42))
        {
            return FileFormat::DSN;
        }

        // SES files start with "(ses" or "(SES".
        if ((static_cast<unsigned char>(buffer[0]) == 0x28
             && static_cast<unsigned char>(buffer[1]) == 0x73
             && static_cast<unsigned char>(buffer[2]) == 0x65
             && static_cast<unsigned char>(buffer[3]) == 0x73)
            || (static_cast<unsigned char>(buffer[0]) == 0x28
                && static_cast<unsigned char>(buffer[1]) == 0x53
                && static_cast<unsigned char>(buffer[2]) == 0x45
                && static_cast<unsigned char>(buffer[3]) == 0x53))
        {
            return FileFormat::SES;
        }

        // RULES files start with "(rules" or "(RULES".
        if (static_cast<unsigned char>(buffer[0]) == 0x28
            && (static_cast<unsigned char>(buffer[1]) == 0x72
                || static_cast<unsigned char>(buffer[1]) == 0x52)
            && (static_cast<unsigned char>(buffer[2]) == 0x75
                || static_cast<unsigned char>(buffer[2]) == 0x55)
            && (static_cast<unsigned char>(buffer[3]) == 0x6C
                || static_cast<unsigned char>(buffer[3]) == 0x4C))
        {
            return FileFormat::RULES;
        }
    }

    return FileFormat::UNKNOWN;
}

FileFormat RoutingJob::get_file_format_from_path(const std::string& p_path)
{
    std::string filename = p_path;
    std::transform(filename.begin(), filename.end(), filename.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    size_t last_dot = filename.find_last_of('.');
    if (last_dot != std::string::npos)
    {
        std::string extension = filename.substr(last_dot + 1);
        if (extension == RoutingJob::DSN_FILE_EXTENSION)
        {
            return FileFormat::DSN;
        }
        if (extension == RoutingJob::BINARY_FILE_EXTENSION)
        {
            return FileFormat::FRB;
        }
        if (extension == "ses")
        {
            return FileFormat::SES;
        }
        if (extension == "rules")
        {
            return FileFormat::RULES;
        }
        if (extension == "scr")
        {
            return FileFormat::SCR;
        }
        if (extension == "json")
        {
            return FileFormat::KICAD_DESIGN_JSON;
        }
    }
    return FileFormat::UNKNOWN;
}

std::string to_string(RoutingJobState p_state)
{
    switch (p_state) {
        case RoutingJobState::INVALID:
            return "INVALID";
        case RoutingJobState::QUEUED:
            return "QUEUED";
        case RoutingJobState::READY_TO_START:
            return "READY_TO_START";
        case RoutingJobState::RUNNING:
            return "RUNNING";
        case RoutingJobState::PAUSED:
            return "PAUSED";
        case RoutingJobState::COMPLETED:
            return "COMPLETED";
        case RoutingJobState::TIMED_OUT:
            return "TIMED_OUT";
        case RoutingJobState::STOPPING:
            return "STOPPING";
        case RoutingJobState::CANCELLED:
            return "CANCELLED";
        case RoutingJobState::TERMINATED:
            return "TERMINATED";
        default:
            return "UNKNOWN";
    }
}

std::string to_string(RoutingJobPriority p_priority)
{
    switch (p_priority) {
        case RoutingJobPriority::LOWEST: return "LOWEST";
        case RoutingJobPriority::LOW: return "LOW";
        case RoutingJobPriority::BELOWNORMAL: return "BELOWNORMAL";
        case RoutingJobPriority::NORMAL: return "NORMAL";
        case RoutingJobPriority::ABOVENORMAL: return "ABOVENORMAL";
        case RoutingJobPriority::HIGH: return "HIGH";
        case RoutingJobPriority::HIGHEST: return "HIGHEST";
    }
    return "UNKNOWN";
}

RoutingJob::RoutingJob()
    : id(random_uuid()), created_at_(std::chrono::system_clock::now())
{
    name_ = "J-" + uuid_short_code(id);
    short_name = uuid_short_code(id);
}

RoutingJob::RoutingJob(const std::string& p_name) : RoutingJob()
{
    name_ = p_name;
}

RoutingJob::RoutingJob(const std::string& p_name, const std::string& p_input_file,
                       const std::string& p_output_file)
    : RoutingJob()
{
    name_ = p_name;
    input_file_ = p_input_file;
    output_file_ = p_output_file;
}

std::shared_ptr<RoutingJob> RoutingJob::for_session(const std::string& p_session_id)
{
    auto job = std::make_shared<RoutingJob>();
    job->session_id = p_session_id;
    job->short_name = uuid_short_code(p_session_id) + "\\" + uuid_short_code(job->id);
    return job;
}

namespace {

/** Java RoutingJob.changeFileExtension(filename, newFileExtension). */
std::string change_file_extension(const std::string& p_filename, const std::string& p_new_extension)
{
    namespace fs = std::filesystem;
    const fs::path file_path(p_filename);
    std::error_code ec;
    const fs::path parent = fs::absolute(file_path, ec).parent_path();
    const std::string original_filename = file_path.filename().string();
    const std::size_t dot = original_filename.find_last_of('.');
    if (dot != std::string::npos && dot > 0)
    {
        std::string extension = original_filename.substr(dot + 1);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extension == p_new_extension)
        {
            return file_path.string();
        }
        return (parent / (original_filename.substr(0, dot) + "." + p_new_extension)).string();
    }
    return (parent / (original_filename + "." + p_new_extension)).string();
}

std::string read_whole_file(const std::string& p_file_path)
{
    std::ifstream input(p_file_path, std::ios::binary);
    if (!input.good())
    {
        throw std::ios_base::failure("Couldn't read the input file '" + p_file_path + "'");
    }
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

} // namespace

uint32_t JobFile::calculate_crc32(std::string_view p_data)
{
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
            {
                c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            t[i] = c;
        }
        return t;
    }();
    uint32_t crc = 0xFFFFFFFFu;
    for (const unsigned char c : p_data)
    {
        crc = table[(crc ^ c) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

void JobFile::set_data(std::string p_data)
{
    size = static_cast<int64_t>(p_data.size());
    crc32 = calculate_crc32(p_data);
    // read the file contents to determine the file format
    const FileFormat detected = RoutingJob::get_file_format(p_data);
    if (detected != FileFormat::UNKNOWN)
    {
        format = detected;
    }
    else if (format == FileFormat::UNKNOWN && !filename.empty())
    {
        format = RoutingJob::get_file_format_from_path(filename);
    }
    statistics_format = format;
    data = std::move(p_data);
}

void JobFile::set_filename(const std::string& p_filename)
{
    namespace fs = std::filesystem;
    if (p_filename.empty())
    {
        directory_path.clear();
        filename.clear();
        return;
    }
    std::error_code ec;
    fs::path path = fs::absolute(p_filename, ec);
    if (ec)
    {
        path = fs::path(p_filename);
    }
    if (p_filename.find('/') != std::string::npos || p_filename.find('\\') != std::string::npos)
    {
        directory_path = path.parent_path().string();
    }
    else
    {
        directory_path.clear();
    }
    filename = path.filename().string();
    if (format == FileFormat::UNKNOWN)
    {
        format = RoutingJob::get_file_format_from_path(filename);
    }
    if (format != FileFormat::UNKNOWN && filename.find('.') == std::string::npos)
    {
        const char* extension = "";
        switch (format)
        {
            case FileFormat::SES: extension = "ses"; break;
            case FileFormat::DSN: extension = "dsn"; break;
            case FileFormat::FRB: extension = "frb"; break;
            case FileFormat::RULES: extension = "rules"; break;
            case FileFormat::SCR: extension = "scr"; break;
            default: break;
        }
        if (*extension != '\0')
        {
            filename += std::string(".") + extension;
        }
    }
}

std::string JobFile::filename_without_extension() const
{
    const std::size_t dot = filename.find_last_of('.');
    return dot == std::string::npos ? filename : filename.substr(0, dot);
}

std::string JobFile::absolute_path() const
{
    return (std::filesystem::path(directory_path) / filename).string();
}

std::string RoutingJob::to_string() const
{
    std::ostringstream oss;
    oss << "RoutingJob{"
        << "name='" << name_ << "'"
        << ", input_file='" << input_file_ << "'"
        << ", output_file='" << output_file_ << "'"
        << ", state=" << freerouting::core::to_string(state_)
        << ", priority=" << freerouting::core::to_string(priority_);
    
    // Format timestamp
    auto time_t = std::chrono::system_clock::to_time_t(created_at_);
    std::tm created{};
#if defined(_WIN32)
    localtime_s(&created, &time_t);
#else
    localtime_r(&time_t, &created); // std::localtime shares one buffer between threads (T618, TSan)
#endif
    oss << ", created_at=" << std::put_time(&created, "%Y-%m-%d %H:%M:%S");
    
    oss << "}";
    return oss.str();
}

void RoutingJob::set_input(const std::string& p_file_path)
{
    namespace fs = std::filesystem;
    // Java setInputFromFile: an unreadable file throws (the CLI aborts).
    const std::string content = read_whole_file(p_file_path);
    input_file_ = p_file_path;

    // Java setInput(byte[]) -> tryToSetInput: the data is only kept when the content has a known format.
    input = JobFile{};
    input->format = get_file_format(content);
    if (input->format != FileFormat::UNKNOWN)
    {
        input->set_data(content);
    }
    std::error_code ec;
    const fs::path absolute = fs::absolute(p_file_path, ec);
    input->set_filename(ec ? p_file_path : absolute.string());
    if (input->format == FileFormat::UNKNOWN)
    {
        input->format = get_file_format_from_path(input->absolute_path());
    }

    const auto prepare_output = [this](const std::string& p_extension) {
        output = JobFile{};
        output->set_filename(change_file_extension(input->absolute_path(), p_extension));
    };
    if (input->format == FileFormat::FRB)
    {
        prepare_output(BINARY_FILE_EXTENSION);
    }
    if (input->format == FileFormat::DSN)
    {
        prepare_output("ses");
    }
    if (input->format == FileFormat::KICAD_DESIGN_JSON)
    {
        prepare_output("json");
    }
    if (input->format != FileFormat::UNKNOWN)
    {
        name_ = input->filename_without_extension();
    }
    logger::FRLogger::instance().info("RoutingJob input set to: " + p_file_path);
}

void RoutingJob::set_rules(const std::string& p_file_path)
{
    std::ifstream rules_stream(p_file_path, std::ios::binary);
    if (!rules_stream.good())
    {
        return; // Java: only an existing file is read
    }
    rules = JobFile{};
    rules->format = FileFormat::RULES;
    rules->set_filename(std::filesystem::path(p_file_path).filename().string());
    rules->set_data(std::string((std::istreambuf_iterator<char>(rules_stream)), std::istreambuf_iterator<char>()));
}

bool RoutingJob::try_to_set_output_file(const std::string& p_file_path)
{
    // Java tryToSetOutputFile(File): DSN, FRB, SES, SCR and KiCad JSON (stored as KICAD_SESSION_JSON).
    const FileFormat ff = get_file_format_from_path(p_file_path);
    if (ff == FileFormat::DSN || ff == FileFormat::FRB || ff == FileFormat::SES || ff == FileFormat::SCR
        || ff == FileFormat::KICAD_DESIGN_JSON)
    {
        // Java new BoardFileDetails(File): the name, and the content if the file exists.
        output = JobFile{};
        output->set_filename(p_file_path);
        std::ifstream existing(p_file_path, std::ios::binary);
        if (existing.good())
        {
            output->set_data(std::string((std::istreambuf_iterator<char>(existing)), std::istreambuf_iterator<char>()));
        }
        output->format = ff == FileFormat::KICAD_DESIGN_JSON ? FileFormat::KICAD_SESSION_JSON : ff;
        output_file_ = p_file_path;
        return true;
    }
    return false;
}

} // namespace core
} // namespace freerouting
