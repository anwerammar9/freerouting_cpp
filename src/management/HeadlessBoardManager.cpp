#include "management/HeadlessBoardManager.h"

#include "board/RoutingBoard.h"

#include <algorithm>
#include <cmath>
#include <charconv>
#include <typeinfo>
#include <vector>

#include "board/BoardOutline.h"
#include "board/Communication.h"
#include "board/ObstacleArea.h"
#include "settings/ProfileSettings.h"
#include "drc/DesignRulesChecker.h"
#include "board/Via.h"
#include "board/PolylineTrace.h"
#include "board/Pin.h"
#include "board/Package.h"
#include "board/ConductionArea.h"
#include "board/Component.h"
#include "board/SearchTreeManager.h"
#include "board/Unit.h"
#include "core/RoutingJob.h"
#include "designforms/specctra/DsnReader.h"
#include "designforms/specctra/SessionWriter.h"
#include "geometry/planar/CircleArea.h"
#include "logger/FRLogger.h"
#include "rules/BoardRules.h"
#include "rules/ClearanceMatrix.h"
#include "rules/DefaultItemClearanceClasses.h"
#include "rules/Net.h"
#include "rules/NetClass.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::management {

namespace bread = designforms::specctra::board_read_result;

HeadlessBoardManager::HeadlessBoardManager(core::RoutingJob* p_routing_job)
    : routing_job_(p_routing_job)
{
}

void HeadlessBoardManager::replace_routing_board(std::shared_ptr<board::RoutingBoard> p_new_routing_board)
{
    board_ = std::move(p_new_routing_board);
}

designforms::specctra::BoardReadResult HeadlessBoardManager::load_from_specctra_dsn(
    std::istream& p_input_stream, const std::string& p_input_file_name)
{
    logger::FRLogger::instance().info(
        "Loading board file" + (p_input_file_name.empty() ? std::string() : " '" + p_input_file_name + "'") + "...");
    designforms::specctra::BoardReadResult dsn_result =
        designforms::specctra::DsnReader::read_board(p_input_stream, p_input_file_name);
    return apply_parsed_board_result(std::move(dsn_result), p_input_file_name);
}

designforms::specctra::BoardReadResult HeadlessBoardManager::apply_parsed_board_result(
    designforms::specctra::BoardReadResult p_dsn_result, const std::string& /*p_input_file_name*/)
{
    if (auto* success = std::get_if<bread::Success>(&p_dsn_result))
    {
        board_ = std::move(success->board);
    }
    else if (auto* outline_missing = std::get_if<bread::OutlineMissing>(&p_dsn_result))
    {
        board_ = std::move(outline_missing->board);
    }
    else if (const auto* io_error = std::get_if<bread::IoError>(&p_dsn_result))
    {
        logger::FRLogger::instance().error("There was an IO error while reading board file: " + io_error->cause);
        return p_dsn_result;
    }
    else if (const auto* parse_error = std::get_if<bread::ParseError>(&p_dsn_result))
    {
        logger::FRLogger::instance().error("There was a parse error while reading board file at '"
            + parse_error->location + "': " + parse_error->detail);
        return p_dsn_result;
    }
    apply_router_settings_for_loaded_board();
    apply_post_load_processing();
    return p_dsn_result;
}

namespace {

/** Java Double.toString for the info/debug messages (integral values keep their ".0"). */
std::string java_double_text(double p_value)
{
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), p_value);
    std::string text(buffer, result.ptr);
    if (text.find_first_of(".eEn") == std::string::npos)
    {
        text += ".0";
    }
    return text;
}

int default_area_class_no(board::RoutingBoard& p_board)
{
    return p_board.mutable_rules().get_default_net_class()->get_default_item_clearance_classes().get(
        rules::ItemClass::AREA);
}

} // namespace

void HeadlessBoardManager::create_board(const geometry::planar::IntBox& p_bounding_box,
    const board::LayerStructure& p_layer_structure,
    std::vector<std::shared_ptr<geometry::planar::PolylineShape>> p_outline_shapes,
    const std::string& p_outline_clearance_class_name, std::unique_ptr<rules::BoardRules> p_rules,
    std::unique_ptr<board::Communication> p_board_communication)
{
    if (board_ != nullptr)
    {
        // Java routingJob.logWarning (a NullPointerException there without a job).
        logger::FRLogger::instance().warn(" BoardHandling.create_board: board already created");
    }
    int outline_cl_class_no = 0;
    if (p_rules != nullptr)
    {
        // Java: outlineClearanceClassName != null; the C++ passes "" for null (as BoardParserCallback).
        if (!p_outline_clearance_class_name.empty())
        {
            outline_cl_class_no =
                std::max(p_rules->get_clearance_matrix().get_no(p_outline_clearance_class_name), 0);
        }
        else
        {
            outline_cl_class_no =
                p_rules->get_default_net_class()->get_default_item_clearance_classes().get(rules::ItemClass::AREA);
        }
    }
    board_ = std::make_shared<board::RoutingBoard>(p_bounding_box, p_layer_structure, std::move(p_rules), nullptr);
    board_->adopt_communication(std::move(p_board_communication));
    // Java's RoutingBoard constructor inserts the outline (the first item); the C++ constructor does not.
    board_->insert_outline(std::move(p_outline_shapes), outline_cl_class_no);
    apply_copper_to_edge_clearance_override();
    apply_hole_clearance_override();
    apply_plane_nets_override();
    apply_plane_as_obstacle_override();
}

void HeadlessBoardManager::apply_router_settings_for_loaded_board()
{
    if (board_ == nullptr || routing_job_ == nullptr)
    {
        return;
    }
    settings::RouterSettings& router_settings = routing_job_->router_settings;
    const int board_layer_count = board_->get_layer_count();
    if (router_settings.get_layer_count() != board_layer_count)
    {
        router_settings.set_layer_count(board_layer_count);
    }
    router_settings.apply_board_specific_optimizations(*board_);
    apply_copper_to_edge_clearance_override();
    apply_hole_clearance_override();
    apply_plane_nets_override();
    apply_plane_as_obstacle_override();
}

int HeadlessBoardManager::um_to_board_units(double p_um) const
{
    const board::Communication* communication = board_->communication();
    const int board_resolution = std::max(1, communication != nullptr ? communication->get_resolution() : 1);
    const board::Unit board_unit = communication != nullptr ? communication->get_unit() : board::Unit::MIL;
    // Java (int) Math.round(double): floor(x + 0.5), then the long is narrowed to int.
    const double scaled = board::UnitHelper::scale(p_um * board_resolution, board::Unit::UM, board_unit);
    return static_cast<int>(static_cast<long long>(std::floor(scaled + 0.5)));
}

void HeadlessBoardManager::apply_hole_clearance_override()
{
    if (board_ == nullptr || routing_job_ == nullptr || !routing_job_->router_settings.hole_clearance_um)
    {
        return;
    }
    const double configured_clearance_um = *routing_job_->router_settings.hole_clearance_um;
    if (configured_clearance_um < 0)
    {
        logger::FRLogger::instance().warn("Ignoring router.hole_clearance_um because it is negative: "
                                          + java_double_text(configured_clearance_um));
        return;
    }

    const int configured_clearance_board_units = um_to_board_units(configured_clearance_um);
    rules::BoardRules& board_rules = board_->mutable_rules();
    const bool changed = configured_clearance_board_units != board_rules.get_hole_clearance();
    board_rules.set_hole_clearance(configured_clearance_board_units);
    int hole_keepouts = 0;
    if (configured_clearance_board_units > 0)
    {
        hole_keepouts = assign_hole_keepout_clearance_class(configured_clearance_board_units);
    }
    if (changed || hole_keepouts > 0)
    {
        // Tree shapes are precalculated at insert time; the items loaded before the override must be
        // re-inserted so their obstacle shapes include the drill-hole inflation.
        board_->search_tree_manager().reinsert_tree_items();
    }

    if (configured_clearance_board_units > 0)
    {
        logger::FRLogger::instance().info(
            "Applied drill-hole clearance override: " + java_double_text(configured_clearance_um) + " um ("
            + std::to_string(configured_clearance_board_units) + " board units)"
            + (hole_keepouts > 0 ? ", " + std::to_string(hole_keepouts) + " hole keepouts reclassified." : "."));
    }
}

int HeadlessBoardManager::assign_hole_keepout_clearance_class(int p_hole_clearance_board_units)
{
    rules::ClearanceMatrix& matrix = board_->mutable_rules().get_clearance_matrix();
    std::vector<board::ObstacleArea*> hole_keepouts;
    for (board::Item* item : board_->get_items())
    {
        // Java: item.getClass() == ObstacleArea.class (no subclasses).
        if (item == nullptr || typeid(*item) != typeid(board::ObstacleArea))
        {
            continue;
        }
        auto* keepout = static_cast<board::ObstacleArea*>(item);
        // Package keepouts belong to a component; a circular one is a drilled hole in the footprint
        // (the only way KiCad expresses NPTH in DSN). The C++ Circle is a Shape; a Java Circle area is
        // held as a CircleArea.
        if (keepout->get_component_no() > 0
            && std::dynamic_pointer_cast<geometry::planar::CircleArea>(keepout->get_area()) != nullptr)
        {
            hole_keepouts.push_back(keepout);
        }
    }
    if (hole_keepouts.empty())
    {
        return 0;
    }
    int hole_edge_class_no = matrix.get_no(HOLE_EDGE_CLEARANCE_CLASS_NAME);
    if (hole_edge_class_no < 0)
    {
        matrix.append_class(HOLE_EDGE_CLEARANCE_CLASS_NAME);
        hole_edge_class_no = matrix.get_no(HOLE_EDGE_CLEARANCE_CLASS_NAME);
    }
    if (hole_edge_class_no < 0)
    {
        logger::FRLogger::instance().warn(
            "Unable to create/find the hole_edge clearance class for the hole clearance override.");
        return 0;
    }
    const int area_class_no = default_area_class_no(*board_);
    for (int layer = 0; layer < matrix.get_layer_count(); ++layer)
    {
        for (int class_no = 1; class_no < matrix.get_class_count(); ++class_no)
        {
            // Never reduce an existing requirement: hole clearance is a floor on top of the normal
            // copper clearance the keepout would otherwise get.
            const int value =
                std::max(p_hole_clearance_board_units, matrix.get_value(area_class_no, class_no, layer, false));
            matrix.set_value(hole_edge_class_no, class_no, layer, value);
            matrix.set_value(class_no, hole_edge_class_no, layer, value);
        }
    }
    int reclassified = 0;
    for (board::ObstacleArea* keepout : hole_keepouts)
    {
        if (keepout->get_clearance_class() != hole_edge_class_no)
        {
            keepout->set_clearance_class(hole_edge_class_no);
            keepout->clear_derived_data();
            ++reclassified;
        }
    }
    return reclassified;
}

void HeadlessBoardManager::apply_copper_to_edge_clearance_override()
{
    if (board_ == nullptr || routing_job_ == nullptr
        || !routing_job_->router_settings.copper_to_edge_clearance_um)
    {
        return;
    }
    const double configured_clearance_um = *routing_job_->router_settings.copper_to_edge_clearance_um;
    if (configured_clearance_um < 0)
    {
        logger::FRLogger::instance().warn("Ignoring router.copper_to_edge_clearance_um because it is negative: "
                                          + java_double_text(configured_clearance_um));
        return;
    }

    board::BoardOutline* outline = board_->get_outline();
    if (outline == nullptr)
    {
        logger::FRLogger::instance().warn(
            "Ignoring router.copper_to_edge_clearance_um because the board outline is unavailable.");
        return;
    }

    const int area_class_no = default_area_class_no(*board_);
    const bool uses_fallback_outline_class = outline->get_clearance_class() == area_class_no;
    const bool uses_default_edge_clearance_value =
        std::abs(configured_clearance_um - settings::sources::DefaultSettings::DEFAULT_COPPER_TO_EDGE_CLEARANCE_UM)
        < 1e-9;
    // Keep explicit DSN outline-clearance classes untouched when only the global default is active.
    if (uses_default_edge_clearance_value && !uses_fallback_outline_class)
    {
        return;
    }

    const int configured_clearance_board_units = um_to_board_units(configured_clearance_um);

    rules::ClearanceMatrix& matrix = board_->mutable_rules().get_clearance_matrix();
    int board_edge_class_no = matrix.get_no(BOARD_EDGE_CLEARANCE_CLASS_NAME);
    if (board_edge_class_no < 0)
    {
        matrix.append_class(BOARD_EDGE_CLEARANCE_CLASS_NAME);
        board_edge_class_no = matrix.get_no(BOARD_EDGE_CLEARANCE_CLASS_NAME);
    }
    if (board_edge_class_no < 0)
    {
        logger::FRLogger::instance().warn(
            "Unable to create/find the board_edge clearance class for copper-to-edge override.");
        return;
    }

    for (int layer = 0; layer < matrix.get_layer_count(); ++layer)
    {
        for (int class_no = 1; class_no < matrix.get_class_count(); ++class_no)
        {
            matrix.set_value(board_edge_class_no, class_no, layer, configured_clearance_board_units);
            matrix.set_value(class_no, board_edge_class_no, layer, configured_clearance_board_units);
        }
    }

    board_->search_tree_manager().remove(outline);
    outline->set_clearance_class(board_edge_class_no);
    outline->clear_derived_data();
    board_->search_tree_manager().insert(outline);

    logger::FRLogger::instance().debug("Applied copper-to-edge clearance override: "
                                       + java_double_text(configured_clearance_um) + " um ("
                                       + std::to_string(configured_clearance_board_units) + " board units).");
}

void HeadlessBoardManager::apply_plane_nets_override()
{
    if (board_ == nullptr || routing_job_ == nullptr || !routing_job_->router_settings.plane_nets)
    {
        return;
    }
    for (const std::string& net_name : *routing_job_->router_settings.plane_nets)
    {
        // Java isBlank(): empty or only whitespace; the lookup uses trim().
        const auto first = net_name.find_first_not_of(" \t\n\r\f\v");
        if (first == std::string::npos)
        {
            continue;
        }
        const auto last = net_name.find_last_not_of(" \t\n\r\f\v");
        const std::string trimmed = net_name.substr(first, last - first + 1);
        for (rules::Net* net : board_->mutable_rules().get_nets().get_all_by_name(trimmed))
        {
            if (!net->contains_plane())
            {
                net->set_contains_plane(true);
                logger::FRLogger::instance().info("Configured net '" + net->get_name()
                                                  + "' as a power plane net via router.plane_nets.");
            }
        }
    }
}

void HeadlessBoardManager::apply_plane_as_obstacle_override()
{
    if (board_ == nullptr || routing_job_ == nullptr || !routing_job_->router_settings.plane_as_obstacle)
    {
        return;
    }
    const bool as_obstacle = *routing_job_->router_settings.plane_as_obstacle;
    board_->change_plane_as_obstacle(as_obstacle);
    logger::FRLogger::instance().debug(std::string("Applied plane_as_obstacle override: ")
                                       + (as_obstacle ? "true" : "false"));
}

namespace {

/** Java: comp.getPackage().getPin(pin.pinIndex).name, or the pin index when unavailable. */
std::string pin_display_name(const board::Pin& p_pin, const board::Component* p_component)
{
    if (p_component != nullptr && p_component->get_package() != nullptr
        && p_pin.get_pin_no() < p_component->get_package()->pin_count())
    {
        const board::Package::Pin* package_pin = p_component->get_package()->get_pin(p_pin.get_pin_no());
        if (package_pin != nullptr)
        {
            return package_pin->name;
        }
    }
    return std::to_string(p_pin.get_pin_no());
}

/** Java conductionAreasOverlap: some convex pieces intersect with dimension 2. */
bool conduction_areas_overlap(const board::ConductionArea& p_area1, const board::ConductionArea& p_area2)
{
    const auto area1 = p_area1.get_area();
    const auto area2 = p_area2.get_area();
    if (area1 == nullptr || area2 == nullptr)
    {
        return false;
    }
    for (const auto& piece1 : area1->split_to_convex())
    {
        for (const auto& piece2 : area2->split_to_convex())
        {
            // Java tests intersects() first as a fast path; the 2-dimensional intersection decides.
            const std::unique_ptr<geometry::planar::TileShape> intersection =
                geometry::planar::TileShape::intersection_of(*piece1, *piece2);
            if (intersection != nullptr && !intersection->is_empty() && intersection->dimension() == 2)
            {
                return true;
            }
        }
    }
    return false;
}

} // namespace

void HeadlessBoardManager::apply_post_load_processing()
{
    if (board_ == nullptr)
    {
        return;
    }
    // Java applyImmediatePostLoadProcessing.
    board_->reduce_nets_of_route_items();
    validate_power_planes();
    validate_board_design_errors();

    // Java scheduleDeferredPostLoadProcessing (a virtual thread there; synchronous here): the
    // full-board DRC of the loaded design.
    drc::DesignRulesChecker drc(board_.get(), settings::DesignRulesCheckerSettings{});
    const auto violations = drc.get_all_clearance_violations();
    board_->pre_existing_clearance_violations_count = static_cast<int>(violations.size());
    if (violations.empty())
    {
        return;
    }
    // Java warnPreExistingClearanceViolations.
    std::vector<std::string> net_names;
    std::vector<std::string> item_descriptors;
    auto add_unique = [](std::vector<std::string>& p_list, const std::string& p_value) {
        if (std::find(p_list.begin(), p_list.end(), p_value) == p_list.end())
        {
            p_list.push_back(p_value);
        }
    };
    auto collect = [&](const board::Item* p_item) {
        if (p_item == nullptr)
        {
            return;
        }
        for (int net_no : p_item->get_net_nos())
        {
            const rules::Net* net = board_->get_rules().get_nets().get(net_no);
            if (net != nullptr && net->get_name().find_first_not_of(" \t\n\r\f\v") != std::string::npos)
            {
                add_unique(net_names, net->get_name());
            }
        }
        if (const auto* pin = item_cast<board::Pin>(p_item))
        {
            const board::Component* component =
                board_->components() != nullptr ? board_->components()->get(pin->get_component_no()) : nullptr;
            add_unique(item_descriptors,
                       (component != nullptr ? component->get_name() : std::string("?")) + "."
                           + pin_display_name(*pin, component));
        }
        else
        {
            // Java getClass().getSimpleName().
            std::string type_name = "Item";
            if (item_cast<board::Via>(p_item) != nullptr) type_name = "Via";
            else if (item_cast<board::PolylineTrace>(p_item) != nullptr) type_name = "PolylineTrace";
            else if (item_cast<board::ConductionArea>(p_item) != nullptr) type_name = "ConductionArea";
            else if (dynamic_cast<const board::BoardOutline*>(p_item) != nullptr) type_name = "BoardOutline";
            else if (dynamic_cast<const board::ObstacleArea*>(p_item) != nullptr) type_name = "ObstacleArea";
            add_unique(item_descriptors, type_name + "#" + std::to_string(p_item->get_id()));
        }
    };
    for (const auto& violation : violations)
    {
        collect(violation->get_first_item());
        collect(violation->get_second_item());
    }
    auto join = [](const std::vector<std::string>& p_list) {
        std::string text;
        for (std::size_t i = 0; i < p_list.size(); ++i)
        {
            text += (i > 0 ? ", " : "") + p_list[i];
        }
        return text;
    };
    logger::FRLogger::instance().warn(
        "Design Warning: Board has " + std::to_string(violations.size())
        + " pre-existing clearance violation(s) in the loaded design (before routing). These violations must be"
          " fixed in the EDA tool to ensure correct routing.\n  Nets involved ("
        + std::to_string(net_names.size()) + "): " + (net_names.empty() ? "(none)" : join(net_names))
        + "\n  Items involved (" + std::to_string(item_descriptors.size())
        + "): " + (item_descriptors.empty() ? "(none)" : join(item_descriptors)));
}

std::string HeadlessBoardManager::validate_power_planes() const
{
    // Port of Java validatePowerPlanes.
    if (board_ == nullptr)
    {
        return {};
    }
    bool validation_failed = false;
    std::vector<std::string> violations;
    const board::LayerStructure& layer_structure = board_->get_layer_structure();
    std::vector<board::ConductionArea*> conduction_areas;
    for (board::Item* item : board_->get_items())
    {
        if (auto* area = item_cast<board::ConductionArea>(item))
        {
            conduction_areas.push_back(area);
        }
    }
    const std::vector<board::Trace*> traces = board_->get_traces();
    for (int i = 0; i < board_->get_layer_count(); ++i)
    {
        const auto& layer = layer_structure.get_layer(i);
        if (layer->is_signal)
        {
            continue;
        }
        // 1. Signal wires/traces on the plane layer.
        long long trace_count = 0;
        for (board::Trace* trace : traces)
        {
            if (trace->get_layer() == i)
            {
                ++trace_count;
            }
        }
        if (trace_count > 0)
        {
            validation_failed = true;
            violations.push_back("- Dedicated power layer '" + layer->name + "' contains "
                                 + std::to_string(trace_count) + " signal wire(s)/trace(s).");
        }
        // 2. At least one conduction area.
        std::vector<board::ConductionArea*> layer_areas;
        for (board::ConductionArea* area : conduction_areas)
        {
            if (area->get_layer() == i)
            {
                layer_areas.push_back(area);
            }
        }
        if (layer_areas.empty())
        {
            validation_failed = true;
            violations.push_back("- Dedicated power layer '" + layer->name + "' has no conduction areas defined.");
        }
        // 3. Overlapping conduction areas.
        auto net_names = [this](const board::ConductionArea* p_area) {
            std::string text;
            for (int k = 0; k < p_area->net_count(); ++k)
            {
                const int net_no = p_area->get_net_no(k);
                const rules::Net* net = board_->get_rules().get_nets().get(net_no);
                text += (k > 0 ? ", " : "") + (net != nullptr ? net->get_name() : std::to_string(net_no));
            }
            return text;
        };
        for (std::size_t j = 0; j < layer_areas.size(); ++j)
        {
            for (std::size_t k = j + 1; k < layer_areas.size(); ++k)
            {
                if (conduction_areas_overlap(*layer_areas[j], *layer_areas[k]))
                {
                    validation_failed = true;
                    violations.push_back("- Dedicated power layer '" + layer->name
                                         + "' has overlapping conduction areas: Area (ID "
                                         + std::to_string(layer_areas[j]->get_id()) + ", Net(s): ["
                                         + net_names(layer_areas[j]) + "]) and Area (ID "
                                         + std::to_string(layer_areas[k]->get_id()) + ", Net(s): ["
                                         + net_names(layer_areas[k]) + "]) overlap.");
                }
            }
        }
    }
    if (!validation_failed)
    {
        return {};
    }
    std::string text = "Power-plane validation failed:\n";
    for (const std::string& violation : violations)
    {
        text += violation + "\n";
    }
    text += "\nProper Definition and Best Practices for Power Planes:\n"
            "1. What Belongs on a Power Plane:\n"
            "   - Solid Copper Pours: A single, uninterrupted sheet of copper assigned to one voltage (e.g., +3.3V).\n"
            "   - Split Planes: Multiple distinct voltage zones divided by thin isolation gaps (puzzle pieces).\n"
            "   - Vias and Anti-Pads: Plated holes passing through the board, surrounded by circular voids "
            "(anti-pads) to prevent shorting.\n"
            "   - Thermal Reliefs: Spoked connections for vias or pins that connect to the plane, facilitating "
            "soldering.\n"
            "2. Why Signal Wires/Traces are Banned:\n"
            "   - Destroyed Return Paths: High-speed signals on adjacent layers couple to the solid plane "
            "below/above as return paths. Crossing a trace gap detours return currents, causing severe EMI and "
            "signal integrity issues.\n"
            "   - Compromised Power Delivery: Power planes should provide the lowest impedance path. Routing "
            "traces chops up the copper, creating bottleneck restrictions and voltage drops.\n";
    logger::FRLogger::instance().warn(text);
    return text;
}

std::vector<std::string> HeadlessBoardManager::validate_board_design_errors() const
{
    // Port of Java validateBoardDesignErrors.
    std::vector<std::string> warnings;
    if (board_ == nullptr)
    {
        return warnings;
    }
    const board::BoardOutline* outline = static_cast<const board::RoutingBoard&>(*board_).get_outline();
    if (outline == nullptr || outline->shape_count() == 0)
    {
        warnings.push_back("Design Error: Board outline is missing. Routing without a defined board boundary may"
                           " lead to unconstrained routing or DRC issues.");
        logger::FRLogger::instance().warn(warnings.back());
        return warnings;
    }
    for (board::Pin* pin : board_->get_pins())
    {
        const geometry::planar::IntPoint& center = pin->get_center();
        if (!outline->contains(center))
        {
            const board::Component* component =
                board_->components() != nullptr ? board_->components()->get(pin->get_component_no()) : nullptr;
            warnings.push_back("Design Error: Component '"
                               + (component != nullptr ? component->get_name() : std::string("Unknown"))
                               + "' pin '" + pin_display_name(*pin, component) + "' (ID "
                               + std::to_string(pin->get_id()) + ") is outside board outline at "
                               + center.to_string() + ".");
            logger::FRLogger::instance().warn(warnings.back());
        }
    }
    return warnings;
}

bool HeadlessBoardManager::save_as_specctra_session_ses(std::ostream& p_output_stream, const std::string& p_design_name)
{
    if (board_ == nullptr)
    {
        logger::FRLogger::instance().error("unable to write session file: no board loaded");
        return false;
    }
    designforms::specctra::SessionWriter::write(*board_, p_output_stream, p_design_name);
    if (!p_output_stream.good())
    {
        logger::FRLogger::instance().error("unable to write session file");
        return false;
    }
    // Java: originalBoardChecksum = calculateCrc32() (needs the DSN writer, T204c).
    return true;
}

} // namespace freerouting::management
