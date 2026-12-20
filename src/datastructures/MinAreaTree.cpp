#include "datastructures/MinAreaTree.h"

#include <algorithm>
#include <memory>
#include <typeinfo>

#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/RegularTileShape.h"
#include "geometry/planar/IntOctagon.h"
#include "logger/FRLogger.h"

namespace freerouting {
namespace datastructures {

using geometry::planar::IntOctagon;
using geometry::planar::RegularTileShape;
using geometry::planar::IntOctagon;

// ============== MinAreaTree ==============

MinAreaTree::MinAreaTree(const geometry::planar::ShapeBoundingDirections& p_directions)
    : ShapeTree(p_directions)
{
}

MinAreaTree::LeafList MinAreaTree::overlaps(const RegularTileShape& p_shape)
{
    return overlaps(p_shape, ALL_LAYERS);
}

MinAreaTree::LeafList MinAreaTree::overlaps(const RegularTileShape& p_shape, std::uint64_t p_layer_mask)
{
    LeafList found_overlaps;
    if (this->root == nullptr)
    {
        return found_overlaps;
    }
    // The search shape and the bounding shapes of a 45 degree tree are octagons: test them
    // inline instead of through two virtual calls per node.
    const IntOctagon* shape_octagon = geometry::planar::tile_cast<IntOctagon>(&p_shape);
    found_overlaps.reserve(32);
    this->node_stack.clear();
    this->node_stack.push_back(this->root);
    TreeNode* curr_node = nullptr;
    for (;;)
    {
        if (this->node_stack.empty())
        {
            break;
        }
        curr_node = this->node_stack.back();
        this->node_stack.pop_back();
        if (curr_node == nullptr || (curr_node->layer_mask & p_layer_mask) == 0)
        {
            continue;
        }
        const RegularTileShape* node_shape = curr_node->bounding_shape.get();
        const IntOctagon* node_octagon =
            shape_octagon != nullptr ? geometry::planar::tile_cast<IntOctagon>(node_shape) : nullptr;
        bool intersects = node_octagon != nullptr ? node_octagon->intersects(*shape_octagon)
                                                  : node_shape->intersects(p_shape);
        if (intersects)
        {
            if (Leaf* leaf = curr_node->as_leaf())
            {
                found_overlaps.push_back(leaf);
            }
            else
            {
                InnerNode* inner = static_cast<InnerNode*>(curr_node);
                this->node_stack.push_back(inner->first_child);
                this->node_stack.push_back(inner->second_child);
            }
        }
    }
    LeafLess less;
    std::stable_sort(found_overlaps.begin(), found_overlaps.end(), less);
    found_overlaps.erase(std::unique(found_overlaps.begin(), found_overlaps.end(),
                             [&less](Leaf* p_a, Leaf* p_b) { return !less(p_a, p_b) && !less(p_b, p_a); }),
        found_overlaps.end());
    return found_overlaps;
}

void MinAreaTree::insert(Leaf& p_leaf)
{
    ++this->leaf_count;
    item_entries_changed(p_leaf);

    // Tree is empty - just insert the new leaf.
    if (root == nullptr)
    {
        root = &p_leaf;
        return;
    }

    // Non-empty tree - do a recursive location for leaf replacement.
    Leaf* leaf_to_replace = position_locate(root, p_leaf);

    // Construct a new node - whenever a leaf is added so is a new node.
    std::unique_ptr<RegularTileShape> new_bounds = p_leaf.bounding_shape->union_with(*leaf_to_replace->bounding_shape);
    InnerNode* curr_parent = leaf_to_replace->parent;
    InnerNode* new_node = this->create_inner_node(std::move(new_bounds), curr_parent);
    new_node->layer_mask = p_leaf.layer_mask | leaf_to_replace->layer_mask;

    if (leaf_to_replace->parent != nullptr)
    {
        // Replace the pointer from the parent to the leaf with our new node.
        if (leaf_to_replace == curr_parent->first_child)
        {
            curr_parent->first_child = new_node;
        }
        else
        {
            curr_parent->second_child = new_node;
        }
    }
    // Update the parent pointers of the old leaf and new leaf to point to new node.
    leaf_to_replace->parent = new_node;
    p_leaf.parent = new_node;

    // Insert the children in any order.
    new_node->first_child = leaf_to_replace;
    new_node->second_child = &p_leaf;

    if (root == leaf_to_replace)
    {
        root = new_node;
    }
}

namespace {

// union_with(p_child)->area() - p_child.area(), computed on the stack for two octagons (the
// common case: the 45 degree trees); the same functions, so the same value.
double area_increase(const RegularTileShape& p_leaf, const RegularTileShape& p_child)
{
    const auto* leaf_octagon = geometry::planar::tile_cast<IntOctagon>(&p_leaf);
    const auto* child_octagon = geometry::planar::tile_cast<IntOctagon>(&p_child);
    if (leaf_octagon != nullptr && child_octagon != nullptr)
    {
        return leaf_octagon->union_with(*child_octagon).area() - child_octagon->area();
    }
    return p_leaf.union_with(p_child)->area() - p_child.area();
}

} // namespace

MinAreaTree::Leaf* MinAreaTree::position_locate(TreeNode* p_curr_node, const Leaf& p_leaf_to_insert)
{
    TreeNode* curr_node = p_curr_node;

    while (curr_node->as_leaf() == nullptr)
    {
        InnerNode* curr_inner_node = static_cast<InnerNode*>(curr_node);
        curr_inner_node->layer_mask |= p_leaf_to_insert.layer_mask;
        const RegularTileShape& leaf_shape = *p_leaf_to_insert.bounding_shape;
        auto* inner_octagon = geometry::planar::tile_cast<IntOctagon>(curr_inner_node->bounding_shape.get());
        const auto* leaf_octagon = geometry::planar::tile_cast<IntOctagon>(&leaf_shape);
        if (inner_octagon != nullptr && leaf_octagon != nullptr)
        {
            // Same union as below, without a heap allocation per level (C++ only).
            *inner_octagon = leaf_octagon->union_with(*inner_octagon);
        }
        else
        {
            curr_inner_node->bounding_shape = leaf_shape.union_with(*curr_inner_node->bounding_shape);
        }

        // Choose the child, so that the area increase of that child after taking the union
        // with the shape of p_leaf_to_insert is minimal.
        double first_area_increase = area_increase(leaf_shape, *curr_inner_node->first_child->bounding_shape);
        double second_area_increase = area_increase(leaf_shape, *curr_inner_node->second_child->bounding_shape);

        if (first_area_increase <= second_area_increase)
        {
            curr_node = curr_inner_node->first_child;
        }
        else
        {
            curr_node = curr_inner_node->second_child;
        }
    }
    return static_cast<Leaf*>(curr_node);
}

void MinAreaTree::remove_leaf(Leaf* p_leaf)
{
    if (p_leaf == nullptr)
    {
        return;
    }
    if (p_leaf->parent == nullptr && root != p_leaf)
    {
        // Java: a leaf that is no longer in the tree; removing it again would empty the tree.
        return;
    }
    // remove the leaf node
    item_entries_changed(*p_leaf);
    InnerNode* parent = p_leaf->parent;
    p_leaf->bounding_shape.reset();
    p_leaf->parent = nullptr;
    p_leaf->object = nullptr;
    --this->leaf_count;
    if (parent == nullptr)
    {
        // tree gets empty
        root = nullptr;
        return;
    }
    // find the other leaf of the parent
    TreeNode* other_leaf = nullptr;
    if (parent->second_child == p_leaf)
    {
        other_leaf = parent->first_child;
    }
    else if (parent->first_child == p_leaf)
    {
        other_leaf = parent->second_child;
    }
    else
    {
        logger::FRLogger::instance().warn("MinAreaTree.remove_leaf: parent inconsistent");
    }
    if (other_leaf == nullptr)
    {
        return;
    }
    // link the other leaf to the grand_parent and remove the parent node
    InnerNode* grand_parent = parent->parent;
    other_leaf->parent = grand_parent;
    if (grand_parent == nullptr)
    {
        // only one leaf left in the tree
        root = other_leaf;
    }
    else
    {
        if (grand_parent->second_child == parent)
        {
            grand_parent->second_child = other_leaf;
        }
        else if (grand_parent->first_child == parent)
        {
            grand_parent->first_child = other_leaf;
        }
        else
        {
            logger::FRLogger::instance().warn("MinAreaTree.remove_leaf: grand_parent inconsistent");
        }
    }
    parent->parent = nullptr;
    parent->first_child = nullptr;
    parent->second_child = nullptr;
    parent->bounding_shape.reset();
    this->destroy_inner_node(parent);

    // C++ only: recalculate the layer masks of the ancestors as long as they change.
    for (InnerNode* node = grand_parent; node != nullptr; node = node->parent)
    {
        const std::uint64_t new_mask = node->first_child->layer_mask | node->second_child->layer_mask;
        if (new_mask == node->layer_mask)
        {
            break;
        }
        node->layer_mask = new_mask;
    }

    // recalculate the bounding shapes of the ancestors
    // as long as it gets smaller after removing p_leaf
    InnerNode* node_to_recalculate = grand_parent;
    while (node_to_recalculate != nullptr)
    {
        std::unique_ptr<RegularTileShape> new_bounds =
            node_to_recalculate->second_child->bounding_shape->union_with(*node_to_recalculate->first_child->bounding_shape);
        if (new_bounds->contains(*node_to_recalculate->bounding_shape))
        {
            // the new bounds are not smaller, no further recalculate necessary
            break;
        }
        node_to_recalculate->bounding_shape = std::move(new_bounds);
        node_to_recalculate = node_to_recalculate->parent;
    }
}

} // namespace datastructures
} // namespace freerouting