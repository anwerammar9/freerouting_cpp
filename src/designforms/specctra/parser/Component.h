#pragma once

#include <string>

#include <optional>

#include "designforms/specctra/parser/ComponentPlacement.h"
#include "designforms/specctra/parser/ScopeKeyword.h"

namespace freerouting::board {
class Component;
class ObstacleArea;
class RoutingBoard;
} // namespace freerouting::board

namespace freerouting::designforms::specctra::parser {

class WriteScopeParameter;

class IJFlexScanner;

/**
 * Reads a (component <image> (place ...) ...) scope of the placement scope. Port of the read part of
 * Java parser.Component; the placements are inserted by Network.insertComponents (T115).
 */
class Component : public ScopeKeyword
{
public:
    Component() : ScopeKeyword("component") {}

    /** Appends the placement to p_par.placement_list. Java Component.readScope(ReadScopeParameter). */
    bool read_scope(ReadScopeParameter& p_par) const override;

    /** Reads the component scope after the keyword; nullopt on error. Used also by the session reader. */
    static std::optional<ComponentPlacement> read_component_scope(IJFlexScanner& p_scanner);

    static std::optional<ComponentPlacement::ComponentLocation> read_place_scope(IJFlexScanner& p_scanner);
    static std::optional<ComponentPlacement::ItemClearanceInfo> read_item_clearance_info(IJFlexScanner& p_scanner);
    static bool read_lock_type(IJFlexScanner& p_scanner);

    /** Writes the (place ...) scope of p_component. Java Component.writeScope. */
    static void write_scope(WriteScopeParameter& p_par, const board::Component& p_component);

private:
    /** Java Component.writePinInfo. */
    static void write_pin_info(WriteScopeParameter& p_par, const board::Component& p_component, int p_pin_index);
    /** Java Component.writeKeepoutInfos. */
    static void write_keepout_infos(WriteScopeParameter& p_par, const board::Component& p_component);
    /** Java Component.getKeepout: the obstacle area of the component with p_name, or nullptr. */
    static const board::ObstacleArea* get_keepout(
        const board::RoutingBoard& p_board, int p_component_id, const std::string& p_name);
};

} // namespace freerouting::designforms::specctra::parser
