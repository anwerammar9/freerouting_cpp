#include "designforms/specctra/parser/Package.h"
#include "designforms/specctra/parser/WriteScopeParameter.h"
#include "designforms/specctra/parser/CoordinateTransform.h"
#include "designforms/specctra/parser/Component.h"
#include "datastructures/JavaFormat.h"
#include "board/RoutingBoard.h"
#include "board/Padstacks.h"
#include "board/Padstack.h"
#include "board/Layer.h"
#include "board/Item.h"
#include "board/Component.h"
#include "board/BoardLibrary.h"

#include <stdexcept>

#include "designforms/specctra/parser/IJFlexScanner.h"
#include "designforms/specctra/parser/Keyword.h"
#include "designforms/specctra/parser/Layer.h"
#include "designforms/specctra/parser/ScopeKeyword.h"
#include "designforms/specctra/parser/SpecctraDsnStreamReader.h"
#include "logger/FRLogger.h"

namespace freerouting::designforms::specctra::parser {

namespace {

void warn(const std::string& p_message) { logger::FRLogger::instance().warn(p_message); }

/** Java nextToken.toString() for a String or Integer token. */
std::string token_text(const Token& p_token)
{
    return p_token.is_int() ? std::to_string(p_token.int_value) : p_token.string_value;
}

} // namespace

std::optional<Package> Package::read_scope(IJFlexScanner& p_scanner, const LayerStructure& p_layer_structure)
{
    Package result;
    Token next_token = p_scanner.next_token();
    if (!next_token.is_string())
    {
        warn("Package.read_scope: String expected at '" + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    result.name = next_token.string_value;
    p_scanner.set_scope_identifier(result.name);
    for (;;)
    {
        const Token prev_token = next_token;
        next_token = p_scanner.next_token();
        if (next_token.is_eof())
        {
            warn("Package.read_scope: unexpected end of file at '" + p_scanner.get_scope_identifier() + "'");
            return std::nullopt;
        }
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            break; // end of scope
        }
        if (!prev_token.is(Keyword::OPEN_BRACKET))
        {
            continue;
        }
        if (next_token.is(Keyword::PIN))
        {
            std::optional<PinInfo> next_pin = read_pin_info(p_scanner);
            if (!next_pin.has_value())
            {
                return std::nullopt;
            }
            result.pin_info_arr.push_back(std::move(*next_pin));
        }
        else if (next_token.is(Keyword::SIDE))
        {
            result.is_front = read_placement_side(p_scanner);
        }
        else if (next_token.is(Keyword::OUTLINE))
        {
            std::unique_ptr<Shape> current_shape = Shape::read_scope(p_scanner, &p_layer_structure);
            if (current_shape != nullptr)
            {
                result.outline.push_back(std::move(current_shape));
            }
            // overread the closing bracket
            next_token = p_scanner.next_token();
            if (!next_token.is(Keyword::CLOSED_BRACKET))
            {
                warn("Package.read_scope: closed bracket expected at '" + p_scanner.get_scope_identifier() + "'");
                return std::nullopt;
            }
        }
        else if (next_token.is(Keyword::KEEPOUT))
        {
            std::optional<Shape::ReadAreaScopeResult> keepout_area =
                Shape::read_area_scope(p_scanner, &p_layer_structure, false);
            if (keepout_area.has_value())
            {
                result.keepouts.push_back(std::move(*keepout_area));
            }
            else
            {
                logger::FRLogger::instance().error(
                    "Package.read_scope: could not read keepout area of package '" + result.name + "'");
            }
        }
        else if (next_token.is(Keyword::VIA_KEEPOUT))
        {
            std::optional<Shape::ReadAreaScopeResult> keepout_area =
                Shape::read_area_scope(p_scanner, &p_layer_structure, false);
            if (keepout_area.has_value())
            {
                result.via_keepouts.push_back(std::move(*keepout_area));
            }
        }
        else if (next_token.is(Keyword::PLACE_KEEPOUT))
        {
            std::optional<Shape::ReadAreaScopeResult> keepout_area =
                Shape::read_area_scope(p_scanner, &p_layer_structure, false);
            if (keepout_area.has_value())
            {
                result.place_keepouts.push_back(std::move(*keepout_area));
            }
        }
        else
        {
            ScopeKeyword::skip_scope(p_scanner);
        }
    }
    return result;
}

std::optional<Package::PinInfo> Package::read_pin_info(IJFlexScanner& p_scanner)
{
    PinInfo result;
    // Read the padstack name.
    p_scanner.yybegin(SpecctraDsnStreamReader::NAME);
    Token next_token = p_scanner.next_token();
    if (!next_token.is_string() && !next_token.is_int())
    {
        warn("Package.read_pin_info: String or Integer expected at '" + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    result.padstack_name = token_text(next_token);

    p_scanner.yybegin(SpecctraDsnStreamReader::NAME); // to handle pin names starting with a digit
    next_token = p_scanner.next_token();
    if (next_token.is(Keyword::OPEN_BRACKET))
    {
        // read the padstack rotation
        next_token = p_scanner.next_token();
        if (next_token.is(Keyword::ROTATE))
        {
            result.rotation = read_rotation(p_scanner);
        }
        else
        {
            ScopeKeyword::skip_scope(p_scanner);
        }
        p_scanner.yybegin(SpecctraDsnStreamReader::NAME);
        next_token = p_scanner.next_token();
    }
    // Read the pin name.
    if (!next_token.is_string() && !next_token.is_int())
    {
        warn("Package.read_pin_info: String or Integer expected at '" + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    result.pin_name = token_text(next_token);

    for (int i = 0; i < 2; ++i)
    {
        next_token = p_scanner.next_token();
        if (!next_token.is_number())
        {
            warn("Package.read_pin_info: number expected at '" + p_scanner.get_scope_identifier() + "'");
            return std::nullopt;
        }
        result.rel_coor[i] = next_token.number();
    }
    // Handle scopes at the end of the pin scope.
    for (;;)
    {
        const Token prev_token = next_token;
        next_token = p_scanner.next_token();
        if (next_token.is_eof())
        {
            warn("Package.read_pin_info: unexpected end of file at '" + p_scanner.get_scope_identifier() + "'");
            return std::nullopt;
        }
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            break; // end of scope
        }
        if (prev_token.is(Keyword::OPEN_BRACKET))
        {
            if (next_token.is(Keyword::ROTATE))
            {
                result.rotation = read_rotation(p_scanner);
            }
            else
            {
                ScopeKeyword::skip_scope(p_scanner);
            }
        }
    }
    return result;
}

double Package::read_rotation(IJFlexScanner& p_scanner)
{
    double result = 0;
    const std::string next_string = p_scanner.next_string();
    try
    {
        result = std::stod(next_string); // Java Double.parseDouble
    }
    catch (const std::exception&)
    {
        warn("Package.read_rotation: number expected at '" + p_scanner.get_scope_identifier() + "'");
    }
    // overread the closing bracket
    const Token next_token = p_scanner.next_token();
    if (!next_token.is(Keyword::CLOSED_BRACKET))
    {
        warn("Package.read_rotation: closing bracket expected at '" + p_scanner.get_scope_identifier() + "'");
    }
    return result;
}

bool Package::read_placement_side(IJFlexScanner& p_scanner)
{
    Token next_token = p_scanner.next_token();
    const bool result = !next_token.is(Keyword::BACK);
    next_token = p_scanner.next_token();
    if (!next_token.is(Keyword::CLOSED_BRACKET))
    {
        warn("Package.read_placement_side: closing bracket expected at '" + p_scanner.get_scope_identifier() + "'");
    }
    return result;
}


// ---- write part (T204c) -------------------------------------------------------------------------------------

void Package::write_scope(WriteScopeParameter& p_par, const board::Package& p_board_package)
{
    board::RoutingBoard& board = p_par.routing_board();
    p_par.file.start_scope();
    p_par.file << "image ";
    p_par.identifier_type.write(p_board_package.get_name(), p_par.file.stream());
    // write the placement side of the package
    p_par.file.new_line();
    p_par.file << "(side ";
    p_par.file << (p_board_package.is_front() ? "front)" : "back)");
    // write the pins of the package
    for (int i = 0; i < p_board_package.pin_count(); ++i)
    {
        const board::Package::Pin* curr_pin = p_board_package.get_pin(i);
        p_par.file.new_line();
        p_par.file << "(pin ";
        const board::Padstack* curr_padstack = board.library().padstacks().get(curr_pin->padstack_id);
        p_par.identifier_type.write(curr_padstack->get_name(), p_par.file.stream());
        p_par.file << " ";
        p_par.identifier_type.write(curr_pin->name, p_par.file.stream());
        const std::vector<double> rel_coor = p_par.coordinate_transform.board_to_dsn(curr_pin->relative_location);
        for (const double coor : rel_coor)
        {
            p_par.file << " ";
            p_par.file << datastructures::java_double_to_string(coor);
        }
        const int rotation = static_cast<int>(datastructures::java_math_round(curr_pin->rotation_in_degree));
        if (rotation != 0)
        {
            p_par.file << "(rotate ";
            p_par.file << std::to_string(rotation);
            p_par.file << ")";
        }
        p_par.file << ")";
    }
    // write the keepouts belonging to  the package.
    for (const board::Package::Keepout& keepout : p_board_package.keepouts())
    {
        write_package_keepout(keepout, p_par, false);
    }
    for (const board::Package::Keepout& keepout : p_board_package.via_keepouts())
    {
        write_package_keepout(keepout, p_par, true);
    }
    // write the package outline.
    for (const auto& outline : p_board_package.outline())
    {
        p_par.file.start_scope();
        p_par.file << "outline";
        std::unique_ptr<Shape> curr_outline = p_par.coordinate_transform.board_to_dsn_rel(*outline, Layer::signal());
        curr_outline->write_scope(p_par.file, p_par.identifier_type);
        p_par.file.end_scope();
    }
    p_par.file.end_scope();
}

void Package::write_package_keepout(
    const board::Package::Keepout& p_keepout, WriteScopeParameter& p_par, bool p_is_via_keepout)
{
    std::shared_ptr<Layer> keepout_layer;
    if (p_keepout.layer >= 0)
    {
        const auto& board_layer = p_par.board->get_layer_structure().get_layer(p_keepout.layer);
        keepout_layer = std::make_shared<Layer>(board_layer->name, p_keepout.layer, board_layer->is_signal);
    }
    else
    {
        keepout_layer = Layer::signal();
    }
    const AreaBoundary area = split_area(*p_keepout.area);
    p_par.file.start_scope();
    p_par.file << (p_is_via_keepout ? "via_keepout" : "keepout");
    if (std::unique_ptr<Shape> dsn_shape = p_par.coordinate_transform.board_to_dsn(*area.boundary, keepout_layer))
    {
        dsn_shape->write_scope(p_par.file, p_par.identifier_type);
    }
    for (const geometry::planar::Shape* hole : area.holes)
    {
        std::unique_ptr<Shape> dsn_hole = p_par.coordinate_transform.board_to_dsn(*hole, keepout_layer);
        dsn_hole->write_hole_scope(p_par.file, p_par.identifier_type);
    }
    p_par.file.end_scope();
}

void Package::write_placement_scope(WriteScopeParameter& p_par, const board::Package& p_board_package)
{
    board::RoutingBoard& board = p_par.routing_board();
    const std::vector<board::Item*> board_items = board.get_items();
    bool component_found = false;
    const board::Components& components = *board.components();
    for (int i = 1; i <= components.component_count(); ++i)
    {
        const board::Component* curr_component = components.get(i);
        if (curr_component->get_package() == &p_board_package)
        {
            // check, if not all items of the component are deleted
            bool undeleted_item_found = false;
            for (const board::Item* curr_item : board_items)
            {
                if (curr_item->get_component_no() == curr_component->get_id())
                {
                    undeleted_item_found = true;
                    break;
                }
            }
            if (undeleted_item_found || !curr_component->is_placed())
            {
                if (!component_found)
                {
                    // write the scope header
                    p_par.file.start_scope();
                    p_par.file << "component ";
                    p_par.identifier_type.write(p_board_package.get_name(), p_par.file.stream());
                    component_found = true;
                }
                Component::write_scope(p_par, *curr_component);
            }
        }
    }
    if (component_found)
    {
        p_par.file.end_scope();
    }
}

} // namespace freerouting::designforms::specctra::parser
