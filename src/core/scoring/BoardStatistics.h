#pragma once

#include <string>
#include <vector>
#include <memory>
#include <cstdint>

#include "board/RoutingBoard.h"
#include "core/scoring/BoardStatisticsBounds.h"
#include "settings/RouterSettings.h"
#include "settings/RoutingCostSettings.h"
#include "core/FileFormat.h"
#include "geometry/planar/Point.h"

namespace freerouting {
namespace settings {
class Json;
}
namespace board {
class Item;
class Trace;
class Via;
class PolylineTrace;
class ConductionArea;
class Pin;
class ComponentOutline;
class DrillItem;
} // namespace board
} // namespace freerouting

namespace freerouting {
namespace core {
namespace scoring {

// Sub-struct mirrors Java BoardStatisticsBoard
struct BoardStatisticsBoard {
    /**
     * Java Rectangle2D.Float(ur.x, ur.y, ll.x, ll.y): x/y hold the upper-right corner and Java's "width"/"height"
     * the lower-left corner (boundingBoxLl here); Gson writes them as bounding_box {x, y, width, height}.
     */
    geometry::planar::FloatPoint boundingBox = {0, 0};
    geometry::planar::FloatPoint boundingBoxLl = {0, 0};
    /** Java Rectangle2D.Float(0, 0, |ll.x - ur.x|, |ll.y - ur.y|): x = width, y = height. */
    geometry::planar::FloatPoint size = {0, 0};
    float areaCm2 = 0;
};

// Sub-struct mirrors Java BoardStatisticsLayers
struct BoardStatisticsLayers {
    int totalCount = 0;
    int signalCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsItems
struct BoardStatisticsItems {
    int totalCount = 0;
    int traceCount = 0;
    int viaCount = 0;
    int conductionAreaCount = 0;
    int drillItemCount = 0;
    int pinCount = 0;
    int componentOutlineCount = 0;
    int otherCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsComponents
struct BoardStatisticsComponents {
    int totalCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsPads
struct BoardStatisticsPads {
    int totalCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsNets
struct BoardStatisticsNets {
    int totalCount = 0;
    int classCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsConnections
struct BoardStatisticsConnections {
    int maximumCount = 0;
    int incompleteCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsTraces
struct BoardStatisticsTraces {
    int totalCount = 0;
    float totalLength = 0;
    float totalLengthMm = 0;
    float averageLength = 0;
    int totalSegmentCount = 0;
    float totalHorizontalLength = 0;
    float totalVerticalLength = 0;
    float totalAngledLength = 0;
    float totalWeightedLength = 0;
};

// Sub-struct mirrors Java BoardStatisticsBends
struct BoardStatisticsBends {
    int totalCount = 0;
    int ninetyDegreeCount = 0;
    int fortyFiveDegreeCount = 0;
    int otherAngleCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsVias
struct BoardStatisticsVias {
    int totalCount = 0;
    int throughHoleCount = 0;
    int blindCount = 0;
    int buriedCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsClearanceViolations
struct BoardStatisticsClearanceViolations {
    int totalCount = 0;
    /** Sum of clearance-violation depths in micrometres. Java totalViolationUm. */
    double totalViolationUm = 0.0;
    /** Java minViolationUm / maxViolationUm / avgViolationUm. */
    double minViolationUm = 0.0;
    double maxViolationUm = 0.0;
    double avgViolationUm = 0.0;
    /** Java preExistingCount / routerIntroducedCount (the board's post-load DRC count). */
    int preExistingCount = 0;
    int routerIntroducedCount = 0;
};

// Sub-struct mirrors Java BoardStatisticsDifficulty
struct BoardStatisticsDifficulty {
    int pinCount = 0;
    int signalLayerCount = 0;
    int complexityC = 0;
    float boardAreaCm2 = 0;
    float difficultyD = 0;
};

// Sub-struct mirrors Java BoardStatisticsFanout
struct BoardStatisticsFanout {
    int totalSmdPins = 0;
    int pinsToEscape = 0;
    int escapedCount = 0;
};

class BoardStatistics
{
public:
    BoardStatistics();
    ~BoardStatistics();

    /**
     * Gson fromJson(json, BoardStatistics.class) for the BenchmarkScoreCalculator: fills the fields from their
     * @SerializedName keys; missing or null values keep the defaults (0 for Java's null Integer/Float).
     * Board bounding box / size (Rectangle2D) are not read. Throws std::runtime_error on a value of the
     * wrong JSON type, like Gson's JsonSyntaxException.
     */
    static BoardStatistics from_json(const settings::Json& p_json);

    /**
     * GsonProvider.GSON.toJsonTree(this): every @SerializedName key in Java's field order, floats through
     * TwoDecimalFloatAdapter ("%.2f", non-finite omitted) and null bounds omitted.
     */
    settings::Json to_json() const;
    /** Gson of a BoardStatisticsBounds (the manifest's top-level "bounds" too): null fields left out. */
    static settings::Json bounds_json(const BoardStatisticsBounds& p_bounds);
    /** Java public field bounds. */
    const BoardStatisticsBounds& bounds() const { return bounds_; }

    BoardStatistics(board::RoutingBoard* board);
    BoardStatistics(board::RoutingBoard* board, const std::string& unit);
    /**
     * Java BoardStatistics(board, unit, includeClearanceViolations[, includeConnections]): without
     * clearance violations the counts stay 0 (the batch optimizer, fanout and pass progress use
     * this: a whole-board clearance check per call would dominate their run time); without
     * connections the incomplete counts stay 0. An empty unit is Java's null (mm).
     */
    BoardStatistics(board::RoutingBoard* board, const std::string& unit, bool include_clearance_violations,
        bool include_connections = true);
    BoardStatistics(const std::string& data, FileFormat format);

    float calculateScore(const settings::RoutingCostSettings& scoringSettings);
    float getMaximumScore(const settings::RoutingCostSettings& scoringSettings);
    float getNormalizedScore(const settings::RoutingCostSettings& scoringSettings);

    /** V2/legacy router score via RouterSettings. Java getRouterScore(RouterSettings). */
    float get_router_score(const settings::RouterSettings& settings);
    /** V2/legacy optimizer score via RouterSettings. Java getOptimizerScore(RouterSettings). */
    float get_optimizer_score(const settings::RouterSettings& settings);

    /** Ensures difficulty metrics are computed from pin/layer counts. Java ensureDifficulty(). */
    void ensure_difficulty();

    std::string toString() const;

    // Accessors for sub-sections
    int totalCount() const { return items_.totalCount; }
    int traceCount() const { return items_.traceCount; }
    int viaCount() const { return items_.viaCount; }
    float board_area_cm2() const { return board_.areaCm2; }
    float total_length_mm() const { return traces_.totalLengthMm; }
    int difficulty_pin_count() const { return difficulty_.pinCount; }
    int difficulty_signal_layer_count() const { return difficulty_.signalLayerCount; }
    int difficulty_complexity_c() const { return difficulty_.complexityC; }
    float difficulty_d() const { return difficulty_.difficultyD; }
    int fanout_total_smd_pins() const { return fanout_.totalSmdPins; }
    int fanout_pins_to_escape() const { return fanout_.pinsToEscape; }
    int fanout_escaped_count() const { return fanout_.escapedCount; }
    const std::string& host() const { return host_; }
    int total_layers() const { return layers_.totalCount; }
    int net_count() const { return nets_.totalCount; }
    int net_class_count() const { return nets_.classCount; }
    int component_count() const { return components_.totalCount; }
    int trace_count() const { return traces_.totalCount; }
    int via_count() const { return vias_.totalCount; }
    const std::string& get_unit() const { return unit_; }
    const geometry::planar::FloatPoint& get_size() const { return board_.size; }
    int signal_layer_count() const { return layers_.signalCount; }
    int pad_count() const { return pads_.totalCount; }
    int maximum_connections() const { return connections_.maximumCount; }
    int incomplete_connections() const { return connections_.incompleteCount; }
    float total_trace_length() const { return traces_.totalLength; }
    float total_weighted_trace_length() const { return traces_.totalWeightedLength; }
    float average_trace_length() const { return traces_.averageLength; }
    int total_segment_count() const { return traces_.totalSegmentCount; }
    float total_horizontal_length() const { return traces_.totalHorizontalLength; }
    float total_vertical_length() const { return traces_.totalVerticalLength; }
    float total_angled_length() const { return traces_.totalAngledLength; }
    int bend_count() const { return bends_.totalCount; }
    int ninety_degree_bend_count() const { return bends_.ninetyDegreeCount; }
    int forty_five_degree_bend_count() const { return bends_.fortyFiveDegreeCount; }
    int via_total_count() const { return vias_.totalCount; }
    /**
     * Java writes stats.vias.totalCount / stats.traces.totalCount directly (BatchFanout refreshes the
     * counts of its progress statistics between full recalculations).
     */
    void set_via_and_trace_total_counts(int p_via_count, int p_trace_count)
    {
        vias_.totalCount = p_via_count;
        traces_.totalCount = p_trace_count;
    }
    int via_through_hole_count() const { return vias_.throughHoleCount; }
    int clearance_violation_count() const { return clearanceViolations_.totalCount; }
    int clearance_violation_pre_existing_count() const { return clearanceViolations_.preExistingCount; }
    int clearance_violation_router_introduced_count() const { return clearanceViolations_.routerIntroducedCount; }

private:
    void init_from_board(board::RoutingBoard* board, const std::string& unit,
        bool include_clearance_violations = true, bool include_connections = true);

    float get_legacy_normalized_score(const settings::RoutingCostSettings& scoring_settings);
    float get_v2_router_score(const settings::RouterScoreSettings& settings);
    float get_v2_optimizer_score(const settings::OptimizerScoreSettings& settings);
    static settings::RoutingCostSettings legacy_scoring_or_default(const settings::RouterSettings& settings);
    static float value_or_default(const std::optional<float>& value, float default_value)
    {
        return value.has_value() ? *value : default_value;
    }

    BoardStatisticsBoard board_;
    BoardStatisticsLayers layers_;
    BoardStatisticsItems items_;
    BoardStatisticsComponents components_;
    BoardStatisticsPads pads_;
    BoardStatisticsNets nets_;
    BoardStatisticsConnections connections_;
    BoardStatisticsTraces traces_;
    BoardStatisticsBends bends_;
    BoardStatisticsVias vias_;
    BoardStatisticsClearanceViolations clearanceViolations_;
    BoardStatisticsDifficulty difficulty_;
    BoardStatisticsFanout fanout_;
    BoardStatisticsBounds bounds_;
    std::string host_;
    std::string unit_;
};

} // namespace scoring
} // namespace core
} // namespace freerouting