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

## T623: job timeout (2026-12-15)
- `management::RoutingJobSchedulerActionThread` ports the timeout part of Java's `threadAction`. Java runs the whole
  job on that thread; the C++ CLI calls `start()` before and `finish()` after `RoutingPipeline::run()` on its own
  thread. The monitor ticks once a second, requests a full stop at `timeoutAt` (`--router.job_timeout`, default
  12:00:00, capped at 24 h), waits while the job is still RUNNING for up to 30 s past `timeoutAt`, then sets TIMED_OUT.
- Java logs "Job '...' finished with state: COMPLETED" for a timed-out job: its daemon monitor turns the state into
  TIMED_OUT only on its next tick. `finish()` keeps that order (log, then stop the monitor, which sets TIMED_OUT).
  The CLI exit code is 0 for COMPLETED and TIMED_OUT when the SES was written (Java computeCliExitCode).
- Two stop levels (Java `StoppableThread.StopRequestState`) live in `datastructures::Stoppable`: the routing stage stops
  and checks with the auto-router level, the maze search, pull-tight and optimizer only with the full level. With the
  single level the C++ had, a job thread would have skipped the optimizer after every pass-limit or stagnation stop.
  Java quirk kept: an auto-router stop stays set, so the optimizer's per-item reroutes
  (`autoroutePassesForOptimizingItem`) run no pass after a batch loop that ended by a stop request.
- Not ported: the ThreadMXBean CPU/memory monitor, analytics, the stage listener's "Auto-routing stage ..." line, job
  output into the job object. The job name replaces Java's UUID-based shortName.

## T625a: BoardManager, ThreadActionListener (2026-12-20)

- `BoardManager` interface (`get_routing_board`, `create_board`, `get_current_routing_job`);
  `HeadlessBoardManager` implements it and gained Java `createBoard` (outline clearance class by name or the
  default net class AREA class, outline inserted first, then the four router-settings overrides).
- `ThreadActionListener` interface; `HeadlessBoardManager::autorouter_listener` = Java `autorouterListener`.

## T625d part 1: BoardLoader, MultiOutputGenerator (2026-12-20)

- `management/BoardLoader::load_board_if_needed(job)`: Java `BoardLoader.loadBoardIfNeeded`. Java reads
  `job.input` (BoardFileDetails, not ported: T709); C++ reads the job's input file and detects the format as
  `RoutingJob.setInputFromFile` does (content first, extension as the fallback). Only DSN loads; KiCad design JSON
  logs that its reader is not ported (io/kicad is out of scope). `Freerouting::InitializeDRC` uses it.
- `designforms/MultiOutputGenerator`: the 2.1 "reduced" generator (SES only, via `SessionWriter`; blank design name
  -> "design"). `Freerouting::InitializeCLI` writes each extra `-do` file through it (`.drc` / `.drc.json` map to
  DRC_JSON, which it skips like Java), creates the parent directories, logs Java's "Successfully saved additional
  output file" line, and counts a written file toward the exit code (Java `anyWritten`); a failed main SES no longer
  returns before the extra files. Checked against the 2.1 jar (same files, bytes and exit codes).
- T625f (printInfo) was dropped: dead code in Java 2.1 (no caller, no ItemInfoPrinter implementation).

## T625d part 2: RoutingJobScheduler (2026-12-20)

- `RoutingJobScheduler` is a singleton with its own loop thread (Java: a daemon thread sleeping 250 ms); the C++
  loop waits on a condition variable so the destructor can stop it. Job threads are `std::thread`s kept with a
  `done` flag and reaped on each pass; `join_job_threads()` lets the CLI and tests wait for them.
- `prepare_job` is Java's scheduler-thread prologue: load the board, merge prototype + DSN + RULES + ApiSettings
  (the job's router settings), `RulesReader.read`, `applyBoardSpecificOptimizations`, then the initial session.
- The CLI (`InitializeCLI`) now enqueues a job and polls it, then `write_cli_output_if_available` writes
  `job.output` data; exit code 0 only for COMPLETED/TIMED_OUT with the output written.
- `RoutingJob.input`/`output` use `core::JobFile`, not `BoardFileDetails`: that class is built into
  `freerouting_scoring`, which depends on core (T709 tracks the rest).
- `save_job` writes the input and output files but not the job JSON (no serializer).

## T710 CompositeBoardInput

- Mirrors the scheduler's prepare_job load path; the settings prototype comes from
  `RoutingJobScheduler::get_global_settings()` (Java `Freerouting.globalSettings`), DefaultSettings only without it.
- `job.setRules(byte[])` is a RULES JobFile with the data, then `setFilename` when the name is known.
- KiCad design JSON throws and a KiCad JSON session logs "Failed to import session data onto board" (out of scope).
- Oracle: `tools/java_ref/composite_board_input_oracle.sh` → `tests/data/expected/composite_board_input/`.
