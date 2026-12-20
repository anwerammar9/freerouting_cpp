#pragma once

#include "datastructures/ContentEpoch.h"

#include <cstdint>

/**
 * Port of the Java ShapeTree (src/datastructures/ShapeTree.java).
 * Abstract binary search tree for shapes in the plane. The shapes are stored
 * in the leaves of the tree. Objects to be stored in the tree must implement
 * the interface ShapeTree::Storable.
 */

#include <list>
#include <memory>
#include <string>
#include <vector>

namespace freerouting::geometry::planar {
class RegularTileShape;
class ShapeBoundingDirections;
class TileShape;
} // namespace freerouting::geometry::planar

namespace freerouting {
namespace datastructures {

class ShapeTree
{
public:
    /** Layer mask with every bit set (see TreeNode::layer_mask). */
    static constexpr std::uint64_t ALL_LAYERS = ~std::uint64_t{0};

    /** The mask bit of p_layer; all bits for layers outside 0..63 (never pruned). */
    static constexpr std::uint64_t layer_bit(int p_layer)
    {
        return p_layer >= 0 && p_layer < 64 ? std::uint64_t{1} << p_layer : ALL_LAYERS;
    }

    class Leaf;
    class TreeNode;
    class InnerNode;

    class Storable
    {
    public:
        virtual ~Storable() = default;

        /**
         * Number of shapes of an object to store in p_tree.
         */
        virtual int tree_shape_count(const ShapeTree& p_tree) const = 0;

        /**
         * Gets the shape of this object with index p_index stored in p_tree.
         * Returns nullptr, if this object has no shape with that index.
         */
        virtual const geometry::planar::TileShape* get_tree_shape(const ShapeTree& p_tree, int p_index) const = 0;

        /**
         * Stores the entries in the ShapeTrees of this object for better
         * performance while for example deleting tree entries. Called only by
         * insert methods of class ShapeTree. The tree transfers the ownership
         * of the leaves to the storable, which keeps them alive as long as it
         * references them (mirroring the Java contract, where the storable
         * stores the Leaf[] array).
         */
        virtual void set_search_tree_entries(std::vector<std::unique_ptr<Leaf>> p_entries, ShapeTree& p_tree) = 0;

        /**
         * Compares this object with p_other to obtain a total order of the
         * stored objects. Port of the Java Comparable<Object> compareTo.
         */
        virtual int compare_to(const Storable& p_other) const = 0;

        /**
         * True for board items (board::Item overrides it), so Item::compare_to - called for
         * every leaf comparison of the search trees - needs no dynamic_cast. C++ only.
         */
        virtual bool is_board_item() const { return false; }

        /**
         * Layer mask stored with the leaf of shape p_index (see TreeNode::layer_mask): must contain
         * the bit of every layer the shape can have while the leaf is in the tree. Default: all
         * layers, never pruned. C++ only.
         */
        virtual std::uint64_t leaf_layer_mask(int p_index) const
        {
            (void)p_index;
            return ALL_LAYERS;
        }
    };

    /**
     * Information of a single object stored in a tree.
     */
    class TreeEntry
    {
    public:
        TreeEntry(Storable* p_object, int p_shape_index_in_object)
            : object(p_object), shape_index_in_object(p_shape_index_in_object)
        {
        }

        Storable* object;
        int shape_index_in_object;
    };

    /**
     * Common functionality of inner nodes and leaf nodes.
     */
    class TreeNode
    {
    public:
        TreeNode() = default;
        TreeNode(std::unique_ptr<geometry::planar::RegularTileShape> p_bounding_shape, InnerNode* p_parent);
        virtual ~TreeNode();

        std::unique_ptr<geometry::planar::RegularTileShape> bounding_shape;
        InnerNode* parent = nullptr;

        /**
         * C++ only (from fastroute, min_area_tree.rs): leaf - Storable::leaf_layer_mask of its
         * shape; inner node - the union of the masks of its children. A query that drops every
         * leaf not on layer L skips the subtrees whose mask misses layer_bit(L).
         */
        std::uint64_t layer_mask = ALL_LAYERS;

        /** C++ only: the node class, so the tree walks need no dynamic_cast (see TileKind). */
        enum class Kind : unsigned char { BASE, INNER, LEAF };
        Kind node_kind = Kind::BASE;

        /** dynamic_cast<Leaf*>(this) */
        Leaf* as_leaf();
        const Leaf* as_leaf() const;
        /** dynamic_cast<InnerNode*>(this) */
        InnerNode* as_inner();
    };

    /**
     * Description of an inner node of the tree, which implements a fork to its
     * two children.
     */
    class InnerNode : public TreeNode
    {
    public:
        InnerNode(std::unique_ptr<geometry::planar::RegularTileShape> p_bounding_shape, InnerNode* p_parent);

        TreeNode* first_child = nullptr;
        TreeNode* second_child = nullptr;

        /**
         * Position of this node in the ownership list of its ShapeTree, used
         * to release the node when it is removed from the tree. Maintained by
         * ShapeTree::create_inner_node.
         */
        std::list<std::unique_ptr<TreeNode>>::iterator all_nodes_iterator;
    };

    /**
     * Description of a leaf of the tree, where the geometric information is
     * stored.
     */
    class Leaf : public TreeNode
    {
    public:
        Leaf(Storable* p_object, int p_index, InnerNode* p_parent,
            std::unique_ptr<geometry::planar::RegularTileShape> p_bounding_shape);

        /**
         * Actual object stored.
         */
        Storable* object;

        /**
         * Index of the shape in the object.
         */
        int shape_index_in_object;

        int compare_to(const Leaf& p_other) const;

        /**
         * Returns the number of nodes between this leaf and the root of the
         * tree.
         */
        int distance_to_root() const;
    };

    /**
     * Creates a new instance of ShapeTree.
     */
    explicit ShapeTree(const geometry::planar::ShapeBoundingDirections& p_directions);

    virtual ~ShapeTree() = default;

    ShapeTree(const ShapeTree&) = delete;
    ShapeTree& operator=(const ShapeTree&) = delete;

    /**
     * Inserts all shapes of p_obj into the tree.
     */
    void insert(Storable& p_obj);

    /**
     * Inserts the leaves of this tree into an array.
     */
    std::vector<Leaf*> to_array() const;

    /**
     * Removes all entries of p_obj in the tree.
     */
    void remove(const std::vector<Leaf*>& p_entries);

    /**
     * Returns the number of entries stored in the tree.
     */
    int size() const { return leaf_count; }

    /**
     * The fixed directions for calculating bounding RegularTileShapes of the
     * shapes stored in this tree. Java keeps the field
     * ShapeTree.boundingDirections protected, because the search tree
     * implementation (ShapeSearchTree45Degree etc.) is a subclass; the C++
     * selection of the neighbour calculation mode needs the directions from
     * outside, so they are exposed here.
     */
    const geometry::planar::ShapeBoundingDirections& get_bounding_directions() const
    {
        return bounding_directions;
    }

    /**
     * Content epoch of the board item entries (see datastructures/ContentEpoch.h): renewed by
     * every insertion or removal of a leaf whose object is a board item, so equal values mean
     * unchanged item entries. Leaves of other objects (autoroute rooms) do not renew it.
     * C++ only; keys the normal contacts cache (board/NormalContactsCache.h).
     */
    std::uint64_t get_item_epoch() const { return item_epoch_; }

    /**
     * True if p_leaf and all its ancestors have p_bit in their layer mask, so no query with that
     * bit prunes it (FREEROUTING_VERIFY_CACHES checks).
     */
    static bool layer_mask_covers(const Leaf& p_leaf, std::uint64_t p_bit);

    /**
     * Outputs some statistic information about the tree.
     */
    void statistics(const std::string& p_message);

    /**
     * Creates the inner node in the ownership list of this tree and returns a
     * raw pointer to it.
     */
    InnerNode* create_inner_node(std::unique_ptr<geometry::planar::RegularTileShape> p_bounding_shape,
        InnerNode* p_parent);

    /**
     * Removes p_node from the ownership list of this tree.
     */
    void destroy_inner_node(InnerNode* p_node);

protected:
    /**
     * Inserts a shape - creates a new leaf with a bounding shape.
     */
    std::unique_ptr<Leaf> insert(Storable& p_object, int p_index);

    virtual void insert(Leaf& p_leaf) = 0;

    virtual void remove_leaf(Leaf* p_leaf) = 0;

    /**
     * The fixed directions for calculating bounding RegularTileShapes of
     * shapes to store in this tree.
     */
    const geometry::planar::ShapeBoundingDirections& bounding_directions;

    /**
     * Root node - initially nullptr.
     */
    TreeNode* root = nullptr;

    /**
     * The number of entries stored in the tree.
     */
    int leaf_count = 0;

    /** Renews the item entry epoch if p_leaf stores a board item (see get_item_epoch). */
    void item_entries_changed(const Leaf& p_leaf)
    {
        if (p_leaf.object != nullptr && p_leaf.object->is_board_item())
        {
            item_epoch_ = next_content_epoch();
        }
    }

private:
    std::uint64_t item_epoch_ = next_content_epoch();

    /**
     * Ownership of all inner nodes created by this tree.
     */
    std::list<std::unique_ptr<TreeNode>> all_nodes_;
};

inline ShapeTree::Leaf* ShapeTree::TreeNode::as_leaf()
{
    return node_kind == Kind::LEAF ? static_cast<Leaf*>(this) : nullptr;
}

inline const ShapeTree::Leaf* ShapeTree::TreeNode::as_leaf() const
{
    return node_kind == Kind::LEAF ? static_cast<const Leaf*>(this) : nullptr;
}

inline ShapeTree::InnerNode* ShapeTree::TreeNode::as_inner()
{
    return node_kind == Kind::INNER ? static_cast<InnerNode*>(this) : nullptr;
}

} // namespace datastructures
} // namespace freerouting