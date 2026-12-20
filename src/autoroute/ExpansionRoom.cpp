#include "autoroute/ExpansionRoom.h"
#include "autoroute/AutorouteEngine.h"
#include "autoroute/ItemAutorouteInfo.h"
#include "geometry/planar/FloatLine.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"
#include "geometry/planar/Simplex.h"
#include "board/ConductionArea.h"
#include "board/Item.h"
#include "board/PolylineTrace.h"
#include "board/ShapeSearchTree.h"
#include <cmath>
#include <algorithm>

namespace freerouting::autoroute {

CompleteExpansionRoom::CompleteExpansionRoom(int p_layer, int p_room_id)
    : layer_(p_layer), room_id_(p_room_id)
{
}

void CompleteExpansionRoom::add_door(ExpansionDoor* p_door)
{
    if (p_door)
    {
        doors_.push_back(p_door);
    }
}

std::vector<ExpansionDoor*> CompleteExpansionRoom::get_doors() const
{
    return doors_;
}

void CompleteExpansionRoom::clear_doors()
{
    doors_.clear();
}

void CompleteExpansionRoom::reset_doors()
{
    for (auto* door : doors_)
    {
        if (door)
        {
            door->reset();
        }
    }
}

bool CompleteExpansionRoom::door_exists(ExpansionRoom* p_other) const
{
    for (auto* door : doors_)
    {
        if (door)
        {
            if (door->other_room(p_other) != nullptr)
            {
                return true;
            }
        }
    }
    return false;
}

bool CompleteExpansionRoom::remove_door(ExpandableObject* p_door)
{
    auto it = std::find(doors_.begin(), doors_.end(), static_cast<ExpansionDoor*>(p_door));
    if (it != doors_.end())
    {
        doors_.erase(it);
        return true;
    }
    return false;
}

geometry::planar::IntBox CompleteExpansionRoom::get_shape() const
{
    return geometry::planar::IntBox::INFINITE;
}

const geometry::planar::TileShape& CompleteExpansionRoom::get_shape_tile() const
{
    return geometry::planar::IntBox::INFINITE;
}

void CompleteExpansionRoom::add_target_door(ExpansionDoor* p_door)
{
    if (p_door)
    {
        target_doors_.push_back(p_door);
    }
}

CompleteFreeSpaceExpansionRoom::CompleteFreeSpaceExpansionRoom(int p_layer, int p_room_id,
    const geometry::planar::TileShape& p_shape)
    : CompleteExpansionRoom(p_layer, p_room_id), shape_tile_(p_shape.clone())
{
}

geometry::planar::IntBox CompleteFreeSpaceExpansionRoom::get_shape() const
{
    return shape_tile_->bounding_box();
}

int CompleteFreeSpaceExpansionRoom::tree_shape_count(const datastructures::ShapeTree& p_tree) const
{
    (void)p_tree;
    return 1;
}

const geometry::planar::TileShape* CompleteFreeSpaceExpansionRoom::get_tree_shape(
    const datastructures::ShapeTree& p_tree, int p_index) const
{
    (void)p_tree;
    if (p_index != 0)
    {
        return nullptr;
    }
    return shape_tile_.get();
}

void CompleteFreeSpaceExpansionRoom::set_search_tree_entries(
    std::vector<std::unique_ptr<datastructures::ShapeTree::Leaf>> p_entries, datastructures::ShapeTree& p_tree)
{
    (void)p_tree;
    tree_entries_ = std::move(p_entries);
}

int CompleteFreeSpaceExpansionRoom::compare_to(const datastructures::ShapeTree::Storable& p_other) const
{
    // Mirrors Java CompleteFreeSpaceExpansionRoom.compareTo(): rooms are
    // ordered by reversed id before any non-room object.
    // A board item is never a room (the check spares the dynamic_cast in the search tree).
    const CompleteFreeSpaceExpansionRoom* other = p_other.is_board_item()
        ? nullptr
        : dynamic_cast<const CompleteFreeSpaceExpansionRoom*>(&p_other);
    if (other == nullptr)
    {
        return -1;
    }
    return other->room_id_ - room_id_;
}

void CompleteFreeSpaceExpansionRoom::remove_from_tree(board::ShapeSearchTree& p_tree)
{
    std::vector<datastructures::ShapeTree::Leaf*> raw_entries;
    raw_entries.reserve(tree_entries_.size());
    for (auto& entry : tree_entries_)
    {
        raw_entries.push_back(entry.get());
    }
    static_cast<datastructures::ShapeTree&>(p_tree).remove(raw_entries);
    tree_entries_.clear();
}

ObstacleExpansionRoom::ObstacleExpansionRoom(board::Item* p_item, int p_index_in_item, int p_layer, const geometry::planar::IntBox& p_shape)
    : CompleteExpansionRoom(p_layer, (p_item->get_id() << 10) | p_index_in_item),
      item_(p_item), index_in_item_(p_index_in_item), shape_(p_shape), shape_tile_(p_shape.clone())
{
}

ObstacleExpansionRoom::ObstacleExpansionRoom(board::Item* p_item, int p_index_in_item, board::ShapeSearchTree* p_shape_tree)
    : ObstacleExpansionRoom(p_item, p_index_in_item, p_item->shape_layer(p_index_in_item),
          p_item->get_tree_shape(*p_shape_tree, p_index_in_item) != nullptr
              ? p_item->get_tree_shape(*p_shape_tree, p_index_in_item)->bounding_box()
              : geometry::planar::IntBox::EMPTY)
{
    const geometry::planar::TileShape* exact_shape =
        p_item->get_tree_shape(*p_shape_tree, p_index_in_item);
    if (exact_shape != nullptr)
    {
        // Java ObstacleExpansionRoom.getShape() returns the item's tree shape itself.
        shape_tile_ = exact_shape->clone();
    }
}

bool ObstacleExpansionRoom::create_overlap_door(ObstacleExpansionRoom* p_other, AutorouteEngine* p_autoroute_engine)
{
    if (p_other == nullptr || p_autoroute_engine == nullptr || door_exists(p_other))
    {
        return false;
    }
    if (!(item_->is_routable() && p_other->item_->is_routable()))
    {
        return false;
    }
    if (!item_->shares_net(p_other->item_))
    {
        return false;
    }
    if (item_ == p_other->item_)
    {
        // Two expansion rooms of the same item are only connected if their
        // shapes are neighbouring along a trace polyline.
        if (item_cast<board::PolylineTrace>(item_) == nullptr)
        {
            return false;
        }
        if (index_in_item_ != p_other->index_in_item_ + 1
            && index_in_item_ != p_other->index_in_item_ - 1)
        {
            return false;
        }
    }
    ExpansionDoor* new_door = p_autoroute_engine->own_door(std::make_unique<ExpansionDoor>(this, p_other, 2));
    add_door(new_door);
    p_other->add_door(new_door);
    return true;
}

void CompleteFreeSpaceExpansionRoom::calculate_target_doors(
    const datastructures::ShapeTree::TreeEntry& p_own_net_object, int p_net_no,
    board::ShapeSearchTree* p_autoroute_tree, AutorouteEngine* p_autoroute_engine)
{
    set_net_dependent();
    if (p_autoroute_engine == nullptr)
    {
        return;
    }

    // C++ analogue of the Java `instanceof Connectable` guard: the C++
    // Connectable interface is a dead draft implemented by no real item, so a
    // connectable object is a routeable item (trace, drill) or a conduction
    // area.
    auto* current_item = board::as_board_item(p_own_net_object.object);
    if (current_item == nullptr)
    {
        return;
    }
    if (!(current_item->is_trace() || current_item->is_via() || current_item->is_pin()
          || item_cast<board::ConductionArea>(current_item) != nullptr))
    {
        return;
    }
    if (!current_item->contains_net(p_net_no))
    {
        return;
    }
    // Java parity: CompleteFreeSpaceExpansionRoom.calculateTargetDoors() tests the item's
    // *trace connection shape* (getTraceConnectionShape), not its clearance compensated tree
    // shape. For a DrillItem the connection shape is the degenerate box at its centre, so a
    // target door exists only for a room whose exact TileShape really intersects the drill
    // centre. Java intersects the exact room shape here (`this.getShape()`, a TileShape), so the
    // C++ must use get_shape_tile() and NOT the IntBox bounding box of get_shape(): a pin centre
    // can lie inside the bounding box but outside the room (e.g. cut off by a 45-degree border),
    // and the bounding-box test then creates a bogus target door whose room does not contain the
    // centre -- FoundConnectionLocator then reports an empty target shape and aborts the
    // connection (T611c).
    const std::shared_ptr<geometry::planar::TileShape> connection_shape =
        current_item->get_trace_connection_shape(*p_autoroute_tree, p_own_net_object.shape_index_in_object);
    if (connection_shape == nullptr)
    {
        return;
    }
    if (!get_shape_tile().intersects(*connection_shape))
    {
        return;
    }
    ExpansionDoor* new_target_door = p_autoroute_engine->own_door(std::make_unique<TargetItemExpansionDoor>(
        this, current_item, p_own_net_object.shape_index_in_object, p_autoroute_tree));
    add_target_door(new_target_door);
}

geometry::planar::IntBox ObstacleExpansionRoom::get_shape() const
{
    return shape_;
}

ExpansionDoor::ExpansionDoor(ExpansionRoom* p_first_room, ExpansionRoom* p_second_room, int p_dimension)
    : first_room_(p_first_room), second_room_(p_second_room), dimension_(p_dimension)
{
}

namespace {

/**
 * Java `firstRoom.getShape().intersection(secondRoom.getShape()).dimension()` on the exact room
 * shapes. Octagon (and box) shapes intersect as IntOctagons in Java, and Java IntOctagon.dimension()
 * is 0 or 1 for a degenerate octagon, while the C++ IntOctagon::dimension() reports every degenerate
 * octagon as empty (01_MEMORY gotcha 15, T611e), so the Java rule is applied here.
 */
int java_intersection_dimension(const geometry::planar::TileShape& p_first,
                                const geometry::planar::TileShape& p_second)
{
    namespace fp = geometry::planar;
    const bool first_is_oct = fp::tile_cast<fp::IntOctagon>(&p_first) != nullptr
                              || fp::tile_cast<fp::IntBox>(&p_first) != nullptr;
    const bool second_is_oct = fp::tile_cast<fp::IntOctagon>(&p_second) != nullptr
                               || fp::tile_cast<fp::IntBox>(&p_second) != nullptr;
    if (first_is_oct && second_is_oct)
    {
        const fp::IntOctagon oct = p_first.bounding_octagon().intersection(p_second.bounding_octagon());
        if (oct == fp::IntOctagon::EMPTY)
        {
            return -1;
        }
        if (oct.right > oct.left && oct.top > oct.bottom && oct.right_bottom > oct.left_top
            && oct.right_top > oct.left_bottom)
        {
            return 2;
        }
        return (oct.right == oct.left && oct.top == oct.bottom) ? 0 : 1;
    }
    return fp::TileShape::intersection_of(p_first, p_second)->dimension();
}

} // namespace

ExpansionDoor::ExpansionDoor(ExpansionRoom* p_first_room, ExpansionRoom* p_second_room)
    : first_room_(p_first_room)
    , second_room_(p_second_room)
    , dimension_(java_intersection_dimension(p_first_room->get_shape_tile(), p_second_room->get_shape_tile()))
{
}

ExpansionRoom* ExpansionDoor::other_room(ExpansionRoom* p_room)
{
    if (p_room == first_room_)
        return second_room_;
    if (p_room == second_room_)
        return first_room_;
    return nullptr;
}

CompleteExpansionRoom* ExpansionDoor::other_room(CompleteExpansionRoom* p_room)
{
    ExpansionRoom* result = other_room(static_cast<ExpansionRoom*>(p_room));
    return dynamic_cast<CompleteExpansionRoom*>(result);
}

geometry::planar::IntBox ExpansionDoor::get_shape() const
{
    if (!first_room_ || !second_room_)
        return geometry::planar::IntBox::EMPTY;
    // The bounding box of the exact door shape (Java getShape().boundingBox()); the intersection
    // of the room boxes is larger for octagon rooms.
    return get_shape_tile()->bounding_box();
}

std::unique_ptr<geometry::planar::TileShape> ExpansionDoor::get_shape_tile() const
{
    namespace fp = geometry::planar;
    if (!first_room_ || !second_room_)
        return std::make_unique<fp::IntBox>(fp::IntBox::EMPTY);

    return fp::TileShape::intersection_of(first_room_->get_shape_tile(), second_room_->get_shape_tile());
}

int ExpansionDoor::maze_search_element_count() const
{
    return static_cast<int>(section_arr_.size());
}

MazeSearchElement* ExpansionDoor::get_maze_search_element(int p_no)
{
    if (p_no >= 0 && p_no < static_cast<int>(section_arr_.size()))
    {
        return &section_arr_[p_no];
    }
    return nullptr;
}

void ExpansionDoor::reset()
{
    for (auto& elem : section_arr_)
    {
        elem.reset();
    }
}

int64_t ExpansionDoor::get_id() const
{
    // Port of Java ExpansionDoor.getId(): a stable combination of the room ids.
    // min/max ensures order-independence.
    const int64_t id1 = first_room_ != nullptr ? first_room_->get_room_id() : 0;
    const int64_t id2 = second_room_ != nullptr ? second_room_->get_room_id() : 0;
    return geometry::planar::to_java_int(std::min(id1, id2) * 31 + std::max(id1, id2));
}

void ExpansionDoor::allocate_sections(int p_count)
{
    // Java allocateSections: keep the sections when the count is unchanged, otherwise start
    // with fresh ones.
    if (static_cast<int>(section_arr_.size()) == p_count)
    {
        return;
    }
    section_arr_.assign(static_cast<size_t>(p_count), MazeSearchElement());
}

std::optional<geometry::planar::FloatLine> ExpansionDoor::calc_door_line_segment(
    const geometry::planar::TileShape& p_door_shape) const
{
    // Port of Java ExpansionDoor.calcDoorLineSegment: a diagonal of the 2-dimensional door shape,
    // which represents the restraint line between the shapes of the two rooms.
    const geometry::planar::TileShape& first_room_shape = first_room_->get_shape_tile();
    const geometry::planar::TileShape& second_room_shape = second_room_->get_shape_tile();
    std::unique_ptr<geometry::planar::Point> first_corner;
    std::unique_ptr<geometry::planar::Point> second_corner;
    const int corner_count = p_door_shape.border_line_count();
    for (int i = 0; i < corner_count; i++)
    {
        // exact like Java: a rounded corner may move into a room, which loses the door diagonal
        std::unique_ptr<geometry::planar::Point> current_corner = p_door_shape.corner_exact(i);
        if (!first_room_shape.contains_inside(*current_corner) && !second_room_shape.contains_inside(*current_corner))
        {
            // current_corner is on the border of both room shapes.
            if (first_corner == nullptr)
            {
                first_corner = std::move(current_corner);
            }
            else if (!first_corner->equals(current_corner.get()))
            {
                second_corner = std::move(current_corner);
                break;
            }
        }
    }
    if (first_corner == nullptr || second_corner == nullptr)
    {
        return std::nullopt;
    }
    return geometry::planar::FloatLine(first_corner->to_float(), second_corner->to_float());
}

std::vector<geometry::planar::FloatLine> ExpansionDoor::get_section_segments(double p_offset)
{
    // Port of Java ExpansionDoor.getSectionSegments.
    namespace fp = geometry::planar;
    const double offset = p_offset + AutorouteEngine::TRACE_WIDTH_TOLERANCE;
    if (!first_room_ || !second_room_)
    {
        return {};
    }
    const std::unique_ptr<fp::TileShape> door_shape = get_shape_tile();
    // Java TileShape.isEmpty(): a degenerate octagon is a 1-dimensional door (gotcha 15).
    if (geometry::planar::java_is_empty(*door_shape))
    {
        return {};
    }
    fp::FloatLine door_line_segment(fp::FloatPoint(0, 0), fp::FloatPoint(0, 0));
    fp::FloatLine shrinked_line_segment = door_line_segment;
    if (dimension_ == 1)
    {
        // Java TileShape.diagonalCornerSegment (without its isEmpty check, done above).
        door_line_segment =
            fp::FloatLine(door_shape->corner_approx(0), door_shape->corner_approx(door_shape->border_line_count() / 2));
        shrinked_line_segment = door_line_segment.shrink_segment(offset);
    }
    else if (dimension_ == 2 && room_cast<CompleteFreeSpaceExpansionRoom>(first_room_) != nullptr
             && room_cast<CompleteFreeSpaceExpansionRoom>(second_room_) != nullptr)
    {
        // Overlapping doors at a corner possible in case of 90- or 45-degree routing.
        // In case of freeangle routing the corners are cut off.
        const std::optional<fp::FloatLine> calculated = calc_door_line_segment(*door_shape);
        if (!calculated.has_value())
        {
            // CompleteFreeSpaceExpansionRoom inside other room
            return {};
        }
        door_line_segment = *calculated;
        if (door_line_segment.b().distance_square(door_line_segment.a()) < 4 * offset * offset)
        {
            // door is small, 2 dimensional small doors are not yet expanded.
            return {};
        }
        shrinked_line_segment = door_line_segment.shrink_segment(offset);
    }
    else
    {
        const fp::FloatPoint gravity_point = door_shape->centre_of_gravity();
        door_line_segment = fp::FloatLine(gravity_point, gravity_point);
        shrinked_line_segment = door_line_segment;
    }
    const double max_door_section_width = 10 * offset;
    const int section_count =
        static_cast<int>(door_line_segment.b().distance(door_line_segment.a()) / max_door_section_width) + 1;
    allocate_sections(section_count);
    return shrinked_line_segment.divide_segment_into_sections(section_count);
}

IncompleteExpansionRoom::IncompleteExpansionRoom(ExpansionRoom* p_source_room, int p_layer, const geometry::planar::IntBox& p_shape)
    : layer_(p_layer), room_id_(0), shape_(p_shape)
{
    (void)p_source_room;
}

void IncompleteExpansionRoom::add_door(ExpansionDoor* p_door)
{
    if (p_door)
    {
        doors_.push_back(p_door);
    }
}

std::vector<ExpansionDoor*> IncompleteExpansionRoom::get_doors() const
{
    return doors_;
}

void IncompleteExpansionRoom::clear_doors()
{
    doors_.clear();
}

void IncompleteExpansionRoom::reset_doors()
{
    for (auto* door : doors_)
    {
        if (door)
        {
            door->reset();
        }
    }
}

bool IncompleteExpansionRoom::door_exists(ExpansionRoom* p_other) const
{
    for (auto* door : doors_)
    {
        if (door)
        {
            if (door->other_room(p_other) != nullptr)
            {
                return true;
            }
        }
    }
    return false;
}

bool IncompleteExpansionRoom::remove_door(ExpandableObject* p_door)
{
    auto it = std::find(doors_.begin(), doors_.end(), static_cast<ExpansionDoor*>(p_door));
    if (it != doors_.end())
    {
        doors_.erase(it);
        return true;
    }
    return false;
}

IncompleteFreeSpaceExpansionRoom::IncompleteFreeSpaceExpansionRoom(ExpansionRoom* p_source_room, int p_layer, const geometry::planar::IntBox& p_shape)
    : IncompleteExpansionRoom(p_source_room, p_layer, p_shape), shape_tile_(p_shape.clone()),
      contained_shape_tile_(p_shape.clone())
{
}

IncompleteFreeSpaceExpansionRoom::IncompleteFreeSpaceExpansionRoom(ExpansionRoom* p_source_room, int p_layer,
    const geometry::planar::TileShape& p_shape, const geometry::planar::TileShape& p_contained_shape)
    : IncompleteExpansionRoom(p_source_room, p_layer, p_shape.bounding_box()), shape_tile_(p_shape.clone()),
      contained_shape_tile_(p_contained_shape.clone())
{
}

IncompleteFreeSpaceExpansionRoom::IncompleteFreeSpaceExpansionRoom(ExpansionRoom* p_source_room, int p_layer,
    WholePlaneShapeTag, const geometry::planar::TileShape& p_contained_shape)
    : IncompleteExpansionRoom(p_source_room, p_layer, geometry::planar::IntBox::EMPTY),
      shape_tile_(geometry::planar::Simplex::EMPTY.clone()), contained_shape_tile_(p_contained_shape.clone()),
      whole_plane_(true)
{
}

geometry::planar::IntBox IncompleteFreeSpaceExpansionRoom::get_shape() const
{
    return shape_tile_->bounding_box();
}

TargetItemExpansionDoor::TargetItemExpansionDoor(CompleteExpansionRoom* p_room, board::Item* p_item, int p_tree_entry_no,
    board::ShapeSearchTree* p_tree)
    : ExpansionDoor(p_room, nullptr, 2), room_(p_room)
{
    item = p_item;
    tree_entry_no = p_tree_entry_no;
    if (p_item != nullptr && p_tree != nullptr && p_room != nullptr)
    {
        const geometry::planar::TileShape* item_shape = p_item->get_tree_shape(*p_tree, p_tree_entry_no);
        if (item_shape != nullptr)
        {
            shape_tile_ = geometry::planar::TileShape::intersection_of(*item_shape, p_room->get_shape_tile());
            shape_ = shape_tile_->bounding_box();
        }
    }
    if (!shape_tile_)
    {
        shape_tile_ = std::make_unique<geometry::planar::IntBox>(shape_);
    }
    // A target door has exactly one maze search element, which the Java
    // TargetItemExpansionDoor creates in its constructor. The C++ door stores
    // the maze search elements of a plain ExpansionDoor in the section array
    // of the base class, so the target door overrides the accessors below and
    // uses its own element instead.
}

MazeSearchElement* TargetItemExpansionDoor::get_maze_search_element(int p_no)
{
    // The Java TargetItemExpansionDoor.getMazeSearchElement() ignores the
    // index. Only the section number 0 is a valid section number for a target
    // door, so any other index is rejected instead of silently returning the
    // same element.
    if (p_no != 0)
    {
        return nullptr;
    }
    return &maze_search_info_;
}

void TargetItemExpansionDoor::reset()
{
    maze_search_info_.reset();
}

geometry::planar::IntBox TargetItemExpansionDoor::get_shape() const
{
    return shape_;
}

int64_t TargetItemExpansionDoor::get_id() const
{
    // Port of Java TargetItemExpansionDoor.getId(): hash of target item id and
    // room id.
    const int64_t item_id = item != nullptr ? item->get_id() : 0;
    const int room_id = room_ != nullptr ? room_->get_room_id() : 0;
    return geometry::planar::to_java_int(31 * item_id + room_id);
}

bool TargetItemExpansionDoor::is_destination_door() const
{
    if (item == nullptr)
    {
        return false;
    }
    auto info = item->get_autoroute_info();
    return !info->is_start_info();
}

} // namespace freerouting::autoroute