#pragma once

namespace freerouting::designforms::specctra {

/**
 * Summary of a Specctra session (.ses) file import returned by SesReader::read. Port of the Java
 * record io.specctra.SesImportSummary.
 *
 * A non-zero errors_encountered means that one or more wires or vias could not be imported (e.g.
 * an unknown net name or a malformed coordinate); the board may still be partially populated.
 */
struct SesImportSummary
{
    /** The number of wire traces successfully imported into the board. */
    int wires_imported = 0;
    /** The number of vias successfully imported into the board. */
    int vias_imported = 0;
    /** The number of non-fatal errors encountered during the import. */
    int errors_encountered = 0;
};

} // namespace freerouting::designforms::specctra
