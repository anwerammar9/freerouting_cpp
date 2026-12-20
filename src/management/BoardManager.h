#pragma once

#include <memory>
#include <string>
#include <vector>

namespace freerouting::board {
class Communication;
class LayerStructure;
class RoutingBoard;
} // namespace freerouting::board

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::geometry::planar {
class IntBox;
class PolylineShape;
} // namespace freerouting::geometry::planar

namespace freerouting::rules {
class BoardRules;
} // namespace freerouting::rules

namespace freerouting::management {

/**
 * Port of app.freerouting.management.BoardManager: owns the routing board of a job (the headless
 * implementation is HeadlessBoardManager). The DSN parser's BoardParserCallback has the same three
 * methods.
 */
class BoardManager
{
public:
    virtual ~BoardManager() = default;

    /** Java getRoutingBoard(): the board, or nullptr before one was created or loaded. */
    virtual board::RoutingBoard* get_routing_board() const = 0;

    /** Java createBoard: a new board with this outline, rules and communication (it replaces an old one). */
    virtual void create_board(const geometry::planar::IntBox& p_bounding_box,
        const board::LayerStructure& p_layer_structure,
        std::vector<std::shared_ptr<geometry::planar::PolylineShape>> p_outline_shapes,
        const std::string& p_outline_clearance_class_name, std::unique_ptr<rules::BoardRules> p_rules,
        std::unique_ptr<board::Communication> p_board_communication) = 0;

    /** Java getCurrentRoutingJob(): the job this manager works for (may be nullptr). */
    virtual core::RoutingJob* get_current_routing_job() const = 0;
};

} // namespace freerouting::management
