#include "board/BoardComparator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "board/BoardLibrary.h"
#include "board/Communication.h"
#include "board/Component.h"
#include "board/ComponentOutline.h"
#include "board/ConductionArea.h"
#include "board/Item.h"
#include "board/Layer.h"
#include "board/ObstacleArea.h"
#include "board/Package.h"
#include "board/Padstack.h"
#include "board/Padstacks.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/Trace.h"
#include "board/Unit.h"
#include "board/Via.h"
#include "datastructures/JavaFormat.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/Shape.h"
#include "rules/BoardRules.h"
#include "rules/Net.h"
#include "rules/NetClass.h"

namespace freerouting::board {

namespace {

using datastructures::java_format_fixed;

/** Java "%.4f" / "%.2f" / "%.6f". */
std::string f4(double p_value)
{
    return java_format_fixed(p_value, 4);
}

std::string b(bool p_value)
{
    return p_value ? "true" : "false";
}

/** UTF-8 to the UTF-16 code units Java's String.hashCode runs over. */
std::vector<std::uint16_t> utf16_units(std::string_view p_text)
{
    std::vector<std::uint16_t> units;
    for (std::size_t i = 0; i < p_text.size();)
    {
        const auto c = static_cast<unsigned char>(p_text[i]);
        std::uint32_t code = c;
        int extra = 0;
        if (c >= 0xF0)
        {
            code = c & 0x07;
            extra = 3;
        }
        else if (c >= 0xE0)
        {
            code = c & 0x0F;
            extra = 2;
        }
        else if (c >= 0xC0)
        {
            code = c & 0x1F;
            extra = 1;
        }
        ++i;
        for (int k = 0; k < extra && i < p_text.size(); ++k, ++i)
        {
            code = (code << 6) | (static_cast<unsigned char>(p_text[i]) & 0x3F);
        }
        if (code >= 0x10000)
        {
            code -= 0x10000;
            units.push_back(static_cast<std::uint16_t>(0xD800 + (code >> 10)));
            units.push_back(static_cast<std::uint16_t>(0xDC00 + (code & 0x3FF)));
        }
        else
        {
            units.push_back(static_cast<std::uint16_t>(code));
        }
    }
    return units;
}

std::int32_t java_string_hash(std::string_view p_text)
{
    std::uint32_t h = 0;
    for (std::uint16_t unit : utf16_units(p_text))
    {
        h = 31 * h + unit;
    }
    return static_cast<std::int32_t>(h);
}

/**
 * Java HashMap<String, V> insertion and keySet() iteration: buckets by (h ^ h >>> 16) & (capacity - 1), each
 * bucket in insertion order (resize splits keep it); a put of an existing key replaces the value in place.
 * The capacity starts at 16 and doubles when the size passes 0.75 of it, or when a bucket would treeify on a
 * table smaller than 64. (Iteration of a treeified bucket is taken as insertion order.)
 */
template <class V>
class JavaHashMap
{
public:
    void put(const std::string& p_key, V p_value)
    {
        for (auto& entry : entries_)
        {
            if (entry.key == p_key)
            {
                entry.value = std::move(p_value);
                return;
            }
        }
        const std::int32_t h = java_string_hash(p_key);
        const std::uint32_t spread = static_cast<std::uint32_t>(h) ^ (static_cast<std::uint32_t>(h) >> 16);
        // A bucket that reaches 9 entries asks treeifyBin to resize while the table is below 64.
        int in_bucket = 0;
        for (const auto& entry : entries_)
        {
            if ((entry.hash & (capacity_ - 1)) == (spread & (capacity_ - 1)))
            {
                ++in_bucket;
            }
        }
        entries_.push_back({p_key, std::move(p_value), spread});
        if (in_bucket + 1 >= 9 && capacity_ < 64)
        {
            capacity_ *= 2;
        }
        if (static_cast<double>(entries_.size()) > 0.75 * capacity_)
        {
            capacity_ *= 2;
        }
    }

    const V* get(const std::string& p_key) const
    {
        for (const auto& entry : entries_)
        {
            if (entry.key == p_key)
            {
                return &entry.value;
            }
        }
        return nullptr;
    }

    /** The keys in Java HashMap iteration order. */
    std::vector<std::string> keys() const
    {
        std::vector<std::size_t> order(entries_.size());
        for (std::size_t i = 0; i < order.size(); ++i)
        {
            order[i] = i;
        }
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            return (entries_[a].hash & (capacity_ - 1)) < (entries_[b].hash & (capacity_ - 1));
        });
        std::vector<std::string> result;
        for (std::size_t i : order)
        {
            result.push_back(entries_[i].key);
        }
        return result;
    }

    std::size_t size() const { return entries_.size(); }

private:
    struct Entry
    {
        std::string key;
        V value;
        std::uint32_t hash;
    };
    std::vector<Entry> entries_;
    std::uint32_t capacity_ = 16;
};

/** Java String.CASE_INSENSITIVE_ORDER (ASCII case folding). */
struct CaseInsensitiveLess
{
    bool operator()(const std::string& p_a, const std::string& p_b) const
    {
        const std::vector<std::uint16_t> a = utf16_units(p_a);
        const std::vector<std::uint16_t> c = utf16_units(p_b);
        const std::size_t n = std::min(a.size(), c.size());
        for (std::size_t i = 0; i < n; ++i)
        {
            std::uint16_t x = a[i];
            std::uint16_t y = c[i];
            if (x != y)
            {
                const auto upper = [](std::uint16_t u) { return (u >= 'a' && u <= 'z') ? static_cast<std::uint16_t>(u - 32) : u; };
                const auto lower = [](std::uint16_t u) { return (u >= 'A' && u <= 'Z') ? static_cast<std::uint16_t>(u + 32) : u; };
                x = upper(x);
                y = upper(y);
                if (x != y)
                {
                    x = lower(x);
                    y = lower(y);
                    if (x != y)
                    {
                        return x < y;
                    }
                }
            }
        }
        return a.size() < c.size();
    }
};

/** TreeMap / TreeSet with CASE_INSENSITIVE_ORDER: the first key spelling stays, put replaces the value. */
using CaseInsensitiveSet = std::set<std::string, CaseInsensitiveLess>;

template <class V>
using CaseInsensitiveMap = std::map<std::string, V, CaseInsensitiveLess>;

bool equals_ignore_case(const std::string& p_a, const std::string& p_b)
{
    return !CaseInsensitiveLess{}(p_a, p_b) && !CaseInsensitiveLess{}(p_b, p_a);
}

double get_mm_factor(const RoutingBoard& p_board)
{
    const Communication* communication = p_board.communication();
    const Unit unit = communication != nullptr ? communication->get_unit() : Unit::MIL;
    const int resolution = communication != nullptr ? communication->get_resolution() : 1;
    return UnitHelper::scale(1.0, unit, Unit::MM) / (resolution > 0 ? resolution : 1);
}

CaseInsensitiveMap<const rules::NetClass*> build_net_class_map(const RoutingBoard& p_board)
{
    CaseInsensitiveMap<const rules::NetClass*> map;
    const rules::NetClasses& classes = p_board.get_rules().get_net_classes();
    for (int i = 0; i < classes.count(); ++i)
    {
        const rules::NetClass* net_class = classes.get(i);
        if (net_class != nullptr)
        {
            map[net_class->get_name()] = net_class;
        }
    }
    return map;
}

CaseInsensitiveMap<const rules::Net*> build_net_map(const RoutingBoard& p_board)
{
    CaseInsensitiveMap<const rules::Net*> map;
    const rules::Nets& nets = p_board.get_rules().get_nets();
    for (int i = 1; i <= nets.max_net_no(); ++i)
    {
        const rules::Net* net = nets.get(i);
        if (net != nullptr)
        {
            map[net->get_name()] = net;
        }
    }
    return map;
}

CaseInsensitiveSet collect_padstack_names(const RoutingBoard& p_board)
{
    CaseInsensitiveSet names;
    const Padstacks& padstacks = p_board.library().padstacks();
    for (int i = 1; i <= padstacks.count(); ++i)
    {
        if (const Padstack* padstack = padstacks.get(i))
        {
            names.insert(padstack->get_name());
        }
    }
    return names;
}

CaseInsensitiveSet collect_package_keys(const RoutingBoard& p_board)
{
    CaseInsensitiveSet keys;
    const Packages& packages = p_board.library().packages();
    for (int i = 1; i <= packages.count(); ++i)
    {
        if (const Package* package = packages.get(i))
        {
            keys.insert(package->get_name() + (package->is_front() ? ":front" : ":back"));
        }
    }
    return keys;
}

bool report_missing_keys(const std::string& p_item_label, const CaseInsensitiveSet& p_keys1,
                         const CaseInsensitiveSet& p_keys2, std::string& p_report)
{
    bool matched = true;
    for (const std::string& key : p_keys1)
    {
        if (!p_keys2.contains(key))
        {
            matched = false;
            p_report += "[-] " + p_item_label + " '" + key + "' is present in Board 1 but missing in Board 2\n";
        }
    }
    for (const std::string& key : p_keys2)
    {
        if (!p_keys1.contains(key))
        {
            matched = false;
            p_report += "[-] " + p_item_label + " '" + key + "' is present in Board 2 but missing in Board 1\n";
        }
    }
    return matched;
}

template <class V>
CaseInsensitiveSet key_set(const CaseInsensitiveMap<V>& p_map)
{
    CaseInsensitiveSet keys;
    for (const auto& entry : p_map)
    {
        keys.insert(entry.first);
    }
    return keys;
}

/** Java Polyline.corners()[i].toFloat(): the exact corner (a RationalPoint when not integral). */
geometry::planar::FloatPoint corner_float(const geometry::planar::Polyline& p_polyline, int p_index)
{
    return p_polyline.corner_exact(p_index)->to_float();
}

bool polylines_match(const geometry::planar::Polyline& p_poly1, double p_scale1, const geometry::planar::Polyline& p_poly2,
                     double p_scale2, double p_epsilon_mm)
{
    if (p_poly1.corner_count() != p_poly2.corner_count())
    {
        return false;
    }
    const int count = p_poly1.corner_count();
    bool forward_match = true;
    bool reverse_match = true;
    for (int i = 0; i < count; ++i)
    {
        const auto pt1 = corner_float(p_poly1, i);
        // Check forward
        const auto pt2f = corner_float(p_poly2, i);
        if (std::abs(pt1.x * p_scale1 - pt2f.x * p_scale2) > p_epsilon_mm
            || std::abs(pt1.y * p_scale1 - pt2f.y * p_scale2) > p_epsilon_mm)
        {
            forward_match = false;
        }
        // Check reverse
        const auto pt2r = corner_float(p_poly2, count - 1 - i);
        if (std::abs(pt1.x * p_scale1 - pt2r.x * p_scale2) > p_epsilon_mm
            || std::abs(pt1.y * p_scale1 - pt2r.y * p_scale2) > p_epsilon_mm)
        {
            reverse_match = false;
        }
    }
    return forward_match || reverse_match;
}

/** The name of the first net of p_item (Java board.rules.nets.get(item.getNetNumber(0)).name), else "". */
std::string first_net_name(const RoutingBoard& p_board, const Item& p_item)
{
    if (p_item.net_count() > 0)
    {
        if (const rules::Net* net = p_board.get_rules().get_nets().get(p_item.get_net_no(0)))
        {
            return net->get_name();
        }
    }
    return "";
}

/** Java Net.getPins().size(): the pins of the board's item list that contain the net. */
int net_pin_count(const RoutingBoard& p_board, int p_net_no)
{
    int count = 0;
    for (const Pin* pin : p_board.get_pins())
    {
        const auto& nets = pin->get_net_nos();
        if (std::find(nets.begin(), nets.end(), p_net_no) != nets.end())
        {
            ++count;
        }
    }
    return count;
}

/** The first and last layer with a padstack shape, and the diameter on the first (Java's via loop). */
struct ViaLayers
{
    int first_layer;
    int last_layer;
    double diameter;
};

ViaLayers via_layers(const RoutingBoard& p_board, const Via& p_via, double p_scale)
{
    const Padstack* pad = p_via.get_padstack();
    int first_layer = 0;
    while (first_layer < p_board.get_layer_count() && pad->get_shape(first_layer) == nullptr)
    {
        ++first_layer;
    }
    int last_layer = p_board.get_layer_count() - 1;
    while (last_layer >= 0 && pad->get_shape(last_layer) == nullptr)
    {
        --last_layer;
    }
    double diameter = 0.0;
    if (const geometry::planar::Shape* shape = pad->get_shape(first_layer))
    {
        diameter = shape->bounding_box().width() * p_scale;
    }
    return {first_layer, last_layer, diameter};
}

/** Java: ConductionArea first, then an ObstacleArea that is neither a Pin nor a ComponentOutline. */
void count_areas(const RoutingBoard& p_board, int& o_conduction_count, int& o_obstacle_count)
{
    for (Item* item : p_board.get_items())
    {
        if (dynamic_cast<ConductionArea*>(item) != nullptr)
        {
            ++o_conduction_count;
        }
        else if (dynamic_cast<ObstacleArea*>(item) != nullptr && dynamic_cast<Pin*>(item) == nullptr
                 && dynamic_cast<ComponentOutline*>(item) == nullptr)
        {
            ++o_obstacle_count;
        }
    }
}

} // namespace

BoardComparator::ComparisonResult BoardComparator::compare(const RoutingBoard& p_board1, const RoutingBoard& p_board2,
                                                           double p_epsilon_mm)
{
    std::string report;
    bool equal = true;

    report += "=== Freerouting Board Parity Report ===\n";
    report += "Comparing Board 1 (from DSN/JSON) and Board 2 (from JSON/DSN) with epsilon = "
        + java_format_fixed(p_epsilon_mm, 6) + " mm\n\n";

    // 1. Check units and scaling factors
    const double scale1 = get_mm_factor(p_board1);
    const double scale2 = get_mm_factor(p_board2);

    // 2. Bounding Box
    const geometry::planar::IntBox box1 = p_board1.get_bounding_box();
    const geometry::planar::IntBox box2 = p_board2.get_bounding_box();
    const double box1_ll_x = box1.ll.x * scale1;
    const double box1_ll_y = box1.ll.y * scale1;
    const double box1_ur_x = box1.ur.x * scale1;
    const double box1_ur_y = box1.ur.y * scale1;
    const double box2_ll_x = box2.ll.x * scale2;
    const double box2_ll_y = box2.ll.y * scale2;
    const double box2_ur_x = box2.ur.x * scale2;
    const double box2_ur_y = box2.ur.y * scale2;

    if (std::abs(box1_ll_x - box2_ll_x) > p_epsilon_mm || std::abs(box1_ll_y - box2_ll_y) > p_epsilon_mm
        || std::abs(box1_ur_x - box2_ur_x) > p_epsilon_mm || std::abs(box1_ur_y - box2_ur_y) > p_epsilon_mm)
    {
        equal = false;
        report += "[-] Bounding Box mismatch:\n    Board 1: LL(" + f4(box1_ll_x) + ", " + f4(box1_ll_y) + ") UR("
            + f4(box1_ur_x) + ", " + f4(box1_ur_y) + ") mm\n    Board 2: LL(" + f4(box2_ll_x) + ", " + f4(box2_ll_y)
            + ") UR(" + f4(box2_ur_x) + ", " + f4(box2_ur_y) + ") mm\n\n";
    }
    else
    {
        report += "[+] Bounding Boxes match.\n";
    }

    // 3. Layers
    const int layers_count1 = p_board1.get_layer_count();
    const int layers_count2 = p_board2.get_layer_count();
    if (layers_count1 != layers_count2)
    {
        equal = false;
        report += "[-] Layer count mismatch: Board 1 = " + std::to_string(layers_count1)
            + ", Board 2 = " + std::to_string(layers_count2) + "\n";
    }
    else
    {
        report += "[+] Layer counts match: " + std::to_string(layers_count1) + "\n";
        for (int i = 0; i < layers_count1; ++i)
        {
            const Layer& layer1 = *p_board1.get_layer_structure().get_layer(i);
            const Layer& layer2 = *p_board2.get_layer_structure().get_layer(i);
            if (!equals_ignore_case(layer1.name, layer2.name))
            {
                equal = false;
                report += "[-] Layer " + std::to_string(i) + " name mismatch: Board 1 = '" + layer1.name
                    + "', Board 2 = '" + layer2.name + "'\n";
            }
            if (layer1.is_signal != layer2.is_signal)
            {
                equal = false;
                report += "[-] Layer " + std::to_string(i) + " type mismatch: Board 1 = "
                    + (layer1.is_signal ? "signal" : "plane/other") + ", Board 2 = "
                    + (layer2.is_signal ? "signal" : "plane/other") + "\n";
            }
        }
    }

    // 4. Components
    const Components* components1 = p_board1.components();
    const Components* components2 = p_board2.components();
    const int comp_count1 = components1 != nullptr ? components1->component_count() : 0;
    const int comp_count2 = components2 != nullptr ? components2->component_count() : 0;
    if (comp_count1 != comp_count2)
    {
        equal = false;
        report += "[-] Component count mismatch: Board 1 = " + std::to_string(comp_count1)
            + ", Board 2 = " + std::to_string(comp_count2) + "\n";
    }
    else
    {
        report += "[+] Component counts match: " + std::to_string(comp_count1) + "\n";
    }

    JavaHashMap<const Component*> comp_map1;
    JavaHashMap<const Component*> comp_map2;
    for (int i = 1; i <= comp_count1; ++i)
    {
        const Component* c = components1->get(i);
        comp_map1.put(c->get_name(), c);
    }
    for (int i = 1; i <= comp_count2; ++i)
    {
        const Component* c = components2->get(i);
        comp_map2.put(c->get_name(), c);
    }

    for (const std::string& comp_name : comp_map1.keys())
    {
        const Component* c1 = *comp_map1.get(comp_name);
        const Component* const* c2_entry = comp_map2.get(comp_name);
        if (c2_entry == nullptr)
        {
            equal = false;
            report += "[-] Component '" + comp_name + "' is present in Board 1 but missing in Board 2\n";
            continue;
        }
        const Component* c2 = *c2_entry;
        // Compare details
        if (!c1->is_placed() || !c2->is_placed())
        {
            // Java p1 != p2 on two nulls is false; one null and one point is a mismatch.
            if (c1->is_placed() != c2->is_placed())
            {
                equal = false;
                report += "[-] Component '" + comp_name + "' placement mismatch (one is placed, one is not)\n";
            }
        }
        else
        {
            const auto p1 = c1->get_location().to_float();
            const auto p2 = c2->get_location().to_float();
            const double x1 = p1.x * scale1;
            const double y1 = p1.y * scale1;
            const double x2 = p2.x * scale2;
            const double y2 = p2.y * scale2;
            if (std::abs(x1 - x2) > p_epsilon_mm || std::abs(y1 - y2) > p_epsilon_mm)
            {
                equal = false;
                report += "[-] Component '" + comp_name + "' position mismatch: Board 1 = (" + f4(x1) + ", " + f4(y1)
                    + "), Board 2 = (" + f4(x2) + ", " + f4(y2) + ") mm\n";
            }
        }
        const double rot1 = c1->get_rotation();
        const double rot2 = c2->get_rotation();
        if (std::abs(rot1 - rot2) > 0.01)
        {
            equal = false;
            report += "[-] Component '" + comp_name + "' rotation mismatch: Board 1 = " + java_format_fixed(rot1, 2)
                + ", Board 2 = " + java_format_fixed(rot2, 2) + "\n";
        }
        if (c1->is_placed_on_front() != c2->is_placed_on_front())
        {
            equal = false;
            report += "[-] Component '" + comp_name + "' layer side mismatch: Board 1 Front = "
                + b(c1->is_placed_on_front()) + ", Board 2 Front = " + b(c2->is_placed_on_front()) + "\n";
        }
    }

    // 5. Pins
    const std::vector<Pin*> pins1 = p_board1.get_pins();
    const std::vector<Pin*> pins2 = p_board2.get_pins();
    if (pins1.size() != pins2.size())
    {
        equal = false;
        report += "[-] Pin count mismatch: Board 1 = " + std::to_string(pins1.size())
            + ", Board 2 = " + std::to_string(pins2.size()) + "\n";
    }

    const auto pin_key = [](const Components* p_components, const Pin& p_pin) -> std::optional<std::string> {
        const Component* comp = p_components != nullptr ? p_components->get(p_pin.get_component_no()) : nullptr;
        if (comp == nullptr)
        {
            return std::nullopt;
        }
        // Java string concatenation of a null pin name gives "null".
        return comp->get_name() + "." + p_pin.name().value_or("null");
    };
    JavaHashMap<const Pin*> pin_map1;
    JavaHashMap<const Pin*> pin_map2;
    for (const Pin* p : pins1)
    {
        if (auto key = pin_key(components1, *p))
        {
            pin_map1.put(*key, p);
        }
    }
    for (const Pin* p : pins2)
    {
        if (auto key = pin_key(components2, *p))
        {
            pin_map2.put(*key, p);
        }
    }

    for (const std::string& key : pin_map1.keys())
    {
        const Pin* p1 = *pin_map1.get(key);
        const Pin* const* p2_entry = pin_map2.get(key);
        if (p2_entry == nullptr)
        {
            equal = false;
            report += "[-] Pin '" + key + "' is present in Board 1 but missing in Board 2\n";
            continue;
        }
        const auto c1 = p1->get_center().to_float();
        const auto c2 = (*p2_entry)->get_center().to_float();
        const double x1 = c1.x * scale1;
        const double y1 = c1.y * scale1;
        const double x2 = c2.x * scale2;
        const double y2 = c2.y * scale2;
        if (std::abs(x1 - x2) > p_epsilon_mm || std::abs(y1 - y2) > p_epsilon_mm)
        {
            equal = false;
            report += "[-] Pin '" + key + "' center mismatch: Board 1 = (" + f4(x1) + ", " + f4(y1) + "), Board 2 = ("
                + f4(x2) + ", " + f4(y2) + ") mm\n";
        }
    }

    // 6. Net Classes (order-independent: match by name)
    const auto net_class_map1 = build_net_class_map(p_board1);
    const auto net_class_map2 = build_net_class_map(p_board2);
    if (net_class_map1.size() != net_class_map2.size())
    {
        equal = false;
        report += "[-] Net class count mismatch: Board 1 = " + std::to_string(net_class_map1.size())
            + ", Board 2 = " + std::to_string(net_class_map2.size()) + "\n";
    }
    else
    {
        report += "[+] Net class counts match: " + std::to_string(net_class_map1.size()) + "\n";
    }
    equal &= report_missing_keys("Net class", key_set(net_class_map1), key_set(net_class_map2), report);

    // 7. Nets (order-independent: match by name)
    const auto nets_map1 = build_net_map(p_board1);
    const auto nets_map2 = build_net_map(p_board2);
    if (nets_map1.size() != nets_map2.size())
    {
        equal = false;
        report += "[-] Net count mismatch: Board 1 = " + std::to_string(nets_map1.size())
            + ", Board 2 = " + std::to_string(nets_map2.size()) + "\n";
    }
    else
    {
        report += "[+] Net counts match: " + std::to_string(nets_map1.size()) + "\n";
    }
    equal &= report_missing_keys("Net", key_set(nets_map1), key_set(nets_map2), report);

    for (const auto& [net_name, n1] : nets_map1)
    {
        const auto found = nets_map2.find(net_name);
        if (found == nets_map2.end())
        {
            continue;
        }
        const rules::Net* n2 = found->second;
        const int pin_count1 = net_pin_count(p_board1, n1->get_net_no());
        const int pin_count2 = net_pin_count(p_board2, n2->get_net_no());
        if (pin_count1 != pin_count2)
        {
            equal = false;
            report += "[-] Net '" + net_name + "' pin count mismatch: Board 1 = " + std::to_string(pin_count1)
                + ", Board 2 = " + std::to_string(pin_count2) + "\n";
        }
        const std::string class1 = n1->get_net_class() != nullptr ? n1->get_net_class()->get_name() : "null";
        const std::string class2 = n2->get_net_class() != nullptr ? n2->get_net_class()->get_name() : "null";
        if (class1 != class2)
        {
            equal = false;
            report += "[-] Net class mismatch for net '" + net_name + "': Board 1 = '" + class1 + "', Board 2 = '"
                + class2 + "'\n";
        }
    }

    // 8. Board Items (traces, vias, conduction areas, obstacles)
    const std::vector<Trace*> tr1 = p_board1.get_traces();
    const std::vector<Trace*> tr2 = p_board2.get_traces();
    if (tr1.size() != tr2.size())
    {
        equal = false;
        report += "[-] Trace count mismatch: Board 1 = " + std::to_string(tr1.size())
            + ", Board 2 = " + std::to_string(tr2.size()) + "\n";
    }

    // Detailed Trace Matching
    bool traces_all_matched = true;
    std::vector<bool> matched_tr2(tr2.size(), false);
    for (const Trace* t1 : tr1)
    {
        const auto* pt1 = dynamic_cast<const PolylineTrace*>(t1);
        if (pt1 == nullptr)
        {
            continue;
        }
        const std::string net_name1 = first_net_name(p_board1, *pt1);
        const double width1 = 2 * pt1->get_half_width() * scale1;

        bool found_match = false;
        for (std::size_t i = 0; i < tr2.size(); ++i)
        {
            if (matched_tr2[i])
            {
                continue;
            }
            const auto* pt2 = dynamic_cast<const PolylineTrace*>(tr2[i]);
            if (pt2 == nullptr)
            {
                continue;
            }
            if (pt1->get_layer() != pt2->get_layer())
            {
                continue;
            }
            if (!equals_ignore_case(net_name1, first_net_name(p_board2, *pt2)))
            {
                continue;
            }
            const double width2 = 2 * pt2->get_half_width() * scale2;
            if (std::abs(width1 - width2) > p_epsilon_mm)
            {
                continue;
            }
            if (polylines_match(pt1->polyline(), scale1, pt2->polyline(), scale2, p_epsilon_mm))
            {
                found_match = true;
                matched_tr2[i] = true;
                break;
            }
        }
        if (!found_match)
        {
            traces_all_matched = false;
            const auto start = corner_float(pt1->polyline(), 0);
            report += "[-] Trace in Board 1 on layer " + std::to_string(pt1->get_layer()) + " of net '" + net_name1
                + "' starting at (" + f4(start.x * scale1) + ", " + f4(start.y * scale1)
                + ") mm has no matching trace in Board 2.\n";
        }
    }
    for (std::size_t i = 0; i < tr2.size(); ++i)
    {
        if (matched_tr2[i])
        {
            continue;
        }
        traces_all_matched = false;
        if (const auto* pt2 = dynamic_cast<const PolylineTrace*>(tr2[i]))
        {
            const auto start = corner_float(pt2->polyline(), 0);
            report += "[-] Trace in Board 2 on layer " + std::to_string(pt2->get_layer()) + " of net '"
                + first_net_name(p_board2, *pt2) + "' starting at (" + f4(start.x * scale2) + ", "
                + f4(start.y * scale2) + ") mm has no matching trace in Board 1.\n";
        }
    }
    if (!traces_all_matched)
    {
        equal = false;
    }

    const std::vector<Via*> vias1 = p_board1.get_vias();
    const std::vector<Via*> vias2 = p_board2.get_vias();
    if (vias1.size() != vias2.size())
    {
        equal = false;
        report += "[-] Via count mismatch: Board 1 = " + std::to_string(vias1.size())
            + ", Board 2 = " + std::to_string(vias2.size()) + "\n";
    }

    // Detailed Via Matching
    bool vias_all_matched = true;
    std::vector<bool> matched_vias2(vias2.size(), false);
    for (const Via* v1 : vias1)
    {
        const std::string net_name1 = first_net_name(p_board1, *v1);
        const ViaLayers layers1 = via_layers(p_board1, *v1, scale1);
        const double cx1 = v1->get_center().to_float().x * scale1;
        const double cy1 = v1->get_center().to_float().y * scale1;

        bool found_match = false;
        for (std::size_t i = 0; i < vias2.size(); ++i)
        {
            if (matched_vias2[i])
            {
                continue;
            }
            const Via* v2 = vias2[i];
            const double cx2 = v2->get_center().to_float().x * scale2;
            const double cy2 = v2->get_center().to_float().y * scale2;
            if (std::abs(cx1 - cx2) > p_epsilon_mm || std::abs(cy1 - cy2) > p_epsilon_mm)
            {
                continue;
            }
            if (!equals_ignore_case(net_name1, first_net_name(p_board2, *v2)))
            {
                continue;
            }
            const ViaLayers layers2 = via_layers(p_board2, *v2, scale2);
            if (layers1.first_layer != layers2.first_layer || layers1.last_layer != layers2.last_layer)
            {
                continue;
            }
            if (std::abs(layers1.diameter - layers2.diameter) > p_epsilon_mm)
            {
                continue;
            }
            found_match = true;
            matched_vias2[i] = true;
            break;
        }
        if (!found_match)
        {
            vias_all_matched = false;
            report += "[-] Via in Board 1 at (" + f4(cx1) + ", " + f4(cy1) + ") mm on net '" + net_name1
                + "' has no matching via in Board 2.\n";
        }
    }
    for (std::size_t i = 0; i < vias2.size(); ++i)
    {
        if (matched_vias2[i])
        {
            continue;
        }
        vias_all_matched = false;
        const Via* v2 = vias2[i];
        const double cx2 = v2->get_center().to_float().x * scale2;
        const double cy2 = v2->get_center().to_float().y * scale2;
        report += "[-] Via in Board 2 at (" + f4(cx2) + ", " + f4(cy2) + ") mm on net '" + first_net_name(p_board2, *v2)
            + "' has no matching via in Board 1.\n";
    }
    if (!vias_all_matched)
    {
        equal = false;
    }

    // Compare conduction areas & obstacles count
    int cond_count1 = 0;
    int cond_count2 = 0;
    int obst_count1 = 0;
    int obst_count2 = 0;
    count_areas(p_board1, cond_count1, obst_count1);
    count_areas(p_board2, cond_count2, obst_count2);
    if (cond_count1 != cond_count2)
    {
        equal = false;
        report += "[-] Conduction Area count mismatch: Board 1 = " + std::to_string(cond_count1)
            + ", Board 2 = " + std::to_string(cond_count2) + "\n";
    }
    if (obst_count1 != obst_count2)
    {
        equal = false;
        report += "[-] Keepout/Obstacle Area count mismatch: Board 1 = " + std::to_string(obst_count1)
            + ", Board 2 = " + std::to_string(obst_count2) + "\n";
    }

    // Compare Padstack names (order-independent)
    const CaseInsensitiveSet padstack_names1 = collect_padstack_names(p_board1);
    const CaseInsensitiveSet padstack_names2 = collect_padstack_names(p_board2);
    if (padstack_names1.size() != padstack_names2.size())
    {
        equal = false;
        report += "[-] Padstack count mismatch: Board 1 = " + std::to_string(padstack_names1.size())
            + ", Board 2 = " + std::to_string(padstack_names2.size()) + "\n";
    }
    else
    {
        report += "[+] Padstack counts match: " + std::to_string(padstack_names1.size()) + "\n";
    }
    equal &= report_missing_keys("Padstack", padstack_names1, padstack_names2, report);

    // Compare Package names (order-independent; front/back side disambiguates same name)
    const CaseInsensitiveSet package_keys1 = collect_package_keys(p_board1);
    const CaseInsensitiveSet package_keys2 = collect_package_keys(p_board2);
    if (package_keys1.size() != package_keys2.size())
    {
        equal = false;
        report += "[-] Package count mismatch: Board 1 = " + std::to_string(package_keys1.size())
            + ", Board 2 = " + std::to_string(package_keys2.size()) + "\n";
    }
    else
    {
        report += "[+] Package counts match: " + std::to_string(package_keys1.size()) + "\n";
    }
    equal &= report_missing_keys("Package", package_keys1, package_keys2, report);

    // 8. Trace lengths match
    double trace_length1 = 0.0;
    for (const Item* item : p_board1.get_items())
    {
        if (const auto* trace = dynamic_cast<const Trace*>(item))
        {
            trace_length1 += trace->get_length() * scale1;
        }
    }
    double trace_length2 = 0.0;
    for (const Item* item : p_board2.get_items())
    {
        if (const auto* trace = dynamic_cast<const Trace*>(item))
        {
            trace_length2 += trace->get_length() * scale2;
        }
    }
    if (std::abs(trace_length1 - trace_length2) > p_epsilon_mm)
    {
        equal = false;
        report += "[-] Trace length sum mismatch: Board 1 = " + f4(trace_length1) + " mm, Board 2 = "
            + f4(trace_length2) + " mm\n";
    }
    else
    {
        report += "[+] Trace length sums match.\n";
    }

    // Conduction zone shapes and fill status match
    const std::vector<ConductionArea*> conds1 = p_board1.get_conduction_areas();
    const std::vector<ConductionArea*> conds2 = p_board2.get_conduction_areas();
    for (const ConductionArea* area1 : conds1)
    {
        const ConductionArea* match_area2 = nullptr;
        const geometry::planar::IntBox area1_box = area1->bounding_box();
        for (const ConductionArea* area2 : conds2)
        {
            const geometry::planar::IntBox area2_box = area2->bounding_box();
            if (area2->get_layer() == area1->get_layer()
                && std::abs(area2_box.ll.x * scale2 - area1_box.ll.x * scale1) < p_epsilon_mm
                && std::abs(area2_box.ll.y * scale2 - area1_box.ll.y * scale1) < p_epsilon_mm)
            {
                match_area2 = area2;
                break;
            }
        }
        if (match_area2 == nullptr)
        {
            equal = false;
            report += "[-] Conduction Area on layer " + std::to_string(area1->get_layer()) + " at ("
                + std::to_string(area1_box.ll.x) + "," + std::to_string(area1_box.ll.y)
                + ") in Board 1 has no match in Board 2.\n";
        }
        // Java also compares getIsFilled(): only BasicBoard.unfillConductionAreas (not ported) clears it, so
        // every C++ conduction area is filled and the fill status always matches.
    }

    if (equal)
    {
        report += "\n[+] Success: Boards are identical within the coordinate tolerance threshold.\n";
    }
    else
    {
        report += "\n[-] Failure: Differences were detected between the two boards.\n";
    }
    return {equal, report};
}

} // namespace freerouting::board
