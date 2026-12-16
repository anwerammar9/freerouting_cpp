#include "designforms/specctra/RulesReader.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <sstream>
#include <vector>

#include "board/AngleRestriction.h"
#include "board/BoardLibrary.h"
#include "board/Communication.h"
#include "board/Layer.h"
#include "board/RoutingBoard.h"
#include "designforms/specctra/SesReader.h"
#include "designforms/specctra/parser/AutorouteSettings.h"
#include "designforms/specctra/parser/CoordinateTransform.h"
#include "designforms/specctra/parser/IJFlexScanner.h"
#include "designforms/specctra/parser/Keyword.h"
#include "designforms/specctra/parser/Layer.h"
#include "designforms/specctra/parser/Library.h"
#include "designforms/specctra/parser/NetClass.h"
#include "designforms/specctra/parser/Network.h"
#include "designforms/specctra/parser/Rule.h"
#include "designforms/specctra/parser/ScopeKeyword.h"
#include "designforms/specctra/parser/SpecctraDsnStreamReader.h"
#include "designforms/specctra/parser/Structure.h"
#include "logger/FRLogger.h"
#include "rules/BoardRules.h"
#include "rules/ViaInfo.h"
#include "settings/RouterSettings.h"

namespace freerouting::designforms::specctra {

using parser::IJFlexScanner;
using parser::Keyword;
using parser::ScopeKeyword;
using parser::SpecctraDsnStreamReader;
using parser::Token;

namespace {

/** Java (int) Math.round(p_value). */
int java_round(double p_value)
{
    return static_cast<int>(static_cast<long long>(std::floor(p_value + 0.5)));
}

/** The board's dsn transform. Java board.communication.coordinateTransform. */
parser::CoordinateTransform coordinate_transform_of(const board::Communication& p_communication)
{
    return parser::CoordinateTransform(p_communication.get_transform_scale_factor(),
        p_communication.get_transform_base_x(), p_communication.get_transform_base_y());
}

/** Java passes the board enum to BoardRules.setTraceAngleRestriction (see Structure.cpp). */
rules::AngleRestriction to_rules_angle_restriction(board::AngleRestriction p_angle)
{
    switch (p_angle)
    {
    case board::AngleRestriction::NINETY_DEGREE:
        return rules::AngleRestriction::RIGHT;
    case board::AngleRestriction::FORTYFIVE_DEGREE:
        return rules::AngleRestriction::FORTY_FIVE;
    default:
        return rules::AngleRestriction::NONE;
    }
}

/** Java RulesReader.applyRules; p_layer_name empty = Java null (all layers). */
void apply_rules(const std::optional<std::vector<std::shared_ptr<parser::Rule>>>& p_rules,
    board::RoutingBoard& p_board, const std::optional<std::string>& p_layer_name)
{
    if (!p_rules.has_value())
    {
        return;
    }
    int layer_index = -1;
    if (p_layer_name.has_value())
    {
        layer_index = p_board.get_layer_structure().get_no(*p_layer_name);
        if (layer_index < 0)
        {
            logger::FRLogger::instance().warn("RulesReader.applyRules: layer not found: '" + *p_layer_name + "'");
        }
    }
    const board::Communication& communication = *p_board.communication();
    const parser::CoordinateTransform coordinate_transform = coordinate_transform_of(communication);
    const std::string& string_quote = communication.get_parser_info().string_quote;
    rules::BoardRules& board_rules = p_board.mutable_rules();
    for (const std::shared_ptr<parser::Rule>& rule : *p_rules)
    {
        if (const auto* width_rule = dynamic_cast<const parser::WidthRule*>(rule.get()))
        {
            const int trace_half_width = java_round(coordinate_transform.dsn_to_board(width_rule->value) / 2);
            if (layer_index < 0)
            {
                board_rules.set_default_trace_half_widths(trace_half_width);
            }
            else
            {
                board_rules.set_default_trace_half_width(layer_index, trace_half_width);
            }
        }
        else if (const auto* clearance_rule = dynamic_cast<const parser::ClearanceRule*>(rule.get()))
        {
            parser::Structure::set_clearance_rule(
                *clearance_rule, layer_index, coordinate_transform, board_rules, string_quote);
        }
    }
}

/** Java RulesReader.applyLayerRules: (layer <name> (rule ...) ...). */
void apply_layer_rules(IJFlexScanner& p_scanner, board::RoutingBoard& p_board)
{
    auto& log = logger::FRLogger::instance();
    Token next_token = p_scanner.next_token();
    if (!next_token.is_string())
    {
        log.warn("RulesReader.applyLayerRules: String expected at '" + p_scanner.get_scope_identifier() + "'");
        return;
    }
    const std::string layer_string = next_token.string_value;
    next_token = p_scanner.next_token();
    while (!next_token.is(Keyword::CLOSED_BRACKET))
    {
        if (!next_token.is(Keyword::OPEN_BRACKET))
        {
            log.warn("RulesReader.applyLayerRules: '(' expected at '" + p_scanner.get_scope_identifier() + "'");
            return;
        }
        next_token = p_scanner.next_token();
        if (next_token.is(Keyword::RULE))
        {
            apply_rules(parser::Rule::read_scope(p_scanner), p_board, layer_string);
        }
        else
        {
            ScopeKeyword::skip_scope(p_scanner);
        }
        next_token = p_scanner.next_token();
    }
}

/** Java RulesReader.applyViaInfo: replaces a via info with the same name. */
void apply_via_info(IJFlexScanner& p_scanner, board::RoutingBoard& p_board)
{
    std::shared_ptr<rules::ViaInfo> via_info = parser::Network::read_via_info(p_scanner, p_board);
    if (via_info == nullptr)
    {
        return;
    }
    rules::ViaInfos& via_infos = p_board.mutable_rules().get_via_infos();
    std::shared_ptr<rules::ViaInfo> existing = via_infos.get(via_info->get_name());
    if (existing != nullptr)
    {
        via_infos.remove(existing);
    }
    via_infos.add(via_info);
}

/** Java RulesReader.applyViaRule. */
void apply_via_rule(IJFlexScanner& p_scanner, board::RoutingBoard& p_board)
{
    std::optional<std::vector<std::string>> via_rule = parser::Network::read_via_rule(p_scanner, p_board);
    if (via_rule.has_value())
    {
        parser::Network::add_via_rule(*via_rule, p_board);
    }
}

/** Java RulesReader.applyNetClass. */
void apply_net_class(IJFlexScanner& p_scanner, const parser::LayerStructure& p_layer_structure,
    board::RoutingBoard& p_board)
{
    std::optional<parser::NetClass> net_class = parser::NetClass::read_scope(p_scanner);
    if (!net_class.has_value())
    {
        return;
    }
    parser::Network::insert_net_class(
        *net_class, p_layer_structure, p_board, coordinate_transform_of(*p_board.communication()), false);
}

/**
 * Reads the "(rules PCB" header and switches the scanner to the NAME state for the design name.
 * Java logs a warning per failed step in read() and returns silently in readRouterSettings().
 */
bool read_header(IJFlexScanner& p_scanner, bool p_log)
{
    auto& log = logger::FRLogger::instance();
    if (!p_scanner.next_token().is(Keyword::OPEN_BRACKET))
    {
        if (p_log)
        {
            log.warn("RulesReader.read: open bracket expected at '" + p_scanner.get_scope_identifier() + "'");
        }
        return false;
    }
    if (!p_scanner.next_token().is(Keyword::RULES))
    {
        if (p_log)
        {
            log.warn("RulesReader.read: keyword 'rules' expected at '" + p_scanner.get_scope_identifier() + "'");
        }
        return false;
    }
    if (!p_scanner.next_token().is(Keyword::PCB_SCOPE))
    {
        if (p_log)
        {
            log.warn("RulesReader.read: keyword 'pcb' expected at '" + p_scanner.get_scope_identifier() + "'");
        }
        return false;
    }
    p_scanner.yybegin(SpecctraDsnStreamReader::NAME);
    return true;
}

/** Java RulesReader.discoverLayerStructure: the layer names of the layer and layer_rule scopes. */
parser::LayerStructure discover_layer_structure(const std::string& p_data)
{
    std::vector<std::string> layer_names; // Java LinkedHashSet: insertion order, no duplicates
    SpecctraDsnStreamReader scanner(p_data, true);
    try
    {
        Token token;
        for (;;)
        {
            const Token prev = token;
            token = scanner.next_token();
            if (token.is_eof())
            {
                break;
            }
            if (prev.is(Keyword::OPEN_BRACKET) && (token.is(Keyword::LAYER_RULE) || token.is(Keyword::LAYER)))
            {
                scanner.yybegin(SpecctraDsnStreamReader::NAME);
                const Token name_token = scanner.next_token();
                const bool blank = name_token.string_value.find_first_not_of(" \t\n\r\f\v") == std::string::npos;
                if (name_token.is_string() && !blank
                    && std::find(layer_names.begin(), layer_names.end(), name_token.string_value)
                        == layer_names.end())
                {
                    layer_names.push_back(name_token.string_value);
                }
            }
        }
    }
    catch (const std::exception&)
    {
        // Java ignores IOExceptions here and uses the names found so far.
    }
    if (layer_names.empty())
    {
        layer_names = { "F.Cu", "B.Cu" };
    }
    std::vector<std::shared_ptr<parser::Layer>> layers;
    int index = 0;
    for (const std::string& name : layer_names)
    {
        layers.push_back(std::make_shared<parser::Layer>(name, index++, true));
    }
    return parser::LayerStructure(std::move(layers));
}

} // namespace

bool RulesReader::read(std::istream& p_input, const std::string& p_design_name, board::RoutingBoard& p_board,
    settings::RouterSettings* p_target_settings)
{
    auto& log = logger::FRLogger::instance();
    if (p_board.communication() == nullptr)
    {
        log.warn("RulesReader.read: board is null");
        return false;
    }
    SpecctraDsnStreamReader scanner(p_input);
    if (!read_header(scanner, true))
    {
        return false;
    }
    const Token design_token = scanner.next_token();
    if (!design_token.is_string() || design_token.string_value != p_design_name)
    {
        log.warn("RulesReader.read: designName not matching at '" + scanner.get_scope_identifier() + "' (expected '"
            + p_design_name + "', got '" + design_token.to_string() + "')");
        // Java continues: a renamed design still gets its rules.
    }

    const parser::LayerStructure layer_structure = SesReader::layer_structure_of(p_board);
    const parser::CoordinateTransform coordinate_transform = coordinate_transform_of(*p_board.communication());

    Token next_token;
    for (;;)
    {
        const Token prev_token = next_token;
        next_token = scanner.next_token();
        if (next_token.is_eof())
        {
            log.warn("RulesReader.read: unexpected end of file at '" + scanner.get_scope_identifier() + "'");
            return false;
        }
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            break; // end of the rules scope
        }
        if (!prev_token.is(Keyword::OPEN_BRACKET))
        {
            continue;
        }
        if (next_token.is(Keyword::RULE))
        {
            apply_rules(parser::Rule::read_scope(scanner), p_board, std::nullopt);
        }
        else if (next_token.is(Keyword::LAYER))
        {
            apply_layer_rules(scanner, p_board);
        }
        else if (next_token.is(Keyword::PADSTACK))
        {
            parser::Library::read_padstack_scope(
                scanner, layer_structure, coordinate_transform, p_board.library().padstacks());
        }
        else if (next_token.is(Keyword::VIA))
        {
            apply_via_info(scanner, p_board);
        }
        else if (next_token.is(Keyword::VIA_RULE))
        {
            apply_via_rule(scanner, p_board);
        }
        else if (next_token.is(Keyword::CLASS))
        {
            apply_net_class(scanner, layer_structure, p_board);
        }
        else if (next_token.is(Keyword::SNAP_ANGLE))
        {
            std::optional<board::AngleRestriction> snap_angle = parser::Structure::read_snap_angle(scanner);
            if (snap_angle.has_value())
            {
                p_board.mutable_rules().set_trace_angle_restriction(to_rules_angle_restriction(*snap_angle));
            }
        }
        else if (next_token.is(Keyword::AUTOROUTE_SETTINGS))
        {
            std::shared_ptr<settings::RouterSettings> parsed_settings =
                parser::AutorouteSettings::read_scope(scanner, layer_structure);
            if (p_target_settings != nullptr && parsed_settings != nullptr)
            {
                p_target_settings->apply_new_values_from(*parsed_settings);
            }
        }
        else
        {
            ScopeKeyword::skip_scope(scanner);
        }
    }
    return true;
}

std::shared_ptr<settings::RouterSettings> RulesReader::read_router_settings(std::istream& p_input)
{
    const std::string data{ std::istreambuf_iterator<char>(p_input), std::istreambuf_iterator<char>() };
    if (data.empty())
    {
        return nullptr;
    }
    const parser::LayerStructure layer_structure = discover_layer_structure(data);
    SpecctraDsnStreamReader scanner(data, true);
    if (!read_header(scanner, false))
    {
        return nullptr;
    }
    scanner.next_token(); // design name
    Token next_token;
    for (;;)
    {
        const Token prev_token = next_token;
        next_token = scanner.next_token();
        if (next_token.is_eof() || next_token.is(Keyword::CLOSED_BRACKET))
        {
            break;
        }
        if (prev_token.is(Keyword::OPEN_BRACKET))
        {
            if (next_token.is(Keyword::AUTOROUTE_SETTINGS))
            {
                return parser::AutorouteSettings::read_scope(scanner, layer_structure);
            }
            ScopeKeyword::skip_scope(scanner);
        }
    }
    return nullptr;
}

} // namespace freerouting::designforms::specctra
