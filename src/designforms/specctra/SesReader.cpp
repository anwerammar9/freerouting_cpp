#include "designforms/specctra/SesReader.h"

#include <cmath>
#include <exception>
#include <memory>
#include <regex>
#include <stdexcept>
#include <string>

#include "board/BoardLibrary.h"
#include "board/Communication.h"
#include "board/FixedState.h"
#include "board/Layer.h"
#include "board/Padstacks.h"
#include "board/RoutingBoard.h"
#include "designforms/specctra/parser/IJFlexScanner.h"
#include "designforms/specctra/parser/Keyword.h"
#include "designforms/specctra/parser/Path.h"
#include "designforms/specctra/parser/ScopeKeyword.h"
#include "designforms/specctra/parser/Shape.h"
#include "designforms/specctra/parser/SpecctraDsnStreamReader.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "logger/FRLogger.h"
#include "rules/BoardRules.h"
#include "rules/DefaultItemClearanceClasses.h"
#include "rules/Net.h"
#include "rules/NetClass.h"

namespace freerouting::designforms::specctra {

using parser::Keyword;
using parser::ScopeKeyword;
using parser::Token;

namespace {

/** Java (int) Math.round(p_value). */
int java_round(double p_value)
{
    return static_cast<int>(static_cast<long long>(std::floor(p_value + 0.5)));
}

int default_clearance_class(board::RoutingBoard& p_board, rules::ItemClass p_item_class)
{
    rules::NetClass* default_net_class = p_board.mutable_rules().get_default_net_class();
    if (default_net_class == nullptr)
    {
        return 0;
    }
    return default_net_class->get_default_item_clearance_classes().get(p_item_class);
}

} // namespace

SesReader::SesReader(parser::IJFlexScanner& p_scanner, board::RoutingBoard& p_board, double p_scale_denominator)
    : scanner_(p_scanner)
    , board_(p_board)
    , specctra_layer_structure_(layer_structure_of(p_board))
    , session_file_scale_denominator_(p_scale_denominator)
{
}

parser::LayerStructure SesReader::layer_structure_of(const board::RoutingBoard& p_board)
{
    const board::LayerStructure& board_layers = p_board.get_layer_structure();
    std::vector<std::shared_ptr<parser::Layer>> layers;
    layers.reserve(static_cast<size_t>(board_layers.layer_count()));
    for (int i = 0; i < board_layers.layer_count(); i++)
    {
        const std::shared_ptr<board::Layer>& board_layer = board_layers.get_layer(i);
        layers.push_back(std::make_shared<parser::Layer>(board_layer->name, i, board_layer->is_signal));
    }
    return parser::LayerStructure(std::move(layers));
}

SesImportSummary SesReader::read(std::istream& p_input, board::RoutingBoard& p_board)
{
    if (p_board.communication() == nullptr)
    {
        throw std::runtime_error("SesReader.read: board has no communication data");
    }
    parser::SpecctraDsnStreamReader scanner(p_input);

    // SES files use the DSN-to-board scale factor: dsn_to_board(1) / resolution
    // Java parity: the SES coordinates are DIVIDED by this factor and the
    // transform base offset is not applied (SesWriter writes with base 0).
    const board::Communication& communication = *p_board.communication();
    const double scale_factor = communication.get_transform_scale_factor() / communication.get_resolution();

    SesReader reader(scanner, p_board, scale_factor);
    reader.process_session_scope();
    logger::FRLogger::instance().info(
        "SES file import complete: " + std::to_string(reader.wires_imported_) + " wires, "
        + std::to_string(reader.vias_imported_) + " vias imported"
        + (reader.errors_encountered_ > 0 ? " (" + std::to_string(reader.errors_encountered_) + " errors)"
                                          : std::string()));
    return SesImportSummary{ reader.wires_imported_, reader.vias_imported_, reader.errors_encountered_ };
}

void SesReader::process_session_scope()
{
    // Validate the "(session <name>" header
    Token next_token;
    for (int i = 0; i < 3; i++)
    {
        next_token = scanner_.next_token();
        bool keyword_ok = true;
        if (i == 0)
        {
            keyword_ok = next_token.is(Keyword::OPEN_BRACKET);
        }
        else if (i == 1)
        {
            keyword_ok = next_token.is(Keyword::SESSION);
            scanner_.yybegin(parser::SpecctraDsnStreamReader::NAME); // consume the session name
        }
        if (!keyword_ok)
        {
            throw std::runtime_error(
                "SesReader: not a Specctra session file — expected '(session <name>' header, got: "
                + next_token.to_string());
        }
    }

    // Read the direct subscopes of the session scope
    for (;;)
    {
        const Token prev_token = next_token;
        next_token = scanner_.next_token();
        if (next_token.is_eof())
        {
            // end of file
            return;
        }
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            // end of session scope
            break;
        }
        if (prev_token.is(Keyword::OPEN_BRACKET))
        {
            if (next_token.is(Keyword::ROUTES))
            {
                process_routes_scope();
            }
            else
            {
                // skip placement, was_is, and any other scopes we don't need
                ScopeKeyword::skip_scope(scanner_);
            }
        }
    }
}

void SesReader::process_routes_scope()
{
    Token next_token;
    for (;;)
    {
        const Token prev_token = next_token;
        next_token = scanner_.next_token();
        if (next_token.is_eof())
        {
            logger::FRLogger::instance().warn("SesReader.processRoutesScope: unexpected end of file at '"
                                              + scanner_.get_scope_identifier() + "'");
            return;
        }
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            break;
        }
        if (prev_token.is(Keyword::OPEN_BRACKET))
        {
            if (next_token.is(Keyword::NETWORK_OUT))
            {
                process_network_scope();
            }
            else
            {
                ScopeKeyword::skip_scope(scanner_);
            }
        }
    }
}

void SesReader::process_network_scope()
{
    Token next_token;
    for (;;)
    {
        const Token prev_token = next_token;
        next_token = scanner_.next_token();
        if (next_token.is_eof())
        {
            logger::FRLogger::instance().warn("SesReader.processNetworkScope: unexpected end of file at '"
                                              + scanner_.get_scope_identifier() + "'");
            return;
        }
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            break;
        }
        if (prev_token.is(Keyword::OPEN_BRACKET))
        {
            if (next_token.is(Keyword::NET))
            {
                process_net_scope();
            }
            else
            {
                ScopeKeyword::skip_scope(scanner_);
            }
        }
    }
}

void SesReader::process_net_scope()
{
    Token next_token = scanner_.next_token();
    if (!next_token.is_string())
    {
        logger::FRLogger::instance().warn("SesReader.processNetScope: String expected at '"
                                          + scanner_.get_scope_identifier() + "'");
        errors_encountered_++;
        return;
    }
    const std::string net_name = next_token.string_value;
    scanner_.set_scope_identifier(net_name);

    const rules::Net* net = board_.get_rules().get_nets().get(net_name, 1);
    if (net == nullptr)
    {
        logger::FRLogger::instance().warn("SesReader: net not found: '" + net_name + "' — skipping");
        errors_encountered_++;
        ScopeKeyword::skip_scope(scanner_);
        return;
    }
    const std::vector<int> net_numbers{ net->get_net_no() };

    for (;;)
    {
        const Token prev_token = next_token;
        next_token = scanner_.next_token();
        if (next_token.is_eof())
        {
            return;
        }
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            break;
        }
        if (prev_token.is(Keyword::OPEN_BRACKET))
        {
            if (next_token.is(Keyword::WIRE))
            {
                if (!process_wire_scope(net_numbers))
                {
                    errors_encountered_++;
                }
            }
            else if (next_token.is(Keyword::VIA))
            {
                if (!process_via_scope(net_numbers))
                {
                    errors_encountered_++;
                }
            }
            else
            {
                ScopeKeyword::skip_scope(scanner_);
            }
        }
    }
}

bool SesReader::process_wire_scope(const std::vector<int>& p_net_numbers)
{
    std::unique_ptr<parser::Shape> wire_shape;
    Token next_token;
    for (;;)
    {
        const Token prev_token = next_token;
        next_token = scanner_.next_token();
        if (next_token.is_eof())
        {
            logger::FRLogger::instance().warn("SesReader.processWireScope: unexpected end of file at '"
                                              + scanner_.get_scope_identifier() + "'");
            return false;
        }
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            break;
        }
        if (prev_token.is(Keyword::OPEN_BRACKET))
        {
            if (next_token.is(Keyword::POLYGON_PATH))
            {
                wire_shape = parser::Shape::read_polygon_path_scope(scanner_, &specctra_layer_structure_);
            }
            else
            {
                ScopeKeyword::skip_scope(scanner_);
            }
        }
    }

    const auto* wire_path = dynamic_cast<const parser::PolygonPath*>(wire_shape.get());
    if (wire_path == nullptr)
    {
        // conduction areas have no polygon_path — silently skip
        // (Java also lands here when readPolygonPathScope returned null)
        return true;
    }

    try
    {
        const int layer_index = wire_path->layer->no;
        std::vector<geometry::planar::IntPoint> points;
        points.reserve(wire_path->coordinate_arr.size() / 2);
        for (size_t i = 0; i + 1 < wire_path->coordinate_arr.size(); i += 2)
        {
            // Java Point.getInstance(int, int): an IntPoint for board coordinates
            points.emplace_back(java_round(wire_path->coordinate_arr[i] / session_file_scale_denominator_),
                                java_round(wire_path->coordinate_arr[i + 1] / session_file_scale_denominator_));
        }

        // Java new Polyline(Point[]) (01_MEMORY gotcha 22)
        auto polyline = std::make_shared<geometry::planar::Polyline>(geometry::planar::Polyline::from_corners(points));
        const int half_width = java_round(wire_path->width / (2.0 * session_file_scale_denominator_));
        const int clearance_class = default_clearance_class(board_, rules::ItemClass::TRACE);

        board_.insert_trace(polyline, layer_index, half_width, p_net_numbers, clearance_class,
                            board::FixedState::USER_FIXED);

        wires_imported_++;
        return true;
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().warn(std::string("SesReader.processWireScope: failed to import wire — ")
                                          + e.what());
        return false;
    }
}

bool SesReader::process_via_scope(const std::vector<int>& p_net_numbers)
{
    Token next_token = scanner_.next_token();
    if (!next_token.is_string())
    {
        logger::FRLogger::instance().warn("SesReader.processViaScope: padstack name expected at '"
                                          + scanner_.get_scope_identifier() + "'");
        return false;
    }
    const std::string padstack_name = next_token.string_value;
    scanner_.set_scope_identifier(padstack_name);

    double location[2] = { 0.0, 0.0 };
    for (double& coordinate : location)
    {
        next_token = scanner_.next_token();
        if (next_token.is_number())
        {
            coordinate = next_token.number();
        }
        else
        {
            logger::FRLogger::instance().warn("SesReader.processViaScope: number expected at '"
                                              + scanner_.get_scope_identifier() + "'");
            return false;
        }
    }

    // Skip any additional sub-scopes (e.g. type, lock_type)
    next_token = scanner_.next_token();
    while (next_token.is(Keyword::OPEN_BRACKET))
    {
        ScopeKeyword::skip_scope(scanner_);
        next_token = scanner_.next_token();
    }

    if (!next_token.is(Keyword::CLOSED_BRACKET))
    {
        logger::FRLogger::instance().warn("SesReader.processViaScope: closing bracket expected at '"
                                          + scanner_.get_scope_identifier() + "'");
        return false;
    }

    try
    {
        // Java padstackName.replaceAll("\\.\\d+", "")
        static const std::regex kNumberSuffix("\\.\\d+");
        const std::string cleaned_name = std::regex_replace(padstack_name, kNumberSuffix, "");
        board::Padstack* via_padstack = board_.library().padstacks().get(cleaned_name);
        if (via_padstack == nullptr)
        {
            logger::FRLogger::instance().warn("SesReader.processViaScope: via padstack not found: " + padstack_name);
            return false;
        }

        const int x = java_round(location[0] / session_file_scale_denominator_);
        const int y = java_round(location[1] / session_file_scale_denominator_);
        const geometry::planar::IntPoint via_location(x, y);
        const int clearance_class = default_clearance_class(board_, rules::ItemClass::VIA);

        board_.insert_via(via_padstack, via_location, p_net_numbers, clearance_class, board::FixedState::USER_FIXED,
                          true);

        vias_imported_++;
        return true;
    }
    catch (const std::exception& e)
    {
        logger::FRLogger::instance().warn(std::string("SesReader.processViaScope: failed to import via — ")
                                          + e.what());
        return false;
    }
}

} // namespace freerouting::designforms::specctra
