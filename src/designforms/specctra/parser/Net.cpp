#include "designforms/specctra/parser/Net.h"

#include "board/Component.h"
#include "board/Package.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "datastructures/IdentifierType.h"
#include "datastructures/IndentFileWriter.h"
#include "designforms/specctra/parser/WriteScopeParameter.h"
#include "logger/FRLogger.h"
#include "rules/Net.h"

namespace freerouting::designforms::specctra::parser {

void Net::write_scope(WriteScopeParameter& p_par, const rules::Net& p_net, const std::vector<board::Pin*>& p_pin_list)
{
    p_par.file.start_scope();
    write_net_id(p_net, p_par.file, p_par.identifier_type);
    // write the pins scope
    p_par.file.start_scope();
    p_par.file << "pins";
    for (const board::Pin* curr_pin : p_pin_list)
    {
        if (curr_pin->contains_net(p_net.get_net_no()))
        {
            write_pin(p_par, *curr_pin);
        }
    }
    p_par.file.end_scope();
    p_par.file.end_scope();
}

void Net::write_net_id(const rules::Net& p_net, datastructures::IndentFileWriter& p_file,
    const datastructures::IdentifierType& p_identifier_type)
{
    p_file << "net ";
    p_identifier_type.write(p_net.get_name(), p_file.stream());
    p_file << " ";
    p_file << std::to_string(p_net.get_subnet_number());
}

void Net::write_pin(WriteScopeParameter& p_par, const board::Pin& p_pin)
{
    const board::Component* curr_component = p_par.routing_board().components()->get(p_pin.get_component_no());
    if (curr_component == nullptr)
    {
        // Java dereferences the null component in this message (a NullPointerException).
        logger::FRLogger::instance().warn("Net.write_scope: component not found");
        return;
    }
    const board::Package::Pin* lib_pin = curr_component->get_package()->get_pin(p_pin.get_pin_no());
    if (lib_pin == nullptr)
    {
        logger::FRLogger::instance().warn(
            "Net.write_scope:  pin number out of range at '" + curr_component->get_name() + "'");
        return;
    }
    p_par.file.new_line();
    p_par.identifier_type.write(curr_component->get_name(), p_par.file.stream());
    p_par.file << "-";
    p_par.identifier_type.write(lib_pin->name, p_par.file.stream());
}

} // namespace freerouting::designforms::specctra::parser
