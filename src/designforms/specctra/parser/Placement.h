#pragma once

namespace freerouting::designforms::specctra::parser {

class WriteScopeParameter;

/**
 * Writes the (placement ...) scope of a dsn file. Port of Java parser.Placement; Java Placement is a
 * ScopeKeyword without a readScope, which the C++ reader keeps as the plain ScopeKeyword PLACEMENT_SCOPE.
 */
class Placement
{
public:
    Placement() = delete;

    /**
     * Writes the placement scope: the flip style and the components of each package.
     * Java Placement.writeScope.
     */
    static void write_scope(WriteScopeParameter& p_par);
};

} // namespace freerouting::designforms::specctra::parser
