#pragma once

namespace freerouting::board {

/**
 * Port of app.freerouting.board.model.items.BoardItemType: the neutral semantic category of a
 * board item (Item::get_board_item_type), independent of any renderer.
 */
enum class BoardItemType
{
    TRACE,
    PIN,
    VIA,
    OBSTACLE_AREA,
    VIA_OBSTACLE_AREA,
    CONDUCTION_AREA,
    COMPONENT_OBSTACLE_AREA,
    BOARD_OUTLINE,
    COMPONENT_OUTLINE,
    OTHER
};

} // namespace freerouting::board
