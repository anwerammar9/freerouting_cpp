#pragma once

#include <istream>
#include <memory>
#include <ostream>
#include <string>
#include <vector>

#include "designforms/specctra/BoardReadResult.h"
#include "management/BoardManager.h"
#include "management/ThreadActionListener.h"

namespace freerouting::board {
class RoutingBoard;
} // namespace freerouting::board

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::management {

/**
 * Owns the board of a routing job without any GUI: loads it from a Specctra DSN file and saves the
 * routing result as a Specctra session file. Port of the headless core of Java
 * management.HeadlessBoardManager (constructor, getRoutingBoard, replaceRoutingBoard,
 * getCurrentRoutingJob, loadFromSpecctraDsn, applyParsedBoardResult, saveAsSpecctraSessionSes).
 * The router-settings overrides and the post-load processing follow in T124b / T124c.
 */
class HeadlessBoardManager : public BoardManager
{
public:
    /** Java HeadlessBoardManager(RoutingJob); p_routing_job may be nullptr. */
    explicit HeadlessBoardManager(core::RoutingJob* p_routing_job);

    /** The routing board, or nullptr if no board was loaded. Java getRoutingBoard. */
    board::RoutingBoard* get_routing_board() const override { return board_.get(); }
    /** The board with shared ownership (for RoutingJob::board). */
    const std::shared_ptr<board::RoutingBoard>& get_shared_routing_board() const { return board_; }

    /** Java replaceRoutingBoard. */
    void replace_routing_board(std::shared_ptr<board::RoutingBoard> p_new_routing_board);

    /** Java getCurrentRoutingJob. */
    core::RoutingJob* get_current_routing_job() const override { return routing_job_; }

    /**
     * Java createBoard (320-355): the outline clearance class from p_outline_clearance_class_name (or
     * the AREA class of the default net class when it is empty), a new RoutingBoard with that outline,
     * then the copper-to-edge, hole-clearance, plane-nets and plane-as-obstacle overrides.
     */
    void create_board(const geometry::planar::IntBox& p_bounding_box, const board::LayerStructure& p_layer_structure,
        std::vector<std::shared_ptr<geometry::planar::PolylineShape>> p_outline_shapes,
        const std::string& p_outline_clearance_class_name, std::unique_ptr<rules::BoardRules> p_rules,
        std::unique_ptr<board::Communication> p_board_communication) override;

    /**
     * Reads a DSN stream with DsnReader and takes the board over (Java loadFromSpecctraDsn).
     * p_input_file_name is the job's input file name used in log messages (may be empty).
     * On Success / OutlineMissing the returned result's board has been moved into this manager.
     */
    designforms::specctra::BoardReadResult load_from_specctra_dsn(
        std::istream& p_input_stream, const std::string& p_input_file_name = {});

    /**
     * Takes the board of a parsed result over (Java applyParsedBoardResult); parse and I/O errors are
     * logged. The router-settings overrides and post-load processing are not ported yet (T124b/c).
     */
    designforms::specctra::BoardReadResult apply_parsed_board_result(
        designforms::specctra::BoardReadResult p_dsn_result, const std::string& p_input_file_name);

    /** Writes the routing result as a Specctra session file. Java saveAsSpecctraSessionSes. */
    bool save_as_specctra_session_ses(std::ostream& p_output_stream, const std::string& p_design_name);

    /**
     * Java applyRouterSettingsForLoadedBoard (784-796): sizes the job's router settings to the board,
     * applies the board-specific optimizations and then the copper-to-edge, hole-clearance,
     * plane-nets and plane-as-obstacle overrides. Called after every successful load.
     */
    void apply_router_settings_for_loaded_board();

    /**
     * Java applyImmediatePostLoadProcessing (798-808) followed by the routing-relevant part of the
     * deferred post-load processing (810-844), run synchronously: reduce the nets of route items,
     * validate the power planes and the board design, count (and warn about) the clearance
     * violations of the loaded design. Analytics, the counterpart comparison and the CRC (T204b)
     * are not ported.
     */
    void apply_post_load_processing();

    /** Java validatePowerPlanes; returns the warning text ("" when the planes are valid). */
    std::string validate_power_planes() const;

    /** Java validateBoardDesignErrors; returns the warnings it logged. */
    std::vector<std::string> validate_board_design_errors() const;

    /** Java BOARD_EDGE_CLEARANCE_CLASS_NAME. */
    static constexpr const char* BOARD_EDGE_CLEARANCE_CLASS_NAME = "board_edge";
    /** Java HOLE_EDGE_CLEARANCE_CLASS_NAME. */
    static constexpr const char* HOLE_EDGE_CLEARANCE_CLASS_NAME = "hole_edge";

    /** Java autorouterListener: notified about the autorouter thread (nullptr: none). Not owned. */
    ThreadActionListener* autorouter_listener = nullptr;

private:
    void apply_hole_clearance_override();
    int assign_hole_keepout_clearance_class(int p_hole_clearance_board_units);
    void apply_copper_to_edge_clearance_override();
    void apply_plane_nets_override();
    void apply_plane_as_obstacle_override();
    /** Java Math.round(Unit.scale(um * resolution, UM, communication.unit)) as an int. */
    int um_to_board_units(double p_um) const;

    core::RoutingJob* routing_job_;
    std::shared_ptr<board::RoutingBoard> board_;
};

} // namespace freerouting::management
