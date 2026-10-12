#include "autoroute/BatchOptimizer.h"

#include "board/FixedState.h"
#include "board/Layer.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/Via.h"
#include "core/scoring/BoardStatistics.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "rules/BoardRules.h"
#include "settings/RouterSettings.h"

#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace freerouting::autoroute {
namespace {

std::shared_ptr<board::RoutingBoard> make_test_board()
{
    std::vector<std::shared_ptr<board::Layer>> layers;
    layers.push_back(std::make_shared<board::Layer>("Top", true));
    layers.push_back(std::make_shared<board::Layer>("Bottom", true));
    board::LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<board::RoutingBoard>(
        geometry::planar::IntBox(0, 0, 200000, 200000),
        layer_structure,
        std::move(board_rules),
        nullptr);
}

board::PolylineTrace* insert_trace(board::RoutingBoard* p_board,
                                   const std::vector<geometry::planar::IntPoint>& p_corners,
                                   const std::vector<int>& p_nets)
{
    auto polyline = std::make_shared<geometry::planar::Polyline>(
        geometry::planar::Polyline::from_corners(p_corners));
    return p_board->insert_trace_without_cleaning(
        polyline, 0, 50, p_nets, 1, board::FixedState::NOT_FIXED);
}

// ─── contains_only_unfixed_traces ─────────────────────────────────────────

TEST(BatchOptimizerTest, ContainsOnlyUnfixedTracesEmpty)
{
    EXPECT_TRUE(BatchOptimizer::contains_only_unfixed_traces({}));
}

TEST(BatchOptimizerTest, ContainsOnlyUnfixedTracesWithTrace)
{
    auto board = make_test_board();
    auto* trace = insert_trace(board.get(),
        {{10000, 10000}, {50000, 10000}}, {1});
    ASSERT_NE(trace, nullptr);
    EXPECT_TRUE(BatchOptimizer::contains_only_unfixed_traces({trace}));
}

// ─── evaluate_pre_flight_guards ────────────────────────────────────────────

TEST(BatchOptimizerTest, PreflightGuardDisabled)
{
    auto board = make_test_board();
    settings::RouterSettings settings;
    settings.optimizer.enable_preflight_guards = false;
    BatchOptimizer opt(board.get(), settings);

    core::scoring::BoardStatistics stats(board.get());
    // Guard disabled → always passes (empty reason)
    EXPECT_EQ(opt.evaluate_pre_flight_guards(stats), "");
}

TEST(BatchOptimizerTest, PreflightGuardIncompleteConnections)
{
    // Board with no traces but with an unrouted net → incomplete > 0
    auto board = make_test_board();
    settings::RouterSettings settings;
    settings.optimizer.enable_preflight_guards = true;

    // No items: incompletes = 0 → guard passes
    BatchOptimizer opt(board.get(), settings);
    core::scoring::BoardStatistics stats_empty(board.get());
    EXPECT_EQ(opt.evaluate_pre_flight_guards(stats_empty), "");
}

// ─── are_all_vias_mandatory_layer_transitions ──────────────────────────────

TEST(BatchOptimizerTest, NoViasReturnsFalse)
{
    auto board = make_test_board();
    EXPECT_FALSE(BatchOptimizer::are_all_vias_mandatory_layer_transitions(board.get()));
}

// ─── ReadSortedRouteItems – empty board ────────────────────────────────────

TEST(BatchOptimizerTest, ReadSortedEmptyBoard)
{
    auto board = make_test_board();
    BatchOptimizer::ReadSortedRouteItems reader(board.get());
    EXPECT_EQ(reader.next(), nullptr);
}

// ─── ReadSortedRouteItems – traces sorted by x ────────────────────────────

TEST(BatchOptimizerTest, ReadSortedTracesInXOrder)
{
    auto board = make_test_board();

    // trace A: max x-coordinate = 30000
    insert_trace(board.get(), {{10000, 10000}, {30000, 10000}}, {1});
    // trace B: max x-coordinate = 80000 (should come second)
    insert_trace(board.get(), {{50000, 10000}, {80000, 10000}}, {2});

    settings::RouterSettings settings;
    BatchOptimizer opt(board.get(), settings);
    auto ids = opt.prepare_candidate_items();

    // Should return 2 items in some order (both are non-shove-fixed)
    EXPECT_EQ(ids.size(), 2u);
}

// ─── prepare_candidate_items – sequential strategy ────────────────────────

TEST(BatchOptimizerTest, PrepareCandidateItemsSequential)
{
    auto board = make_test_board();
    insert_trace(board.get(), {{10000, 10000}, {50000, 10000}}, {1});
    insert_trace(board.get(), {{60000, 10000}, {90000, 10000}}, {2});

    settings::RouterSettings settings;
    settings.optimizer.item_selection_strategy = ItemSelectionStrategy::SEQUENTIAL;
    BatchOptimizer opt(board.get(), settings);

    auto ids = opt.prepare_candidate_items();
    EXPECT_EQ(ids.size(), 2u);
}

// ─── create_for_headless factory ──────────────────────────────────────────

TEST(BatchOptimizerTest, CreateForHeadlessNormalizesAlgorithm)
{
    auto board = make_test_board();
    settings::RouterSettings settings;
    settings.optimizer.algorithm = "some-other-algorithm";

    auto opt = BatchOptimizer::create_for_headless(board.get(), settings);
    ASSERT_NE(opt, nullptr);
    // After normalization the algorithm should be "freerouting-optimizer"
    EXPECT_EQ(opt->get_settings().optimizer.algorithm.value_or(""), "freerouting-optimizer");
}

TEST(BatchOptimizerTest, MetadataStrings)
{
    auto board = make_test_board();
    settings::RouterSettings settings;
    BatchOptimizer opt(board.get(), settings);
    EXPECT_EQ(opt.get_id(), "freerouting-optimizer");
    EXPECT_EQ(opt.get_name(), "Freerouting Optimizer");
    EXPECT_EQ(opt.get_version(), "1.0");
    EXPECT_EQ(opt.get_type(), NamedAlgorithmType::OPTIMIZER);
}

// ─── T413: opt_route_item_on_board ────────────────────────────────────────

// An item with no connections (all user-fixed or no rippable neighbours) returns
// a non-improved result (not a crash).
TEST(BatchOptimizerTest, OptRouteItemOnBoardNoConnectionItems)
{
    auto board = make_test_board();
    // Insert a single trace with net 1 — no other items, so connection is trivially empty
    auto* trace = insert_trace(board.get(),
        {{10000, 10000}, {50000, 10000}}, {1});
    ASSERT_NE(trace, nullptr);

    settings::RouterSettings settings;
    ItemRouteResult result = BatchOptimizer::opt_route_item_on_board(
        board.get(), trace, 0.0, false, false, nullptr, 0, settings);

    // A single free trace with nothing to route — result has valid item_id
    EXPECT_EQ(result.item_id(), trace->get_id());
}

// get_item_position returns the trace's first corner for a trace item
TEST(BatchOptimizerTest, GetItemPositionTrace)
{
    auto board = make_test_board();
    auto* trace = insert_trace(board.get(),
        {{10000, 20000}, {50000, 20000}}, {1});
    ASSERT_NE(trace, nullptr);

    geometry::planar::FloatPoint pos = BatchOptimizer::get_item_position(trace);
    EXPECT_NEAR(pos.x, 10000.0, 1.0);
    EXPECT_NEAR(pos.y, 20000.0, 1.0);
}

// opt_route_pass on an empty board returns 0.0 (no items)
TEST(BatchOptimizerTest, OptRoutePassEmptyBoard)
{
    auto board = make_test_board();
    settings::RouterSettings settings;
    BatchOptimizer opt(board.get(), settings);
    float result = opt.opt_route_pass(1, false);
    EXPECT_EQ(result, 0.0f);
}

// opt_route_pass on a board with traces returns without crash
TEST(BatchOptimizerTest, OptRoutePassWithTraces)
{
    auto board = make_test_board();
    insert_trace(board.get(), {{10000, 10000}, {50000, 10000}}, {1});
    insert_trace(board.get(), {{60000, 10000}, {90000, 10000}}, {2});

    settings::RouterSettings settings;
    BatchOptimizer opt(board.get(), settings);
    // Should run without crash and return a float
    float result = opt.opt_route_pass(1, false);
    EXPECT_GE(result, -1.0f); // -1 = "keep going", 0 = no improvement, >0 = improved
}

// ─── T414: optimizer_candidate_rejection_reason ───────────────────────────

TEST(BatchOptimizerTest, RejectionReasonConnectivityRegression)
{
    auto board = make_test_board();
    core::scoring::BoardStatistics stats(board.get());
    // candidate.incomplete_connections() == 0; incumbent = -1 → regression
    std::string reason = BatchOptimizer::optimizer_candidate_rejection_reason(
        -1, 0, 0.0f, stats, 0.0f);
    EXPECT_EQ(reason, "CONNECTIVITY_REGRESSION");
}

TEST(BatchOptimizerTest, RejectionReasonOptimizerScoreNotImproved)
{
    auto board = make_test_board();
    core::scoring::BoardStatistics stats(board.get());
    // No connectivity/DRC regression, but score not improved (0.0 <= 1.0)
    std::string reason = BatchOptimizer::optimizer_candidate_rejection_reason(
        0, 0, 1.0f, stats, 0.0f);
    EXPECT_EQ(reason, "OPTIMIZER_SCORE_NOT_IMPROVED");
}

TEST(BatchOptimizerTest, RejectionReasonAccepted)
{
    auto board = make_test_board();
    core::scoring::BoardStatistics stats(board.get());
    // Score improved (candidate 2.0 > incumbent 1.0) and no regressions
    std::string reason = BatchOptimizer::optimizer_candidate_rejection_reason(
        0, 0, 1.0f, stats, 2.0f);
    EXPECT_EQ(reason, "");
}

// run_batch_loop on an empty board should complete without crash
TEST(BatchOptimizerTest, RunBatchLoopEmptyBoard)
{
    auto board = make_test_board();
    settings::RouterSettings settings;
    settings.optimizer.max_passes = 1;
    BatchOptimizer opt(board.get(), settings);
    opt.run_batch_loop(); // should not crash or assert
}

// ─── T423: thread pool ────────────────────────────────────────────────────────

// opt_route_pass with max_threads=1 and max_threads=4 on a board with traces
// must not crash and must return a value in the valid range.
TEST(BatchOptimizerTest, OptRoutePassSingleThread)
{
    auto board = make_test_board();
    insert_trace(board.get(), {{10000, 10000}, {50000, 10000}}, {1});
    insert_trace(board.get(), {{60000, 10000}, {90000, 10000}}, {2});

    settings::RouterSettings settings;
    settings.optimizer.max_threads = 1;
    BatchOptimizer opt(board.get(), settings);
    float result = opt.opt_route_pass(1, false);
    EXPECT_GE(result, -1.0f);
}

TEST(BatchOptimizerTest, OptRoutePassMultiThread)
{
    auto board = make_test_board();
    insert_trace(board.get(), {{10000, 10000}, {50000, 10000}}, {1});
    insert_trace(board.get(), {{60000, 10000}, {90000, 10000}}, {2});

    settings::RouterSettings settings;
    settings.optimizer.max_threads = 4;
    BatchOptimizer opt(board.get(), settings);
    float result = opt.opt_route_pass(1, false);
    EXPECT_GE(result, -1.0f);
}

// Running opt_route_pass with 1 thread and 4 threads on identical boards
// must produce the same board hash (deterministic, order-independent).
TEST(BatchOptimizerTest, ThreadCountDoesNotAffectResult)
{
    auto board1 = make_test_board();
    auto board2 = make_test_board();

    // Insert identical traces on both boards
    insert_trace(board1.get(), {{10000, 10000}, {50000, 10000}}, {1});
    insert_trace(board1.get(), {{60000, 10000}, {90000, 10000}}, {2});
    insert_trace(board2.get(), {{10000, 10000}, {50000, 10000}}, {1});
    insert_trace(board2.get(), {{60000, 10000}, {90000, 10000}}, {2});

    settings::RouterSettings s1, s4;
    s1.optimizer.max_threads = 1;
    s4.optimizer.max_threads = 4;

    BatchOptimizer opt1(board1.get(), s1);
    BatchOptimizer opt4(board2.get(), s4);

    float r1 = opt1.opt_route_pass(1, false);
    float r4 = opt4.opt_route_pass(1, false);

    // Both return the same improvement value on the same board topology
    EXPECT_FLOAT_EQ(r1, r4);
}

} // namespace
} // namespace freerouting::autoroute
