#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "core/scoring/BoardStatistics.h"
#include "board/RoutingBoard.h"
#include "board/Pin.h"
#include "board/Padstack.h"
#include "board/PolylineTrace.h"
#include "board/Layer.h"
#include "board/SearchTreeManager.h"
#include "settings/RouterSettings.h"
#include "settings/RouterScoringVersion.h"
#include "settings/OptimizerScoringVersion.h"
#include "settings/RoutingCostSettings.h"
#include "settings/sources/DefaultSettings.h"
#include "board/Unit.h"
#include "rules/BoardRules.h"
#include "core/FileFormat.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/PolygonShape.h"

using namespace freerouting::board;
using namespace freerouting::rules;
using namespace freerouting::core;
using namespace freerouting::core::scoring;
using namespace freerouting::settings;
using namespace freerouting::geometry::planar;

namespace {

/** A padstack owned by the test program: the board library of these tests does not own it. */
freerouting::board::Padstack* new_test_padstack(const std::string& p_name)
{
    static std::vector<std::unique_ptr<freerouting::board::Padstack>> padstacks;
    return padstacks.emplace_back(std::make_unique<freerouting::board::Padstack>(p_name)).get();
}

std::shared_ptr<RoutingBoard> make_test_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    layers.push_back(std::make_shared<Layer>("Inner1", false));
    layers.push_back(std::make_shared<Layer>("Inner2", false));
    LayerStructure layer_structure(layers);
    auto rules = std::make_unique<BoardRules>(layer_structure, 1);
    rules->get_nets().add("net1", 1, false);
    rules->get_nets().add("net2", 1, false);
    rules->get_nets().add("net3", 1, false);
    return std::make_shared<RoutingBoard>(IntBox(0, 0, 10000, 10000), layer_structure,
                                          std::move(rules), nullptr);
}

PolylineTrace* insert_trace_on_layer0(RoutingBoard* p_board,
                                      const std::vector<IntPoint>& p_corners,
                                      const std::vector<int>& p_nets)
{
    auto polyline = std::make_shared<Polyline>(Polyline::from_corners(p_corners));
    return p_board->insert_trace_without_cleaning(polyline, 0, 50, p_nets, 1,
                                                  FixedState::NOT_FIXED);
}

Pin* insert_smd_pin(RoutingBoard* p_board, const IntPoint& p_center, const std::vector<int>& p_nets)
{
    auto* pin = new Pin(7, 1, p_nets, 1, p_board->generate_item_id(), FixedState::NOT_FIXED,
                        p_board);
    pin->set_center(p_center);
    auto* padstack = new_test_padstack("p1");
    padstack->set_from_layer(0);
    padstack->set_to_layer(0);
    padstack->add_shape(0, std::make_unique<PolygonShape>(std::vector<IntPoint>{
                               {-50, -50}, {50, -50}, {50, 50}, {-50, 50}}));
    pin->set_padstack(padstack);
    pin->set_bounding_box(IntBox(p_center.x - 50, p_center.y - 50, p_center.x + 50,
                                 p_center.y + 50));
    p_board->get_search_tree_manager()->insert(pin);
    p_board->add_item(std::unique_ptr<Pin>(pin));
    return pin;
}

} // namespace

TEST(BoardStatisticsTest, CanCreateFromBoard) {
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    layers.push_back(std::make_shared<Layer>("Inner1", false));
    layers.push_back(std::make_shared<Layer>("Vcc", false));
    LayerStructure layerStructure(layers);

    auto rules = std::make_unique<BoardRules>(layerStructure, 1);

    RoutingBoard board(
        IntBox(0, 0, 1000, 1000),
        layerStructure,
        std::move(rules)
    );

    BoardStatistics stats(&board);
    EXPECT_NE(&stats, nullptr);
}

TEST(BoardStatisticsTest, CanCreateFromDSN) {
    std::string dsnContent = R"(
(host_cad "test")
(host_version "1.0")
(layer F.Cu)
(layer B.Cu)
(layer F.Paste)
)";
    BoardStatistics stats(dsnContent, FileFormat::DSN);
    EXPECT_NE(&stats, nullptr);
}

TEST(BoardStatisticsTest, CanCreateFromSES) {
    std::string sesContent = R"(
(path F.Cu)
(path B.Cu)
(component R1 0 0 0 SMD)
)";
    BoardStatistics stats(sesContent, FileFormat::SES);
    EXPECT_NE(&stats, nullptr);
}

TEST(BoardStatisticsTest, ScoreCalculation) {
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layerStructure(layers);

    auto rules = std::make_unique<BoardRules>(layerStructure, 1);

    RoutingBoard board(
        IntBox(0, 0, 1000, 1000),
        layerStructure,
        std::move(rules)
    );

    BoardStatistics stats(&board);
    RoutingCostSettings settings = sources::DefaultSettings::create_settings().scoring;
    float score = stats.calculateScore(settings);
    EXPECT_GE(score, 0.0f);
}

TEST(BoardStatisticsTest, AreaDifficultyAndLengthMm) {
    auto board = make_test_board();
    insert_trace_on_layer0(board.get(),
                           {IntPoint(0, 0), IntPoint(200, 0), IntPoint(200, 100)},
                           {1});
    BoardStatistics stats(board.get());

    // 10000 x 10000 board in mils (default board unit) with resolution 1.
    double factor = 25.4 / 1000.0;
    double area = 10000.0 * factor * 10000.0 * factor / 100.0;
    EXPECT_NEAR(stats.board_area_cm2(), area, 0.01);
    EXPECT_NEAR(stats.total_length_mm(), 300.0f * (float)factor, 0.001);
    // 2 pins? none, so difficulty C falls back to max(1, 0 * signal layers) = 1.
    EXPECT_EQ(stats.difficulty_pin_count(), 0);
    EXPECT_EQ(stats.difficulty_signal_layer_count(), 2);
    EXPECT_EQ(stats.difficulty_complexity_c(), 1);
    EXPECT_EQ(stats.difficulty_d(), 1.0f);
}

TEST(BoardStatisticsTest, DifficultyFromPinCount) {
    auto board = make_test_board();
    insert_smd_pin(board.get(), IntPoint(200, 200), {1});
    insert_smd_pin(board.get(), IntPoint(4000, 200), {1});
    insert_smd_pin(board.get(), IntPoint(200, 6000), {3});
    insert_smd_pin(board.get(), IntPoint(4000, 6000), {3});
    BoardStatistics stats(board.get());

    EXPECT_EQ(stats.difficulty_pin_count(), 4);
    EXPECT_EQ(stats.difficulty_signal_layer_count(), 2);
    EXPECT_EQ(stats.difficulty_complexity_c(), 8);
    EXPECT_FLOAT_EQ(stats.difficulty_d(), 8.0f);
}

TEST(BoardStatisticsTest, FanoutOfSmdPins) {
    auto board = make_test_board();
    // Net 1: two SMD pins connected by a trace -> both connected and escaped.
    Pin* a = insert_smd_pin(board.get(), IntPoint(200, 200), {1});
    Pin* b = insert_smd_pin(board.get(), IntPoint(4000, 200), {1});
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    insert_trace_on_layer0(board.get(), {IntPoint(200, 200), IntPoint(4000, 200)}, {1});
    // Net 3: two isolated SMD pins -> not escaped.
    Pin* c = insert_smd_pin(board.get(), IntPoint(200, 6000), {3});
    Pin* d = insert_smd_pin(board.get(), IntPoint(4000, 6000), {3});
    ASSERT_NE(c, nullptr);
    ASSERT_NE(d, nullptr);

    BoardStatistics stats(board.get());

    EXPECT_EQ(stats.fanout_total_smd_pins(), 4);
    EXPECT_EQ(stats.fanout_escaped_count(), 2);
    EXPECT_EQ(stats.fanout_pins_to_escape(), 2);
}

TEST(BoardStatisticsTest, DsnCountsAndHost) {
    std::string dsn = R"((parser name "test") (hostCad "CadSoft") (hostVersion "v8")
(layer F.Cu)
(layer B.Cu)
(class default 10 10)
(net "n1")
(net "n2")
(wire F.Cu path)
(via 0 0)
(component R1)
)";
    BoardStatistics stats(dsn, FileFormat::DSN);

    EXPECT_EQ(stats.host().find("CadSoft, v8") != std::string::npos, true);
    EXPECT_EQ(stats.total_layers(), 2);
    EXPECT_EQ(stats.net_count(), 2);
    EXPECT_EQ(stats.net_class_count(), 1);
    EXPECT_EQ(stats.component_count(), 1);
    EXPECT_EQ(stats.trace_count(), 1);
    EXPECT_EQ(stats.via_count(), 1);
}

TEST(BoardStatisticsTest, SesLayerAndComponentCounts) {
    std::string ses = R"((path F.Cu)
(path B.Cu)
(component R1 0 0 0 SMD)
(net "n1")
(wire F.Cu path)
)";
    BoardStatistics stats(ses, FileFormat::SES);

    EXPECT_EQ(stats.total_layers(), 2);
    EXPECT_EQ(stats.component_count(), 1);
    EXPECT_EQ(stats.net_count(), 1);
    EXPECT_EQ(stats.trace_count(), 1);
}

TEST(BoardStatisticsTest, NormalizedScoreUsesMmLength) {
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto rules = std::make_unique<BoardRules>(layer_structure, 1);
    // Only net1 is registered (one 2-pin net).
    rules->get_nets().add("net1", 1, false);
    auto board = std::make_shared<RoutingBoard>(IntBox(0, 0, 10000, 10000),
                                                layer_structure, std::move(rules), nullptr);

    insert_smd_pin(board.get(), IntPoint(200, 200), {1});
    insert_smd_pin(board.get(), IntPoint(4000, 200), {1});
    insert_trace_on_layer0(board.get(), {IntPoint(200, 200), IntPoint(4000, 200)}, {1});

    BoardStatistics stats(board.get());
    RoutingCostSettings settings = sources::DefaultSettings::create_settings().scoring;

    // Java DesignRulesChecker.calculateAllIncompletes: per net (pins + conduction areas) - 1, so the
    // 2 pins of net1 need 1 connection (the trace does not count).
    EXPECT_FLOAT_EQ(stats.getMaximumScore(settings), 1.0f * *settings.unrouted_net_penalty);
    float score = stats.calculateScore(settings);
    EXPECT_GT(score, 0.0f);
    float normalized = stats.getNormalizedScore(settings);
    EXPECT_GT(normalized, 0.0f);
    EXPECT_LE(normalized, 1000.0f);
}

// Java parity: the weighted trace length uses board.clearanceValue() (clearance plus the safety
// margin 16), and the mil -> mm conversion is (float) Unit.scale(value, ...), i.e. computed in
// double. A length of 1007 rounds differently when the float is multiplied by a float factor.
TEST(BoardStatisticsTest, WeightedTraceLengthLikeJava) {
    auto board = make_test_board();
    insert_trace_on_layer0(board.get(), {IntPoint(200, 200), IntPoint(1207, 200)}, {1});

    BoardStatistics stats(board.get());
    // Half width 50 + matrix clearance + safety margin 16.
    const int clearance = board->get_rules().get_clearance_matrix().get_value(1, 1, 0);
    const float weighted_in_mil =
        static_cast<float>(1007.0 * (50 + clearance + ClearanceMatrix::clearance_safety_margin));
    EXPECT_EQ(static_cast<float>(UnitHelper::scale(weighted_in_mil, Unit::MIL, Unit::MM)),
              stats.total_weighted_trace_length());
    EXPECT_EQ(static_cast<float>(UnitHelper::scale(1007.0f, Unit::MIL, Unit::MM)), stats.total_trace_length());
}

TEST(BoardStatisticsTest, NormalizedScoreZeroForNoConnections) {
    auto board = make_test_board();
    BoardStatistics stats(board.get());
    RoutingCostSettings settings = sources::DefaultSettings::create_settings().scoring;

    // Empty board -> total items (0) - registered nets (3) is negative, the
    // same degenerate value the Java RatsNest computes. The normalisation
    // guard must clamp the result to zero.
    EXPECT_LE(stats.getMaximumScore(settings), 0.0f);
    EXPECT_FLOAT_EQ(stats.getNormalizedScore(settings), 0.0f);
}

// ---- T421: V2 router and optimizer scoring ----

TEST(BoardStatisticsTest, V2RouterScoreFullyRoutedBoardIs1000) {
    // Board with 2 pins on net1, connected by a trace → no incompletes, no DRC
    // violations. V2_CONTINUOUS router score should be 1000.
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto rules = std::make_unique<BoardRules>(layer_structure, 1);
    rules->get_nets().add("net1", 1, false);
    auto board = std::make_shared<RoutingBoard>(IntBox(0, 0, 10000, 10000),
                                                layer_structure, std::move(rules), nullptr);
    insert_smd_pin(board.get(), IntPoint(200, 200), {1});
    insert_smd_pin(board.get(), IntPoint(4000, 200), {1});
    insert_trace_on_layer0(board.get(), {IntPoint(200, 200), IntPoint(4000, 200)}, {1});

    BoardStatistics stats(board.get());

    RouterSettings router_settings;
    router_settings.router_scoring.version = RouterScoringVersion::V2_CONTINUOUS;

    float score = stats.get_router_score(router_settings);
    EXPECT_FLOAT_EQ(score, 1000.0f);
}

TEST(BoardStatisticsTest, V2RouterScoreFallsWithUnrouted) {
    // Board with 2 pins on net1, NOT connected → incompletes > 0.
    // V2_CONTINUOUS router score must be < 1000 and >= 0.
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto rules = std::make_unique<BoardRules>(layer_structure, 1);
    rules->get_nets().add("net1", 1, false);
    auto board = std::make_shared<RoutingBoard>(IntBox(0, 0, 10000, 10000),
                                                layer_structure, std::move(rules), nullptr);
    insert_smd_pin(board.get(), IntPoint(200, 200), {1});
    insert_smd_pin(board.get(), IntPoint(4000, 200), {1});
    // No trace → 1 incomplete connection.

    BoardStatistics stats(board.get());

    RouterSettings router_settings;
    router_settings.router_scoring.version = RouterScoringVersion::V2_CONTINUOUS;

    float score = stats.get_router_score(router_settings);
    EXPECT_GE(score, 0.0f);
    EXPECT_LT(score, 1000.0f);
}

TEST(BoardStatisticsTest, V2RouterScoreFallsBackToLegacyWhenVersionNotSet) {
    // No version set → must delegate to legacy (getNormalizedScore).
    auto board = make_test_board();
    insert_smd_pin(board.get(), IntPoint(200, 200), {1});
    insert_smd_pin(board.get(), IntPoint(4000, 200), {1});
    insert_trace_on_layer0(board.get(), {IntPoint(200, 200), IntPoint(4000, 200)}, {1});

    BoardStatistics stats(board.get());
    RouterSettings default_settings;  // no version → V1_LEGACY path

    float v2_score = stats.get_router_score(default_settings);
    // Legacy normalized score is in [0, 1000].
    EXPECT_GE(v2_score, 0.0f);
    EXPECT_LE(v2_score, 1000.0f);
}

TEST(BoardStatisticsTest, V2OptimizerScoreFullyOptimizedIsNear1000) {
    // Board where actual = lower bound (pins connected optimally on one layer).
    // No excess wire, no excess vias, no excess bends → score close to 1000.
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto rules = std::make_unique<BoardRules>(layer_structure, 1);
    rules->get_nets().add("net1", 1, false);
    auto board = std::make_shared<RoutingBoard>(IntBox(0, 0, 10000, 10000),
                                                layer_structure, std::move(rules), nullptr);
    // 2 pins at (200,200) and (4000,200) — straight horizontal trace = MST.
    insert_smd_pin(board.get(), IntPoint(200, 200), {1});
    insert_smd_pin(board.get(), IntPoint(4000, 200), {1});
    insert_trace_on_layer0(board.get(), {IntPoint(200, 200), IntPoint(4000, 200)}, {1});

    BoardStatistics stats(board.get());

    RouterSettings router_settings;
    router_settings.optimizer_scoring.version = OptimizerScoringVersion::V2_LOWER_BOUND;

    float score = stats.get_optimizer_score(router_settings);
    // Straight trace at MST distance → length_penalty ≈ 0, no excess vias/bends.
    EXPECT_GE(score, 900.0f);
    EXPECT_LE(score, 1000.0f);
}

TEST(BoardStatisticsTest, V2OptimizerScoreInRange) {
    // General test: V2 optimizer score is always in [0, 1000].
    auto board = make_test_board();
    insert_smd_pin(board.get(), IntPoint(200, 200), {1});
    insert_smd_pin(board.get(), IntPoint(4000, 200), {2});
    insert_trace_on_layer0(board.get(),
                           {IntPoint(200, 200), IntPoint(4000, 200), IntPoint(4000, 500)},
                           {1});

    BoardStatistics stats(board.get());

    RouterSettings router_settings;
    router_settings.optimizer_scoring.version = OptimizerScoringVersion::V2_LOWER_BOUND;

    float score = stats.get_optimizer_score(router_settings);
    EXPECT_GE(score, 0.0f);
    EXPECT_LE(score, 1000.0f);
}
// Java BoardStatistics(board, unit, includeClearanceViolations, includeConnections): the batch
// optimizer and the fanout skip the whole-board clearance check; the rest stays the same.
TEST(BoardStatisticsTest, OptionalClearanceViolationsAndConnections) {
    auto board = make_test_board();
    // Two traces of different nets crossing on layer 0: a clearance violation.
    insert_trace_on_layer0(board.get(), {IntPoint(200, 500), IntPoint(1200, 500)}, {1});
    insert_trace_on_layer0(board.get(), {IntPoint(700, 100), IntPoint(700, 900)}, {2});

    BoardStatistics full(board.get());
    BoardStatistics no_clearance(board.get(), "", false);
    BoardStatistics bare(board.get(), "", false, false);

    ASSERT_GT(full.clearance_violation_count(), 0);
    EXPECT_EQ(0, no_clearance.clearance_violation_count());
    EXPECT_EQ(0, no_clearance.clearance_violation_pre_existing_count());
    EXPECT_EQ(0, no_clearance.clearance_violation_router_introduced_count());
    EXPECT_EQ(full.maximum_connections(), no_clearance.maximum_connections());
    EXPECT_EQ(full.incomplete_connections(), no_clearance.incomplete_connections());

    EXPECT_EQ(0, bare.clearance_violation_count());
    EXPECT_EQ(0, bare.maximum_connections());
    EXPECT_EQ(0, bare.incomplete_connections());

    for (const BoardStatistics* stats : {&no_clearance, &bare}) {
        EXPECT_EQ(full.via_total_count(), stats->via_total_count());
        EXPECT_EQ(full.total_weighted_trace_length(), stats->total_weighted_trace_length());
        EXPECT_EQ(full.total_trace_length(), stats->total_trace_length());
    }
}
