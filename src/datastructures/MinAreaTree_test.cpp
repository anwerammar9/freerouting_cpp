#include "datastructures/MinAreaTree.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <set>
#include <vector>

#include "datastructures/JavaRandom.h"
#include "geometry/planar/FortyfiveDegreeBoundingDirections.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"

namespace freerouting::datastructures {
namespace {

using geometry::planar::IntBox;
using geometry::planar::IntOctagon;

/** A box on one layer (or on all layers, layer -1). */
class BoxObject : public ShapeTree::Storable
{
public:
    BoxObject(int p_id, IntBox p_box, int p_layer) : id_(p_id), box_(p_box), layer_(p_layer) {}

    int tree_shape_count(const ShapeTree&) const override { return 1; }
    const geometry::planar::TileShape* get_tree_shape(const ShapeTree&, int p_index) const override
    {
        return p_index == 0 ? &box_ : nullptr;
    }
    void set_search_tree_entries(std::vector<std::unique_ptr<ShapeTree::Leaf>> p_entries, ShapeTree&) override
    {
        entries_ = std::move(p_entries);
    }
    int compare_to(const Storable& p_other) const override
    {
        return static_cast<const BoxObject&>(p_other).id_ - id_;
    }
    std::uint64_t leaf_layer_mask(int) const override { return ShapeTree::layer_bit(layer_); }

    std::vector<ShapeTree::Leaf*> leaves() const
    {
        std::vector<ShapeTree::Leaf*> result;
        for (const auto& entry : entries_)
        {
            result.push_back(entry.get());
        }
        return result;
    }
    int layer() const { return layer_; }

private:
    int id_;
    IntBox box_;
    int layer_;
    std::vector<std::unique_ptr<ShapeTree::Leaf>> entries_;
};

/** Every inner node on a leaf's path has the union of its children as mask. */
void expect_masks_consistent(const MinAreaTree& p_tree)
{
    std::set<const ShapeTree::InnerNode*> inner_nodes;
    for (ShapeTree::Leaf* leaf : p_tree.to_array())
    {
        EXPECT_TRUE(ShapeTree::layer_mask_covers(*leaf, leaf->layer_mask));
        for (const ShapeTree::InnerNode* node = leaf->parent; node != nullptr; node = node->parent)
        {
            inner_nodes.insert(node);
        }
    }
    for (const ShapeTree::InnerNode* node : inner_nodes)
    {
        EXPECT_EQ(node->layer_mask, node->first_child->layer_mask | node->second_child->layer_mask);
    }
}

TEST(MinAreaTreeTest, LayerBit)
{
    EXPECT_EQ(ShapeTree::layer_bit(0), 1u);
    EXPECT_EQ(ShapeTree::layer_bit(5), 32u);
    EXPECT_EQ(ShapeTree::layer_bit(-1), ShapeTree::ALL_LAYERS);
    EXPECT_EQ(ShapeTree::layer_bit(64), ShapeTree::ALL_LAYERS);
}

TEST(MinAreaTreeTest, LayerMasksFollowInsertAndRemove)
{
    MinAreaTree tree(geometry::planar::FortyfiveDegreeBoundingDirections::INSTANCE);
    JavaRandom random(17);
    std::vector<std::unique_ptr<BoxObject>> objects;
    for (int i = 0; i < 400; ++i)
    {
        const int x = random.next_int(10000);
        const int y = random.next_int(10000);
        const int layer = i % 7 == 0 ? -1 : random.next_int(4);
        objects.push_back(std::make_unique<BoxObject>(
            i, IntBox(x, y, x + 1 + random.next_int(800), y + 1 + random.next_int(800)), layer));
        tree.insert(*objects.back());
    }
    expect_masks_consistent(tree);

    // Remove every third object; the masks shrink back to the remaining leaves.
    for (std::size_t i = 0; i < objects.size(); i += 3)
    {
        tree.remove(objects[i]->leaves());
    }
    expect_masks_consistent(tree);

    // The masked query returns the unmasked result restricted to the leaves on the layer.
    const IntBox query_box(2000, 2000, 7000, 6000);
    const geometry::planar::IntOctagon query = query_box.bounding_octagon();
    for (int layer = 0; layer < 4; ++layer)
    {
        const MinAreaTree::LeafList all = tree.overlaps(query);
        MinAreaTree::LeafList expected;
        for (ShapeTree::Leaf* leaf : all)
        {
            const int leaf_layer = static_cast<const BoxObject*>(leaf->object)->layer();
            if (leaf_layer == layer || leaf_layer < 0)
            {
                expected.push_back(leaf);
            }
        }
        EXPECT_EQ(tree.overlaps(query, ShapeTree::layer_bit(layer)), expected) << "layer " << layer;
        EXPECT_FALSE(expected.empty());
    }
}

/** One octagon per object; ordered by id like a board item. */
class OctagonObject : public ShapeTree::Storable
{
public:
    OctagonObject(int p_id, const IntOctagon& p_shape) : id_(p_id), shape_(p_shape) {}

    int tree_shape_count(const ShapeTree&) const override { return 1; }
    const geometry::planar::TileShape* get_tree_shape(const ShapeTree&, int) const override { return &shape_; }
    void set_search_tree_entries(std::vector<std::unique_ptr<ShapeTree::Leaf>> p_entries, ShapeTree&) override
    {
        entries_ = std::move(p_entries);
    }
    int compare_to(const Storable& p_other) const override
    {
        return id_ - static_cast<const OctagonObject&>(p_other).id_;
    }

    int id() const { return id_; }
    const IntOctagon& shape() const { return shape_; }

private:
    int id_;
    IntOctagon shape_;
    std::vector<std::unique_ptr<ShapeTree::Leaf>> entries_;
};

std::vector<int> found_ids(const MinAreaTree::LeafList& p_found)
{
    std::vector<int> result;
    for (const ShapeTree::Leaf* leaf : p_found)
    {
        result.push_back(static_cast<const OctagonObject*>(leaf->object)->id());
    }
    return result;
}

// T610b: overlaps() tests an octagon node against an octagon query without the double dispatch and finds leaves
// without a dynamic_cast. The result must stay what the generic RegularTileShape::intersects gives: every object
// whose bounding octagon touches the query, in Leaf.compareTo order (Java TreeSet). A box query takes the generic
// path.
TEST(MinAreaTreeTest, OverlapsFindsTheSameLeavesForOctagonAndBoxQueriesAsABruteForceScan)
{
    MinAreaTree tree(geometry::planar::FortyfiveDegreeBoundingDirections::INSTANCE);
    std::vector<std::unique_ptr<OctagonObject>> objects;
    int id = 0;
    for (int x = 0; x < 12; ++x)
    {
        for (int y = 0; y < 9; ++y)
        {
            // Diamonds and boxes of different sizes, some touching only at a corner or a diagonal.
            const int64_t left = x * 100;
            const int64_t bottom = y * 100;
            const int64_t size = 60 + 20 * ((x + y) % 3);
            IntOctagon shape = (x + y) % 2 == 0
                ? IntBox(left, bottom, left + size, bottom + size).to_IntOctagon()
                : IntOctagon(left, bottom, left + size, bottom + size, left - bottom - size / 2,
                      left - bottom + size / 2, left + bottom + size / 2, left + bottom + 3 * size / 2);
            // Insert in a scrambled id order, so the result order comes from compare_to, not from insertion.
            objects.push_back(std::make_unique<OctagonObject>((id * 37) % 108, shape.normalize()));
            ++id;
        }
    }
    for (auto& object : objects)
    {
        tree.insert(*object);
    }

    const std::vector<IntOctagon> queries = {
        IntBox(150, 150, 420, 330).to_IntOctagon(),
        IntOctagon(0, 0, 1200, 900, -300, 300, 200, 1500).normalize(),
        IntBox(80, 80, 80, 80).to_IntOctagon(), // a point on a box corner
        IntBox(5000, 5000, 5100, 5100).to_IntOctagon(), // outside
    };
    for (const IntOctagon& query : queries)
    {
        std::vector<int> expected;
        for (const auto& object : objects)
        {
            if (object->shape().intersects(query))
            {
                expected.push_back(object->id());
            }
        }
        std::sort(expected.begin(), expected.end());

        EXPECT_EQ(found_ids(tree.overlaps(query)), expected) << query.to_string();
        if (query.is_IntBox())
        {
            EXPECT_EQ(found_ids(tree.overlaps(query.bounding_box())), expected) << query.to_string();
        }
    }
}

} // namespace
} // namespace freerouting::datastructures
