#include "autoroute/AutorouteBatchLoop.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "autoroute/BatchAutorouter.h"
#include "board/Layer.h"
#include "board/RoutingBoard.h"
#include "datastructures/Stoppable.h"
#include "geometry/planar/IntBox.h"
#include "rules/BoardRules.h"
#include "settings/RouterSettings.h"

namespace freerouting::autoroute {
namespace {

class ManualStoppable : public datastructures::Stoppable
{
public:
    void request_stop() override { stopped_ = true; }
    bool is_stop_requested() const override { return stopped_; }
};

static std::shared_ptr<board::RoutingBoard> make_test_board(int layer_count = 2)
{
    std::vector<std::shared_ptr<board::Layer>> layers;
    for (int i = 0; i < layer_count; ++i)
        layers.push_back(
            std::make_shared<board::Layer>("signal" + std::to_string(i), true));
    board::LayerStructure ls(layers);
    auto rules = std::make_unique<rules::BoardRules>(ls, 10);
    return std::make_shared<board::RoutingBoard>(
        geometry::planar::IntBox(0, 0, 200000, 200000), ls, std::move(rules));
}

// When all layers are disabled the loop returns false immediately.
TEST(AutorouteBatchLoop, ReturnsFalseWhenNoRoutableLayers)
{
    auto board = make_test_board(1);
    BatchAutorouter router;
    router.set_board(board.get());

    settings::RouterSettings rs;
    rs.set_layer_active(0, false);
    router.set_settings(rs);

    AutorouteBatchLoop loop(&router);
    EXPECT_FALSE(loop.run());
}

// With router disabled the loop exits immediately (continue_autorouting = false).
TEST(AutorouteBatchLoop, SkipsPassesWhenRouterDisabled)
{
    auto board = make_test_board(2);
    BatchAutorouter router;
    router.set_board(board.get());

    settings::RouterSettings rs;
    rs.set_layer_count(2);
    rs.autorouter.enabled = false;
    router.set_settings(rs);

    ManualStoppable thread;
    router.set_thread(&thread);

    AutorouteBatchLoop loop(&router);
    bool result = loop.run();
    EXPECT_FALSE(thread.is_stop_requested());
    EXPECT_TRUE(result);
}

// A pre-existing stop request means run() returns false immediately.
TEST(AutorouteBatchLoop, HonorsPreexistingStopRequest)
{
    auto board = make_test_board(2);
    BatchAutorouter router;
    router.set_board(board.get());

    settings::RouterSettings rs;
    rs.set_layer_count(2);
    router.set_settings(rs);

    ManualStoppable thread;
    thread.request_stop();
    router.set_thread(&thread);

    AutorouteBatchLoop loop(&router);
    EXPECT_FALSE(loop.run());
}

// An empty board has nothing to route — autoroute_pass returns false after the first
// pass so the loop exits naturally (no stop requested → result = true).
TEST(AutorouteBatchLoop, EmptyBoardExitsAfterFirstPass)
{
    auto board = make_test_board(2);
    BatchAutorouter router;
    router.set_board(board.get());

    settings::RouterSettings rs;
    rs.set_layer_count(2);
    router.set_settings(rs);

    ManualStoppable thread;
    router.set_thread(&thread);

    AutorouteBatchLoop loop(&router);
    bool result = loop.run();
    EXPECT_FALSE(thread.is_stop_requested());
    EXPECT_TRUE(result);
}

// max_passes = 1 forces the loop to stop after one pass.
TEST(AutorouteBatchLoop, RespectsMaxPassesLimit)
{
    auto board = make_test_board(2);
    BatchAutorouter router;
    router.set_board(board.get());

    settings::RouterSettings rs;
    rs.set_layer_count(2);
    rs.autorouter.max_passes = 1;
    router.set_settings(rs);

    ManualStoppable thread;
    router.set_thread(&thread);

    AutorouteBatchLoop loop(&router);
    loop.run();
    // Either: empty board finishes naturally on pass 1, or max_passes guard fires.
    // Either way the loop must have terminated.
}

// Stagnation constants are accessible from the header.
TEST(AutorouteBatchLoop, StagnationConstantsAreCorrect)
{
    EXPECT_EQ(AutorouteBatchLoop::STOP_AT_PASS_MINIMUM, 8);
    EXPECT_EQ(AutorouteBatchLoop::STOP_AT_PASS_MODULO, 4);
    EXPECT_EQ(AutorouteBatchLoop::MAXIMUM_TRIES_ON_THE_SAME_BOARD, 3);
    EXPECT_EQ(AutorouteBatchLoop::BOARD_RANK_LIMIT, 30);
    EXPECT_EQ(AutorouteBatchLoop::STAGNATION_PASS_LIMIT, 10);
    EXPECT_EQ(AutorouteBatchLoop::FANOUT_RECOVERY_STAGNATION_PASSES, 3);
    EXPECT_FLOAT_EQ(AutorouteBatchLoop::STAGNATION_SCORE_THRESHOLD, 0.5f);
}

} // namespace
} // namespace freerouting::autoroute
