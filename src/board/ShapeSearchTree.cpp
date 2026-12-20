#include "board/ShapeSearchTree.h"

#include <typeinfo>

#include "board/BasicBoard.h"
#include "board/BoardOutline.h"
#include "board/ObstacleArea.h"
#include "board/RoutingBoard.h"
#include "board/Item.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "board/Via.h"
#include "board/PolylineTrace.h"
#include "board/SearchTreeObject.h"
#include "geometry/planar/FortyfiveDegreeBoundingDirections.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/LineSegment.h"
#include "geometry/planar/OrthogonalBoundingDirections.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/RegularTileShape.h"
#include "geometry/planar/Simplex.h"
#include "logger/FRLogger.h"
#include "rules/BoardRules.h"
#include "rules/ClearanceMatrix.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>

namespace freerouting::board {
namespace fp = freerouting::geometry::planar;

namespace {

/**
 * Used to sort the tree entries found by the clearance overlap search by
 * ascending clearance. Port of the Java EntrySortedByClearance.
 */
struct EntrySortedByClearance
{
    const ::freerouting::datastructures::ShapeTree::Leaf* leaf = nullptr;
    int clearance = 0;
    int entry_id_no = 0;
};

struct EntrySortedByClearanceLess
{
    bool operator()(const EntrySortedByClearance& p_a, const EntrySortedByClearance& p_b) const
    {
        if (p_a.clearance != p_b.clearance)
        {
            return p_a.clearance < p_b.clearance;
        }
        return p_a.entry_id_no < p_b.entry_id_no;
    }
};

} // namespace

ShapeSearchTree::ShapeSearchTree(BasicBoard* p_board, int p_compensated_clearance_class_no)
    : ShapeSearchTree(fp::FortyfiveDegreeBoundingDirections::INSTANCE, p_board, p_compensated_clearance_class_no)
{
}

ShapeSearchTree::ShapeSearchTree(const fp::ShapeBoundingDirections& p_directions, BasicBoard* p_board,
    int p_compensated_clearance_class_no)
    : ::freerouting::datastructures::MinAreaTree(p_directions), board_(p_board), compensated_clearance_class_no_(p_compensated_clearance_class_no)
{
}

void ShapeSearchTree::insert(Item* p_item)
{
    if (!p_item)
    {
        return;
    }
    ::freerouting::datastructures::ShapeTree::insert(*p_item);
}

void ShapeSearchTree::insert(Item* p_item, int p_shape_index)
{
    if (!p_item)
    {
        return;
    }
    std::unique_ptr<ShapeTree::Leaf> new_leaf = ::freerouting::datastructures::ShapeTree::insert(*p_item, p_shape_index);
    if (!new_leaf)
    {
        return;
    }
    std::vector<std::unique_ptr<ShapeTree::Leaf>> entries = p_item->take_search_tree_entries(*this);
    entries.push_back(std::move(new_leaf));
    p_item->set_search_tree_entries(std::move(entries), *this);
}

void ShapeSearchTree::insert(SearchTreeObject& p_object)
{
    ::freerouting::datastructures::ShapeTree::insert(p_object);
}

void ShapeSearchTree::remove(Item* p_item)
{
    if (!p_item)
    {
        return;
    }
    // The entries are taken from the item (Java SearchTreeManager.remove calls
    // item.clearSearchTreeEntries()), and stay alive until they are unlinked.
    std::vector<std::unique_ptr<ShapeTree::Leaf>> owned_entries = p_item->take_search_tree_entries(*this);
    std::vector<ShapeTree::Leaf*> entries;
    entries.reserve(owned_entries.size());
    for (const auto& entry : owned_entries)
    {
        entries.push_back(entry.get());
    }
    ::freerouting::datastructures::ShapeTree::remove(entries);
}

ShapeSearchTree::LeafList ShapeSearchTree::overlaps(const fp::IntBox& p_box)
{
    fp::IntOctagon octagon = p_box.bounding_octagon();
    return overlaps(octagon);
}

ShapeSearchTree::LeafList ShapeSearchTree::overlaps(const fp::IntOctagon& p_oct)
{
    return ::freerouting::datastructures::MinAreaTree::overlaps(p_oct);
}

namespace {

[[noreturn]] void layer_mask_failure(const char* p_where)
{
    logger::FRLogger::instance().error(std::string("FREEROUTING_VERIFY_CACHES: layer mask check failed in ") + p_where);
    std::abort();
}

// FREEROUTING_VERIFY_CACHES: p_leaf is on p_layer, so no mask on its path may miss the layer.
void verify_layer_mask(const datastructures::ShapeTree::Leaf& p_leaf, int p_layer, const char* p_where)
{
    if (!datastructures::ShapeTree::layer_mask_covers(p_leaf, datastructures::ShapeTree::layer_bit(p_layer)))
    {
        layer_mask_failure(p_where);
    }
}

} // namespace

ShapeSearchTree::LeafList ShapeSearchTree::overlaps_on_layer(const fp::IntOctagon& p_oct, int p_layer)
{
    if (p_layer < 0)
    {
        return overlaps(p_oct);
    }
    const std::uint64_t layer_mask = layer_bit(p_layer);
    LeafList result = ::freerouting::datastructures::MinAreaTree::overlaps(p_oct, layer_mask);
    if (datastructures::verify_caches_enabled())
    {
        const LeafList all = ::freerouting::datastructures::MinAreaTree::overlaps(p_oct);
        LeafList expected;
        for (Leaf* leaf : all)
        {
            if (leaf->object != nullptr
                && static_cast<SearchTreeObject*>(leaf->object)->shape_layer(leaf->shape_index_in_object) == p_layer)
            {
                verify_layer_mask(*leaf, p_layer, "overlaps_on_layer");
            }
            if ((leaf->layer_mask & layer_mask) != 0)
            {
                expected.push_back(leaf);
            }
        }
        if (expected != result)
        {
            layer_mask_failure("overlaps_on_layer (masked result)");
        }
    }
    return result;
}

void ShapeSearchTree::overlapping_tree_entries(const fp::TileShape& p_shape, int p_layer,
    std::vector<TreeEntry>& p_tree_entries)
{
    overlapping_tree_entries(p_shape, p_layer, std::vector<int>{}, p_tree_entries);
}

void ShapeSearchTree::overlapping_tree_entries(const fp::TileShape& p_shape, int p_layer,
    const std::vector<int>& p_ignore_net_nos, std::vector<TreeEntry>& p_tree_entries)
{
    if (p_shape.is_empty())
    {
        return;
    }
    fp::IntOctagon bounds = p_shape.bounding_shape(bounding_directions);
    // Zero-size (point) query shapes yield a degenerate but bounded octagon;
    // only reject truly unbounded shapes like Java does.
    if (!p_shape.is_bounded())
    {
        logger::FRLogger::instance().warn("ShapeSearchTree.overlapping_tree_entries: p_shape not bounded");
        return;
    }
    LeafList tmp_list = overlaps_on_layer(bounds, p_layer);
    bool is_45_degree = fp::tile_cast<fp::IntOctagon>(&p_shape) != nullptr;

    for (Leaf* curr_leaf : tmp_list)
    {
        if (curr_leaf == nullptr || curr_leaf->object == nullptr)
        {
            continue;
        }
        SearchTreeObject* curr_object = static_cast<SearchTreeObject*>(curr_leaf->object);
        int shape_index = curr_leaf->shape_index_in_object;
        bool ignore_object = p_layer >= 0 && curr_object->shape_layer(shape_index) != p_layer;
        if (!ignore_object)
        {
            for (int curr_net_no : p_ignore_net_nos)
            {
                if (!curr_object->is_obstacle(curr_net_no))
                {
                    ignore_object = true;
                    break;
                }
            }
        }
        if (!ignore_object)
        {
            const fp::TileShape* curr_shape = curr_object->get_tree_shape(*this, shape_index);
            if (curr_shape == nullptr)
            {
                continue;
            }
            bool add_item;
            if (is_45_degree && fp::tile_cast<fp::IntOctagon>(curr_shape) != nullptr)
            {
                // The check for intersection is redundant and therefore skipped
                // for performance reasons.
                add_item = true;
            }
            else
            {
                add_item = shapes_intersect(*curr_shape, p_shape);
            }
            if (add_item)
            {
                p_tree_entries.emplace_back(curr_leaf->object, shape_index);
            }
        }
    }
}

std::vector<ShapeSearchTree::TreeEntry> ShapeSearchTree::overlapping_tree_entries(const fp::TileShape& p_shape, int p_layer)
{
    std::vector<TreeEntry> result;
    overlapping_tree_entries(p_shape, p_layer, std::vector<int>{}, result);
    return result;
}

void ShapeSearchTree::overlapping_objects(const fp::TileShape& p_shape, int p_layer,
    const std::vector<int>& p_ignore_net_nos, std::set<SearchTreeObject*, TreeStorableLess>& p_obstacles)
{
    std::vector<TreeEntry> tree_entries;
    overlapping_tree_entries(p_shape, p_layer, p_ignore_net_nos, tree_entries);
    for (const TreeEntry& curr_entry : tree_entries)
    {
        if (curr_entry.object != nullptr)
        {
            p_obstacles.insert(static_cast<SearchTreeObject*>(curr_entry.object));
        }
    }
}

std::set<SearchTreeObject*, TreeStorableLess> ShapeSearchTree::overlapping_objects(const fp::TileShape& p_shape, int p_layer)
{
    std::set<SearchTreeObject*, TreeStorableLess> result;
    overlapping_objects(p_shape, p_layer, std::vector<int>{}, result);
    return result;
}

void ShapeSearchTree::overlapping_tree_entries_with_clearance_exact(const fp::TileShape& p_shape, int p_layer,
    const std::vector<int>& p_ignore_net_nos, int p_cl_type, std::vector<TreeEntry>& p_obstacle_entries)
{
    if (p_shape.is_empty())
    {
        return;
    }
    if (board_ == nullptr)
    {
        logger::FRLogger::instance().warn("ShapeSearchTree.overlapping_tree_entries_with_clearance: board is null");
        return;
    }
    const rules::ClearanceMatrix& cl_matrix = board_->get_rules().get_clearance_matrix();
    fp::IntOctagon bounds = p_shape.bounding_shape(bounding_directions);
    if (!p_shape.is_bounded())
    {
        logger::FRLogger::instance().warn("ShapeSearchTree.overlapping_tree_entries_with_clearance: p_shape is not bounded");
        return;
    }
    // the maximum on the layer across all clearance classes is a safe upper
    // bound for the per-class maximum used in Java
    int max_clearance = static_cast<int>(1.2 * cl_matrix.get_max_value_on_layer(p_layer));
    // search with the bounds enlarged by the maximum clearance to get all
    // candidates for overlap
    fp::IntOctagon offset_bounds = bounds.offset(max_clearance);
    LeafList tmp_list = overlaps_on_layer(offset_bounds, p_layer);
    // sort the found items by their clearance to p_cl_type on layer p_layer
    std::set<EntrySortedByClearance, EntrySortedByClearanceLess> sorted_items;
    // Java numbers the entries of each call from 0 (local nextEntryId). A process-wide counter
    // is shared by the optimizer worker threads: two threads could draw the same number, and the
    // set then drops one of two entries with equal clearance.
    int next_entry_id = 0;

    for (Leaf* curr_leaf : tmp_list)
    {
        if (curr_leaf == nullptr || curr_leaf->object == nullptr)
        {
            continue;
        }
        SearchTreeObject* curr_object = static_cast<SearchTreeObject*>(curr_leaf->object);
        int shape_index = curr_leaf->shape_index_in_object;
        bool ignore_item = p_layer >= 0 && curr_object->shape_layer(shape_index) != p_layer;
        if (!ignore_item)
        {
            for (int curr_net_no : p_ignore_net_nos)
            {
                if (!curr_object->is_obstacle(curr_net_no))
                {
                    ignore_item = true;
                    break;
                }
            }
        }
        if (!ignore_item)
        {
            const Item* curr_item = as_board_item(curr_object);
            int curr_clearance = 0;
            if (curr_item != nullptr)
            {
                curr_clearance = cl_matrix.get_value(p_cl_type, curr_item->get_clearance_class(), p_layer, true);
            }
            sorted_items.insert(EntrySortedByClearance{curr_leaf, curr_clearance, next_entry_id++});
        }
    }
    int curr_half_clearance = 0;
    std::unique_ptr<fp::TileShape> curr_offset_shape;
    for (const EntrySortedByClearance& tmp_entry : sorted_items)
    {
        int tmp_half_clearance = tmp_entry.clearance / 2;
        if (tmp_half_clearance != curr_half_clearance)
        {
            curr_half_clearance = tmp_half_clearance;
            curr_offset_shape = enlarge_tile(p_shape, curr_half_clearance);
        }
        if (!curr_offset_shape)
        {
            continue;
        }
        const fp::TileShape* tmp_shape = tmp_entry.leaf->object->get_tree_shape(*this, tmp_entry.leaf->shape_index_in_object);
        if (tmp_shape == nullptr)
        {
            continue;
        }
        std::unique_ptr<fp::TileShape> tmp_offset_shape = enlarge_tile(*tmp_shape, curr_half_clearance);
        if (!tmp_offset_shape)
        {
            continue;
        }
        if (shapes_intersect(*curr_offset_shape, *tmp_offset_shape))
        {
            p_obstacle_entries.emplace_back(tmp_entry.leaf->object, tmp_entry.leaf->shape_index_in_object);
        }
    }
}

std::vector<ShapeSearchTree::TreeEntry> ShapeSearchTree::overlapping_tree_entries_with_clearance(
    const fp::TileShape& p_shape, int p_layer, const std::vector<int>& p_ignore_net_nos, int p_cl_type)
{
    std::vector<TreeEntry> result;
    if (is_clearance_compensation_used())
    {
        overlapping_tree_entries(p_shape, p_layer, p_ignore_net_nos, result);
    }
    else
    {
        overlapping_tree_entries_with_clearance_exact(p_shape, p_layer, p_ignore_net_nos, p_cl_type, result);
    }
    return result;
}

void ShapeSearchTree::overlapping_objects_with_clearance(const fp::TileShape& p_shape, int p_layer,
    const std::vector<int>& p_ignore_net_nos, int p_cl_type, std::set<SearchTreeObject*, TreeStorableLess>& p_obstacles)
{
    std::vector<TreeEntry> tree_entries;
    if (is_clearance_compensation_used())
    {
        overlapping_tree_entries(p_shape, p_layer, p_ignore_net_nos, tree_entries);
    }
    else
    {
        overlapping_tree_entries_with_clearance_exact(p_shape, p_layer, p_ignore_net_nos, p_cl_type, tree_entries);
    }
    for (const TreeEntry& curr_entry : tree_entries)
    {
        if (curr_entry.object != nullptr)
        {
            p_obstacles.insert(static_cast<SearchTreeObject*>(curr_entry.object));
        }
    }
}

std::set<Item*, TreeStorableLess> ShapeSearchTree::overlapping_items_with_clearance(const fp::TileShape& p_shape,
    int p_layer, const std::vector<int>& p_ignore_net_nos, int p_clearance_class)
{
    std::set<SearchTreeObject*, TreeStorableLess> overlaps;
    overlapping_objects_with_clearance(p_shape, p_layer, p_ignore_net_nos, p_clearance_class, overlaps);
    std::set<Item*, TreeStorableLess> result;
    for (SearchTreeObject* curr_object : overlaps)
    {
        if (Item* curr_item = as_board_item(curr_object))
        {
            result.insert(curr_item);
        }
    }
    return result;
}

bool ShapeSearchTree::shapes_intersect(const fp::TileShape& p_a, const fp::TileShape& p_b)
{
    // Java Shape.intersects (type dispatch, exact for a Simplex). Comparing bounding octagons
    // found obstacles near a diagonal trace shape that Java does not see (T616).
    return p_a.intersects(p_b);
}

std::unique_ptr<fp::TileShape> ShapeSearchTree::enlarge_tile(const fp::TileShape& p_shape, int p_offset)
{
    if (const auto* octagon = fp::tile_cast<fp::IntOctagon>(&p_shape))
    {
        return std::make_unique<fp::IntOctagon>(octagon->enlarge(p_offset));
    }
    if (const auto* box = fp::tile_cast<fp::IntBox>(&p_shape))
    {
        return std::make_unique<fp::IntOctagon>(box->enlarge(p_offset));
    }
    if (const auto* simplex = fp::tile_cast<fp::Simplex>(&p_shape))
    {
        return std::make_unique<fp::Simplex>(simplex->enlarge(p_offset));
    }
    logger::FRLogger::instance().warn("ShapeSearchTree.enlarge_tile: unsupported tile shape type");
    return nullptr;
}

std::unique_ptr<fp::TileShape> ShapeSearchTree::intersection_of_two_shapes(
    const fp::TileShape& p_first, const fp::TileShape& p_second)
{
    return fp::TileShape::intersection_of(p_first, p_second);
}

bool ShapeSearchTree::shape_contains(const fp::TileShape& p_outer, const fp::TileShape& p_inner)
{
    // Java ignoreShape.contains(intersection): both are TileShapes, so Java resolves it to
    // TileShape.contains(TileShape) (corner containment), also for a Simplex.
    return p_outer.contains(p_inner);
}

void ShapeSearchTree::restrain_shape(const CompleteShapePiece& p_room,
    const fp::TileShape& p_obstacle_shape, std::vector<CompleteShapePiece>& p_result)
{
    // Port of Java ShapeSearchTree.restrainShape(...). The obstacle is always
    // converted to a Simplex to match the Java semantics: "otherwise border_lines
    // of length 0 for octagons may not be handled correctly".
    fp::Simplex obstacle_simplex = p_obstacle_shape.to_Simplex();

    const fp::TileShape* shape_to_be_contained = p_room.contained_shape.get();
    if (shape_to_be_contained == nullptr || shape_to_be_contained->is_empty())
    {
        return;
    }
    const fp::TileShape* room_shape = p_room.shape.get();
    if (room_shape == nullptr)
    {
        return;
    }

    // Search the edge line of obstacle_simplex, so that shape_to_be_contained
    // are on the right side of this line, and that the line segment intersects
    // with the interior of the room shape. If there are more than 1 such lines
    // take the line which is furthest away from shape_to_be_contained. Then
    // intersect the room shape with the halfplane defined by the opposite of
    // this line.
    std::optional<fp::Line> cut_line;
    double cut_line_distance = -1;
    for (int i = 0; i < obstacle_simplex.border_line_count(); ++i)
    {
        fp::LineSegment current_line_segment(obstacle_simplex, i);
        if (room_shape->is_intersected_interior_by(current_line_segment))
        {
            fp::Line current_line = obstacle_simplex.border_line(i);
            double current_min_distance = shape_to_be_contained->distance_to_the_left(current_line);
            if (current_min_distance > cut_line_distance)
            {
                cut_line_distance = current_min_distance;
                cut_line = current_line.opposite();
            }
        }
    }

    if (cut_line.has_value())
    {
        std::unique_ptr<fp::TileShape> result_piece = fp::TileShape::get_instance(*cut_line);
        result_piece = intersection_of_two_shapes(*result_piece, *room_shape);
        if (result_piece->dimension() >= 2)
        {
            CompleteShapePiece new_piece;
            new_piece.shape = std::move(result_piece);
            new_piece.contained_shape = shape_to_be_contained->clone();
            p_result.push_back(std::move(new_piece));
        }
    }
    else
    {
        // There is no cut line, so that all of shape_to_be_contained is
        // completely on the right side of that line. Search a cut line, so
        // that at least part of shape_to_be_contained is on the right side.
        if (shape_to_be_contained->dimension() < 1)
        {
            // There is already a completed expansion room around shape_to_be_contained.
            return;
        }
        for (int i = 0; i < obstacle_simplex.border_line_count(); ++i)
        {
            fp::LineSegment current_line_segment(obstacle_simplex, i);
            if (room_shape->is_intersected_interior_by(current_line_segment))
            {
                fp::Line current_line = obstacle_simplex.border_line(i);
                if (shape_to_be_contained->side_of(current_line) == fp::Side::COLLINEAR)
                {
                    // current_line intersects with the interior of shape_to_be_contained
                    cut_line = current_line.opposite();
                    break;
                }
            }
        }
        if (!cut_line.has_value())
        {
            // cut line not found, parts or the whole of the shape may be
            // already occupied from somewhere else.
            return;
        }
        // Calculate the new shape to be contained in the result shape.
        std::unique_ptr<fp::TileShape> cut_half_plane = fp::TileShape::get_instance(*cut_line);
        std::unique_ptr<fp::TileShape> new_shape_to_be_contained =
            intersection_of_two_shapes(*shape_to_be_contained, *cut_half_plane);

        std::unique_ptr<fp::TileShape> result_piece = intersection_of_two_shapes(*room_shape, *cut_half_plane);
        if (result_piece->dimension() >= 2)
        {
            CompleteShapePiece new_piece;
            new_piece.shape = std::move(result_piece);
            new_piece.contained_shape = std::move(new_shape_to_be_contained);
            p_result.push_back(std::move(new_piece));
        }
        std::unique_ptr<fp::TileShape> opposite_half_plane = fp::TileShape::get_instance(cut_line->opposite());
        std::unique_ptr<fp::TileShape> rest_piece = intersection_of_two_shapes(*room_shape, *opposite_half_plane);
        if (rest_piece->dimension() >= 2)
        {
            std::unique_ptr<fp::TileShape> rest_shape_to_be_contained =
                intersection_of_two_shapes(*shape_to_be_contained, *opposite_half_plane);
            CompleteShapePiece rest_piece_struct;
            rest_piece_struct.shape = std::move(rest_piece);
            rest_piece_struct.contained_shape = std::move(rest_shape_to_be_contained);
            restrain_shape(rest_piece_struct, p_obstacle_shape, p_result);
        }
    }
}

void ShapeSearchTree::divide_large_room(const fp::IntBox& p_board_box, std::vector<CompleteShapePiece>& p_rooms)
{
    // Port of Java ShapeSearchTree.divideLargeRoom(...). Makes sure that on
    // each layer there will be more than 1 free space room, even if there are
    // no objects on the layer.
    if (p_rooms.size() != 1)
    {
        return;
    }
    CompleteShapePiece& current_room = p_rooms[0];
    fp::IntBox room_bounding_box = current_room.shape->bounding_box();
    if (2 * room_bounding_box.height() <= p_board_box.height()
        || 2 * room_bounding_box.width() <= p_board_box.width())
    {
        return;
    }
    double max_section_width = 0.5 * std::max(p_board_box.height(), p_board_box.width());
    std::vector<fp::IntBox> section_boxes = room_bounding_box.divide_into_sections(max_section_width);
    std::vector<CompleteShapePiece> result;
    result.reserve(section_boxes.size());
    for (const fp::IntBox& current_section_box : section_boxes)
    {
        CompleteShapePiece current_section;
        current_section.shape =
            intersection_of_two_shapes(*current_room.shape, current_section_box);
        if (current_section.shape->dimension() != 2)
        {
            continue;
        }
        current_section.contained_shape =
            intersection_of_two_shapes(*current_room.contained_shape, current_section_box);
        result.push_back(std::move(current_section));
    }
    p_rooms = std::move(result);
}

std::vector<ShapeSearchTree::CompleteShapePiece> ShapeSearchTree::complete_shape(
    const CompleteShapeInput& p_input)
{
    // Port of Java ShapeSearchTree.completeShapeUnlocked(...).
    std::vector<CompleteShapePiece> result;
    if (p_input.contained_shape == nullptr)
    {
        logger::FRLogger::instance().warn("ShapeSearchTree.complete_shape: contained shape expected");
        return result;
    }
    // The room to be completed starts as the whole board box (Java
    // shapeToBeContained = board.getBoundingBox()), intersected with the input
    // room shape if present.
    const fp::IntBox board_box = board_ != nullptr ? board_->get_bounding_box() : fp::IntBox::EMPTY;
    std::unique_ptr<fp::TileShape> start_shape = std::make_unique<fp::IntBox>(board_box);
    if (p_input.shape != nullptr)
    {
        start_shape = intersection_of_two_shapes(*start_shape, *p_input.shape);
    }
    fp::IntOctagon bounding_shape = start_shape->bounding_shape(bounding_directions);
    if (start_shape->dimension() == 2)
    {
        CompleteShapePiece new_piece;
        new_piece.shape = start_shape->clone();
        new_piece.contained_shape = p_input.contained_shape->clone();
        result.push_back(std::move(new_piece));
    }

    // Deviation from Java: Java returns an empty result when the root is null.
    // Here the whole board is used instead, so that a room is always completed
    // on an empty tree. This matches the expected drill behaviour for boards
    // without obstacles.
    std::vector<Leaf*> overlapping_leaves;
    // C++ only: leaves off the room layer are skipped below, so the layer masks prune them (all
    // leaves with FREEROUTING_VERIFY_CACHES=1, which checks the masks of the used leaves instead).
    const bool verify_masks = datastructures::verify_caches_enabled();
    const std::uint64_t room_mask = verify_masks ? ALL_LAYERS : layer_bit(p_input.layer);
    if (root != nullptr)
    {
        std::vector<TreeNode*> stack;
        stack.reserve(64);
        stack.push_back(root);
        while (!stack.empty())
        {
            TreeNode* current_node = stack.back();
            stack.pop_back();
            if (current_node->bounding_shape != nullptr && (current_node->layer_mask & room_mask) != 0
                && fp::tile_intersects(*current_node->bounding_shape, bounding_shape))
            {
                if (auto* leaf = current_node->as_leaf())
                {
                    overlapping_leaves.push_back(leaf);
                }
                else if (auto* inner = current_node->as_inner())
                {
                    stack.push_back(inner->first_child);
                    stack.push_back(inner->second_child);
                }
            }
        }
        // Sort the obstacles by the tree order of their leaves to get a
        // deterministic room partitioning (mirrors the Java Collections.sort).
        std::sort(overlapping_leaves.begin(), overlapping_leaves.end(),
            [](const Leaf* p_a, const Leaf* p_b)
            {
                return p_a->compare_to(*p_b) < 0;
            });
    }

    for (Leaf* current_leaf : overlapping_leaves)
    {
        if (current_leaf == nullptr || current_leaf->object == nullptr)
        {
            continue;
        }
        SearchTreeObject* current_object = static_cast<SearchTreeObject*>(current_leaf->object);
        int shape_index = current_leaf->shape_index_in_object;
        if (current_object->is_trace_obstacle(p_input.net_no)
            && current_object->shape_layer(shape_index) == p_input.layer
            && current_object != p_input.ignore_object)
        {
            if (verify_masks)
            {
                verify_layer_mask(*current_leaf, p_input.layer, "complete_shape");
            }
            const fp::TileShape* current_object_shape =
                current_object->get_tree_shape(*this, shape_index);
            if (current_object_shape == nullptr)
            {
                continue;
            }
            std::vector<CompleteShapePiece> new_result;
            fp::IntOctagon new_bounding_shape = fp::IntOctagon::EMPTY;
            for (const CompleteShapePiece& current_piece : result)
            {
                bool something_changed = false;
                std::unique_ptr<fp::TileShape> intersection =
                    intersection_of_two_shapes(*current_piece.shape, *current_object_shape);
                if (intersection->dimension() == 2)
                {
                    bool ignore_expansion_room =
                        current_object->is_free_space_room() && p_input.ignore_shape != nullptr
                        && shape_contains(*p_input.ignore_shape, *intersection);
                    if (!ignore_expansion_room)
                    {
                        something_changed = true;
                        restrain_shape(current_piece, *current_object_shape, new_result);
                        // The bounding shape must include all accumulated rooms.
                        for (const CompleteShapePiece& tmp_piece : new_result)
                        {
                            new_bounding_shape = new_bounding_shape.union_with(
                                tmp_piece.shape->bounding_shape(bounding_directions));
                        }
                    }
                }
                if (!something_changed)
                {
                    CompleteShapePiece clone_piece;
                    clone_piece.shape = current_piece.shape->clone();
                    clone_piece.contained_shape = current_piece.contained_shape->clone();
                    new_result.push_back(std::move(clone_piece));
                    new_bounding_shape = new_bounding_shape.union_with(
                        current_piece.shape->bounding_shape(bounding_directions));
                }
            }
            result = std::move(new_result);
            bounding_shape = new_bounding_shape;
        }
    }
    divide_large_room(board_box, result);
    return result;
}

std::vector<Item*> ShapeSearchTree::find_nearby(const fp::IntBox& p_box, int p_layer, int p_from_x, int p_from_y)
{
    (void)p_box;
    (void)p_layer;
    std::vector<Item*> result;

    // Search in expanding radius
    int search_radius = 5000;
    int step = 1000;

    for (int r = step; r <= search_radius; r += step)
    {
        fp::IntBox search_box(fp::IntPoint(p_from_x - r, p_from_y - r), fp::IntPoint(p_from_x + r, p_from_y + r));

        LeafList overlaps = this->overlaps(search_box);

        for (Leaf* leaf : overlaps)
        {
            if (leaf && leaf->object)
            {
                result.push_back(static_cast<Item*>(leaf->object));
            }
        }

        // Return items if we found any
        if (!result.empty())
        {
            break;
        }
    }

    return result;
}

namespace {

// Java ShapeSearchTree.DRILL_HOLE_CLEARANCE_MARGIN
constexpr int kDrillHoleClearanceMargin = 10;

// Port of Java ShapeSearchTree.drillHoleObstacle: the drill hole as a circle,
// or nullptr if the hole clearance rule is disabled.
std::unique_ptr<fp::Shape> drill_hole_obstacle(const BasicBoard* p_board, const DrillItem& p_drill_item)
{
    if (p_board == nullptr || p_board->get_rules().get_hole_clearance() <= 0 || p_drill_item.get_padstack() == nullptr)
    {
        return nullptr;
    }
    const double drill_radius = p_drill_item.get_padstack()->get_drill_radius();
    if (drill_radius <= 0)
    {
        return nullptr;
    }
    return std::make_unique<fp::Circle>(p_drill_item.get_center(), static_cast<int64_t>(std::ceil(drill_radius)));
}

} // namespace

// Port of Java ShapeSearchTree.drillHoleClearanceDelta: extra obstacle
// inflation, so that copper of other nets stays hole_clearance away from the
// drill hole of the item and not just from its copper pad.
static int drill_hole_clearance_delta(const BasicBoard* p_board, int p_compensated_clearance_class_no,
    const DrillItem& p_drill_item, const fp::Shape* p_shape, int p_layer)
{
    if (p_board == nullptr)
    {
        return 0;
    }
    const int hole_clearance = p_board->get_rules().get_hole_clearance();
    if (hole_clearance <= 0 || p_shape == nullptr || p_drill_item.get_padstack() == nullptr)
    {
        return 0;
    }
    const Padstack* padstack = p_drill_item.get_padstack();
    const double drill_radius = padstack->get_drill_radius();
    if (drill_radius <= 0)
    {
        return 0;
    }
    double copper_radius;
    if (padstack->is_hole_only())
    {
        copper_radius = drill_radius;
    }
    else
    {
        copper_radius = p_shape->border_distance(p_drill_item.get_center().to_float());
        if (copper_radius <= 0)
        {
            const fp::Shape* pad_shape = padstack->get_shape(p_layer);
            copper_radius = pad_shape == nullptr ? drill_radius : pad_shape->border_distance(fp::FloatPoint(0, 0));
        }
    }
    const int clearance_class = p_compensated_clearance_class_no > 0 ? p_compensated_clearance_class_no
                                                                     : rules::BoardRules::default_clearance_class();
    const int copper_clearance = p_board->get_rules().get_clearance_matrix().get_value(
        p_drill_item.get_clearance_class(), clearance_class, p_layer, false);
    return std::max(0, static_cast<int>(std::ceil(drill_radius + hole_clearance + kDrillHoleClearanceMargin
                                                 - copper_radius - copper_clearance)));
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree::calculate_tree_shapes(const DrillItem& p_drill_item) const
{
    // Port of Java ShapeSearchTree.calculateTreeShapes(DrillItem).
    std::vector<std::shared_ptr<fp::TileShape>> result;
    if (board_ == nullptr)
    {
        return result;
    }
    const int shape_count = p_drill_item.tile_shape_count();
    result.resize(static_cast<size_t>(shape_count));
    const rules::AngleRestriction angle_restriction = board_->get_rules().get_trace_angle_restriction();
    for (int i = 0; i < shape_count; ++i)
    {
        const fp::Shape* curr_shape = p_drill_item.get_shape(i);
        std::unique_ptr<fp::Shape> hole_shape;
        if (curr_shape == nullptr)
        {
            hole_shape = drill_hole_obstacle(board_, p_drill_item);
            curr_shape = hole_shape.get();
        }
        if (curr_shape == nullptr)
        {
            continue;
        }
        std::unique_ptr<fp::TileShape> curr_tile_shape;
        if (angle_restriction == rules::AngleRestriction::RIGHT)
        {
            curr_tile_shape = std::make_unique<fp::IntBox>(curr_shape->bounding_box());
        }
        else if (angle_restriction == rules::AngleRestriction::FORTY_FIVE)
        {
            curr_tile_shape = std::make_unique<fp::IntOctagon>(
                curr_shape->bounding_shape(fp::FortyfiveDegreeBoundingDirections::INSTANCE));
        }
        else
        {
            curr_tile_shape = curr_shape->bounding_tile();
        }
        int offset_width =
            clearance_compensation_value(p_drill_item.get_clearance_class(), p_drill_item.shape_layer(i));
        offset_width += drill_hole_clearance_delta(
            board_, compensated_clearance_class_no_, p_drill_item, curr_shape, p_drill_item.shape_layer(i));
        if (curr_tile_shape == nullptr)
        {
            logger::FRLogger::instance().warn("ShapeSearchTree.calculate_tree_shapes: shape is null");
        }
        else
        {
            curr_tile_shape = curr_tile_shape->enlarge(offset_width);
        }
        result[i] = std::move(curr_tile_shape);
    }
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree::calculate_tree_shapes(
    const BoardOutline& p_board_outline) const
{
    std::vector<std::shared_ptr<fp::TileShape>> result;
    if (board_ == nullptr)
    {
        return result;
    }
    const int layer_count = board_->get_layer_count();
    if (p_board_outline.keepout_outside_outline_generated())
    {
        const fp::Area* keepout = p_board_outline.get_keepout_area();
        if (keepout == nullptr)
        {
            return result;
        }
        const std::vector<std::unique_ptr<fp::TileShape>>& convex_shapes = keepout->split_to_convex();
        for (int layer = 0; layer < layer_count; ++layer)
        {
            for (const auto& curr_convex_shape : convex_shapes)
            {
                const int offset_width = clearance_compensation_value(p_board_outline.get_clearance_class(), layer);
                result.push_back(curr_convex_shape->enlarge(offset_width));
            }
        }
        return result;
    }
    // Only the line shapes of the outline are inserted as obstacles into the tree.
    const int half_width = p_board_outline.get_half_width();
    for (int layer = 0; layer < layer_count; ++layer)
    {
        for (int shape_index = 0; shape_index < p_board_outline.shape_count(); ++shape_index)
        {
            const fp::PolylineShape* curr_outline_shape = p_board_outline.get_shape(shape_index);
            const int border_line_count = curr_outline_shape->border_line_count();
            std::vector<fp::Line> curr_line_arr{ curr_outline_shape->border_line(border_line_count - 1),
                curr_outline_shape->border_line(0), curr_outline_shape->border_line(0) };
            for (int i = 0; i < border_line_count; ++i)
            {
                curr_line_arr[1] = curr_outline_shape->border_line(i);
                curr_line_arr[2] = curr_outline_shape->border_line((i + 1) % border_line_count);
                const fp::Polyline tmp_polyline(curr_line_arr);
                const int cmp_value = clearance_compensation_value(p_board_outline.get_clearance_class(), layer);
                result.push_back(tmp_polyline.offset_shape(half_width + cmp_value, 0));
                curr_line_arr[0] = curr_line_arr[1];
            }
        }
    }
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree::calculate_tree_shapes(
    const ObstacleArea& p_obstacle_area) const
{
    std::vector<std::shared_ptr<fp::TileShape>> result;
    if (board_ == nullptr)
    {
        return result;
    }
    const std::vector<std::unique_ptr<fp::TileShape>>& convex_shapes = p_obstacle_area.split_to_convex();
    double max_tree_shape_width = 50000;
    const auto* routing_board = dynamic_cast<const RoutingBoard*>(board_);
    if (routing_board != nullptr && routing_board->communication() != nullptr
        && routing_board->communication()->host_cad_exists())
    {
        max_tree_shape_width =
            std::min(500 * routing_board->communication()->get_resolution(Unit::MIL), max_tree_shape_width);
    }
    for (const auto& curr_convex_shape : convex_shapes)
    {
        const int offset_width =
            clearance_compensation_value(p_obstacle_area.get_clearance_class(), p_obstacle_area.get_layer());
        std::unique_ptr<fp::TileShape> enlarged = curr_convex_shape->enlarge(offset_width);
        for (auto& section : enlarged->divide_into_sections(max_tree_shape_width))
        {
            result.push_back(std::move(section));
        }
    }
    return result;
}

int ShapeSearchTree::clearance_compensation_value(int p_clearance_class_no, int p_layer) const
{
    if (p_clearance_class_no <= 0 || !is_clearance_compensation_used() || board_ == nullptr)
    {
        return 0;
    }

    const auto& rules = board_->get_rules();
    int value = rules.get_clearance_matrix().get_value(p_clearance_class_no, compensated_clearance_class_no_, p_layer, false);
    int compensation = rules.get_clearance_matrix().get_clearance_compensation_value(compensated_clearance_class_no_, p_layer);

    return std::max(0, value - compensation);
}

void ShapeSearchTree::change_item_shape(Item* p_item, int p_shape_index,
    std::shared_ptr<fp::TileShape> p_new_shape)
{
    if (p_item == nullptr)
    {
        return;
    }
    // Java: Leaf[] oldEntries = item.getSearchTreeEntries(this). The entries
    // are moved out first, so the old leaf can be released after it is removed
    // from the tree.
    std::vector<std::unique_ptr<ShapeTree::Leaf>> old_entries = p_item->take_search_tree_entries(*this);
    if (p_shape_index < 0 || static_cast<size_t>(p_shape_index) >= old_entries.size())
    {
        logger::FRLogger::instance().warn("ShapeSearchTree.change_item_shape: shape index out of range");
        p_item->set_search_tree_entries(std::move(old_entries), *this);
        return;
    }

    // Java: removeLeaf(oldEntries[shapeIndex]). The leaf object itself stays
    // alive until old_entries goes out of scope.
    if (old_entries[p_shape_index] != nullptr)
    {
        ::freerouting::datastructures::ShapeTree::remove({old_entries[p_shape_index].get()});
    }

    // Java: newPrecalculatedTreeShapes[i] = (i == shapeIndex) ? newShape :
    // item.getTreeShape(this, i). item.getTreeShape lazily calculates the
    // shapes; the untouched shapes are shared with the stored array.
    p_item->tree_shape_count(*this);
    std::vector<std::shared_ptr<fp::TileShape>> new_shapes;
    if (const std::vector<std::shared_ptr<fp::TileShape>>* precalculated =
            p_item->get_precalculated_tree_shapes(*this))
    {
        new_shapes = *precalculated;
    }
    new_shapes.resize(old_entries.size());
    new_shapes[p_shape_index] = p_new_shape;
    p_item->set_precalculated_tree_shapes(std::move(new_shapes), *this);

    // Java: newLeafArr[shapeIndex] = insert(item, shapeIndex), then
    // item.setSearchTreeEntries(newLeafArr, this).
    std::vector<std::unique_ptr<ShapeTree::Leaf>> new_entries(old_entries.size());
    for (size_t i = 0; i < old_entries.size(); ++i)
    {
        if (i != static_cast<size_t>(p_shape_index))
        {
            new_entries[i] = std::move(old_entries[i]);
        }
    }
    new_entries[p_shape_index] = ::freerouting::datastructures::ShapeTree::insert(*p_item, p_shape_index);
    p_item->set_search_tree_entries(std::move(new_entries), *this);
}

void ShapeSearchTree::reduce_trace_shape_at_tie_pin(Pin* p_tie_pin, PolylineTrace* p_trace)
{
    if (p_tie_pin == nullptr || p_trace == nullptr)
    {
        return;
    }
    const fp::TileShape* pin_shape = p_tie_pin->get_tree_shape_on_layer(this, p_trace->get_layer());
    if (pin_shape == nullptr)
    {
        // Java would fail with a NullPointerException in the intersection
        // below; the C++ port skips the reduction instead (the pin has no
        // shape on the layer of the trace).
        return;
    }
    fp::FloatPoint compare_corner;
    int trace_shape_no;
    if (p_trace->first_corner().equals(&p_tie_pin->get_center()))
    {
        trace_shape_no = 0;
        compare_corner = p_trace->polyline().corner_approx(1);
    }
    else if (p_trace->last_corner().equals(&p_tie_pin->get_center()))
    {
        trace_shape_no = p_trace->corner_count() - 2;
        compare_corner = p_trace->polyline().corner_approx(p_trace->corner_count() - 2);
    }
    else
    {
        return;
    }
    const fp::TileShape* trace_shape = p_trace->get_tree_shape(*this, trace_shape_no);
    if (trace_shape == nullptr)
    {
        return;
    }
    std::unique_ptr<fp::TileShape> intersection = fp::TileShape::intersection_of(*trace_shape, *pin_shape);
    if (intersection == nullptr || intersection->dimension() < 2)
    {
        return;
    }
    std::vector<std::unique_ptr<fp::TileShape>> shape_pieces = trace_shape->cutout(*pin_shape);
    std::shared_ptr<fp::TileShape> new_trace_shape = std::make_shared<fp::Simplex>(fp::Simplex::EMPTY);
    bool shape_selected = false;
    for (std::unique_ptr<fp::TileShape>& current_piece : shape_pieces)
    {
        if (current_piece == nullptr || current_piece->dimension() != 2)
        {
            continue;
        }
        // Java keeps the identity check against Simplex.EMPTY on every
        // iteration: the first 2-dimensional piece is always taken, later
        // pieces only replace it when they contain the compare corner.
        if (!shape_selected || current_piece->contains(compare_corner))
        {
            new_trace_shape = std::shared_ptr<fp::TileShape>(std::move(current_piece));
            shape_selected = true;
        }
    }
    change_item_shape(p_trace, trace_shape_no, new_trace_shape);
}

void ShapeSearchTree::clear()
{
    // Removes all leaves generically. This also covers non-Item storables
    // (e.g. complete expansion rooms), which would be an invalid
    // static_cast to Item otherwise.
    std::vector<ShapeTree::Leaf*> leaves = this->to_array();
    ::freerouting::datastructures::ShapeTree::remove(leaves);
}

bool ShapeSearchTree::validate_entries(Item* p_item) const
{
    if (p_item == nullptr)
    {
        return true;
    }
    std::vector<ShapeTree::Leaf*> entries = p_item->get_search_tree_entries(const_cast<ShapeSearchTree&>(*this));
    for (int i = 0; i < static_cast<int>(entries.size()); ++i)
    {
        if (entries[i] == nullptr || entries[i]->shape_index_in_object != i)
        {
            logger::FRLogger::instance().warn("ShapeSearchTree.validate_entries: entry " + std::to_string(i) + " invalid");
            return false;
        }
    }
    return true;
}

std::string ShapeSearchTree::to_string() const
{
    return "ShapeSearchTree" + std::string("_") + std::to_string(compensated_clearance_class_no_);
}

ShapeSearchTree90Degree::ShapeSearchTree90Degree(BasicBoard* p_board, int p_compensated_clearance_class_no)
    : ShapeSearchTree(fp::OrthogonalBoundingDirections::INSTANCE, p_board, p_compensated_clearance_class_no)
{
}

ShapeSearchTree45Degree::ShapeSearchTree45Degree(BasicBoard* p_board, int p_compensated_clearance_class_no)
    : ShapeSearchTree(fp::FortyfiveDegreeBoundingDirections::INSTANCE, p_board, p_compensated_clearance_class_no)
{
}

// ---------------------------------------------------------------------------------------------
// ShapeSearchTree45Degree (Java board/searchtree/ShapeSearchTree45Degree.java)
// ---------------------------------------------------------------------------------------------

namespace {

/**
 * Java TileShape.isEmpty: an IntOctagon is empty only if it is IntOctagon.EMPTY (the C++
 * IntOctagon::is_empty also treats degenerate octagons as empty, 01_MEMORY gotcha 15).
 */
bool java_tile_is_empty(const fp::TileShape& p_shape)
{
    if (const auto* octagon = fp::tile_cast<fp::IntOctagon>(&p_shape))
    {
        return *octagon == fp::IntOctagon::EMPTY;
    }
    return p_shape.is_empty();
}

/** Java TileShape.contains(TileShape): every corner of p_inner lies in p_outer. */
bool java_tile_contains(const fp::TileShape& p_outer, const fp::TileShape& p_inner)
{
    for (int i = 0; i < p_inner.border_line_count(); ++i)
    {
        if (p_outer.is_outside(*p_inner.corner_exact(i)))
        {
            return false;
        }
    }
    return true;
}

/**
 * Java obstacleSegmentTouchesInside: the border line segment p_obstacle_border_line_no of the
 * obstacle intersects the inside of p_room_shape.
 */
bool obstacle_segment_touches_inside(
    const fp::IntOctagon& p_obstacle_shape, int p_obstacle_border_line_no, const fp::IntOctagon& p_room_shape)
{
    int curr_border_line_no = p_obstacle_border_line_no;
    const int curr_obstacle_corner_x = static_cast<int>(p_obstacle_shape.corner_x(p_obstacle_border_line_no));
    const int curr_obstacle_corner_y = static_cast<int>(p_obstacle_shape.corner_y(p_obstacle_border_line_no));
    for (int j = 0; j < 5; ++j)
    {
        if (p_room_shape.side_of_border_line(curr_obstacle_corner_x, curr_obstacle_corner_y, curr_border_line_no)
            != fp::Side::ON_THE_LEFT)
        {
            return false;
        }
        curr_border_line_no = (curr_border_line_no + 1) % 8;
    }
    const int next_obstacle_border_line_no = (p_obstacle_border_line_no + 1) % 8;
    const int next_obstacle_corner_x = static_cast<int>(p_obstacle_shape.corner_x(next_obstacle_border_line_no));
    const int next_obstacle_corner_y = static_cast<int>(p_obstacle_shape.corner_y(next_obstacle_border_line_no));
    curr_border_line_no = (p_obstacle_border_line_no + 5) % 8;
    for (int j = 0; j < 3; ++j)
    {
        if (p_room_shape.side_of_border_line(next_obstacle_corner_x, next_obstacle_corner_y, curr_border_line_no)
            != fp::Side::ON_THE_LEFT)
        {
            return false;
        }
        curr_border_line_no = (curr_border_line_no + 1) % 8;
    }
    return true;
}

/** Java signedLineDistance. */
double signed_line_distance(
    const fp::IntOctagon& p_obstacle_shape, int p_obstacle_line_no, const fp::IntOctagon& p_contained_shape)
{
    switch (p_obstacle_line_no)
    {
    case 0:
        return static_cast<double>(p_obstacle_shape.bottom - p_contained_shape.top);
    case 2:
        return static_cast<double>(p_contained_shape.left - p_obstacle_shape.right);
    case 4:
        return static_cast<double>(p_contained_shape.bottom - p_obstacle_shape.top);
    case 6:
        return static_cast<double>(p_obstacle_shape.left - p_contained_shape.right);
    // factor 0.5 used instead to 1 / sqrt(2) to prefer orthogonal lines slightly to diagonal
    // restraining lines.
    case 1:
        return 0.5 * static_cast<double>(p_contained_shape.left_top - p_obstacle_shape.right_bottom);
    case 3:
        return 0.5 * static_cast<double>(p_contained_shape.left_bottom - p_obstacle_shape.right_top);
    case 5:
        return 0.5 * static_cast<double>(p_obstacle_shape.left_top - p_contained_shape.right_bottom);
    case 7:
        return 0.5 * static_cast<double>(p_obstacle_shape.left_bottom - p_contained_shape.right_top);
    default:
        logger::FRLogger::instance().warn(
            "ShapeSearchTree45Degree.signed_line_distance: obstacleLineNo out of range");
        return 0;
    }
}

} // namespace

fp::IntOctagon ShapeSearchTree45Degree::calc_outside_restrained_shape(
    const fp::IntOctagon& p_obstacle_shape, int p_obstacle_line_no, const fp::IntOctagon& p_room_shape)
{
    int64_t lx = p_room_shape.left;
    int64_t ly = p_room_shape.bottom;
    int64_t rx = p_room_shape.right;
    int64_t uy = p_room_shape.top;
    int64_t ulx = p_room_shape.left_top;
    int64_t lrx = p_room_shape.right_bottom;
    int64_t llx = p_room_shape.left_bottom;
    int64_t urx = p_room_shape.right_top;
    switch (p_obstacle_line_no)
    {
    case 0: uy = p_obstacle_shape.bottom; break;
    case 2: lx = p_obstacle_shape.right; break;
    case 4: ly = p_obstacle_shape.top; break;
    case 6: rx = p_obstacle_shape.left; break;
    case 1: ulx = p_obstacle_shape.right_bottom; break;
    case 3: llx = p_obstacle_shape.right_top; break;
    case 5: lrx = p_obstacle_shape.left_top; break;
    case 7: urx = p_obstacle_shape.left_bottom; break;
    default:
        logger::FRLogger::instance().warn(
            "ShapeSearchTree45Degree.calc_outside_restrained_shape: obstacleLineNo out of range");
    }
    return fp::IntOctagon(lx, ly, rx, uy, ulx, lrx, llx, urx).normalize();
}

fp::IntOctagon ShapeSearchTree45Degree::calc_inside_restrained_shape(
    const fp::IntOctagon& p_obstacle_shape, int p_obstacle_line_no, const fp::IntOctagon& p_room_shape)
{
    int64_t lx = p_room_shape.left;
    int64_t ly = p_room_shape.bottom;
    int64_t rx = p_room_shape.right;
    int64_t uy = p_room_shape.top;
    int64_t ulx = p_room_shape.left_top;
    int64_t lrx = p_room_shape.right_bottom;
    int64_t llx = p_room_shape.left_bottom;
    int64_t urx = p_room_shape.right_top;
    switch (p_obstacle_line_no)
    {
    case 0: ly = p_obstacle_shape.bottom; break;
    case 2: rx = p_obstacle_shape.right; break;
    case 4: uy = p_obstacle_shape.top; break;
    case 6: lx = p_obstacle_shape.left; break;
    case 1: lrx = p_obstacle_shape.right_bottom; break;
    case 3: urx = p_obstacle_shape.right_top; break;
    case 5: ulx = p_obstacle_shape.left_top; break;
    case 7: llx = p_obstacle_shape.left_bottom; break;
    default:
        logger::FRLogger::instance().warn(
            "ShapeSearchTree45Degree.calc_inside_restrained_shape: obstacleLineNo out of range");
    }
    return fp::IntOctagon(lx, ly, rx, uy, ulx, lrx, llx, urx).normalize();
}

void ShapeSearchTree45Degree::restrain_shape_45(
    const CompleteShapePiece& p_room, const fp::IntOctagon& p_obstacle_shape, std::vector<CompleteShapePiece>& p_result)
{
    // Search the edge line of p_obstacle_shape, so that the shape to be contained is on the right
    // side of this line and the line segment intersects the inside of the room shape. If there are
    // more than 1 such lines take the line which is furthest away from the shape to be contained,
    // then intersect the room shape with the half plane defined by the opposite of this line.
    const fp::TileShape* contained_shape = p_room.contained_shape.get();
    if (contained_shape == nullptr || java_tile_is_empty(*contained_shape))
    {
        logger::FRLogger::instance().debug("ShapeSearchTree45Degree.restrain_shape: shapeToBeContained is empty");
        return;
    }
    if (!contained_shape->is_IntOctagon() && fp::tile_cast<fp::Simplex>(contained_shape) == nullptr)
    {
        logger::FRLogger::instance().warn("restrain_shape: incompatible shape type");
        return;
    }
    const fp::IntOctagon shape_to_be_contained = contained_shape->bounding_octagon();
    if (p_room.shape == nullptr
        || (fp::tile_cast<fp::IntOctagon>(p_room.shape.get()) == nullptr
            && fp::tile_cast<fp::IntBox>(p_room.shape.get()) == nullptr // C++: see complete_shape
            && fp::tile_cast<fp::Simplex>(p_room.shape.get()) == nullptr))
    {
        logger::FRLogger::instance().warn("restrain_shape: unsupported room shape type");
        return;
    }
    const fp::IntOctagon room_shape = p_room.shape->bounding_octagon();

    double cut_line_distance = -1;
    int restraining_line_no = -1;
    for (int obstacle_line_no = 0; obstacle_line_no < 8; ++obstacle_line_no)
    {
        const double curr_distance = signed_line_distance(p_obstacle_shape, obstacle_line_no, shape_to_be_contained);
        if (curr_distance > cut_line_distance
            && obstacle_segment_touches_inside(p_obstacle_shape, obstacle_line_no, room_shape))
        {
            cut_line_distance = curr_distance;
            restraining_line_no = obstacle_line_no;
        }
    }
    if (cut_line_distance >= 0)
    {
        CompleteShapePiece piece;
        piece.shape = std::make_unique<fp::IntOctagon>(
            calc_outside_restrained_shape(p_obstacle_shape, restraining_line_no, room_shape));
        piece.contained_shape = std::make_unique<fp::IntOctagon>(shape_to_be_contained);
        p_result.push_back(std::move(piece));
        return;
    }

    // There is no cut line, so that all of the shape to be contained is completely on the right
    // side of that line. Search a cut line, so that at least part of it is on the right side.
    if (fp::java_dimension(shape_to_be_contained) < 1)
    {
        // There is already a completed expansion room around the shape to be contained.
        return;
    }
    restraining_line_no = -1;
    for (int obstacle_line_no = 0; obstacle_line_no < 8; ++obstacle_line_no)
    {
        if (obstacle_segment_touches_inside(p_obstacle_shape, obstacle_line_no, room_shape))
        {
            const fp::Line curr_line = p_obstacle_shape.border_line(obstacle_line_no);
            if (shape_to_be_contained.side_of(curr_line) == fp::Side::COLLINEAR)
            {
                // curr_line intersects with the interior of the shape to be contained
                restraining_line_no = obstacle_line_no;
                break;
            }
        }
    }
    if (restraining_line_no < 0)
    {
        // cut line not found, parts or the whole of shape may be already occupied from somewhere else.
        return;
    }
    const fp::IntOctagon restrained_shape =
        calc_outside_restrained_shape(p_obstacle_shape, restraining_line_no, room_shape);
    if (fp::java_dimension(restrained_shape) == 2)
    {
        const fp::IntOctagon new_shape_to_be_contained = shape_to_be_contained.intersection(restrained_shape);
        if (fp::java_dimension(new_shape_to_be_contained) > 0)
        {
            CompleteShapePiece piece;
            piece.shape = std::make_unique<fp::IntOctagon>(restrained_shape);
            piece.contained_shape = std::make_unique<fp::IntOctagon>(new_shape_to_be_contained);
            p_result.push_back(std::move(piece));
        }
    }
    const fp::IntOctagon rest_piece = calc_inside_restrained_shape(p_obstacle_shape, restraining_line_no, room_shape);
    if (fp::java_dimension(rest_piece) >= 2)
    {
        const fp::IntOctagon rest_shape_to_be_contained = shape_to_be_contained.intersection(rest_piece);
        if (fp::java_dimension(rest_shape_to_be_contained) >= 0)
        {
            CompleteShapePiece rest_room;
            rest_room.shape = std::make_unique<fp::IntOctagon>(rest_piece);
            rest_room.contained_shape = std::make_unique<fp::IntOctagon>(rest_shape_to_be_contained);
            restrain_shape_45(rest_room, p_obstacle_shape, p_result);
        }
    }
}

void ShapeSearchTree45Degree::divide_large_room_45(
    const fp::IntBox& p_board_box, std::vector<CompleteShapePiece>& p_rooms) const
{
    // Java ShapeSearchTree.divideLargeRoom (the base class) followed by the bounding octagons of
    // the 45 degree override. The base is ported here on octagons: the C++ base
    // divide_large_room divides the bounding box and intersects through Simplices, which loses
    // point-sized contained shapes.
    if (p_rooms.size() != 1)
    {
        return;
    }
    const CompleteShapePiece& curr_room = p_rooms[0];
    const fp::IntBox room_bounding_box = curr_room.shape->bounding_box();
    if (2 * room_bounding_box.height() <= p_board_box.height()
        || 2 * room_bounding_box.width() <= p_board_box.width())
    {
        return;
    }
    const double max_section_width = 0.5 * std::max(p_board_box.height(), p_board_box.width());
    const fp::IntOctagon contained_octagon = curr_room.contained_shape->bounding_octagon();
    std::vector<CompleteShapePiece> result;
    for (const std::unique_ptr<fp::TileShape>& curr_section : curr_room.shape->divide_into_sections(max_section_width))
    {
        const fp::IntOctagon section_octagon = curr_section->bounding_octagon();
        CompleteShapePiece section_room;
        section_room.shape = std::make_unique<fp::IntOctagon>(section_octagon);
        section_room.contained_shape = std::make_unique<fp::IntOctagon>(section_octagon.intersection(contained_octagon));
        result.push_back(std::move(section_room));
    }
    p_rooms = std::move(result);
}

std::vector<ShapeSearchTree::CompleteShapePiece> ShapeSearchTree45Degree::complete_shape(const CompleteShapeInput& p_input)
{
    // Port of Java ShapeSearchTree45Degree.completeShapeUnlocked.
    std::vector<CompleteShapePiece> result;
    if (p_input.contained_shape == nullptr)
    {
        logger::FRLogger::instance().warn(
            "ShapeSearchTree45Degree.completeShape: contained shape is null, skipping expansion room");
        return result;
    }
    // A non-IntOctagon contained shape (e.g. a Simplex of a non-45 degree trace) is approximated by
    // its bounding octagon.
    const fp::IntOctagon shape_to_be_contained = p_input.contained_shape->bounding_octagon();
    // Deviation: Java returns no room for an empty tree (root == null). On a real board the tree
    // always holds the board outline, so this only matters for synthetic fixtures; like the generic
    // C++ complete_shape, an empty tree yields the (divided) start room.
    BasicBoard* board = get_board();
    const fp::IntBox board_box = board != nullptr ? board->get_bounding_box() : fp::IntBox::EMPTY;
    fp::IntOctagon start_shape = board_box.bounding_octagon();
    if (p_input.shape != nullptr)
    {
        // Java requires the room shape to be an IntOctagon object. The C++ AutorouteEngine stores
        // every room shape as a Simplex (or an IntBox), so the check is whether the shape is an
        // octagon, not its class.
        if (!p_input.shape->is_IntOctagon())
        {
            logger::FRLogger::instance().warn(
                "ShapeSearchTree45Degree.complete_shape: startShape of type IntOctagon expected");
            return result;
        }
        start_shape = p_input.shape->bounding_octagon().intersection(start_shape);
    }
    fp::IntOctagon bounding_shape = start_shape;
    const int room_layer = p_input.layer;
    // C++ only: leaves off the room layer are skipped below, so the layer masks prune them (all
    // leaves with FREEROUTING_VERIFY_CACHES=1, which checks the masks of the used leaves instead).
    const bool verify_masks = datastructures::verify_caches_enabled();
    const std::uint64_t room_mask = verify_masks ? ALL_LAYERS : layer_bit(room_layer);
    {
        CompleteShapePiece start_room;
        start_room.shape = std::make_unique<fp::IntOctagon>(start_shape);
        start_room.contained_shape = std::make_unique<fp::IntOctagon>(shape_to_be_contained);
        result.push_back(std::move(start_room));
    }

    std::vector<TreeNode*> stack;
    stack.push_back(root);
    // Reused for every obstacle leaf: cleared, it keeps the capacity of the last result.
    std::vector<CompleteShapePiece> new_result;
    while (!stack.empty())
    {
        TreeNode* curr_node = stack.back();
        stack.pop_back();
        if (curr_node == nullptr || curr_node->bounding_shape == nullptr
            || (curr_node->layer_mask & room_mask) == 0
            || !fp::tile_intersects(*curr_node->bounding_shape, bounding_shape))
        {
            continue;
        }
        auto* curr_leaf = curr_node->as_leaf();
        if (curr_leaf == nullptr)
        {
            auto* inner = static_cast<InnerNode*>(curr_node);
            stack.push_back(inner->first_child);
            stack.push_back(inner->second_child);
            continue;
        }
        auto* curr_object = static_cast<SearchTreeObject*>(curr_leaf->object);
        if (curr_object == nullptr)
        {
            continue;
        }
        const int shape_index = curr_leaf->shape_index_in_object;
        if (!curr_object->is_trace_obstacle(p_input.net_no) || curr_object->shape_layer(shape_index) != room_layer
            || curr_object == p_input.ignore_object)
        {
            continue;
        }
        if (verify_masks)
        {
            verify_layer_mask(*curr_leaf, room_layer, "complete_shape");
        }
        const fp::TileShape* curr_tree_shape = curr_object->get_tree_shape(*this, shape_index);
        if (curr_tree_shape == nullptr)
        {
            continue;
        }
        const fp::IntOctagon curr_object_shape = curr_tree_shape->bounding_octagon();
        new_result.clear();
        fp::IntOctagon new_bounding_shape = fp::IntOctagon::EMPTY;
        for (CompleteShapePiece& curr_room : result)
        {
            const auto& curr_shape = static_cast<const fp::IntOctagon&>(*curr_room.shape);
            if (curr_shape.overlaps(curr_object_shape))
            {
                if (curr_object->is_free_space_room() && p_input.ignore_shape != nullptr)
                {
                    const fp::IntOctagon intersection = curr_shape.intersection(curr_object_shape);
                    if (java_tile_contains(*p_input.ignore_shape, intersection))
                    {
                        // ignore also all objects, whose intersection is contained in the
                        // 2-dim overlap-door with the from room.
                        if (!java_tile_contains(*p_input.ignore_shape, curr_shape))
                        {
                            new_bounding_shape = new_bounding_shape.union_with(curr_shape);
                            new_result.push_back(std::move(curr_room));
                        }
                        continue;
                    }
                }
                restrain_shape_45(curr_room, curr_object_shape, new_result);
                for (const CompleteShapePiece& tmp_room : new_result)
                {
                    new_bounding_shape =
                        new_bounding_shape.union_with(static_cast<const fp::IntOctagon&>(*tmp_room.shape));
                }
            }
            else
            {
                new_bounding_shape = new_bounding_shape.union_with(curr_shape);
                new_result.push_back(std::move(curr_room));
            }
        }
        result.swap(new_result);
        bounding_shape = new_bounding_shape;
    }

    divide_large_room_45(board_box, result);
    // remove rooms with shapes equal to the contained shape to prevent endless loop.
    result.erase(std::remove_if(result.begin(), result.end(),
                     [](const CompleteShapePiece& p_room)
                     { return java_tile_contains(*p_room.contained_shape, *p_room.shape); }),
        result.end());
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree45Degree::calculate_tree_shapes(
    const DrillItem& p_drill_item) const
{
    // Port of Java ShapeSearchTree45Degree.calculateTreeShapes(DrillItem).
    std::vector<std::shared_ptr<fp::TileShape>> result;
    BasicBoard* board = get_board();
    if (board == nullptr)
    {
        return result;
    }
    result.resize(static_cast<size_t>(p_drill_item.tile_shape_count()));
    for (int i = 0; i < static_cast<int>(result.size()); ++i)
    {
        const fp::Shape* curr_shape = p_drill_item.get_shape(i);
        std::unique_ptr<fp::Shape> hole_shape;
        if (curr_shape == nullptr)
        {
            hole_shape = drill_hole_obstacle(board, p_drill_item);
            curr_shape = hole_shape.get();
        }
        if (curr_shape == nullptr)
        {
            continue;
        }
        std::unique_ptr<fp::TileShape> curr_tile_shape =
            std::make_unique<fp::IntOctagon>(curr_shape->bounding_shape(fp::FortyfiveDegreeBoundingDirections::INSTANCE));
        if (curr_tile_shape->is_IntBox())
        {
            // To avoid small corner cutoffs when taking the offset as an octagon.
            curr_tile_shape = std::make_unique<fp::IntBox>(curr_shape->bounding_box());
        }
        int offset_width =
            clearance_compensation_value(p_drill_item.get_clearance_class(), p_drill_item.shape_layer(i));
        offset_width += drill_hole_clearance_delta(
            board, get_compensated_clearance_class_no(), p_drill_item, curr_shape, p_drill_item.shape_layer(i));
        // Java TileShape.offset (an IntBox stays a box; enlarge would cut its corners).
        curr_tile_shape = curr_tile_shape->offset(offset_width);
        result[i] = std::make_shared<fp::IntOctagon>(curr_tile_shape->bounding_octagon());
    }
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree45Degree::calculate_tree_shapes(
    const ObstacleArea& p_obstacle_area) const
{
    std::vector<std::shared_ptr<fp::TileShape>> result = ShapeSearchTree::calculate_tree_shapes(p_obstacle_area);
    for (auto& shape : result)
    {
        if (shape != nullptr)
        {
            shape = std::make_shared<fp::IntOctagon>(shape->bounding_octagon());
        }
    }
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree45Degree::calculate_tree_shapes(
    const BoardOutline& p_board_outline) const
{
    std::vector<std::shared_ptr<fp::TileShape>> result = ShapeSearchTree::calculate_tree_shapes(p_board_outline);
    for (auto& shape : result)
    {
        if (shape != nullptr)
        {
            shape = std::make_shared<fp::IntOctagon>(shape->bounding_octagon());
        }
    }
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree::calculate_tree_shapes(const PolylineTrace& p_trace) const
{
    // Port of Java ShapeSearchTree.calculateTreeShapes(PolylineTrace).
    if (board_ == nullptr)
    {
        return {};
    }
    const int offset_width =
        p_trace.get_half_width() + clearance_compensation_value(p_trace.get_clearance_class(), p_trace.get_layer());
    std::vector<std::shared_ptr<fp::TileShape>> result;
    const int shape_count = p_trace.tile_shape_count();
    result.reserve(static_cast<std::size_t>(shape_count));
    for (int i = 0; i < shape_count; ++i)
    {
        result.push_back(std::shared_ptr<fp::TileShape>(offset_shape(p_trace.polyline(), offset_width, i)));
    }
    return result;
}

std::unique_ptr<fp::TileShape> ShapeSearchTree::offset_shape(const fp::Polyline& p_polyline, int p_half_width,
                                                             int p_no) const
{
    return p_polyline.offset_shape(p_half_width, p_no);
}

} // namespace freerouting::board


namespace freerouting::board {

namespace {

/** The current tree shapes of p_item in p_tree (Java item.getTreeShape(tree, i) for every i). */
std::vector<std::shared_ptr<fp::TileShape>> tree_shapes_of(const Item& p_item, const ShapeSearchTree& p_tree)
{
    // tree_shape_count() calculates the shapes, if they are not precalculated yet.
    if (p_item.tree_shape_count(p_tree) <= 0)
    {
        return {};
    }
    const auto* shapes = p_item.get_precalculated_tree_shapes(p_tree);
    return shapes != nullptr ? *shapes : std::vector<std::shared_ptr<fp::TileShape>>{};
}

/** Moves the tree entries of p_item out of it, one slot per tree shape (missing leaves are null). */
std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> take_entries(Item& p_item, ShapeSearchTree& p_tree,
                                                                         std::size_t p_shape_count)
{
    std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> result = p_item.take_search_tree_entries(p_tree);
    if (result.size() < p_shape_count)
    {
        result.resize(p_shape_count);
    }
    return result;
}

void move_leaf(std::unique_ptr<datastructures::ShapeTree::Leaf>& p_target,
               std::unique_ptr<datastructures::ShapeTree::Leaf>& p_source, PolylineTrace& p_new_object, int p_index)
{
    p_target = std::move(p_source);
    if (p_target != nullptr)
    {
        p_target->object = &p_new_object;
        p_target->shape_index_in_object = p_index;
    }
}

} // namespace

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree::offset_shapes(const fp::Polyline& p_polyline,
                                                                           int p_half_width, int p_from_no,
                                                                           int p_to_no) const
{
    std::vector<std::shared_ptr<fp::TileShape>> result;
    for (std::unique_ptr<fp::TileShape>& shape : p_polyline.offset_shapes(p_half_width, p_from_no, p_to_no))
    {
        result.emplace_back(std::move(shape));
    }
    return result;
}

void ShapeSearchTree::change_entries(PolylineTrace& p_obj, const fp::Polyline& p_new_polyline,
                                     int p_keep_at_start_count, int p_keep_at_end_count)
{
    // Port of Java ShapeSearchTree.changeEntries.
    // calculate the shapes of p_new_polyline from p_keep_at_start_count to
    // new_shape_count - p_keep_at_end_count - 1
    const int compensated_half_width =
        p_obj.get_half_width() + clearance_compensation_value(p_obj.get_clearance_class(), p_obj.get_layer());
    std::vector<std::shared_ptr<fp::TileShape>> changed_shapes =
        offset_shapes(p_new_polyline, compensated_half_width, p_keep_at_start_count,
                      static_cast<int>(p_new_polyline.arr.size()) - 1 - p_keep_at_end_count);
    const std::vector<std::shared_ptr<fp::TileShape>> old_tree_shapes = tree_shapes_of(p_obj, *this);
    const int old_shape_count = static_cast<int>(old_tree_shapes.size());
    const int new_shape_count = static_cast<int>(changed_shapes.size()) + p_keep_at_start_count + p_keep_at_end_count;
    std::vector<std::unique_ptr<Leaf>> old_entries = take_entries(p_obj, *this, old_tree_shapes.size());
    std::vector<std::unique_ptr<Leaf>> new_leaf_arr(static_cast<std::size_t>(new_shape_count));
    std::vector<std::shared_ptr<fp::TileShape>> new_precalculated_tree_shapes(static_cast<std::size_t>(new_shape_count));
    for (int i = 0; i < p_keep_at_start_count; ++i)
    {
        new_leaf_arr[i] = std::move(old_entries[i]);
        new_precalculated_tree_shapes[i] = old_tree_shapes[i];
    }
    for (int i = p_keep_at_start_count; i < old_shape_count - p_keep_at_end_count; ++i)
    {
        remove_leaf(old_entries[i].get());
    }
    for (int i = 0; i < p_keep_at_end_count; ++i)
    {
        const int new_index = new_shape_count - p_keep_at_end_count + i;
        const int old_index = old_shape_count - p_keep_at_end_count + i;
        move_leaf(new_leaf_arr[new_index], old_entries[old_index], p_obj, new_index);
        new_precalculated_tree_shapes[new_index] = old_tree_shapes[old_index];
    }
    // correct the precalculated tree shapes first, because they are used in insert
    for (std::size_t i = 0; i < changed_shapes.size(); ++i)
    {
        new_precalculated_tree_shapes[p_keep_at_start_count + i] = changed_shapes[i];
    }
    p_obj.set_precalculated_tree_shapes(std::move(new_precalculated_tree_shapes), *this);
    for (int i = p_keep_at_start_count; i < new_shape_count - p_keep_at_end_count; ++i)
    {
        new_leaf_arr[i] = datastructures::ShapeTree::insert(p_obj, i);
    }
    p_obj.set_search_tree_entries(std::move(new_leaf_arr), *this);
}

void ShapeSearchTree::merge_entries_in_front(PolylineTrace& p_from_trace, PolylineTrace& p_to_trace,
                                             const fp::Polyline& p_joined_polyline, int p_from_entry_no,
                                             int p_to_entry_no)
{
    // Port of Java ShapeSearchTree.mergeEntriesInFront.
    const bool change_order = p_from_trace.polyline().corner_equals(0, p_to_trace.polyline(), 0);
    const std::vector<std::shared_ptr<fp::TileShape>> from_tree_shapes = tree_shapes_of(p_from_trace, *this);
    const std::vector<std::shared_ptr<fp::TileShape>> to_tree_shapes = tree_shapes_of(p_to_trace, *this);
    std::vector<std::unique_ptr<Leaf>> from_trace_entries = take_entries(p_from_trace, *this, from_tree_shapes.size());
    std::vector<std::unique_ptr<Leaf>> to_trace_entries = take_entries(p_to_trace, *this, to_tree_shapes.size());
    // remove the last or first tree entry from p_from_trace and the first tree entry from
    // p_to_trace, because they will be replaced by the new link entries.
    const int from_shape_count_minus_1 = p_from_trace.tile_shape_count() - 1;
    const int remove_no = change_order ? 0 : from_shape_count_minus_1;
    remove_leaf(from_trace_entries[remove_no].get());
    remove_leaf(to_trace_entries[0].get());
    const std::vector<std::shared_ptr<fp::TileShape>> link_shapes = offset_shapes(
        p_joined_polyline,
        p_to_trace.get_half_width() + clearance_compensation_value(p_to_trace.get_clearance_class(), p_to_trace.get_layer()),
        p_from_entry_no, p_to_entry_no);
    const int link_count = static_cast<int>(link_shapes.size());
    const int new_shape_count =
        static_cast<int>(from_trace_entries.size()) + link_count + static_cast<int>(to_trace_entries.size()) - 2;
    std::vector<std::unique_ptr<Leaf>> new_leaf_arr(static_cast<std::size_t>(new_shape_count));
    const int old_to_shape_count = static_cast<int>(to_trace_entries.size());
    std::vector<std::shared_ptr<fp::TileShape>> new_precalculated_tree_shapes(static_cast<std::size_t>(new_shape_count));
    // transfer the tree entries except the last or first from p_from_trace to p_to_trace
    for (int i = 0; i < from_shape_count_minus_1; ++i)
    {
        const int from_no = change_order ? from_shape_count_minus_1 - i : i;
        new_precalculated_tree_shapes[i] = from_tree_shapes[from_no];
        move_leaf(new_leaf_arr[i], from_trace_entries[from_no], p_to_trace, i);
    }
    for (int i = 1; i < old_to_shape_count; ++i)
    {
        const int curr_ind = from_shape_count_minus_1 + link_count + i - 1;
        new_precalculated_tree_shapes[curr_ind] = to_tree_shapes[i];
        move_leaf(new_leaf_arr[curr_ind], to_trace_entries[i], p_to_trace, curr_ind);
    }
    // correct the precalculated tree shapes first, because they are used in insert
    for (int i = 0; i < link_count; ++i)
    {
        new_precalculated_tree_shapes[from_shape_count_minus_1 + i] = link_shapes[i];
    }
    p_to_trace.set_precalculated_tree_shapes(std::move(new_precalculated_tree_shapes), *this);
    // create the new link entries
    for (int i = 0; i < link_count; ++i)
    {
        const int curr_ind = from_shape_count_minus_1 + i;
        new_leaf_arr[curr_ind] = datastructures::ShapeTree::insert(p_to_trace, curr_ind);
    }
    p_to_trace.set_search_tree_entries(std::move(new_leaf_arr), *this);
}

void ShapeSearchTree::merge_entries_at_end(PolylineTrace& p_from_trace, PolylineTrace& p_to_trace,
                                           const fp::Polyline& p_joined_polyline, int p_from_entry_no,
                                           int p_to_entry_no)
{
    // Port of Java ShapeSearchTree.mergeEntriesAtEnd.
    const bool change_order = p_from_trace.polyline().corner_equals(
        p_from_trace.polyline().corner_count() - 1, p_to_trace.polyline(), p_to_trace.polyline().corner_count() - 1);
    const std::vector<std::shared_ptr<fp::TileShape>> from_tree_shapes = tree_shapes_of(p_from_trace, *this);
    const std::vector<std::shared_ptr<fp::TileShape>> to_tree_shapes = tree_shapes_of(p_to_trace, *this);
    std::vector<std::unique_ptr<Leaf>> from_trace_entries = take_entries(p_from_trace, *this, from_tree_shapes.size());
    std::vector<std::unique_ptr<Leaf>> to_trace_entries = take_entries(p_to_trace, *this, to_tree_shapes.size());
    // remove the last or first tree entry from p_from_trace and the last tree entry from
    // p_to_trace, because they will be replaced by the new link entries.
    const int to_shape_count_minus_1 = p_to_trace.tile_shape_count() - 1;
    remove_leaf(to_trace_entries[to_shape_count_minus_1].get());
    const int remove_no = change_order ? p_from_trace.tile_shape_count() - 1 : 0;
    remove_leaf(from_trace_entries[remove_no].get());
    const std::vector<std::shared_ptr<fp::TileShape>> link_shapes = offset_shapes(
        p_joined_polyline,
        p_to_trace.get_half_width() + clearance_compensation_value(p_to_trace.get_clearance_class(), p_to_trace.get_layer()),
        p_from_entry_no, p_to_entry_no);
    const int link_count = static_cast<int>(link_shapes.size());
    const int from_entry_count = static_cast<int>(from_trace_entries.size());
    const int new_shape_count = from_entry_count + link_count + static_cast<int>(to_trace_entries.size()) - 2;
    std::vector<std::unique_ptr<Leaf>> new_leaf_arr(static_cast<std::size_t>(new_shape_count));
    std::vector<std::shared_ptr<fp::TileShape>> new_precalculated_tree_shapes(static_cast<std::size_t>(new_shape_count));
    // transfer the tree entries except the last from the old shapes of p_to_trace to the new shapes
    for (int i = 0; i < to_shape_count_minus_1; ++i)
    {
        new_precalculated_tree_shapes[i] = to_tree_shapes[i];
        new_leaf_arr[i] = std::move(to_trace_entries[i]);
    }
    for (int i = 1; i < from_entry_count; ++i)
    {
        const int curr_ind = to_shape_count_minus_1 + link_count + i - 1;
        const int from_no = change_order ? from_entry_count - i - 1 : i;
        new_precalculated_tree_shapes[curr_ind] = from_tree_shapes[from_no];
        move_leaf(new_leaf_arr[curr_ind], from_trace_entries[from_no], p_to_trace, curr_ind);
    }
    // correct the precalculated tree shapes first, because they are used in insert
    for (int i = 0; i < link_count; ++i)
    {
        new_precalculated_tree_shapes[to_shape_count_minus_1 + i] = link_shapes[i];
    }
    p_to_trace.set_precalculated_tree_shapes(std::move(new_precalculated_tree_shapes), *this);
    // create the new link entries
    for (int i = 0; i < link_count; ++i)
    {
        const int curr_ind = to_shape_count_minus_1 + i;
        new_leaf_arr[curr_ind] = datastructures::ShapeTree::insert(p_to_trace, curr_ind);
    }
    p_to_trace.set_search_tree_entries(std::move(new_leaf_arr), *this);
}

void ShapeSearchTree::reuse_entries_after_cutout(PolylineTrace& p_from_trace, PolylineTrace& p_start_piece,
                                                 PolylineTrace& p_end_piece)
{
    // Port of Java ShapeSearchTree.reuseEntriesAfterCutout.
    const std::size_t from_shape_count = tree_shapes_of(p_from_trace, *this).size();
    std::vector<std::unique_ptr<Leaf>> from_trace_entries = take_entries(p_from_trace, *this, from_shape_count);
    const int start_leaf_count = static_cast<int>(p_start_piece.polyline().arr.size()) - 2;
    std::vector<std::unique_ptr<Leaf>> start_piece_leaf_arr(static_cast<std::size_t>(start_leaf_count));
    // transfer the entries at the start of p_from_trace to p_start_piece.
    for (int i = 0; i < start_leaf_count - 1; ++i)
    {
        move_leaf(start_piece_leaf_arr[i], from_trace_entries[i], p_start_piece, i);
    }
    // create the last tree entry of the start piece.
    start_piece_leaf_arr[start_leaf_count - 1] = datastructures::ShapeTree::insert(p_start_piece, start_leaf_count - 1);

    const int end_leaf_count = static_cast<int>(p_end_piece.polyline().arr.size()) - 2;
    std::vector<std::unique_ptr<Leaf>> end_piece_leaf_arr(static_cast<std::size_t>(end_leaf_count));
    // create the first tree entry of the end piece.
    end_piece_leaf_arr[0] = datastructures::ShapeTree::insert(p_end_piece, 0);
    for (int i = 1; i < end_leaf_count; ++i)
    {
        const int from_index = static_cast<int>(from_trace_entries.size()) - end_leaf_count + i;
        move_leaf(end_piece_leaf_arr[i], from_trace_entries[from_index], p_end_piece, i);
    }
    p_start_piece.set_search_tree_entries(std::move(start_piece_leaf_arr), *this);
    p_end_piece.set_search_tree_entries(std::move(end_piece_leaf_arr), *this);
    // The middle entries stay with p_from_trace, so that removing it from the board unlinks them.
    p_from_trace.set_search_tree_entries(std::move(from_trace_entries), *this);
}

} // namespace freerouting::board


// ---------------------------------------------------------------------------------------------
// ShapeSearchTree90Degree (Java board/searchtree/ShapeSearchTree90Degree.java)
// ---------------------------------------------------------------------------------------------

namespace freerouting::board {

void ShapeSearchTree90Degree::restrain_shape_90(
    const CompleteShapePiece& p_room, const fp::IntBox& p_obstacle_shape, std::vector<CompleteShapePiece>& p_result)
{
    // Port of Java ShapeSearchTree90Degree.restrainShape.
    if (p_room.contained_shape == nullptr || p_room.contained_shape->is_empty())
    {
        FR_TRACE("BoxShapeSearchTree.restrain_shape: shapeToBeContained is empty");
        return;
    }
    const fp::IntBox room_shape = p_room.shape->bounding_box();
    const fp::IntBox contained = p_room.contained_shape->bounding_box();
    const fp::IntBox& obs = p_obstacle_shape;
    int64_t cut_line_distance = 0;
    bool have_restrained = false;
    fp::IntBox restrained_shape;

    if (room_shape.ll.x < obs.ur.x && room_shape.ur.x > obs.ur.x && room_shape.ur.y > obs.ll.y
        && room_shape.ll.y < obs.ur.y)
    {
        // The right line segment of the obstacleShape intersects the interior of shape
        const int64_t d = contained.ll.x - obs.ur.x;
        if (d > cut_line_distance)
        {
            cut_line_distance = d;
            restrained_shape = fp::IntBox(obs.ur.x, room_shape.ll.y, room_shape.ur.x, room_shape.ur.y);
            have_restrained = true;
        }
    }
    if (room_shape.ll.x < obs.ll.x && room_shape.ur.x > obs.ll.x && room_shape.ur.y > obs.ll.y
        && room_shape.ll.y < obs.ur.y)
    {
        // The left line segment
        const int64_t d = obs.ll.x - contained.ur.x;
        if (d > cut_line_distance)
        {
            cut_line_distance = d;
            restrained_shape = fp::IntBox(room_shape.ll.x, room_shape.ll.y, obs.ll.x, room_shape.ur.y);
            have_restrained = true;
        }
    }
    if (room_shape.ll.y < obs.ll.y && room_shape.ur.y > obs.ll.y && room_shape.ur.x > obs.ll.x
        && room_shape.ll.x < obs.ur.x)
    {
        // The lower line segment
        const int64_t d = obs.ll.y - contained.ur.y;
        if (d > cut_line_distance)
        {
            cut_line_distance = d;
            restrained_shape = fp::IntBox(room_shape.ll.x, room_shape.ll.y, room_shape.ur.x, obs.ll.y);
            have_restrained = true;
        }
    }
    if (room_shape.ll.y < obs.ur.y && room_shape.ur.y > obs.ur.y && room_shape.ur.x > obs.ll.x
        && room_shape.ll.x < obs.ur.x)
    {
        // The upper line segment
        const int64_t d = contained.ll.y - obs.ur.y;
        if (d > cut_line_distance)
        {
            cut_line_distance = d;
            restrained_shape = fp::IntBox(room_shape.ll.x, obs.ur.y, room_shape.ur.x, room_shape.ur.y);
            have_restrained = true;
        }
    }
    if (have_restrained)
    {
        CompleteShapePiece piece;
        piece.shape = std::make_unique<fp::IntBox>(restrained_shape);
        piece.contained_shape = std::make_unique<fp::IntBox>(contained);
        p_result.push_back(std::move(piece));
        return;
    }

    // Now shapeToBeContained intersects with the obstacleShape.
    // shapeToBeContained and shape evtl. need to be divided in two.
    const fp::IntBox is = contained.intersection(obs);
    if (is.is_empty())
    {
        logger::FRLogger::instance().warn(
            "BoxShapeSearchTree.restrain_shape: Intersection between obstacleShape and shapeToBeContained expected");
        return;
    }
    bool have_shapes = false;
    fp::IntBox new_shape1;
    fp::IntBox new_shape2;
    if (is.ll.x > room_shape.ll.x && is.ll.x == obs.ll.x && is.ll.x < room_shape.ur.x)
    {
        new_shape1 = fp::IntBox(room_shape.ll.x, room_shape.ll.y, is.ll.x, room_shape.ur.y);
        new_shape2 = fp::IntBox(is.ll.x, room_shape.ll.y, room_shape.ur.x, room_shape.ur.y);
        have_shapes = true;
    }
    else if (is.ur.x > room_shape.ll.x && is.ur.x == obs.ur.x && is.ur.x < room_shape.ur.x)
    {
        new_shape2 = fp::IntBox(room_shape.ll.x, room_shape.ll.y, is.ur.x, room_shape.ur.y);
        new_shape1 = fp::IntBox(is.ur.x, room_shape.ll.y, room_shape.ur.x, room_shape.ur.y);
        have_shapes = true;
    }
    else if (is.ll.y > room_shape.ll.y && is.ll.y == obs.ll.y && is.ll.y < room_shape.ur.y)
    {
        new_shape1 = fp::IntBox(room_shape.ll.x, room_shape.ll.y, room_shape.ur.x, is.ll.y);
        new_shape2 = fp::IntBox(room_shape.ll.x, is.ll.y, room_shape.ur.x, room_shape.ur.y);
        have_shapes = true;
    }
    else if (is.ur.y > room_shape.ll.y && is.ur.y == obs.ur.y && is.ur.y < room_shape.ur.y)
    {
        new_shape2 = fp::IntBox(room_shape.ll.x, room_shape.ll.y, room_shape.ur.x, is.ur.y);
        new_shape1 = fp::IntBox(room_shape.ll.x, is.ur.y, room_shape.ur.x, room_shape.ur.y);
        have_shapes = true;
    }
    if (have_shapes)
    {
        const fp::IntBox new_contained = contained.intersection(new_shape1);
        if (new_contained.dimension() > 0)
        {
            CompleteShapePiece piece;
            piece.shape = std::make_unique<fp::IntBox>(new_shape1);
            piece.contained_shape = std::make_unique<fp::IntBox>(new_contained);
            p_result.push_back(std::move(piece));
            CompleteShapePiece rest;
            rest.shape = std::make_unique<fp::IntBox>(new_shape2);
            rest.contained_shape = std::make_unique<fp::IntBox>(contained.intersection(new_shape2));
            restrain_shape_90(rest, obs, p_result);
        }
    }
}

std::vector<ShapeSearchTree::CompleteShapePiece> ShapeSearchTree90Degree::complete_shape(
    const CompleteShapeInput& p_input)
{
    // Port of Java ShapeSearchTree90Degree.completeShapeUnlocked.
    std::vector<CompleteShapePiece> result;
    if (p_input.contained_shape == nullptr)
    {
        logger::FRLogger::instance().warn("BoxShapeSearchTree.complete_shape: unexpected shapeToBeContained");
        return result;
    }
    // The C++ engine may hold a box shaped room as a Simplex; bounding boxes are exact then.
    const fp::IntBox shape_to_be_contained = p_input.contained_shape->bounding_box();
    if (root == nullptr)
    {
        return result;
    }
    BasicBoard* board = get_board();
    fp::IntBox start_shape = board != nullptr ? board->get_bounding_box() : fp::IntBox::EMPTY;
    if (p_input.shape != nullptr)
    {
        if (!p_input.shape->is_IntBox())
        {
            logger::FRLogger::instance().warn("BoxShapeSearchTree.complete_shape: startShape of type IntBox expected");
            return result;
        }
        start_shape = p_input.shape->bounding_box().intersection(start_shape);
    }
    fp::IntBox bounding_shape = start_shape;
    const int room_layer = p_input.layer;
    // C++ only: leaves off the room layer are skipped below, so the layer masks prune them (all
    // leaves with FREEROUTING_VERIFY_CACHES=1, which checks the masks of the used leaves instead).
    const bool verify_masks = datastructures::verify_caches_enabled();
    const std::uint64_t room_mask = verify_masks ? ALL_LAYERS : layer_bit(room_layer);
    {
        CompleteShapePiece start_room;
        start_room.shape = std::make_unique<fp::IntBox>(start_shape);
        start_room.contained_shape = std::make_unique<fp::IntBox>(shape_to_be_contained);
        result.push_back(std::move(start_room));
    }

    std::vector<TreeNode*> stack;
    stack.push_back(root);
    while (!stack.empty())
    {
        TreeNode* curr_node = stack.back();
        stack.pop_back();
        if (curr_node == nullptr || curr_node->bounding_shape == nullptr
            || (curr_node->layer_mask & room_mask) == 0
            || !curr_node->bounding_shape->intersects(bounding_shape))
        {
            continue;
        }
        auto* curr_leaf = curr_node->as_leaf();
        if (curr_leaf == nullptr)
        {
            auto* inner = static_cast<InnerNode*>(curr_node);
            stack.push_back(inner->first_child);
            stack.push_back(inner->second_child);
            continue;
        }
        auto* curr_object = static_cast<SearchTreeObject*>(curr_leaf->object);
        if (curr_object == nullptr)
        {
            continue;
        }
        const int shape_index = curr_leaf->shape_index_in_object;
        if (!curr_object->is_trace_obstacle(p_input.net_no) || curr_object->shape_layer(shape_index) != room_layer
            || curr_object == p_input.ignore_object)
        {
            continue;
        }
        if (verify_masks)
        {
            verify_layer_mask(*curr_leaf, room_layer, "complete_shape");
        }
        const fp::TileShape* curr_tree_shape = curr_object->get_tree_shape(*this, shape_index);
        if (curr_tree_shape == nullptr)
        {
            continue;
        }
        const fp::IntBox curr_object_shape = curr_tree_shape->bounding_box();
        std::vector<CompleteShapePiece> new_result;
        fp::IntBox new_bounding_shape = fp::IntBox::EMPTY;
        for (CompleteShapePiece& curr_room : result)
        {
            const fp::IntBox curr_shape = curr_room.shape->bounding_box();
            if (curr_shape.overlaps(curr_object_shape))
            {
                if (curr_object->is_free_space_room() && p_input.ignore_shape != nullptr)
                {
                    const fp::IntBox intersection = curr_shape.intersection(curr_object_shape);
                    if (java_tile_contains(*p_input.ignore_shape, intersection))
                    {
                        // ignore also all objects, whose intersection is contained in the
                        // 2-dim overlap-door with the fromRoom.
                        continue;
                    }
                }
                restrain_shape_90(curr_room, curr_object_shape, new_result);
                for (const CompleteShapePiece& tmp_room : new_result)
                {
                    new_bounding_shape = new_bounding_shape.union_with(tmp_room.shape->bounding_box());
                }
            }
            else
            {
                new_bounding_shape = new_bounding_shape.union_with(curr_shape);
                new_result.push_back(std::move(curr_room));
            }
        }
        result = std::move(new_result);
        bounding_shape = new_bounding_shape;
    }
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree90Degree::calculate_tree_shapes(
    const DrillItem& p_drill_item) const
{
    // Port of Java ShapeSearchTree90Degree.calculateTreeShapes(DrillItem).
    std::vector<std::shared_ptr<fp::TileShape>> result;
    BasicBoard* board = get_board();
    if (board == nullptr)
    {
        return result;
    }
    result.resize(static_cast<size_t>(p_drill_item.tile_shape_count()));
    for (int i = 0; i < static_cast<int>(result.size()); ++i)
    {
        const fp::Shape* curr_shape = p_drill_item.get_shape(i);
        std::unique_ptr<fp::Shape> hole_shape;
        if (curr_shape == nullptr)
        {
            hole_shape = drill_hole_obstacle(board, p_drill_item);
            curr_shape = hole_shape.get();
        }
        if (curr_shape == nullptr)
        {
            continue;
        }
        int offset_width =
            clearance_compensation_value(p_drill_item.get_clearance_class(), p_drill_item.shape_layer(i));
        offset_width += drill_hole_clearance_delta(
            board, get_compensated_clearance_class_no(), p_drill_item, curr_shape, p_drill_item.shape_layer(i));
        result[i] = std::make_shared<fp::IntBox>(curr_shape->bounding_box().offset(offset_width));
    }
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree90Degree::calculate_tree_shapes(
    const ObstacleArea& p_obstacle_area) const
{
    std::vector<std::shared_ptr<fp::TileShape>> result = ShapeSearchTree::calculate_tree_shapes(p_obstacle_area);
    for (auto& shape : result)
    {
        if (shape != nullptr)
        {
            shape = std::make_shared<fp::IntBox>(shape->bounding_box());
        }
    }
    return result;
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree90Degree::calculate_tree_shapes(
    const BoardOutline& p_board_outline) const
{
    std::vector<std::shared_ptr<fp::TileShape>> result = ShapeSearchTree::calculate_tree_shapes(p_board_outline);
    for (auto& shape : result)
    {
        if (shape != nullptr)
        {
            shape = std::make_shared<fp::IntBox>(shape->bounding_box());
        }
    }
    return result;
}

std::unique_ptr<fp::TileShape> ShapeSearchTree90Degree::offset_shape(
    const fp::Polyline& p_polyline, int p_half_width, int p_no) const
{
    return std::make_unique<fp::IntBox>(p_polyline.offset_box(p_half_width, p_no));
}

std::vector<std::shared_ptr<fp::TileShape>> ShapeSearchTree90Degree::offset_shapes(
    const fp::Polyline& p_polyline, int p_half_width, int p_from_no, int p_to_no) const
{
    // Port of Java ShapeSearchTree90Degree.offsetShapes.
    const int from_no = std::max(p_from_no, 0);
    const int to_no = std::min(p_to_no, static_cast<int>(p_polyline.arr.size()) - 1);
    const int shape_count = std::max(to_no - from_no - 1, 0);
    std::vector<std::shared_ptr<fp::TileShape>> result(static_cast<size_t>(shape_count));
    for (int j = from_no; j < to_no - 1; ++j)
    {
        result[static_cast<size_t>(j - from_no)] = std::make_shared<fp::IntBox>(p_polyline.offset_box(p_half_width, j));
    }
    return result;
}

} // namespace freerouting::board
