#pragma once

// Port of app.freerouting.io.MultiOutputGenerator (Java 2.1 "reduced multi-format output generator for
// the headless baseline"): of the requested formats only SES is produced, through the session writer.
// Freerouting::InitializeCLI uses it for the "-do" output files beyond the first.

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/FileFormat.h"

namespace freerouting::board {
class RoutingBoard;
} // namespace freerouting::board

namespace freerouting::designforms {

class MultiOutputGenerator
{
public:
    MultiOutputGenerator() = delete;

    /** Java MultiOutputGenerator.MultiOutputResult: the generated files per format, in insertion order. */
    class MultiOutputResult
    {
    public:
        using Bytes = std::vector<std::uint8_t>;

        const std::vector<std::pair<core::FileFormat, Bytes>>& get_files() const { return files_; }
        /** Java getFile: std::nullopt for Java null. */
        std::optional<Bytes> get_file(core::FileFormat p_format) const;
        /** Java getFileAsText (UTF-8): std::nullopt for Java null. */
        std::optional<std::string> get_file_as_text(core::FileFormat p_format) const;
        /** Java putFile: LinkedHashMap.put keeps the first position of a format. */
        void put_file(core::FileFormat p_format, Bytes p_data);

    private:
        std::vector<std::pair<core::FileFormat, Bytes>> files_;
    };

    /**
     * Java generateOutputs(board, designName, requestedFormats, drcSettings, includeDrcSummary).
     * A null p_board gives an empty result; an empty design name becomes "design". Java takes
     * the DRC settings and the summary flag but does not use them in 2.1; neither does this.
     */
    static MultiOutputResult generate_outputs(const board::RoutingBoard* p_board, const std::string& p_design_name,
                                              const std::set<core::FileFormat>& p_requested_formats,
                                              bool p_include_drc_summary = false);

private:
    /** Java generateSesBytes: std::nullopt when the writer throws. */
    static std::optional<MultiOutputResult::Bytes> generate_ses_bytes(const board::RoutingBoard& p_board,
                                                                      const std::string& p_design_name);
};

} // namespace freerouting::designforms
