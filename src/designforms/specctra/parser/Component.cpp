#include "designforms/specctra/parser/Component.h"
#include "rules/ClearanceMatrix.h"
#include "rules/BoardRules.h"
#include "designforms/specctra/parser/WriteScopeParameter.h"
#include "designforms/specctra/parser/CoordinateTransform.h"
#include "datastructures/JavaFormat.h"
#include "board/RoutingBoard.h"
#include "board/Pin.h"
#include "board/Package.h"
#include "board/ObstacleArea.h"
#include "board/Component.h"

#include "designforms/specctra/parser/DsnFile.h"
#include "designforms/specctra/parser/IJFlexScanner.h"
#include "designforms/specctra/parser/Keyword.h"
#include "designforms/specctra/parser/ReadScopeParameter.h"
#include "designforms/specctra/parser/SpecctraDsnStreamReader.h"
#include "logger/FRLogger.h"

namespace freerouting::designforms::specctra::parser {

namespace {

void warn(const std::string& p_message) { logger::FRLogger::instance().warn(p_message); }

bool equals_ignore_case(const std::string& p_a, const std::string& p_b)
{
    if (p_a.size() != p_b.size())
    {
        return false;
    }
    for (size_t i = 0; i < p_a.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(p_a[i])) != std::tolower(static_cast<unsigned char>(p_b[i])))
        {
            return false;
        }
    }
    return true;
}

} // namespace

bool Component::read_scope(ReadScopeParameter& p_par) const
{
    std::optional<ComponentPlacement> component_placement = read_component_scope(p_par.scanner);
    if (!component_placement.has_value())
    {
        return false;
    }
    p_par.placement_list.push_back(std::move(*component_placement));
    return true;
}

std::optional<ComponentPlacement> Component::read_component_scope(IJFlexScanner& p_scanner)
{
    Token next_token = p_scanner.next_token();
    if (!next_token.is_string())
    {
        warn("Component.read_scope: component name expected at '" + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    ComponentPlacement component_placement(next_token.string_value);
    Token prev_token = next_token;
    next_token = p_scanner.next_token();
    while (!next_token.is(Keyword::CLOSED_BRACKET) && !next_token.is_eof())
    {
        if (prev_token.is(Keyword::OPEN_BRACKET) && next_token.is(Keyword::PLACE))
        {
            std::optional<ComponentPlacement::ComponentLocation> next_location = read_place_scope(p_scanner);
            if (!next_location.has_value())
            {
                return std::nullopt;
            }
            component_placement.locations.push_back(std::move(*next_location));
        }
        prev_token = next_token;
        next_token = p_scanner.next_token();
    }
    return component_placement;
}

std::optional<ComponentPlacement::ComponentLocation> Component::read_place_scope(IJFlexScanner& p_scanner)
{
    ComponentPlacement::ComponentLocation result;
    result.name = p_scanner.next_string(true);
    std::array<double, 2> location{};
    Token next_token;
    for (int i = 0; i < 2; ++i)
    {
        next_token = p_scanner.next_token();
        if (next_token.is_number())
        {
            location[i] = next_token.number();
        }
        else if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            // component is not yet placed
            return result;
        }
        else
        {
            warn("Component.read_place_scope: Double was expected as the second and third "
                 "parameter of the component/place command at '"
                + p_scanner.get_scope_identifier() + "'");
            return std::nullopt;
        }
    }
    result.coor = location;
    next_token = p_scanner.next_token();
    if (next_token.is(Keyword::BACK))
    {
        result.is_front = false;
    }
    else if (!next_token.is(Keyword::FRONT))
    {
        warn("Component.read_place_scope: Keyword.FRONT expected at '" + p_scanner.get_scope_identifier() + "'");
    }
    next_token = p_scanner.next_token();
    if (!next_token.is_number())
    {
        warn("Component.read_place_scope: number expected at '" + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    result.rotation = next_token.number();
    next_token = p_scanner.next_token();
    while (next_token.is(Keyword::OPEN_BRACKET))
    {
        next_token = p_scanner.next_token();
        if (next_token.is(Keyword::LOCK_TYPE))
        {
            result.position_fixed = read_lock_type(p_scanner);
        }
        else if (next_token.is(Keyword::PIN) || next_token.is(Keyword::KEEPOUT) || next_token.is(Keyword::VIA_KEEPOUT)
            || next_token.is(Keyword::PLACE_KEEPOUT))
        {
            std::optional<ComponentPlacement::ItemClearanceInfo> info = read_item_clearance_info(p_scanner);
            if (!info.has_value())
            {
                return std::nullopt;
            }
            auto& target = next_token.is(Keyword::PIN) ? result.pin_infos
                : next_token.is(Keyword::KEEPOUT)      ? result.keepout_infos
                : next_token.is(Keyword::VIA_KEEPOUT)  ? result.via_keepout_infos
                                                       : result.place_keepout_infos;
            target[info->name] = *info; // Java Map.put: the last one wins
        }
        else if (next_token.is(Keyword::PN) || (next_token.is_string() && equals_ignore_case(next_token.string_value, "PN")))
        {
            result.part_number = DsnFile::read_string_scope(p_scanner).value_or("");
        }
        else
        {
            skip_scope(p_scanner);
        }
        next_token = p_scanner.next_token();
    }
    if (!next_token.is(Keyword::CLOSED_BRACKET))
    {
        warn("Component.read_place_scope: ) expected at '" + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    return result;
}

std::optional<ComponentPlacement::ItemClearanceInfo> Component::read_item_clearance_info(IJFlexScanner& p_scanner)
{
    p_scanner.yybegin(SpecctraDsnStreamReader::NAME);
    Token next_token = p_scanner.next_token();
    if (!next_token.is_string())
    {
        warn("Component.read_item_clearance_info: String expected at '" + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    const std::string name = next_token.string_value;
    std::optional<std::string> cl_class_name;
    next_token = p_scanner.next_token();
    while (next_token.is(Keyword::OPEN_BRACKET))
    {
        next_token = p_scanner.next_token();
        if (next_token.is(Keyword::CLEARANCE_CLASS)
            || (next_token.is_string()
                && (equals_ignore_case(next_token.string_value, "clearance_class")
                    || equals_ignore_case(next_token.string_value, "clearanceClass"))))
        {
            cl_class_name = DsnFile::read_string_scope(p_scanner);
        }
        else
        {
            skip_scope(p_scanner);
        }
        next_token = p_scanner.next_token();
    }
    if (!next_token.is(Keyword::CLOSED_BRACKET))
    {
        warn("Component.read_item_clearance_info: ) expected at '" + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    if (!cl_class_name.has_value())
    {
        warn("Component.read_item_clearance_info: clearance class name not found at '"
            + p_scanner.get_scope_identifier() + "'");
        return std::nullopt;
    }
    return ComponentPlacement::ItemClearanceInfo{name, *cl_class_name};
}

bool Component::read_lock_type(IJFlexScanner& p_scanner)
{
    bool result = false;
    for (;;)
    {
        const Token next_token = p_scanner.next_token();
        if (next_token.is(Keyword::CLOSED_BRACKET) || next_token.is_eof()) // Java loops forever at EOF
        {
            break;
        }
        if (next_token.is(Keyword::POSITION))
        {
            result = true;
        }
    }
    return result;
}


// ---- write part (T204c) -------------------------------------------------------------------------------------

void Component::write_scope(WriteScopeParameter& p_par, const board::Component& p_component)
{
    p_par.file.start_scope();
    p_par.file << "place ";
    p_par.file.new_line();
    p_par.identifier_type.write(p_component.get_name(), p_par.file.stream());
    if (p_component.is_placed())
    {
        const std::vector<double> coor = p_par.coordinate_transform.board_to_dsn(p_component.get_location().to_float());
        for (const double value : coor)
        {
            p_par.file << " ";
            p_par.file << datastructures::java_double_to_string(value);
        }
        p_par.file << (p_component.is_placed_on_front() ? " front " : " back ");
        const int rotation = static_cast<int>(datastructures::java_math_round(p_component.get_rotation()));
        p_par.file << std::to_string(rotation);
    }
    if (p_component.is_position_fixed())
    {
        p_par.file.new_line();
        p_par.file << " (lock_type position)";
    }
    const int pin_count = p_component.get_package()->pin_count();
    for (int i = 0; i < pin_count; ++i)
    {
        write_pin_info(p_par, p_component, i);
    }
    write_keepout_infos(p_par, p_component);
    p_par.file.end_scope();
}

void Component::write_pin_info(WriteScopeParameter& p_par, const board::Component& p_component, int p_pin_index)
{
    if (!p_component.is_placed())
    {
        return;
    }
    const board::Package::Pin* package_pin = p_component.get_package()->get_pin(p_pin_index);
    if (package_pin == nullptr)
    {
        logger::FRLogger::instance().warn(
            "Component.write_pin_info: package pin not found at '" + p_component.get_name() + "'");
        return;
    }
    const board::Pin* component_pin = p_par.routing_board().get_pin(p_component.get_id(), p_pin_index);
    if (component_pin == nullptr)
    {
        logger::FRLogger::instance().warn(
            "Component.write_pin_info: component pin not found at '" + p_component.get_name() + "'");
        return;
    }
    const std::string cl_class_name =
        p_par.board->get_rules().get_clearance_matrix().get_name(component_pin->get_clearance_class());
    p_par.file.new_line();
    p_par.file << "(pin ";
    p_par.identifier_type.write(package_pin->name, p_par.file.stream());
    p_par.file << " (clearance_class ";
    p_par.identifier_type.write(cl_class_name, p_par.file.stream());
    p_par.file << "))";
}

void Component::write_keepout_infos(WriteScopeParameter& p_par, const board::Component& p_component)
{
    if (!p_component.is_placed())
    {
        return;
    }
    for (int j = 0; j < 3; ++j)
    {
        const std::vector<board::Package::Keepout>* curr_keepout_arr = nullptr;
        std::string keepout_type;
        if (j == 0)
        {
            curr_keepout_arr = &p_component.get_package()->keepouts();
            keepout_type = "(keepout ";
        }
        else if (j == 1)
        {
            curr_keepout_arr = &p_component.get_package()->via_keepouts();
            keepout_type = "(via_keepout ";
        }
        else
        {
            curr_keepout_arr = &p_component.get_package()->place_keepouts();
            keepout_type = "(place_keepout ";
        }
        for (const board::Package::Keepout& curr_keepout : *curr_keepout_arr)
        {
            const board::ObstacleArea* curr_obstacle_area =
                get_keepout(p_par.routing_board(), p_component.get_id(), curr_keepout.name);
            if (curr_obstacle_area == nullptr || curr_obstacle_area->get_clearance_class() == 0)
            {
                continue;
            }
            const std::string cl_class_name =
                p_par.board->get_rules().get_clearance_matrix().get_name(curr_obstacle_area->get_clearance_class());
            p_par.file.new_line();
            p_par.file << keepout_type;
            p_par.identifier_type.write(curr_keepout.name, p_par.file.stream());
            p_par.file << " (clearance_class ";
            p_par.identifier_type.write(cl_class_name, p_par.file.stream());
            p_par.file << "))";
        }
    }
}

const board::ObstacleArea* Component::get_keepout(
    const board::RoutingBoard& p_board, int p_component_id, const std::string& p_name)
{
    for (board::Item* curr_item : p_board.get_items())
    {
        if (curr_item->get_component_no() == p_component_id)
        {
            if (const auto* curr_area = dynamic_cast<const board::ObstacleArea*>(curr_item))
            {
                if (curr_area->get_name() == p_name)
                {
                    return curr_area;
                }
            }
        }
    }
    return nullptr;
}

} // namespace freerouting::designforms::specctra::parser
