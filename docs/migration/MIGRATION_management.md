# Management Module - Migration Status

**Module**: `src/management/`
**CMake Target**: `freerouting_management`
**Java Files**: 18 | **C++ Headers**: 2 | **C++ Impls**: 2 | **Tests**: 0

---

## Completed (Fully Migrated)

| Java Class | C++ Header | C++ Impl | Test | Java Lines | Notes |
|------------|-----------|----------|------|-----------|-------|
| SessionManager | SessionManager.h | SessionManager.cpp | - | 109 | Session management |
| TextManager | TextManager.h | TextManager.cpp | - | 228 | Text/i18n management |

## Not Migrated

| Java Class | Java Lines | Priority | Dependencies / Notes |
|------------|-----------|----------|---------------------|
| ReflectionUtil | 257 | LOW | Java reflection (not needed in C++) |
| RoutingJobScheduler | 395 | MED | Job scheduling |
| RoutingJobSchedulerActionThread | 264 | MED | Scheduler thread |
| VersionChecker | N/A | LOW | Version checking |

### Analytics Submodule (Not Migrated)

| Java Class | Java Lines | Priority | Dependencies / Notes |
|------------|-----------|----------|---------------------|
| FreeroutingAnalyticsClient | 114 | LOW | Analytics client |
| FRAnalytics | 280 | LOW | Analytics facade |
| BoardStatistics | 425 | MED | Board statistics |
| BoardStatisticsWithNetInfo | N/A | MED | Per-net statistics |
| DetailedBoardStatistics | N/A | MED | Detailed statistics |
| EstimatedRouteResult | N/A | LOW | Estimated results |
| OptimizedRouteResult | N/A | LOW | Optimized results |
| RoutedNetStatistics | N/A | MED | Routed net stats |
| RoutedPathSubSection | N/A | LOW | Path subsection |
| RoutedPathSubSections | N/A | LOW | Path subsections |
| RoutedPathWithLine | N/A | LOW | Path with line |
| RoutedPathWithTeardrop | N/A | LOW | Path with teardrop |
| RoutedPathWithVia | N/A | LOW | Path with via |
| UnroutedNetStatistics | N/A | MED | Unrouted net stats |

### Gson Adapter Submodule (Not Migrated)

| Java Class | Java Lines | Priority | Dependencies / Notes |
|------------|-----------|----------|---------------------|
| GsonLocalizationAdapter | N/A | LOW | Gson adapter (Java-specific) |
| GsonRoutingJobAdapter | N/A | LOW | Gson adapter (Java-specific) |
| GsonTimeAdapter | N/A | LOW | Gson adapter (Java-specific) |
| GsonUtil | N/A | LOW | Gson utility (Java-specific) |

## Summary

- **Done**: 2 classes (11% of Java files)
- **Remaining**: 16 classes (89%)
- **Blockers**: Most analytics/scoring classes are optional for headless routing. ReflectionUtil is Java-specific and not needed. Gson adapters are Java-specific (C++ would use nlohmann::json or similar). RoutingJobScheduler needed for production job management.

## T124b — settings overrides after load (2026-10-14)

- `HeadlessBoardManager::apply_router_settings_for_loaded_board()` mirrors Java `applyRouterSettingsForLoadedBoard`
  and runs at the end of `apply_parsed_board_result` for a Success/OutlineMissing result. It reads the job's
  `router_settings`, so the CLI must set them before the load (it does).
- Overrides: copper-to-edge (`board_edge` clearance class; with the 250 um default an explicit DSN outline class is
  kept), hole clearance (`BoardRules` hole clearance + `hole_edge` class for circular package keepouts, as a floor on
  the AREA clearance), plane nets, plane as obstacle (`RoutingBoard::change_plane_as_obstacle`). With
  `DefaultSettings` every CLI run gets the `board_edge` class and `plane_as_obstacle = false` (conduction areas on
  signal layers are not obstacles, `ignore_conduction = true`).
- Java `createBoard` calls the same overrides, but DSN loads create the board in the parser's MinimalBoardManager, so
  only the post-load call matters.
- Oracle: `tools/java_ref/BoardSettingsOracle.java` -> `tests/data/expected/board_settings/`;
  `HeadlessBoardManagerSettings_test` compares the whole clearance matrix and the reclassified items.
- Gotcha: a Java `Circle` area is a C++ `geometry::planar::CircleArea`; `dynamic_pointer_cast<Circle>` on an `Area`
  never matches.


## T601 (E2E empty_board)
- empty_board.dsn headless run matches Java: SES byte-identical, load counts equal, exit 0, e2e_compare row ok (0 wires / 0 vias). No code change was needed.
