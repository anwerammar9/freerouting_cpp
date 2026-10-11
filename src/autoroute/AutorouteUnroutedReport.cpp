// Port of Java app.freerouting.autoroute.pipeline.AutorouteUnroutedReport.
// Java uses DesignRulesChecker.getAllAirlines() to enumerate unrouted connections.
// C++ computes the same set directly from the board to avoid the DRC→interactive→board
// CMake RESCAN cycle: for each net, for each connectable item, we emit one airline
// (item → first unconnected partner) and deduplicate by (min_id, max_id) pair.

#include "autoroute/AutorouteUnroutedReport.h"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "board/Component.h"
#include "board/Item.h"
#include "board/ItemSet.h"
#include "board/Package.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "rules/Net.h"

namespace freerouting::autoroute {

namespace {

// Describes a board item in "ComponentName-PinName" form (or falls back to to_string()).
// Uses public Item::get_component_no() + board->components()->get() to avoid
// the private Pin::get_component() accessor.
std::string describe_item(board::Item* item, board::RoutingBoard* board)
{
    if (item == nullptr) return "(unknown)";

    auto* pin = dynamic_cast<board::Pin*>(item);
    if (pin != nullptr && board != nullptr)
    {
        try
        {
            int comp_no = pin->get_component_no();
            board::Components* comps = board->components();
            if (comps != nullptr && comp_no >= 0)
            {
                board::Component* component = comps->get(comp_no);
                if (component != nullptr)
                {
                    board::Package* pkg = component->get_package();
                    if (pkg != nullptr)
                    {
                        const board::Package::Pin* pkg_pin = pkg->get_pin(pin->get_pin_no());
                        if (pkg_pin != nullptr)
                        {
                            return component->get_name() + "-" + pkg_pin->name;
                        }
                    }
                    return component->get_name() + " (pin #" + std::to_string(pin->get_pin_no()) + ")";
                }
            }
        }
        catch (...)
        {
            // Fall through to generic
        }
    }
    return item->to_string();
}

} // anonymous namespace

std::string AutorouteUnroutedReport::build(board::RoutingBoard* board)
{
    if (board == nullptr)
    {
        return "  (no unrouted connections found)";
    }

    // airline_key = (min_item_id, max_item_id); avoid reporting A→B and B→A
    std::set<std::pair<int, int>> seen_pairs;
    // net_name → list of airline description lines
    std::map<std::string, std::vector<std::string>> by_net;

    for (board::Item* item : board->get_connectable_items())
    {
        if (item == nullptr || item->net_count() == 0) continue;
        // Only start airlines from non-trace/via endpoints (pins, conduction areas)
        if (item->is_trace() || item->is_via()) continue;

        for (int i = 0; i < item->net_count(); ++i)
        {
            int net_no = item->get_net_no(i);
            board::ItemSet unconnected = item->get_unconnected_set(net_no);
            if (unconnected.empty()) continue;

            // Pick the first unconnected partner
            board::Item* partner = *unconnected.begin();
            if (partner == nullptr) continue;

            int id_a = item->get_id();
            int id_b = partner->get_id();
            auto key = std::make_pair(std::min(id_a, id_b), std::max(id_a, id_b));
            if (!seen_pairs.insert(key).second) continue; // already reported

            rules::Net* net = board->get_rules().get_nets().get(net_no);
            std::string net_name = net != nullptr ? net->get_name() : "(unknown net)";
            by_net[net_name].push_back(
                "    - " + describe_item(item, board) + "  ->  " + describe_item(partner, board));
        }
    }

    if (by_net.empty())
    {
        return "  (no unrouted connections found)";
    }

    std::string result;
    for (const auto& [net_name, lines] : by_net)
    {
        int count = static_cast<int>(lines.size());
        result += "  Net '" + net_name + "' (" + std::to_string(count) + " unrouted connection"
                  + (count == 1 ? "" : "s") + "):\n";
        for (const std::string& line : lines)
        {
            result += line + "\n";
        }
    }
    // Strip trailing newline (Java: stripTrailing)
    if (!result.empty() && result.back() == '\n')
    {
        result.pop_back();
    }
    return result;
}

} // namespace freerouting::autoroute
