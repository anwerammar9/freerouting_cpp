#include "designforms/MultiOutputGenerator.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <sstream>

#include "designforms/specctra/SessionWriter.h"

namespace freerouting::designforms {

std::optional<MultiOutputGenerator::MultiOutputResult::Bytes>
MultiOutputGenerator::MultiOutputResult::get_file(core::FileFormat p_format) const
{
    for (const auto& [format, data] : files_)
    {
        if (format == p_format)
        {
            return data;
        }
    }
    return std::nullopt;
}

std::optional<std::string> MultiOutputGenerator::MultiOutputResult::get_file_as_text(core::FileFormat p_format) const
{
    std::optional<Bytes> data = get_file(p_format);
    if (!data.has_value())
    {
        return std::nullopt;
    }
    return std::string(data->begin(), data->end());
}

void MultiOutputGenerator::MultiOutputResult::put_file(core::FileFormat p_format, Bytes p_data)
{
    for (auto& entry : files_)
    {
        if (entry.first == p_format)
        {
            entry.second = std::move(p_data);
            return;
        }
    }
    files_.emplace_back(p_format, std::move(p_data));
}

MultiOutputGenerator::MultiOutputResult MultiOutputGenerator::generate_outputs(
    const board::RoutingBoard* p_board, const std::string& p_design_name,
    const std::set<core::FileFormat>& p_requested_formats, bool p_include_drc_summary)
{
    (void)p_include_drc_summary; // Java 2.1 does not use it either
    MultiOutputResult result;
    if (p_board == nullptr)
    {
        return result;
    }

    // Java: designName != null && !designName.isBlank() ? designName : "design"
    const bool blank = std::all_of(p_design_name.begin(), p_design_name.end(),
                                   [](unsigned char c) { return std::isspace(c) != 0; });
    const std::string effective_design_name = blank ? "design" : p_design_name;

    if (p_requested_formats.contains(core::FileFormat::SES))
    {
        std::optional<MultiOutputResult::Bytes> ses_bytes = generate_ses_bytes(*p_board, effective_design_name);
        if (ses_bytes.has_value())
        {
            result.put_file(core::FileFormat::SES, std::move(*ses_bytes));
        }
    }
    return result;
}

std::optional<MultiOutputGenerator::MultiOutputResult::Bytes>
MultiOutputGenerator::generate_ses_bytes(const board::RoutingBoard& p_board, const std::string& p_design_name)
{
    try
    {
        std::ostringstream out;
        specctra::SessionWriter::write(p_board, out, p_design_name);
        const std::string text = out.str();
        return MultiOutputResult::Bytes(text.begin(), text.end());
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

} // namespace freerouting::designforms
