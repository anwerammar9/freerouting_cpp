#include "datastructures/MinAreaTree.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "geometry/planar/FortyfiveDegreeBoundingDirections.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"

namespace freerouting::datastructures {
namespace {

using geometry::planar::IntBox;
using geometry::planar::IntOctagon;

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

std::vector<int> found_ids(const std::set<ShapeTree::Leaf*, MinAreaTree::LeafLess>& p_found)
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
