#include "board/NormalContactsCache.h"

#include <memory>
#include <vector>

#include "board/Layer.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/SearchTreeManager.h"
#include "board/ShapeSearchTree.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "gtest/gtest.h"
#include "rules/BoardRules.h"

namespace freerouting::board {
namespace {

using geometry::planar::IntPoint;

std::shared_ptr<RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<Layer>> layers;
    layers.push_back(std::make_shared<Layer>("Top", true));
    layers.push_back(std::make_shared<Layer>("Bottom", true));
    LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<RoutingBoard>(geometry::planar::IntBox(0, 0, 10000, 10000), layer_structure,
                                          std::move(board_rules), nullptr);
}

PolylineTrace* insert_trace(RoutingBoard* p_board, const std::vector<IntPoint>& p_corners, int p_layer = 0)
{
    auto polyline = std::make_shared<geometry::planar::Polyline>(geometry::planar::Polyline::from_corners(p_corners));
    return p_board->insert_trace_without_cleaning(polyline, p_layer, 50, {1}, 1, FixedState::NOT_FIXED);
}

NormalContactsCache::Key key_of(const RoutingBoard& p_board)
{
    return {p_board.get_search_tree_manager()->get_default_tree()->get_item_epoch(),
            p_board.get_item_content_epoch()};
}

TEST(NormalContactsCacheTest, FindPutAndSlotEviction)
{
    NormalContactsCache cache;
    Item* const a = reinterpret_cast<Item*>(0x1000);
    Item* const b = reinterpret_cast<Item*>(0x2000);
    const NormalContactsCache::Key k1{1, 2};
    EXPECT_EQ(cache.find(k1, a), nullptr);
    cache.put(k1, a, {b});
    ASSERT_NE(cache.find(k1, a), nullptr);
    EXPECT_EQ(*cache.find(k1, a), std::vector<Item*>{b});
    EXPECT_EQ(cache.find(k1, b), nullptr);
    EXPECT_EQ(cache.find({1, 3}, a), nullptr);

    // Filling the other slots keeps k1 (just used); one more key evicts the oldest, k1.
    for (std::uint64_t i = 0; i < NormalContactsCache::kSlotCount - 1; ++i)
    {
        cache.put({10 + i, 0}, a, {});
    }
    EXPECT_NE(cache.find(k1, a), nullptr);
    cache.put({99, 0}, a, {});
    EXPECT_EQ(cache.find(k1, a), nullptr);
    EXPECT_NE(cache.find({99, 0}, a), nullptr);

    cache.clear();
    EXPECT_EQ(cache.find({99, 0}, a), nullptr);
}

TEST(NormalContactsCacheTest, TreeEpochFollowsItemEntriesOnly)
{
    auto board = make_routing_board();
    const ShapeSearchTree* tree = board->get_search_tree_manager()->get_default_tree();
    const std::uint64_t before = tree->get_item_epoch();
    PolylineTrace* trace = insert_trace(board.get(), {IntPoint(1000, 1000), IntPoint(2000, 1000)});
    ASSERT_NE(trace, nullptr);
    const std::uint64_t after_insert = tree->get_item_epoch();
    EXPECT_NE(after_insert, before);
    board->remove_item(trace);
    EXPECT_NE(tree->get_item_epoch(), after_insert);
}

TEST(NormalContactsCacheTest, ContactsFollowBoardChanges)
{
    NormalContactsCache::for_this_thread().clear();
    auto board = make_routing_board();
    PolylineTrace* a = insert_trace(board.get(), {IntPoint(1000, 1000), IntPoint(2000, 1000)});
    PolylineTrace* b = insert_trace(board.get(), {IntPoint(2000, 1000), IntPoint(2000, 2000)});
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);

    EXPECT_EQ(a->get_normal_contacts(), std::vector<Item*>{b});
    EXPECT_EQ(NormalContactsCache::for_this_thread().size(key_of(*board)), 1u);
    // Hit: same answer, no new entry.
    EXPECT_EQ(a->get_normal_contacts(), std::vector<Item*>{b});
    EXPECT_EQ(NormalContactsCache::for_this_thread().size(key_of(*board)), 1u);

    // A third trace at the shared corner: the tree changed, so the contacts are recomputed.
    PolylineTrace* c = insert_trace(board.get(), {IntPoint(2000, 1000), IntPoint(3000, 1000)});
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(a->get_normal_contacts(), a->calculate_normal_contacts());
    EXPECT_EQ(a->get_normal_contacts().size(), 2u);

    // In-place net change without a tree change renews the item content epoch.
    const std::uint64_t content_epoch = board->get_item_content_epoch();
    ASSERT_TRUE(c->remove_from_net(1));
    EXPECT_NE(board->get_item_content_epoch(), content_epoch);
    EXPECT_EQ(a->get_normal_contacts(), std::vector<Item*>{b});

    // Removal: the contact disappears.
    board->remove_item(b);
    EXPECT_TRUE(a->get_normal_contacts().empty());
}

TEST(NormalContactsCacheTest, OffBoardItemsAreNotCached)
{
    NormalContactsCache::for_this_thread().clear();
    auto board = make_routing_board();
    PolylineTrace* a = insert_trace(board.get(), {IntPoint(1000, 1000), IntPoint(2000, 1000)});
    ASSERT_NE(a, nullptr);
    auto temp = a->copy(a->get_id() + 100);
    ASSERT_NE(temp, nullptr);
    ASSERT_FALSE(temp->is_on_board());
    (void)temp->get_normal_contacts();
    EXPECT_EQ(NormalContactsCache::for_this_thread().size(key_of(*board)), 0u);
}

} // namespace
} // namespace freerouting::board
