#pragma once

#include "designforms/specctra/parser/ScopeKeyword.h"

namespace freerouting::board {
class ConductionArea;
}

namespace freerouting::designforms::specctra::parser {

class WriteScopeParameter;

/**
 * Reads and writes a (plane <net_name> <area>) scope of a dsn file. Port of
 * Java parser.Plane.
 */
class Plane : public ScopeKeyword
{
public:
    Plane() : ScopeKeyword("plane") {}

    bool read_scope(ReadScopeParameter& p_par) const override;

    /** Writes a (plane <net> <shape> [holes]) scope. Java Plane.writeScope. */
    static void write_scope(WriteScopeParameter& p_par, const board::ConductionArea& p_conduction);
};

} // namespace freerouting::designforms::specctra::parser
