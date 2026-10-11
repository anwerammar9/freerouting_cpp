#include "core/scoring/BoardStatisticsBoundsCalculator.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <unordered_map>
#include <vector>

#include "board/ConductionArea.h"
#include "board/Layer.h"
#include "board/ObstacleArea.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "board/Unit.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Shape.h"
#include "rules/Net.h"
#include "rules/NetClass.h"
#include "rules/ViaInfo.h"
#include "rules/ViaRule.h"

namespace freerouting::core::scoring {

namespace {

struct Terminal
{
    double x;
    double y;
    std::set<int> signal_layers;
};

struct MstResult
{
    double length;
    int bend_count;
};

struct ViaSpan
{
    int first_layer;
    int last_layer;
};

// Union-find for layer groups (port of Java LayerGroups).
class LayerGroups
{
public:
    void add_layers(const std::set<int>& layers)
    {
        int first_layer = -1;
        for (int layer : layers)
        {
            parent_.emplace(layer, layer);
            if (first_layer < 0)
                first_layer = layer;
            else
                do_union(first_layer, layer);
        }
    }

    int count() const { return static_cast<int>(roots().size()); }

    std::set<int> roots() const
    {
        std::set<int> result;
        for (auto& kv : parent_)
            result.insert(find(kv.first));
        return result;
    }

    std::set<int> groups_covered_by(const ViaSpan& span) const
    {
        std::set<int> result;
        for (auto& kv : parent_)
        {
            if (kv.first >= span.first_layer && kv.first <= span.last_layer)
                result.insert(find(kv.first));
        }
        return result;
    }

private:
    mutable std::unordered_map<int, int> parent_;

    int find(int layer) const
    {
        int p = parent_.at(layer);
        if (p != layer)
        {
            p = find(p);
            parent_[layer] = p;
        }
        return p;
    }

    void do_union(int a, int b)
    {
        int ra = find(a), rb = find(b);
        if (ra != rb)
            parent_[rb] = ra;
    }
};

void add_signal_layer(const board::RoutingBoard& board, int layer, std::set<int>& signal_layers)
{
    if (layer >= 0 && layer < board.get_layer_count()
        && board.get_layer_structure().get_layer(layer)->is_signal)
    {
        signal_layers.insert(layer);
    }
}

Terminal to_terminal(const board::RoutingBoard& board, board::Item* item)
{
    Terminal t;
    t.x = 0;
    t.y = 0;

    if (auto* pin = dynamic_cast<board::Pin*>(item))
    {
        auto center = pin->get_center().to_float();
        t.x = center.x;
        t.y = center.y;
        for (int layer = pin->first_layer(); layer <= pin->last_layer(); ++layer)
        {
            if (pin->get_shape(layer - pin->first_layer()) != nullptr)
                add_signal_layer(board, layer, t.signal_layers);
        }
    }
    else if (auto* area = dynamic_cast<board::ConductionArea*>(item))
    {
        auto center = area->get_area()->bounding_box().centre_of_gravity();
        t.x = center.x;
        t.y = center.y;
        add_signal_layer(board, area->get_layer(), t.signal_layers);
    }
    else
    {
        // not a terminal item
        t.signal_layers.clear();
    }

    return t;
}

std::vector<Terminal> get_terminals(const board::RoutingBoard& board, int net_no)
{
    std::vector<Terminal> result;
    for (auto* item : board.get_connectable_items(net_no))
    {
        if (item == nullptr)
            continue;
        // Only pins and conduction areas are terminal items (not traces/vias).
        if (!item->is_pin() && dynamic_cast<board::ConductionArea*>(item) == nullptr)
            continue;
        Terminal t = to_terminal(board, item);
        if (!t.signal_layers.empty())
            result.push_back(std::move(t));
    }
    return result;
}

double manhattan_distance(const Terminal& a, const Terminal& b)
{
    return std::abs(a.x - b.x) + std::abs(a.y - b.y);
}

MstResult calculate_mst(const std::vector<Terminal>& terminals)
{
    int n = static_cast<int>(terminals.size());
    std::vector<bool> used(n, false);
    std::vector<double> distances(n, std::numeric_limits<double>::infinity());
    std::vector<int> parents(n, -1);
    distances[0] = 0.0;

    double length = 0.0;
    int bend_count = 0;

    for (int edge = 0; edge < n; ++edge)
    {
        int current = -1;
        for (int i = 0; i < n; ++i)
        {
            if (!used[i] && (current < 0 || distances[i] < distances[current]))
                current = i;
        }
        if (current < 0)
            break;

        used[current] = true;
        if (parents[current] >= 0)
        {
            const Terminal& from = terminals[parents[current]];
            const Terminal& to   = terminals[current];
            length += distances[current];
            if (from.x != to.x && from.y != to.y)
                ++bend_count;
        }

        for (int i = 0; i < n; ++i)
        {
            if (!used[i])
            {
                double d = manhattan_distance(terminals[current], terminals[i]);
                if (d < distances[i])
                {
                    distances[i] = d;
                    parents[i]   = current;
                }
            }
        }
    }

    return {length, bend_count};
}

int calculate_minimum_via_count(const rules::Net& net, const std::vector<Terminal>& terminals)
{
    LayerGroups groups;
    for (const auto& t : terminals)
        groups.add_layers(t.signal_layers);

    if (groups.count() <= 1)
        return 0;

    const rules::NetClass* nc = net.get_net_class();
    const rules::ViaRule* via_rule = (nc != nullptr) ? nc->get_via_rule() : nullptr;
    if (via_rule == nullptr)
        return 0;

    std::vector<ViaSpan> spans;
    for (int i = 0; i < via_rule->via_count(); ++i)
    {
        auto via_info = via_rule->get_via(i);
        if (via_info == nullptr || via_info->get_padstack() == nullptr)
            continue;
        int fl = via_info->get_padstack()->get_from_layer();
        int tl = via_info->get_padstack()->get_to_layer();
        spans.push_back({std::min(fl, tl), std::max(fl, tl)});
    }

    std::set<int> remaining = groups.roots();
    int via_count = 0;
    while (!remaining.empty())
    {
        const ViaSpan* best_span = nullptr;
        std::set<int> best_covered;
        for (const auto& span : spans)
        {
            auto covered = groups.groups_covered_by(span);
            std::set<int> intersection;
            for (int g : covered)
            {
                if (remaining.count(g))
                    intersection.insert(g);
            }
            if (intersection.size() > best_covered.size())
            {
                best_span    = &span;
                best_covered = intersection;
            }
        }
        if (best_span == nullptr || best_covered.empty())
            break;
        for (int g : best_covered)
            remaining.erase(g);
        ++via_count;
    }
    return via_count;
}

} // namespace

BoardStatisticsBounds BoardStatisticsBoundsCalculator::calculate(const board::RoutingBoard& board)
{
    BoardStatisticsBounds result;
    double min_trace_length = 0.0;
    int min_via_count = 0;
    int min_bend_count = 0;

    double board_unit_to_mm = 1.0;
    if (auto* comm = board.communication(); comm != nullptr)
    {
        int res = comm->get_resolution();
        board_unit_to_mm =
            board::UnitHelper::scale(1.0, comm->get_unit(), board::Unit::MM)
            / (res > 0 ? static_cast<double>(res) : 1.0);
    }
    else
    {
        // Default: MIL, resolution 1 → 1 mil = 0.0254 mm
        board_unit_to_mm = board::UnitHelper::scale(1.0, board::Unit::MIL, board::Unit::MM);
    }

    const auto& nets = board.get_rules().get_nets();
    for (int net_no = 1; net_no <= nets.max_net_no(); ++net_no)
    {
        rules::Net* net = nets.get(net_no);
        if (net == nullptr)
            continue;

        auto terminals = get_terminals(board, net_no);
        if (terminals.size() < 2)
            continue;

        auto mst = calculate_mst(terminals);
        min_trace_length += mst.length * board_unit_to_mm;
        min_bend_count += mst.bend_count;
        min_via_count += calculate_minimum_via_count(*net, terminals);
    }

    result.min_trace_length_mm = static_cast<float>(min_trace_length);
    result.min_via_count = min_via_count;
    result.min_bend_count = min_bend_count;
    return result;
}

} // namespace freerouting::core::scoring
