#include "core/scoring/BoardStatistics.h"

#include <stdexcept>

#include "settings/Json.h"
#include "datastructures/JavaFormat.h"

#include <limits>

#include "board/Communication.h"
#include "board/Unit.h"
#include "drc/DesignRulesChecker.h"
#include "settings/ProfileSettings.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <set>
#include <vector>

#include "board/BasicBoard.h"
#include "board/Component.h"
#include "board/ConductionArea.h"
#include "board/Item.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "board/ComponentOutline.h"
#include "constants/Constants.h"
#include "core/scoring/BoardStatisticsBoundsCalculator.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Polyline.h"
#include "rules/BoardRules.h"
#include "rules/Net.h"
#include "rules/NetClass.h"
#include "logger/FRLogger.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting {
namespace core {
namespace scoring {

namespace {

/**
 * Counts the occurrences of p_target in p_text. Mirrors Java
 * BoardStatistics.countOccurrences().
 */
int count_occurrences(const std::string& p_text, const std::string& p_target)
{
    int count = 0;
    size_t index = 0;
    while ((index = p_text.find(p_target, index)) != std::string::npos)
    {
        ++count;
        index += p_target.length();
    }
    return count;
}

/**
 * Returns true, if the pin is connected to all connectable items of its first
 * net. Mirrors the isEmpty(getUnconnectedSet(netNumber)) check in the Java
 * fanout calculation.
 */
bool pin_is_fully_connected(board::Pin* p_pin, board::RoutingBoard* p_board)
{
    const std::vector<int>& net_nos = p_pin->get_net_nos();
    if (net_nos.empty())
    {
        return false;
    }
    int net_no = net_nos[0];
    if (net_no <= 0)
    {
        return false;
    }
    board::ItemSet unconnected;
    for (board::Item* curr_item : p_board->get_connectable_items(net_no))
    {
        unconnected.insert(curr_item);
    }
    const board::ItemSet connected = p_pin->get_connected_set(net_no, false);
    for (board::Item* curr_item : connected)
    {
        unconnected.erase(curr_item);
    }
    return unconnected.empty();
}

/**
 * Returns true, if the pin has a valid trace or via escape. Mirrors Java
 * BoardStatistics.isPinEscaped(). The C++ board model has no per-item DRC
 * clearance-violation collection yet, so the Java checks against
 * trace/via.clearanceViolations() are approximated away (they would only
 * reject a pin whose only contacts already violate clearance).
 */
bool pin_is_escaped(board::Pin* p_pin, board::RoutingBoard* p_board)
{
    (void)p_board;
    for (board::Item* contact : p_pin->get_normal_contacts())
    {
        if (item_cast<board::Trace>(contact) != nullptr)
        {
            return true;
        }
        if (auto* via = item_cast<board::Via>(contact))
        {
            for (board::Item* via_contact : via->get_normal_contacts())
            {
                if (item_cast<board::Trace>(via_contact) != nullptr
                    || item_cast<board::ConductionArea>(via_contact) != nullptr)
                {
                    return true;
                }
            }
        }
        else if (item_cast<board::ConductionArea>(contact) != nullptr)
        {
            return true;
        }
    }
    return false;
}

} // namespace

BoardStatistics::BoardStatistics() {}

BoardStatistics::~BoardStatistics() {}

namespace {

const settings::Json* json_member(const settings::Json& p_object, const char* p_key)
{
    if (!p_object.is_object())
    {
        return nullptr;
    }
    for (const auto& member : p_object.as_object())
    {
        if (member.first == p_key)
        {
            return member.second.is_null() ? nullptr : &member.second;
        }
    }
    return nullptr;
}

void read_int(const settings::Json& p_object, const char* p_key, int& o_value)
{
    if (const settings::Json* value = json_member(p_object, p_key))
    {
        if (!value->is_number())
        {
            throw std::runtime_error(std::string("Expected a number for ") + p_key);
        }
        o_value = static_cast<int>(value->as_long());
    }
}

template <class T>
void read_real(const settings::Json& p_object, const char* p_key, T& o_value)
{
    if (const settings::Json* value = json_member(p_object, p_key))
    {
        if (!value->is_number())
        {
            throw std::runtime_error(std::string("Expected a number for ") + p_key);
        }
        o_value = static_cast<T>(value->as_double());
    }
}

void read_optional_int(const settings::Json& p_object, const char* p_key, std::optional<int>& o_value)
{
    if (const settings::Json* value = json_member(p_object, p_key))
    {
        o_value = static_cast<int>(value->as_long());
    }
}

void read_optional_float(const settings::Json& p_object, const char* p_key, std::optional<float>& o_value)
{
    if (const settings::Json* value = json_member(p_object, p_key))
    {
        o_value = static_cast<float>(value->as_double());
    }
}

void read_string(const settings::Json& p_object, const char* p_key, std::string& o_value)
{
    if (const settings::Json* value = json_member(p_object, p_key))
    {
        o_value = value->as_string();
    }
}

} // namespace

namespace {

/** GsonProvider.TwoDecimalFloatAdapter: "%.2f" text; a non-finite value is a null, which Gson leaves out. */
void put_float(settings::Json& p_object, const char* p_key, double p_value)
{
    if (std::isfinite(p_value))
    {
        p_object[p_key] = settings::Json::number(datastructures::java_format_fixed(p_value, 2));
    }
}

void put_int(settings::Json& p_object, const char* p_key, int p_value)
{
    p_object[p_key] = settings::Json::number(std::to_string(p_value));
}

/** Gson of a java.awt.geom.Rectangle2D.Float: its x, y, width, height float fields. */
settings::Json rectangle_json(float p_x, float p_y, float p_width, float p_height)
{
    settings::Json rect = settings::Json::object();
    put_float(rect, "x", p_x);
    put_float(rect, "y", p_y);
    put_float(rect, "width", p_width);
    put_float(rect, "height", p_height);
    return rect;
}

} // namespace

settings::Json BoardStatistics::to_json() const
{
    using settings::Json;
    Json json = Json::object();
    json["host"] = Json(host_);
    json["unit"] = Json(unit_);

    Json board = Json::object();
    board["bounding_box"] = rectangle_json(static_cast<float>(board_.boundingBox.x), static_cast<float>(board_.boundingBox.y),
                                           static_cast<float>(board_.boundingBoxLl.x), static_cast<float>(board_.boundingBoxLl.y));
    board["size"] = rectangle_json(0.0F, 0.0F, static_cast<float>(board_.size.x), static_cast<float>(board_.size.y));
    put_float(board, "area_cm2", board_.areaCm2);
    json["board"] = std::move(board);

    Json layers = Json::object();
    put_int(layers, "total_count", layers_.totalCount);
    put_int(layers, "signal_count", layers_.signalCount);
    json["layers"] = std::move(layers);

    Json items = Json::object();
    put_int(items, "total_count", items_.totalCount);
    put_int(items, "trace_count", items_.traceCount);
    put_int(items, "via_count", items_.viaCount);
    put_int(items, "conduction_area_count", items_.conductionAreaCount);
    put_int(items, "drill_item_count", items_.drillItemCount);
    put_int(items, "pin_count", items_.pinCount);
    put_int(items, "component_count", items_.componentOutlineCount);
    put_int(items, "other_count", items_.otherCount);
    json["items"] = std::move(items);

    Json components = Json::object();
    put_int(components, "total_count", components_.totalCount);
    json["components"] = std::move(components);

    Json pads = Json::object();
    put_int(pads, "total_count", pads_.totalCount);
    json["pads"] = std::move(pads);

    Json nets = Json::object();
    put_int(nets, "total_count", nets_.totalCount);
    put_int(nets, "class_count", nets_.classCount);
    json["nets"] = std::move(nets);

    Json connections = Json::object();
    put_int(connections, "maximum_count", connections_.maximumCount);
    put_int(connections, "incomplete_count", connections_.incompleteCount);
    json["connections"] = std::move(connections);

    Json traces = Json::object();
    put_int(traces, "total_count", traces_.totalCount);
    put_int(traces, "total_segment_count", traces_.totalSegmentCount);
    put_float(traces, "total_length", traces_.totalLength);
    put_float(traces, "total_length_mm", traces_.totalLengthMm);
    put_float(traces, "total_weighted_length", traces_.totalWeightedLength);
    put_float(traces, "average_length", traces_.averageLength);
    put_float(traces, "total_vertical_length", traces_.totalVerticalLength);
    put_float(traces, "total_horizontal_length", traces_.totalHorizontalLength);
    put_float(traces, "total_angled_length", traces_.totalAngledLength);
    json["traces"] = std::move(traces);

    Json bends = Json::object();
    put_int(bends, "total_count", bends_.totalCount);
    put_int(bends, "90_degree_count", bends_.ninetyDegreeCount);
    put_int(bends, "45_degree_count", bends_.fortyFiveDegreeCount);
    put_int(bends, "other_angle_count", bends_.otherAngleCount);
    json["bends"] = std::move(bends);

    Json vias = Json::object();
    put_int(vias, "total_count", vias_.totalCount);
    put_int(vias, "through_hole_count", vias_.throughHoleCount);
    put_int(vias, "blind_count", vias_.blindCount);
    put_int(vias, "buried_count", vias_.buriedCount);
    json["vias"] = std::move(vias);

    // Java Double fields go through TwoDecimalDoubleAdapter (same "%.2f" text).
    Json violations = Json::object();
    put_int(violations, "total_count", clearanceViolations_.totalCount);
    put_int(violations, "pre_existing_count", clearanceViolations_.preExistingCount);
    put_int(violations, "router_introduced_count", clearanceViolations_.routerIntroducedCount);
    put_float(violations, "total_violation_um", clearanceViolations_.totalViolationUm);
    put_float(violations, "min_violation_um", clearanceViolations_.minViolationUm);
    put_float(violations, "max_violation_um", clearanceViolations_.maxViolationUm);
    put_float(violations, "avg_violation_um", clearanceViolations_.avgViolationUm);
    json["clearance_violations"] = std::move(violations);

    Json difficulty = Json::object();
    put_int(difficulty, "pin_count", difficulty_.pinCount);
    put_int(difficulty, "signal_layer_count", difficulty_.signalLayerCount);
    put_int(difficulty, "complexity_c", difficulty_.complexityC);
    put_float(difficulty, "difficulty_d", difficulty_.difficultyD);
    put_float(difficulty, "board_area_cm2", difficulty_.boardAreaCm2);
    json["difficulty"] = std::move(difficulty);

    json["bounds"] = bounds_json(bounds_);

    Json fanout = Json::object();
    put_int(fanout, "total_smd_pins", fanout_.totalSmdPins);
    put_int(fanout, "pins_to_escape", fanout_.pinsToEscape);
    put_int(fanout, "escaped_count", fanout_.escapedCount);
    json["fanout"] = std::move(fanout);
    return json;
}

settings::Json BoardStatistics::bounds_json(const BoardStatisticsBounds& p_bounds)
{
    settings::Json bounds = settings::Json::object();
    if (p_bounds.min_trace_length_mm)
    {
        put_float(bounds, "min_trace_length_mm", *p_bounds.min_trace_length_mm);
    }
    if (p_bounds.min_via_count)
    {
        put_int(bounds, "min_via_count", *p_bounds.min_via_count);
    }
    if (p_bounds.min_bend_count)
    {
        put_int(bounds, "min_bend_count", *p_bounds.min_bend_count);
    }
    return bounds;
}

BoardStatistics BoardStatistics::from_json(const settings::Json& p_json)
{
    BoardStatistics stats;
    read_string(p_json, "host", stats.host_);
    read_string(p_json, "unit", stats.unit_);
    if (const settings::Json* board = json_member(p_json, "board"))
    {
        read_real(*board, "area_cm2", stats.board_.areaCm2);
    }
    if (const settings::Json* layers = json_member(p_json, "layers"))
    {
        read_int(*layers, "total_count", stats.layers_.totalCount);
        read_int(*layers, "signal_count", stats.layers_.signalCount);
    }
    if (const settings::Json* items = json_member(p_json, "items"))
    {
        read_int(*items, "total_count", stats.items_.totalCount);
        read_int(*items, "trace_count", stats.items_.traceCount);
        read_int(*items, "via_count", stats.items_.viaCount);
        read_int(*items, "conduction_area_count", stats.items_.conductionAreaCount);
        read_int(*items, "drill_item_count", stats.items_.drillItemCount);
        read_int(*items, "pin_count", stats.items_.pinCount);
        read_int(*items, "component_count", stats.items_.componentOutlineCount);
        read_int(*items, "other_count", stats.items_.otherCount);
    }
    if (const settings::Json* components = json_member(p_json, "components"))
    {
        read_int(*components, "total_count", stats.components_.totalCount);
    }
    if (const settings::Json* pads = json_member(p_json, "pads"))
    {
        read_int(*pads, "total_count", stats.pads_.totalCount);
    }
    if (const settings::Json* nets = json_member(p_json, "nets"))
    {
        read_int(*nets, "total_count", stats.nets_.totalCount);
        read_int(*nets, "class_count", stats.nets_.classCount);
    }
    if (const settings::Json* connections = json_member(p_json, "connections"))
    {
        read_int(*connections, "maximum_count", stats.connections_.maximumCount);
        read_int(*connections, "incomplete_count", stats.connections_.incompleteCount);
    }
    if (const settings::Json* traces = json_member(p_json, "traces"))
    {
        read_int(*traces, "total_count", stats.traces_.totalCount);
        read_int(*traces, "total_segment_count", stats.traces_.totalSegmentCount);
        read_real(*traces, "total_length", stats.traces_.totalLength);
        read_real(*traces, "total_length_mm", stats.traces_.totalLengthMm);
        read_real(*traces, "total_weighted_length", stats.traces_.totalWeightedLength);
        read_real(*traces, "average_length", stats.traces_.averageLength);
        read_real(*traces, "total_vertical_length", stats.traces_.totalVerticalLength);
        read_real(*traces, "total_horizontal_length", stats.traces_.totalHorizontalLength);
        read_real(*traces, "total_angled_length", stats.traces_.totalAngledLength);
    }
    if (const settings::Json* bends = json_member(p_json, "bends"))
    {
        read_int(*bends, "total_count", stats.bends_.totalCount);
        read_int(*bends, "90_degree_count", stats.bends_.ninetyDegreeCount);
        read_int(*bends, "45_degree_count", stats.bends_.fortyFiveDegreeCount);
        read_int(*bends, "other_angle_count", stats.bends_.otherAngleCount);
    }
    if (const settings::Json* vias = json_member(p_json, "vias"))
    {
        read_int(*vias, "total_count", stats.vias_.totalCount);
        read_int(*vias, "through_hole_count", stats.vias_.throughHoleCount);
        read_int(*vias, "blind_count", stats.vias_.blindCount);
        read_int(*vias, "buried_count", stats.vias_.buriedCount);
    }
    if (const settings::Json* violations = json_member(p_json, "clearance_violations"))
    {
        read_int(*violations, "total_count", stats.clearanceViolations_.totalCount);
        read_int(*violations, "pre_existing_count", stats.clearanceViolations_.preExistingCount);
        read_int(*violations, "router_introduced_count", stats.clearanceViolations_.routerIntroducedCount);
        read_real(*violations, "total_violation_um", stats.clearanceViolations_.totalViolationUm);
        read_real(*violations, "min_violation_um", stats.clearanceViolations_.minViolationUm);
        read_real(*violations, "max_violation_um", stats.clearanceViolations_.maxViolationUm);
        read_real(*violations, "avg_violation_um", stats.clearanceViolations_.avgViolationUm);
    }
    if (const settings::Json* difficulty = json_member(p_json, "difficulty"))
    {
        read_int(*difficulty, "pin_count", stats.difficulty_.pinCount);
        read_int(*difficulty, "signal_layer_count", stats.difficulty_.signalLayerCount);
        read_int(*difficulty, "complexity_c", stats.difficulty_.complexityC);
        read_real(*difficulty, "difficulty_d", stats.difficulty_.difficultyD);
        read_real(*difficulty, "board_area_cm2", stats.difficulty_.boardAreaCm2);
    }
    if (const settings::Json* bounds = json_member(p_json, "bounds"))
    {
        read_optional_float(*bounds, "min_trace_length_mm", stats.bounds_.min_trace_length_mm);
        read_optional_int(*bounds, "min_via_count", stats.bounds_.min_via_count);
        read_optional_int(*bounds, "min_bend_count", stats.bounds_.min_bend_count);
    }
    if (const settings::Json* fanout = json_member(p_json, "fanout"))
    {
        read_int(*fanout, "total_smd_pins", stats.fanout_.totalSmdPins);
        read_int(*fanout, "pins_to_escape", stats.fanout_.pinsToEscape);
        read_int(*fanout, "escaped_count", stats.fanout_.escapedCount);
    }
    return stats;
}

BoardStatistics::BoardStatistics(board::RoutingBoard* board) : BoardStatistics(board, "") {}

BoardStatistics::BoardStatistics(board::RoutingBoard* board, const std::string& unit) { init_from_board(board, unit); }

BoardStatistics::BoardStatistics(board::RoutingBoard* board, const std::string& unit,
    bool include_clearance_violations, bool include_connections)
{
    init_from_board(board, unit, include_clearance_violations, include_connections);
}

BoardStatistics::BoardStatistics(const std::string& data, FileFormat format)
{
    if (data.empty())
    {
        return;
    }
    if (format == FileFormat::SES)
    {
        // Layers are collected from all "(path <layer>" occurrences.
        std::set<std::string> layers;
        size_t pos = 0;
        while ((pos = data.find("(path ", pos)) != std::string::npos)
        {
            size_t word_start = pos + std::string("(path ").length();
            size_t word_end = data.find_first_of(" \n\r\t", word_start);
            if (word_end != std::string::npos)
            {
                layers.insert(data.substr(word_start, word_end - word_start));
            }
            pos = word_start;
        }
        layers_.totalCount = static_cast<int>(layers.size());
        components_.totalCount = count_occurrences(data, "(component");
        nets_.totalCount = count_occurrences(data, "(net");
        traces_.totalCount = count_occurrences(data, "(wire");
        vias_.totalCount = count_occurrences(data, "(via");
    }
    else if (format == FileFormat::DSN)
    {
        // Extract the host from the "(hostCad ...)" and "(hostVersion ...)"
        // tokens anywhere in the content (in real DSN files they live inside
        // the "(parser ...)" scope, but searching the whole content keeps the
        // parser simple). Mirrors the Java line-based scan in the
        // BoardStatistics file constructor.
        auto extract_quoted_value = [](const std::string& p_content, const std::string& p_key)
            -> std::string {
            size_t key_idx = p_content.find(p_key);
            if (key_idx == std::string::npos)
            {
                return "";
            }
            size_t value_start = key_idx + p_key.length();
            size_t first_quote = p_content.find('"', value_start);
            if (first_quote == std::string::npos)
            {
                return "";
            }
            first_quote += 1;
            size_t last_quote = p_content.find('"', first_quote);
            if (last_quote == std::string::npos)
            {
                return "";
            }
            return p_content.substr(first_quote, last_quote - first_quote);
        };
        std::string host_cad = extract_quoted_value(data, "(hostCad");
        std::string host_version = extract_quoted_value(data, "(hostVersion");

        if (!host_cad.empty() && !host_version.empty())
        {
            host_ = host_cad + ", " + host_version;
        }
        else if (!host_cad.empty())
        {
            host_ = host_cad;
        }

        layers_.totalCount = count_occurrences(data, "(layer");
        components_.totalCount = count_occurrences(data, "(component");
        nets_.classCount = count_occurrences(data, "(class");
        nets_.totalCount = count_occurrences(data, "(net");
        traces_.totalCount = count_occurrences(data, "(wire");
        vias_.totalCount = count_occurrences(data, "(via");
    }
}

void BoardStatistics::init_from_board(board::RoutingBoard* board, const std::string& unit,
    bool include_clearance_violations, bool include_connections) {
    if (board == nullptr) return;

    const auto bb = board->get_bounding_box();

    // Host info
    auto* comm = board->communication();
    if (comm != nullptr && comm->get_parser_info().has_host_cad()) {
        // Java string concatenation writes a null host version as "null".
        host_ = *comm->get_parser_info().host_cad + "," + comm->get_parser_info().host_version.value_or("null");
    } else {
        host_ = "Freerouting," + std::string(constants::FREEROUTING_VERSION);
    }

    // Unit: Java defaults to MM when no preferred unit is given, and otherwise
    // keeps the board communication unit.
    board::Unit board_unit = comm != nullptr ? comm->get_unit() : board::Unit::MIL;
    int resolution = comm != nullptr ? comm->get_resolution() : 1;
    std::string requested_unit_str = unit;
    if (requested_unit_str.empty()) {
        requested_unit_str = "mm";
    }
    board::Unit requested_unit = board::UnitHelper::from_string(requested_unit_str);
    unit_ = board::UnitHelper::to_string(requested_unit);

    double board_unit_to_mm_factor =
        board::UnitHelper::scale(1.0, board_unit, board::Unit::MM) / (resolution > 0 ? resolution : 1);

    auto& layer_structure = board->get_layer_structure();

    // Board
    board_.boundingBox = bb.ur.to_float();
    board_.boundingBoxLl = bb.ll.to_float();
    board_.size = geometry::planar::FloatPoint(
        static_cast<float>(std::abs(bb.ll.x - bb.ur.x)),
        static_cast<float>(std::abs(bb.ll.y - bb.ur.y))
    );
    board_.areaCm2 = static_cast<float>(
        board_.size.x * board_unit_to_mm_factor * board_.size.y * board_unit_to_mm_factor
        / 100.0);

    // Layers
    layers_.totalCount = board->get_layer_count();
    layers_.signalCount = layer_structure.signal_layer_count();

    // Items - iterate through all items on the board
    items_.totalCount = 0;
    items_.traceCount = 0;
    items_.viaCount = 0;
    items_.conductionAreaCount = 0;
    items_.drillItemCount = 0;
    items_.pinCount = 0;
    items_.componentOutlineCount = 0;
    items_.otherCount = 0;

    for (int i = 0; i < board->get_item_count(); ++i) {
        board::Item* curr_item = board->get_item(i);
        if (curr_item == nullptr) continue;
        items_.totalCount++;
        if (item_cast<board::Trace>(curr_item) != nullptr) {
            items_.traceCount++;
        } else if (item_cast<board::Via>(curr_item) != nullptr) {
            items_.viaCount++;
        } else if (item_cast<board::ConductionArea>(curr_item) != nullptr) {
            items_.conductionAreaCount++;
        } else if (item_cast<board::Pin>(curr_item) != nullptr) {
            items_.pinCount++;
        } else if (item_cast<board::DrillItem>(curr_item) != nullptr) {
            // Java else-if chain: only a DrillItem that is neither a Via nor a Pin.
            items_.drillItemCount++;
        } else if (dynamic_cast<board::ComponentOutline*>(curr_item) != nullptr) {
            items_.componentOutlineCount++;
        } else {
            items_.otherCount++;
        }
    }

    // Components
    if (board->components() != nullptr) {
        components_.totalCount = board->components()->component_count();
    } else {
        components_.totalCount = 0;
    }

    // Pads
    pads_.totalCount = static_cast<int>(board->get_pins().size());

    // Nets
    nets_.totalCount = board->get_rules().get_nets().max_net_no();
    nets_.classCount = board->get_rules().get_net_classes().count();

    // Traces
    traces_.totalCount = 0;
    traces_.totalLength = 0;
    traces_.totalLengthMm = 0;
    traces_.averageLength = 0;
    traces_.totalSegmentCount = 0;
    traces_.totalHorizontalLength = 0;
    traces_.totalVerticalLength = 0;
    traces_.totalAngledLength = 0;
    traces_.totalWeightedLength = 0;

    const auto& all_traces = board->get_traces();
    traces_.totalCount = static_cast<int>(all_traces.size());
    if (traces_.totalCount > 0) {
        // Java (float) board.getTraces().stream().mapToDouble(Trace::getLength).sum(): DoubleStream.sum is a
        // Kahan-compensated double sum (Collectors.sumWithCompensation / computeFinalSum), cast to float once.
        double sum = 0.0;
        double compensation = 0.0;
        double simple_sum = 0.0;
        for (board::Trace* curr_trace : all_traces) {
            const double value = curr_trace->get_length();
            const double tmp = value - compensation;
            const double velvel = sum + tmp;
            compensation = (velvel - sum) - tmp;
            sum = velvel;
            simple_sum += value;
        }
        double total = sum - compensation;
        if (std::isnan(total) && std::isinf(simple_sum)) {
            total = simple_sum;
        }
        traces_.totalLength = static_cast<float>(total);
        traces_.averageLength = traces_.totalLength / traces_.totalCount;
    }
    // Normalise trace length to millimetres so that calculateScore() uses a
    // physically meaningful cost regardless of the DSN coordinate resolution.
    traces_.totalLengthMm = static_cast<float>(traces_.totalLength * board_unit_to_mm_factor);

    for (board::Trace* curr_trace : all_traces) {
        if (auto* poly_trace = item_cast<board::PolylineTrace>(curr_trace)) {
            const auto& polyline = poly_trace->polyline();
            int cornerCount = polyline.corner_count();
            if (cornerCount > 1) {
                traces_.totalSegmentCount += cornerCount - 1;
            }

            for (const auto& line : polyline.arr) {
                auto a = line.a.to_float();
                auto b = line.b.to_float();
                float length = static_cast<float>(std::sqrt(std::pow(a.x - b.x, 2) + std::pow(a.y - b.y, 2)));

                if (std::abs(a.x - b.x) < 0.0001f) {
                    traces_.totalVerticalLength += length;
                } else if (std::abs(a.y - b.y) < 0.0001f) {
                    traces_.totalHorizontalLength += length;
                } else {
                    traces_.totalAngledLength += length;
                }
            }
        }
    }

    // Weighted trace length
    int default_clearance_class = rules::BoardRules::default_clearance_class();
    for (board::Trace* curr_trace : all_traces) {
        board::FixedState fixed_state = curr_trace->get_fixed_state();
        if (fixed_state == board::FixedState::NOT_FIXED || fixed_state == board::FixedState::SHOVE_FIXED) {
            // Java board.clearanceValue(): includes the clearance safety margin.
            double weighted_trace_length = curr_trace->get_length() *
                (curr_trace->get_half_width() + board->clearance_value(
                    curr_trace->get_clearance_class(), default_clearance_class, curr_trace->get_layer()));
            if (fixed_state == board::FixedState::SHOVE_FIXED) {
                weighted_trace_length /= 2;
            }
            traces_.totalWeightedLength += static_cast<float>(weighted_trace_length);
        }
    }

    // Connections. Java: only with includeConnections, then new DesignRulesChecker(board, null)
    // .calculateAllIncompletes(); maxConnections is the sum over the nets of (pins + conduction areas - 1).
    // RatsNest.max_connections is the older "items - nets" count (564 vs Java's 147 on Issue034), which
    // shifted every normalized router score.
    if (include_connections) {
        drc::DesignRulesChecker connection_drc(board, settings::DesignRulesCheckerSettings{});
        connection_drc.calculate_all_incompletes();
        connections_.maximumCount = connection_drc.max_connections;
        connections_.incompleteCount = connection_drc.get_incomplete_count();
    }

    // Bends
    bends_.totalCount = 0;
    bends_.ninetyDegreeCount = 0;
    bends_.fortyFiveDegreeCount = 0;
    bends_.otherAngleCount = 0;
    for (board::Trace* curr_trace : all_traces) {
        if (auto* poly_trace = item_cast<board::PolylineTrace>(curr_trace)) {
            const auto& polyline = poly_trace->polyline();
            int cornerCount = polyline.corner_count();
            if (cornerCount >= 3) {
                for (int i = 1; i < cornerCount - 1; ++i) {
                    auto prev = polyline.corner(i - 1).to_float();
                    auto curr = polyline.corner(i).to_float();
                    auto next = polyline.corner(i + 1).to_float();

                    double dx1 = curr.x - prev.x;
                    double dy1 = curr.y - prev.y;
                    double dx2 = next.x - curr.x;
                    double dy2 = next.y - curr.y;

                    double angle = std::abs(std::atan2(dy2, dx2) - std::atan2(dy1, dx1));
                    angle = std::abs(angle * 180.0 / M_PI);
                    angle = std::min(angle, 360.0 - angle);
                    if (angle > 180) angle = 360 - angle;

                    if (std::abs(angle - 90) < 1.0) {
                        bends_.ninetyDegreeCount++;
                    } else if (std::abs(angle - 45) < 1.0 || std::abs(angle - 135) < 1.0) {
                        bends_.fortyFiveDegreeCount++;
                    } else {
                        bends_.otherAngleCount++;
                    }
                }
                bends_.totalCount += cornerCount - 2;
            }
        }
    }

    // Vias
    const auto& vias = board->get_vias();
    vias_.totalCount = static_cast<int>(vias.size());
    vias_.throughHoleCount = 0;
    vias_.blindCount = 0;
    vias_.buriedCount = 0;
    for (const board::Via* curr_via : vias) {
        int first_layer = curr_via->first_layer();
        int last_layer = curr_via->last_layer();
        if (first_layer == 0 && last_layer == layers_.totalCount - 1) {
            vias_.throughHoleCount++;
        } else if (first_layer == 0 || last_layer == layers_.totalCount - 1) {
            vias_.blindCount++;
        } else {
            vias_.buriedCount++;
        }
    }

    // Clearance violations (Java: DesignRulesChecker.getAllClearanceViolations over every item,
    // with the shortfall depths converted to micrometres). Java skips this block when the
    // statistics are created with includeClearanceViolations = false.
    if (include_clearance_violations) {
        const board::Communication* communication = board->communication();
        const int resolution = communication != nullptr && communication->get_resolution() > 0
            ? communication->get_resolution()
            : 1;
        const board::Unit board_unit = communication != nullptr ? communication->get_unit() : board::Unit::MIL;
        const double board_unit_to_um_factor =
            board::UnitHelper::scale(1.0, board_unit, board::Unit::UM) / resolution;
        drc::DesignRulesChecker clearance_drc(board, settings::DesignRulesCheckerSettings{});
        const auto violations_list = clearance_drc.get_all_clearance_violations();
        clearanceViolations_.totalCount = static_cast<int>(violations_list.size());
        if (!violations_list.empty()) {
            double min_violation = std::numeric_limits<double>::max();
            double max_violation = 0.0;
            double sum_violation = 0.0;
            for (const auto& cv : violations_list) {
                const double shortfall = std::max(0.0, cv->get_expected_clearance() - cv->get_actual_clearance());
                const double shortfall_um = shortfall * board_unit_to_um_factor;
                min_violation = std::min(min_violation, shortfall_um);
                max_violation = std::max(max_violation, shortfall_um);
                sum_violation += shortfall_um;
            }
            clearanceViolations_.totalViolationUm = sum_violation;
            clearanceViolations_.minViolationUm = min_violation;
            clearanceViolations_.maxViolationUm = max_violation;
            clearanceViolations_.avgViolationUm = sum_violation / static_cast<double>(violations_list.size());
        } else {
            clearanceViolations_.totalViolationUm = 0.0;
            clearanceViolations_.minViolationUm = 0.0;
            clearanceViolations_.maxViolationUm = 0.0;
            clearanceViolations_.avgViolationUm = 0.0;
        }
        clearanceViolations_.preExistingCount = board->pre_existing_clearance_violations_count;
        clearanceViolations_.routerIntroducedCount =
            std::max(0, clearanceViolations_.totalCount - board->pre_existing_clearance_violations_count);
    } else {
        clearanceViolations_.totalCount = 0;
        clearanceViolations_.preExistingCount = 0;
        clearanceViolations_.routerIntroducedCount = 0;
        clearanceViolations_.totalViolationUm = 0.0;
        clearanceViolations_.minViolationUm = 0.0;
        clearanceViolations_.maxViolationUm = 0.0;
        clearanceViolations_.avgViolationUm = 0.0;
    }

    // Difficulty. Mirrors Java BoardStatistics constructor: C = max(1, pins *
    // signal layers) and D equals C so via/bend/DRC penalties stay comparable
    // across small and large boards.
    difficulty_.pinCount = items_.pinCount;
    difficulty_.signalLayerCount = layers_.signalCount;
    difficulty_.complexityC = std::max(1, difficulty_.pinCount * difficulty_.signalLayerCount);
    difficulty_.boardAreaCm2 = board_.areaCm2;
    difficulty_.difficultyD = static_cast<float>(difficulty_.complexityC);

    // Fanout statistics for surface-mount pins.
    int total = 0;
    int escaped = 0;
    int already_connected = 0;
    for (board::Pin* curr_pin : board->get_pins()) {
        // SMD pins have a padstack on exactly one layer.
        if (curr_pin->first_layer() != curr_pin->last_layer()) {
            continue;
        }
        if (curr_pin->get_net_nos().empty()) {
            continue;
        }
        ++total;
        if (pin_is_fully_connected(curr_pin, board)) {
            ++already_connected;
        }
        if (pin_is_escaped(curr_pin, board)) {
            ++escaped;
        }
    }
    fanout_.totalSmdPins = total;
    fanout_.pinsToEscape = total - already_connected;
    fanout_.escapedCount = escaped;

    // Convert board and trace length values from the board unit to the
    // preferred unit. Mirrors the unit-conversion block in the Java
    // constructor.
    // Java: (float) Unit.scale(value, fromUnit, toUnit), i.e. value * from / to in double.
    if (requested_unit != board_unit) {
        auto scale = [&](auto& p_value) {
            p_value = static_cast<float>(board::UnitHelper::scale(p_value, board_unit, requested_unit));
        };
        scale(board_.boundingBox.x);
        scale(board_.boundingBox.y);
        scale(board_.boundingBoxLl.x);
        scale(board_.boundingBoxLl.y);
        scale(board_.size.x);
        scale(board_.size.y);
        scale(traces_.totalLength);
        scale(traces_.totalWeightedLength);
        scale(traces_.averageLength);
        scale(traces_.totalHorizontalLength);
        scale(traces_.totalVerticalLength);
        scale(traces_.totalAngledLength);
    }

    // Lower bounds for V2 optimizer score. Computed eagerly from the board
    // while we still have the board pointer.
    bounds_ = BoardStatisticsBoundsCalculator::calculate(*board);
}

std::string BoardStatistics::toString() const {
    std::ostringstream oss;
    oss << "{host: " << host_ << ", unit: " << unit_
        << ", board: {size: " << board_.size.x << "," << board_.size.y
        << ", area_cm2: " << board_.areaCm2 << "}"
        << ", layers: {total: " << layers_.totalCount << ", signal: " << layers_.signalCount << "}"
        << ", items: {total: " << items_.totalCount << ", traces: " << items_.traceCount
        << ", vias: " << items_.viaCount << "}"
        << ", traces: {count: " << traces_.totalCount << ", length: " << traces_.totalLength
        << ", length_mm: " << traces_.totalLengthMm << ", avgLength: " << traces_.averageLength
        << ", segments: " << traces_.totalSegmentCount << ", horizontal: " << traces_.totalHorizontalLength
        << ", vertical: " << traces_.totalVerticalLength << ", angled: " << traces_.totalAngledLength << "}"
        << ", connections: {max: " << connections_.maximumCount << ", incomplete: " << connections_.incompleteCount << "}"
        << ", bends: {total: " << bends_.totalCount << ", 90deg: " << bends_.ninetyDegreeCount
        << ", 45deg: " << bends_.fortyFiveDegreeCount << "}"
        << ", vias: {total: " << vias_.totalCount << ", throughHole: " << vias_.throughHoleCount << "}"
        << ", clearanceViolations: {total: " << clearanceViolations_.totalCount << "}"
        << ", difficulty: {pins: " << difficulty_.pinCount << ", layers: " << difficulty_.signalLayerCount
        << ", C: " << difficulty_.complexityC << ", D: " << difficulty_.difficultyD << "}"
        << ", fanout: {smd: " << fanout_.totalSmdPins << ", to_escape: " << fanout_.pinsToEscape
        << ", escaped: " << fanout_.escapedCount << "}"
        << "}";
    return oss.str();
}

float BoardStatistics::calculateScore(const settings::RoutingCostSettings& scoringSettings) {
    float maximumScore = getMaximumScore(scoringSettings);
    // Java unboxes the nullable weights (NullPointerException when unset); value() throws likewise.
    float penalties = connections_.incompleteCount * scoringSettings.unrouted_net_penalty.value()
        + clearanceViolations_.totalCount * scoringSettings.clearance_violation_penalty.value()
        + bends_.totalCount * scoringSettings.bend_penalty.value();
    // Use the mm-normalised trace length so that the trace-cost term is
    // comparable to the unroutedNetPenalty regardless of the DSN internal
    // coordinate resolution (mirrors Java BoardStatistics.calculateScore).
    float traceLengthForCost =
        traces_.totalLengthMm != 0.0f ? traces_.totalLengthMm : traces_.totalLength;
    float costs = static_cast<float>(traceLengthForCost * scoringSettings.default_preferred_direction_trace_cost.value()
        + vias_.totalCount * scoringSettings.via_costs.value());
    return maximumScore - penalties - costs;
}

float BoardStatistics::getMaximumScore(const settings::RoutingCostSettings& scoringSettings) {
    return static_cast<float>(connections_.maximumCount * scoringSettings.unrouted_net_penalty.value());
}

float BoardStatistics::getNormalizedScore(const settings::RoutingCostSettings& scoringSettings) {
    // Legacy score normalized to a range from zero to one thousand. Mirrors
    // Java getLegacyNormalizedScore().
    float maximumScore = getMaximumScore(scoringSettings);
    if (maximumScore <= 0.0f) {
        // Avoid division by zero and negative maximum scores (e.g. boards with
        // no connections, or boards where all nets are single-pin nets).
        return 0.0f;
    }
    return std::max(0.0f, calculateScore(scoringSettings) / maximumScore) * 1000.0f;
}

float BoardStatistics::get_legacy_normalized_score(const settings::RoutingCostSettings& scoring_settings)
{
    return getNormalizedScore(scoring_settings);
}

void BoardStatistics::ensure_difficulty()
{
    if (difficulty_.difficultyD != 0.0f)
        return;

    if (difficulty_.pinCount <= 0)
    {
        if (items_.pinCount > 0)
            difficulty_.pinCount = items_.pinCount;
        else if (pads_.totalCount > 0)
            difficulty_.pinCount = pads_.totalCount;
        else
            difficulty_.pinCount = 0;
    }

    if (difficulty_.signalLayerCount <= 0)
    {
        if (layers_.signalCount > 0)
            difficulty_.signalLayerCount = layers_.signalCount;
        else if (layers_.totalCount > 0)
            difficulty_.signalLayerCount = layers_.totalCount;
        else
            difficulty_.signalLayerCount = 0;
    }

    if (difficulty_.complexityC <= 0)
    {
        int pins   = difficulty_.pinCount;
        int layers = difficulty_.signalLayerCount;
        difficulty_.complexityC = std::max(1, pins * layers);
    }

    difficulty_.difficultyD = static_cast<float>(difficulty_.complexityC);
}

settings::RoutingCostSettings BoardStatistics::legacy_scoring_or_default(const settings::RouterSettings& settings)
{
    // Java parity: if scoring.unroutedNetPenalty is non-null, the caller has configured it;
    // otherwise fall back to the default settings. The C++ RoutingCostSettings uses optionals:
    // a default-constructed RouterSettings has all null scoring fields.
    if (settings.scoring.unrouted_net_penalty.has_value())
        return settings.scoring;
    return settings::sources::DefaultSettings::create_settings().scoring;
}

float BoardStatistics::get_router_score(const settings::RouterSettings& settings)
{
    if (settings.router_scoring.version.has_value()
        && *settings.router_scoring.version == settings::RouterScoringVersion::V2_CONTINUOUS)
    {
        return get_v2_router_score(settings.router_scoring);
    }
    return get_legacy_normalized_score(legacy_scoring_or_default(settings));
}

float BoardStatistics::get_optimizer_score(const settings::RouterSettings& settings)
{
    if (settings.optimizer_scoring.version.has_value()
        && *settings.optimizer_scoring.version == settings::OptimizerScoringVersion::V2_LOWER_BOUND)
    {
        return get_v2_optimizer_score(settings.optimizer_scoring);
    }
    return get_legacy_normalized_score(legacy_scoring_or_default(settings));
}

float BoardStatistics::get_v2_router_score(const settings::RouterScoreSettings& s)
{
    ensure_difficulty();
    double difficulty    = std::max(1.0, static_cast<double>(difficulty_.difficultyD));
    double connections   = std::max(0, connections_.maximumCount);
    double incomplete    = std::max(0, connections_.incompleteCount);
    double violation_cnt = std::max(0, clearanceViolations_.totalCount);
    double violation_depth = std::max(0.0, clearanceViolations_.totalViolationUm);

    double split            = std::min(1.0, std::max(0.0, static_cast<double>(value_or_default(s.unrouted_free_fraction, 0.5f))));
    double first_half_wt    = value_or_default(s.unrouted_first_half_weight,  1000.0f / 3.0f);
    double second_half_wt   = value_or_default(s.unrouted_second_half_weight, 2000.0f / 3.0f);

    double open_fraction = (connections > 0) ? incomplete / connections : 0.0;
    double first_half_open, second_half_open;
    if (connections <= 0)
    {
        first_half_open = 0.0;
        second_half_open = 0.0;
    }
    else if (split <= 0.0)
    {
        first_half_open = 0.0;
        second_half_open = open_fraction;
    }
    else if (split >= 1.0)
    {
        first_half_open = open_fraction;
        second_half_open = 0.0;
    }
    else
    {
        first_half_open  = std::min(1.0, std::max(0.0, (open_fraction - split) / (1.0 - split)));
        second_half_open = std::min(1.0, open_fraction / split);
    }

    double unrouted_penalty = first_half_wt * first_half_open + second_half_wt * second_half_open;
    double depth_scale = std::max(1.0, static_cast<double>(value_or_default(s.clearance_violation_depth_scale, 1000.0f)));
    double drc_penalty =
        value_or_default(s.clearance_violation_count_weight, 25.0f) * violation_cnt / difficulty
        + value_or_default(s.clearance_violation_depth_weight, 300.0f) * violation_depth / depth_scale / difficulty;

    return static_cast<float>(std::max(0.0, 1000.0 - unrouted_penalty - drc_penalty));
}

float BoardStatistics::get_v2_optimizer_score(const settings::OptimizerScoreSettings& s)
{
    ensure_difficulty();
    double difficulty         = std::max(1.0, static_cast<double>(difficulty_.difficultyD));
    double min_trace_length   = std::max(0.0, static_cast<double>(bounds_.min_trace_length_mm.value_or(0.0f)));
    double min_via_count      = std::max(0, bounds_.min_via_count.value_or(0));
    double min_bend_count     = std::max(0, bounds_.min_bend_count.value_or(0));
    double actual_trace_len   = std::max(0.0, static_cast<double>(traces_.totalLengthMm));
    double actual_via_count   = std::max(0, vias_.totalCount);
    double actual_bend_count  = std::max(0, bends_.totalCount);

    double length_floor       = std::max(0.0, static_cast<double>(value_or_default(s.length_floor, 1.0f)));
    double difficulty_floor   = std::max(1.0, static_cast<double>(value_or_default(s.difficulty_scale_floor, 1.0f)));

    double length_penalty =
        value_or_default(s.excess_wire_length_weight, 1000.0f)
        * std::max(0.0, actual_trace_len - min_trace_length)
        / std::max(min_trace_length, length_floor);
    double via_penalty =
        value_or_default(s.excess_via_weight, 2000.0f)
        * std::max(0.0, actual_via_count - min_via_count)
        / std::max(difficulty, difficulty_floor);
    double bend_penalty =
        value_or_default(s.excess_bend_weight, 500.0f)
        * std::max(0.0, actual_bend_count - min_bend_count)
        / std::max(difficulty, difficulty_floor);

    return static_cast<float>(std::max(0.0, 1000.0 - length_penalty - via_penalty - bend_penalty));
}

} // namespace scoring
} // namespace core
} // namespace freerouting