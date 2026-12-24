# DRC Module - Migration Status

**Module**: `src/drc/`
**CMake Target**: `freerouting_drc`
**Java Files**: 7 | **C++ Headers**: 14 | **C++ Impls**: 7 | **Tests**: 7 (gtest)

---

## Completed (Fully Migrated)

| Java Class | C++ Header | C++ Impl | Test | Java Lines | Notes |
|------------|-----------|----------|------|-----------|-------|
| AirLine | interactive/RatsNest.h/.cpp | - | - | 16 | Lives in `interactive/` (RatsNest), not `src/drc/` |
| ClearanceViolation | ClearanceViolation.h | ClearanceViolation.cpp | - | 66 | DRC violation type; ported |
| DesignRulesChecker | DesignRulesChecker.h | DesignRulesChecker.cpp | DesignRulesChecker_test.cpp | 466 | Core DRC engine; 7 gtest cases, deterministic |
| DrcSummaryResponse | DrcSummaryResponse.h | DrcSummaryResponse.cpp | (via DesignRulesChecker_test) | 8 | JSON summary for KiCad schema |
| NetIncompletes | interactive/NetIncompletes.h/.cpp | - | NetIncompletes_test.cpp | 19 | Lives in `interactive/` |
| UnconnectedItems | UnconnectedItems.h | UnconnectedItems.cpp | (via DesignRulesChecker_test) | 70 | Ported |
| ZoneIslandViolation | ZoneIslandViolation.h | ZoneIslandViolation.cpp | - | 20 | Ported |

Additional C++-only helpers: `DrcReport.{h,cpp}`, `DrcViolation.h`, `DrcViolationItem.h`, `DrcPosition.h`, `drc_json_internal.h`.

`freerouting_drc` links `freerouting_core`, `freerouting_board`, `freerouting_constants`, `freerouting_interactive`.

## Dependencies

- `freerouting_rules` (`ClearanceMatrix`, `BoardRules`, `NetClass`) — see Porting Note 1 below.
- Test fixtures build a `RoutingBoard` inline (see `make_routing_board` in `DesignRulesChecker_test.cpp`).

## Porting Notes

1. **Dangling-reference fix (clearance violations)**: `ClearanceMatrix`, `BoardRules`, and `NetClass`
   originally held `const board::LayerStructure&` reference members bound to stack-locals that die when
   `make_routing_board()`/`BoardBuilder`/`BoardLoader` return. That made `get_value()`/`layer_count()`
   read freed memory, so the clearance prefilter shrank and violations were skipped nondeterministically
   (flaky ctest). Fix: store `LayerStructure` **by value** (it is a `vector<shared_ptr<Layer>>`, so the
   copy is cheap and Layer identity is preserved). Any future class that needs a long-lived
   `LayerStructure` must own it (by value or `shared_ptr`), never a plain reference.

## Summary

- **Done**: 7 classes (100% of Java DRC files).
- **Tests**: 7 gtest cases in `src/drc/DesignRulesChecker_test.cpp` — all deterministic and green.
- **Known, unrelated**: 4 pre-existing failures in `RatsNestTest.*` (in-progress RatsNest/NetIncompletes logic); unrelated to DRC module.
- **2026-10-24 (T501)**: verified hole-clearance paths (tree overrides, HeadlessBoardManager override, DRC `holeClearance` classification); added `ViaNearForeignTraceIsClassifiedAsHoleClearance` test.

## T701 — CLI DRC mode and the Gson report format (2026-12-15)

- `freerouting -de x.dsn [x.ses] [-dr x.rules] -drc out.json` runs `Freerouting::InitializeDRC`, a port of Java
  `initializeDrc`. Without `-drc <file>` the report goes to stdout.
- The report is written the way `GsonProvider.GSON` writes it:
  - two-space pretty printing, `"name": value`, `[]` for empty lists (`detail::gson_pretty`);
  - doubles as `new BigDecimal(String.format(Locale.ROOT, "%.2f", v))` (`detail::java_format_2f`). Java's Formatter
    rounds the shortest decimal representation HALF_UP, so 103.505 becomes 103.51, where printf rounds the binary
    value 103.50499… to 103.50. BigDecimal has no negative zero.
  - DrcSummaryResponse keeps its compact format (no Java reference was checked).
- Positions use Java's `coordinateTransform.boardToDsn(v)` = v / scale factor, then `Unit.scale`. The earlier
  mm-per-unit product differed in the last bit and showed up as ±0.01 after rounding.
- Remaining differences (T701a): zone island violations, unconnected item lists, and the qualityScore on some boards.

## T701a zone islands (ConductionArea detailed fill)

- The fill is `board::ConductionArea::get_detailed_fill_area()` (Java `getDetailedFillArea`), built with
  Boost.Geometry instead of java.awt.geom.Area (user decision; no port of the JDK's GPLv2 AreaOp). Circles are
  64-gons; Java's sequence of subtracts/adds is done as one difference of the unions (same set).
- Thermal spokes are one board unit longer and clipped to the clearance grown by one unit (`SPOKE_OVERLAP`), else
  they end exactly on the clearance edge and stay separate islands.
- Do not chase Java's island counts: AWT returns a pour with holes as contours touching along lines and
  `decomposeAreaIntoIslands` keeps those as separate islands, so Java reports hundreds of slices of the main pour as
  dead copper. C++ reports the real islands; island order also differs from Java (Boost vs AWT path order).
- Java's unconnected-item group order and dangling-trace dedupe depend on `HashSet<Item>` identity hash codes and
  vary between runs of the jar.
- Probe used for the comparison: a Java class calling `getDetailedFillArea` and, by reflection,
  `decomposeAreaIntoIslands` (not kept in tools/java_ref).
