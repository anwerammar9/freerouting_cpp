// Tests for the pin connection restrictions of PolylineTrace (Java PolylineTrace.checkConnectionToPin,
// correctConnectionToPin, swapConnectionToPin) and for the item id parity of temporary traces, on the
// Issue143 board where the Java trace diff found them (T611f).

#include "board/PolylineTrace.h"

#include <gtest/gtest.h>

#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "board/Pin.h"
#include "autoroute/ExpansionCostFactor.h"
#include "board/PullTightAlgo.h"
#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"
#include "management/HeadlessBoardManager.h"
#include "rules/BoardRules.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::board {
namespace {

namespace fp = geometry::planar;

constexpr int kNet = 3;           // GND
constexpr int kLayer = 0;         // Top
constexpr int kHalfWidth = 20320; // the default trace half width of the board
constexpr int kClearanceClass = 1;

class PolylineTracePinConnectionTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const std::string data_dir = FREEROUTING_TEST_DATA_DIR;
        job_.router_settings = settings::sources::DefaultSettings::create_settings();
        manager_ = std::make_unique<management::HeadlessBoardManager>(&job_);
        std::ifstream input(data_dir + "/Issue143-rpi_splitter.dsn", std::ios::binary);
        ASSERT_TRUE(input.good());
        manager_->load_from_specctra_dsn(input, "Issue143-rpi_splitter.dsn");
        board_ = manager_->get_routing_board();
        ASSERT_NE(nullptr, board_);
    }

    /** The trace the Java fanout inserts from its via to pin J2-GND (Issue143, net 3). */
    PolylineTrace* insert_j2_gnd_fanout_trace()
    {
        const std::vector<fp::IntPoint> corners{{470664, 2237232}, {695368, 2237232}, {727900, 2204700}};
        return board_->insert_trace_without_cleaning(std::make_shared<fp::Polyline>(fp::Polyline::from_corners(corners)),
                                                     kLayer, kHalfWidth,
                                                     {kNet}, kClearanceClass, FixedState::NOT_FIXED);
    }

    std::vector<fp::IntPoint> corners_of(const PolylineTrace& p_trace)
    {
        std::vector<fp::IntPoint> result;
        for (int i = 0; i < p_trace.polyline().corner_count(); ++i)
        {
            result.push_back(p_trace.polyline().corner(i));
        }
        return result;
    }

    core::RoutingJob job_;
    std::unique_ptr<management::HeadlessBoardManager> manager_;
    RoutingBoard* board_ = nullptr;
};

TEST_F(PolylineTracePinConnectionTest, BoardHasAPinEdgeToTurnDistance)
{
    // Precondition of the pin connection correction in Java PolylineTrace.pullTight.
    EXPECT_GT(board_->get_rules().get_pin_edge_to_turn_dist(), 0);
    EXPECT_EQ(board_->get_rules().get_trace_angle_restriction(), rules::AngleRestriction::FORTY_FIVE);
}

TEST_F(PolylineTracePinConnectionTest, TurnTooCloseToThePadViolatesTheConnectionRestriction)
{
    PolylineTrace* trace = insert_j2_gnd_fanout_trace();
    ASSERT_NE(nullptr, trace);
    // The 45 degree bend at (695368,2237232) is only ~46000 away from the pin center, closer than
    // the pin exit restriction allows.
    EXPECT_FALSE(trace->check_connection_to_pin(false));
    // The start of the trace is not at a pin.
    EXPECT_TRUE(trace->check_connection_to_pin(true));
}

TEST_F(PolylineTracePinConnectionTest, PullTightCorrectsTheConnectionToThePinLikeJava)
{
    PolylineTrace* trace = insert_j2_gnd_fanout_trace();
    ASSERT_NE(nullptr, trace);
    std::unique_ptr<PullTightAlgo> pull_tight_algo =
        PullTightAlgo::get_instance(board_, {kNet}, nullptr, 500, nullptr, 1000, nullptr, -1);
    ASSERT_NE(nullptr, pull_tight_algo);

    // The 45 degree pull tight cannot shorten the trace, so Java PolylineTrace.pullTight falls back to
    // correctConnectionToPin: the trace ends on the offset pad border and a shove fixed exit stub
    // runs straight into the pin (values from the Java run of the trace diff).
    ASSERT_TRUE(trace->pull_tight(pull_tight_algo.get()));
    EXPECT_EQ(corners_of(*trace),
              (std::vector<fp::IntPoint>{{470664, 2237232}, {519551, 2237232}, {552083, 2204700}}));

    PolylineTrace* exit_stub = nullptr;
    for (Item* item : board_->get_items())
    {
        auto* candidate = dynamic_cast<PolylineTrace*>(item);
        if (candidate != nullptr && candidate != trace && candidate->get_fixed_state() == FixedState::SHOVE_FIXED)
        {
            exit_stub = candidate;
        }
    }
    ASSERT_NE(nullptr, exit_stub);
    EXPECT_EQ(corners_of(*exit_stub), (std::vector<fp::IntPoint>{{727900, 2204700}, {552083, 2204700}}));
}

TEST_F(PolylineTracePinConnectionTest, CheckPolylineTraceDrawsAnItemIdLikeJava)
{
    // Java BasicBoard.checkPolylineTrace builds a temporary PolylineTrace with id 0 and the board, so
    // it draws an item id. Item ids order every TreeSet of items, so the C++ has to keep the
    // sequence identical.
    const int id_before = board_->get_max_generated_id();
    const std::vector<fp::IntPoint> corners{{10000000, 10000000}, {10001000, 10000000}};
    board_->check_polyline_trace(fp::Polyline::from_corners(corners), kLayer, kHalfWidth, {kNet}, kClearanceClass);
    EXPECT_EQ(board_->get_max_generated_id(), id_before + 1);
}

// Issue026 J2-B14: the fanout connects the pin straight up to the neighbour pin. The changed area of
// that vertical trace is 1-dimensional; Java's optChangedArea still pull-tightens the trace, which
// corrects the connection at both pins (two shove fixed exit stubs). The C++ skipped the area as
// empty (gotcha 15, T611f).
TEST(PolylineTracePinConnectionIssue026Test, OptChangedAreaCorrectsAStraightPinToPinTrace)
{
    core::RoutingJob job;
    job.router_settings = settings::sources::DefaultSettings::create_settings();
    management::HeadlessBoardManager manager(&job);
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/Issue026-J2_reference.dsn", std::ios::binary);
    ASSERT_TRUE(input.good());
    manager.load_from_specctra_dsn(input, "Issue026-J2_reference.dsn");
    RoutingBoard* board = manager.get_routing_board();
    ASSERT_NE(nullptr, board);

    board->start_marking_changed_area();
    const std::vector<fp::IntPoint> corners{{1275650, -831250}, {1275650, -823250}};
    PolylineTrace* trace = board->insert_trace_without_cleaning(
        std::make_shared<fp::Polyline>(fp::Polyline::from_corners(corners)), 0, 1250, {19}, 1, FixedState::NOT_FIXED);
    ASSERT_NE(nullptr, trace);
    for (const fp::IntPoint& corner : corners)
    {
        board->join_changed_area(corner.to_float(), 0);
    }
    const std::vector<autoroute::ExpansionCostFactor> trace_costs(2, autoroute::ExpansionCostFactor(1, 1));
    board->opt_changed_area({19}, nullptr, 500, &trace_costs, nullptr, nullptr, 1000);

    int exit_stubs = 0;
    for (Item* item : board->get_items())
    {
        auto* candidate = dynamic_cast<PolylineTrace*>(item);
        if (candidate != nullptr && candidate->get_fixed_state() == FixedState::SHOVE_FIXED)
        {
            ++exit_stubs;
        }
    }
    EXPECT_EQ(exit_stubs, 2);
}

} // namespace
} // namespace freerouting::board
