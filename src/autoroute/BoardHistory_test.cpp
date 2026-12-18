#include "autoroute/BoardHistory.h"

#include "board/ConductionArea.h"
#include "board/FixedState.h"
#include "board/Layer.h"
#include "board/RoutingBoard.h"
#include "board/SearchTreeManager.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Shape.h"
#include "geometry/planar/Vector.h"
#include "rules/BoardRules.h"

#include <gtest/gtest.h>

#include <memory>
#include <unordered_map>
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

// Inserts a small square ConductionArea at (x, y) so that different boards get
// different state_hash() values.
void insert_area(board::RoutingBoard* p_board, int x, int y, int net_no)
{
    const int half = 5000;
    auto area = std::make_shared<geometry::planar::PolygonArea>(
        std::vector<geometry::planar::IntPoint>{
            {x - half, y - half}, {x + half, y - half},
            {x + half, y + half}, {x - half, y + half}});
    auto* ca = new board::ConductionArea(
        area, 0,
        geometry::planar::IntVector(0, 0), 0.0, false,
        std::vector<int>{net_no},
        1,
        p_board->generate_item_id(),
        0, "a", false, board::FixedState::NOT_FIXED,
        p_board);
    p_board->get_search_tree_manager()->insert(ca);
    p_board->add_item(std::unique_ptr<board::ConductionArea>(ca));
}

// Convenience: build 3 boards with distinct state_hashes and fill a score map.
struct ThreeBoards
{
    std::shared_ptr<board::RoutingBoard> b1, b2, b3;
    std::unordered_map<uint64_t, float> scores;

    ThreeBoards()
    {
        b1 = make_test_board(); insert_area(b1.get(), 10000, 10000, 1);
        b2 = make_test_board(); insert_area(b2.get(), 20000, 20000, 2);
        b3 = make_test_board(); insert_area(b3.get(), 30000, 30000, 3);
        scores[b1->state_hash()] = 0.5f;
        scores[b2->state_hash()] = 0.8f;
        scores[b3->state_hash()] = 0.3f;
    }

    BoardHistory make_history() const
    {
        return BoardHistory([this](const board::RoutingBoard& b) {
            return scores.at(b.state_hash());
        });
    }
};

} // namespace

TEST(BoardHistoryTest, AddThreeBoardsAndMaxScore)
{
    ThreeBoards tb;
    auto bh = tb.make_history();

    bh.add(*tb.b1);
    bh.add(*tb.b2);
    bh.add(*tb.b3);

    EXPECT_EQ(bh.size(), 3);
    EXPECT_FLOAT_EQ(bh.get_max_score(), 0.8f);  // b2 has the highest score
}

TEST(BoardHistoryTest, DuplicateBoardNotAdded)
{
    auto b = make_test_board();
    insert_area(b.get(), 10000, 10000, 1);

    BoardHistory bh([](const board::RoutingBoard&) { return 0.5f; });
    bh.add(*b);
    bh.add(*b);  // same hash → must be ignored

    EXPECT_EQ(bh.size(), 1);
}

TEST(BoardHistoryTest, RestoreBestBoardReturnsHighestScore)
{
    ThreeBoards tb;
    auto bh = tb.make_history();
    bh.add(*tb.b1);
    bh.add(*tb.b2);
    bh.add(*tb.b3);

    auto restored = bh.restore_best_board();
    ASSERT_NE(restored, nullptr);
    // restore_best_board() uses restore_board(0) → Integer.MAX_VALUE cap → any restoreCount ok
    EXPECT_EQ(restored->state_hash(), tb.b2->state_hash());
}

// Java parity: with restore_board(3) the best board is returned on restore counts 0,1,2,3
// (all <= 3), so it is returned 4 times, then the next-best board on the 5th call.
TEST(BoardHistoryTest, RestoreBoardRespectsMaxAllowed)
{
    auto b1 = make_test_board(); insert_area(b1.get(), 10000, 10000, 1);  // best
    auto b2 = make_test_board(); insert_area(b2.get(), 20000, 20000, 2);  // second

    uint64_t h1 = b1->state_hash(), h2 = b2->state_hash();
    std::unordered_map<uint64_t, float> scores{{h1, 0.8f}, {h2, 0.3f}};

    BoardHistory bh([&scores](const board::RoutingBoard& b) {
        return scores.at(b.state_hash());
    });
    bh.add(*b1);
    bh.add(*b2);

    // Calls 1–4: restoreCount 0,1,2,3 all <= 3 → best board each time
    for (int i = 0; i < 4; ++i)
    {
        auto r = bh.restore_board(3);
        ASSERT_NE(r, nullptr) << "Call " << (i + 1);
        EXPECT_EQ(r->state_hash(), h1) << "Expected best board on call " << (i + 1);
    }
    // Call 5: b1.restoreCount == 4 > 3, so returns b2
    auto r5 = bh.restore_board(3);
    ASSERT_NE(r5, nullptr);
    EXPECT_EQ(r5->state_hash(), h2);
}

TEST(BoardHistoryTest, GetRankReflectsInsertionOrder)
{
    auto b1 = make_test_board(); insert_area(b1.get(), 10000, 10000, 1);
    auto b2 = make_test_board(); insert_area(b2.get(), 20000, 20000, 2);
    auto b3 = make_test_board(); insert_area(b3.get(), 30000, 30000, 3);

    BoardHistory bh([](const board::RoutingBoard&) { return 0.5f; });
    bh.add(*b1);
    bh.add(*b2);

    EXPECT_EQ(bh.get_rank(*b1), 1);
    EXPECT_EQ(bh.get_rank(*b2), 2);
    EXPECT_EQ(bh.get_rank(*b3), -1);  // not in history
}

TEST(BoardHistoryTest, ClearEmptiesHistory)
{
    auto b = make_test_board(); insert_area(b.get(), 10000, 10000, 1);

    BoardHistory bh([](const board::RoutingBoard&) { return 0.5f; });
    bh.add(*b);
    EXPECT_EQ(bh.size(), 1);
    bh.clear();
    EXPECT_EQ(bh.size(), 0);
    EXPECT_FLOAT_EQ(bh.get_max_score(), 0.0f);
    EXPECT_FALSE(bh.contains(*b));
}

TEST(BoardHistoryTest, CapEvictsWorstAndIgnoresLower)
{
    auto b1 = make_test_board(); insert_area(b1.get(), 10000, 10000, 1);
    auto b2 = make_test_board(); insert_area(b2.get(), 20000, 20000, 2);
    auto b3 = make_test_board(); insert_area(b3.get(), 30000, 30000, 3);
    auto b4 = make_test_board(); insert_area(b4.get(), 40000, 40000, 4);

    std::unordered_map<uint64_t, float> scores{
        {b1->state_hash(), 0.5f}, {b2->state_hash(), 0.7f},
        {b3->state_hash(), 0.9f}, {b4->state_hash(), 0.3f}};

    BoardHistory bh([&scores](const board::RoutingBoard& b) {
        return scores.at(b.state_hash());
    }, 2);  // capacity = 2

    bh.add(*b1);
    bh.add(*b2);
    EXPECT_EQ(bh.size(), 2);

    // b3 (0.9) > worst (b1=0.5) → evicts b1, keeps b2+b3
    bh.add(*b3);
    EXPECT_EQ(bh.size(), 2);
    EXPECT_FLOAT_EQ(bh.get_max_score(), 0.9f);
    EXPECT_FALSE(bh.contains(*b1));
    EXPECT_TRUE(bh.contains(*b2));
    EXPECT_TRUE(bh.contains(*b3));

    // b4 (0.3) <= current worst (b2=0.7) → skipped
    bh.add(*b4);
    EXPECT_EQ(bh.size(), 2);
    EXPECT_FALSE(bh.contains(*b4));
}

} // namespace freerouting::autoroute
