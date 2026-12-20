#include "designforms/specctra/parser/Placement.h"

#include "board/BoardLibrary.h"
#include "board/Component.h"
#include "board/Package.h"
#include "board/RoutingBoard.h"
#include "datastructures/IndentFileWriter.h"
#include "designforms/specctra/parser/Package.h"
#include "designforms/specctra/parser/WriteScopeParameter.h"

namespace freerouting::designforms::specctra::parser {

void Placement::write_scope(WriteScopeParameter& p_par)
{
    board::RoutingBoard& board = p_par.routing_board();
    p_par.file.start_scope();
    p_par.file << "placement";
    // Java board.components.getFlipStyleRotateFirst(); the C++ keeps the flag on BasicBoard.
    if (board.get_flip_style_rotate_first())
    {
        p_par.file.new_line();
        p_par.file << "(place_control (flip_style rotate_first))";
    }

    const board::Packages& packages = board.library().packages();
    for (int i = 1; i <= packages.count(); ++i)
    {
        Package::write_placement_scope(p_par, *packages.get(i));
    }
    p_par.file.end_scope();
}

} // namespace freerouting::designforms::specctra::parser
