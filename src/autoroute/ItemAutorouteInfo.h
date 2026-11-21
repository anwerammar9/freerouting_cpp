#ifndef ITEM_AUTOROUTE_INFO_H
#define ITEM_AUTOROUTE_INFO_H

#include <vector>
#include <memory>

namespace freerouting::board {
class Item;
class ShapeSearchTree;
}

namespace freerouting::autoroute {

class Connection;
class ExpansionRoom;
class ObstacleExpansionRoom;

/**
 * Temporary data stored in board Items used in the autoroute algorithm
 */
class ItemAutorouteInfo {
public:
    ItemAutorouteInfo(board::Item* p_item);
    ~ItemAutorouteInfo();

    bool is_start_info() const { return start_info_; }
    void set_start_info(bool p_value) { start_info_ = p_value; }

    Connection* get_precalculated_connection() const { return precalculated_connection_.get(); }
    void set_precalculated_connection(std::shared_ptr<Connection> p_connection) { precalculated_connection_ = std::move(p_connection); }

    ObstacleExpansionRoom* get_expansion_room(int p_index, board::ShapeSearchTree* p_autoroute_tree);
    void reset_doors();

    /**
     * Moves all expansion rooms of this item, including the ones dropped by a change of the tree shape
     * count, to the end of p_keeper (T618a). AutorouteEngine::clear() calls it before it drops the
     * autoroute infos: the doors and drills of the engine may still reference the rooms. A later
     * get_expansion_room() creates new rooms.
     */
    void release_expansion_rooms(std::vector<std::unique_ptr<ExpansionRoom>>& p_keeper);

private:
    board::Item* item_;
    bool start_info_ = false;
    std::shared_ptr<Connection> precalculated_connection_;
    std::vector<std::unique_ptr<ObstacleExpansionRoom>> expansion_room_arr_;
    /**
     * Rooms dropped from expansion_room_arr_ when the tree shape count of the item shrank. Java leaves them
     * to the garbage collector, which keeps them alive while doors still reference them.
     */
    std::vector<std::unique_ptr<ObstacleExpansionRoom>> dropped_expansion_rooms_;
};

} // namespace freerouting::autoroute

#endif // ITEM_AUTOROUTE_INFO_H
