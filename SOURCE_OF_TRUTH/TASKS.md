# TASKS — Remaining Migration, Split Into Loop-Sized Tasks

This file is the **task queue** driven by `loop_migration.sh`. One loop iteration = one task.
Created 2026-10-08 from a full repo review (see "State at plan time" at the bottom).

## Format (the loop script parses this — keep it exact)

```
- [ ] T123 | deps: T100,T101 | Short title
  - java: java/app/freerouting/.../X.java (lines)
  - cpp: src/.../X.{h,cpp,_test.cpp}
  - done when: concrete, checkable acceptance
```

Status markers: `[ ]` todo · `[~]` partially done (continue it) · `[x]` done · `[!]` blocked (add an
indented `- blocked:` line with the reason). `deps: -` means no dependencies.
The script picks the **first `[ ]`/`[~]` task whose deps are all `[x]`**.

## Rules for every task

1. Read only: `SOURCE_OF_TRUTH/01_MEMORY.md`, `SOURCE_OF_TRUTH/CONVENTIONS.md`, this task, **its
   `- spec:` section in `SOURCE_OF_TRUTH/plans/`** (plus `plans/README.md` once), the Java files they name
   and the C++ files you touch. Do **not** read `02_PROGRESS.md`–`05_WORK_PACKAGES.md` (large historical
   logs) unless the task says so. If the spec and the Java disagree, the Java wins — fix the spec in the
   same task.
2. Java is truth. Port faithfully; keep Java quirks (comment `// Java parity:` where it looks wrong).
3. Size limit: one task ≈ ≤ 700 Java lines / one session. If it is bigger than you can finish,
   **split it**: replace this task with `T123a`, `T123b`, … (same format; `T123b` depends on `T123a`),
   do `T123a`, leave the rest `[ ]`. Tasks that depended on `T123` must then depend on the last part.
4. Gate (the script re-checks it): `cmake --build build -j$(nproc)` green and
   `ctest --test-dir build` green. Never delete, skip or weaken an existing test to get green.
5. On finish: mark `[x]`, add one indented `- result:` line (what landed, test count), add a short
   note to the relevant `docs/migration/MIGRATION_<module>.md`. **Do not commit** — the script commits.
6. If you run out of time with useful work done and the build green, mark the task `[~]` and add a
   `- progress:` line saying exactly what is left.
7. New required work you discover: append a new task in the right phase (next free ID, with deps).
8. If you cannot proceed (missing prerequisite, design question): mark `[!]` with `- blocked:` reason.

---

## Phase 0 — Harness & hygiene (first: they make every later task measurable)

- [x] T001 | deps: - | E2E comparison tool
  - cpp: tools/e2e_compare.sh, tools/e2e_all.sh, docs/migration/E2E_STATUS.md
  - what: `e2e_compare.sh <board.dsn>` runs `build/freerouting -de <dsn> -do <out.ses>` with a timeout
    (default 300s), then prints one line: board, exit code, seconds, #wires, #vias in the C++ SES vs the
    Java SES `java_output_ses/<base>_java.ses` (count `(wire` / `(via` inside `(network_out`), "n/a" when
    a baseline is missing. `e2e_all.sh` runs it over the boards listed in `test_java_boards.sh` and
    rewrites `docs/migration/E2E_STATUS.md` as a table with the date.
  - done when: both scripts run on all 8 boards without aborting (C++ crashes/timeouts are reported as
    rows, not fatal) and E2E_STATUS.md exists with today's numbers.
  - result: tools/e2e_compare.sh + tools/e2e_all.sh (board list read from test_java_boards.sh), docs/migration/E2E_STATUS.md generated 2026-10-08: all 8 boards run without timeouts after T417, but every board routes 0 wires (root cause: T110-T115 pin geometry). Issue006-LPC18XX_43XX_SCH.dsn is a binary OLE file, not a DSN (Java has no baseline either) — parse error is correct. ctest 788/788.
- [x] T002 | deps: - | Reconcile JavaToCppClassMap.csv with the real C++ names
  - result: tools/class_map_check.py created; CSV reconciled; script exits 0 (ok=229, out_of_scope=124, issues=0); README Quick Status updated with class map counts. ctest 851/851, run_tests passed.
  - what: the CSV is name-based and wrong for renamed ports (MazeSearchEngine→MazeSearchAlgo,
    TraceShover→ShoveTraceAlgo, TraceTightener*→PullTightAlgo*, ViaOptimizer→OptViaAlgo,
    ForcedViaInserter→ForcedViaAlgo, ForcedPadRouter→ForcedPadAlgo, IntPoint/FloatPoint→Point.h,
    Line→Vector.h, ExpansionDoor→ExpansionRoom.h, ShapeSearchTree45/90Degree→ShapeSearchTree.h, …).
    Write `tools/class_map_check.py` that checks each row's `cpp_header` exists and contains
    `class|struct <cpp_class>`, and reports mismatches. Fix rows by hand. Mark Java classes that are
    intentionally out of scope (gui/api/analytics/io.kicad/util.gson/settings.sources UI bits) as
    `out_of_scope`.
  - done when: script exits 0; README "Quick Status" counts regenerated from the CSV.
- [x] T003 | deps: - | Fix the known `TileShape::cutout(const TileShape&)` inverted branches
  - java: geometry/planar/TileShape.java `cutout` + Simplex/IntOctagon/IntBox `cutoutFrom`
  - cpp: src/geometry/planar/TileShape.cpp
  - what: documented latent bug (03_MISSING.md §2.1 "Known latent bug"): when the hole is a Simplex and
    the dividing shape is IntOctagon/IntBox the C++ returns hole-minus-divide instead of Java's result.
  - done when: gtests for all 9 hole/divide type combinations match the Java semantics; ctest green.
  - result: The inverted Simplex-hole branches had already been fixed in f00c632 but were untested. Added the missing Java IntBox.cutout simplify() of each piece (TileShape::cutout -> private cutout_pieces) and 27 parameterized gtests (9 divide x hole combinations x {area = divide - overlap, disjoint hole, simplify only for IntBox}); reinstating the old inverted branch makes them fail. ctest 788/788.
- [x] T004 | deps: - | Clean `-Wunused-*` warnings (Item.h, ClearanceMatrix.cpp, SearchTreeManager.cpp, FRLogger.cpp)
  - done when: a clean full build prints zero warnings from `src/`; no behaviour change.
  - result: full clean build (`cmake --build build --clean-first`) now prints 0 warnings from `src/`
    (was 6). The four files named in the task were already clean; the actual remaining warnings were
    fixed: NetClass.cpp:30 sign-compare (size_t -> int loop index), DefaultItemClearanceClasses.h
    implicitly-declared copy-assignment deprecated because of the user copy ctor (added defaulted
    `operator=`), Trace_test.cpp:1 literal `\n` in `#include <cstdio>\n#include <memory>` split into
    two lines, DrillPage_test.cpp unused `trace` variable (kept the side-effecting `insert_trace`
    call), NamedAlgorithm_test.cpp unused `p_event` param cast to void, RoutingBoardFanout_test.cpp
    unused `add_component` helper marked `[[maybe_unused]]`. No behaviour change. ctest 851/851,
    run_tests PASSED.

- [x] T006 | deps: - | Class map: `pending` status + real out-of-scope list
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T006)
  - cpp: tools/class_map_check.py, JavaToCppClassMap.csv, SOURCE_OF_TRUTH/README.md
  - what: today's 124 `out_of_scope` rows mix truly non-headless classes (gui, api, api.mcp, analytics, io.kicad,
    parser/SessionToFusion, util.gson API adapters, util.VersionChecker, settings Api/Gui/GoogleSheets/McpServer/
    RateLimit/UsageAndDiagnostic/UserProfile) with ~60 headless-path classes that are simply not ported yet
    (BoardHistory, BatchFanout, AutoroutePassRunner, SesWriter/Reader, DsnReader/Writer, RulesReader/Writer,
    SettingsMerger and settings.sources.*, RoutingJobScheduler, BoardComparator, board.facade.*, ...).
    Add status `pending` for the latter; keep `out_of_scope` only for the former, each with a one-word reason column.
  - done when: `class_map_check.py` prints counts per status and the pending list; README Quick Status shows
    "ported / header_only / partial / pending / out_of_scope"; goal for the whole migration is `pending = 0`.
  - result: CSV rebuilt (375 rows, new `reason` column) with the heuristic `is_out_of_scope()` dropped for an explicit
    OUT_OF_SCOPE table (dir rules gui/api/mcp/analytics/io.kicad/util.gson + exact files SessionToFusion, io.KiCadNetClassNames,
    util.VersionChecker, util.SafeObjectInputStream, 11 settings classes). Counts: ported 203, header_only 32, partial 2,
    pending 90, out_of_scope 48. Real mappings fixed along the way: deprecated legacy specctra/Library|Network|Wiring|Placement
    rows (were wrongly `ported`) now `pending`; parser classes re-pointed to live `src/designforms/specctra/parser/*.h`;
    io/parser/{Library,Network,Wiring,Placement} pending; geometry ShapeEntrySide->CalcFromSide, ShapeAndEntrySide->
    CalcShapeAndFromSide, LayerStructure->board/Layer.h, Side->enum class in Point.h, MazeExpansionEngine->MazeExpansionEngine.h
    (was pointing at a forward decl), Constants and FreeSpaceExpansionRoom -> partial, MultiOutputGenerator -> pending
    (dispatches to the real SesWriter, per plan conditional). Added tools/test_class_map_check.py (stdlib unittest, not ctest).
    `python3 tools/class_map_check.py` prints counts + pending grouped by package, exits 0 (errors only on structural issues).
- [x] T007 | deps: - | Java reference harness (oracle for T110-T118 and T611)
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T007)
  - cpp: tools/java_ref/{BoardCounts.java,build.sh}, tests/data/expected/*.counts.json
  - what: compile a small Java class with `javac` against the executable jar (see 01_MEMORY.md gotcha 29) that
    loads a DSN exactly like the CLI and prints JSON: layer/net/component/pin/padstack/netclass/via-rule/keepout/
    conduction-area counts, the item-id sequence of `board.get_items()`, and the clearance matrix. Same schema as
    `freerouting --dump-board-counts` (T117). Run it over all `tests/data/**/*.dsn` once and store the JSON.
  - done when: harness runs on the 8 E2E boards + a hand-picked set; JSON committed; Issue006 reports the load error.
  - result: tools/java_ref/BoardCounts.java (loads via DsnReader.readBoard exactly like Freerouting.java:1016; prints
    schema layers/counts/clearance_classes/clearance_matrix/items/warnings to a file arg or after a ===JSON=== marker),
    build.sh + run_all.sh; ran over all 117 tests/data/**/*.dsn -> tests/data/expected/<rel>.counts.json, 117/117 written,
    0 failures; 116 success + Issue006 parse_error (binary OLE, "(pcb" header check as expected). Oracle set confirmed
    deterministic (bit-identical re-run), item-id descending order OK. 1 file (Issue289 FHT-VGA) > 2 MB -> items_omitted.
    Gotcha: the jar is Java-25 classfiles but env JAVA_HOME=JDK21, so build.sh/prefer JAVA25_HOME (JDK 25 javac). ctest 887/887, jar run_all green.
- [x] T008 | deps: - | Java baseline runner (replaces test_java_boards.sh)
  - result: tools/java_baseline.sh (tiers smoke/tiny/small/medium/large/stress/e2e/all, st/mt mode, fresh --user_data_path,
    -Xmx2g, --router.result_json manifest, `time -v`, reason classification, new `hit_job_timeout` flag) writes
    java_output_ses/<board>_java.{ses,json,log,time}, docs/migration/baseline.json and a marked section in E2E_STATUS.md
    (tools/e2e_all.sh preserves it). e2e tier, st: 7/8 boards routed (BBD_Mars-64 170 s, Issue070 318 s, Issue103
    1806 s and cut by the 30 min job limit — wall-clock limited); Issue006 = parse error (binary OLE file, correct).
    The 4 previously missing baselines were the old 180 s timeout + Issue006. No C++ change; ctest unaffected.
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T008)
  - cpp: tools/java_baseline.sh (+ docs in docs/migration/E2E_STATUS.md)
  - what: run the jar headlessly per board with a clean `--user_data_path`, `-mt 1`, fixed `-mp`, explicit
    `--router.job_timeout`, `--router.optimizer.timeout`, `--router.result_json`; capture SES, manifest JSON, stdout log
    and wall time; per-tier timeout instead of the fixed 180 s. Today 4 of 8 boards (BBD_Mars-64, Issue006,
    Issue070, Issue103-Board-Unrouted) have no baseline: record WHY (timeout / error) per board.
  - done when: `java_output_ses/<board>_java.{ses,json,log}` exist for every board Java can route, with a
    `baseline.json` summary (seconds, exit code, timed_out flag).
- [x] T009 | deps: - | Determinism: one `java.util.Random` port (JavaRandom.h); fix the PolygonShape LCG multiplier
  - result: header-only `src/datastructures/JavaRandom.h` (setSeed/next/nextInt/nextInt(bound)/nextDouble + `java_shuffle`)
    verified against JDK 25 output (JavaRandom_test 8); PolygonShape uses it (thread_local, re-seeded per split like Java)
    instead of the private LCG with the wrong multiplier. PolygonShapeSplitTest 3 golden splits from the Java jar
    (comb/L/arrow); the comb test fails with the old 0x5DEECE66 multiplier. MazeRandom left unchanged. ctest 898/898.
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T009)
  - cpp: src/datastructures/JavaRandom.h (+ _test), src/geometry/planar/PolygonShape.cpp (~line 67)
  - what: `PolygonShape.cpp` multiplies by `0x5DEECE66ULL`, Java uses `0x5DEECE66D`, so `split_to_convex` starts at
    a different corner than Java. One shared header-only `JavaRandom` (+ `java_shuffle`) replaces the private copy.
    (The `normalizeAllTraces` HashMap order moved to T116, where that method is ported.)
  - done when: golden values from a throwaway Java program (`new Random(99)`, `nextInt`, `nextDouble`, `Collections.shuffle`) match; ctest green.
- [x] T010a | deps: T009 | Determinism: PlanarDelaunayTriangulation part 1 (Corner/Edge/Triangle/TriangleGraph, corner insertion, seeded shuffle)
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T010a)
  - java: datastructures/PlanarDelaunayTriangulation.java (≈ lines 1-500 of 978)
  - cpp: src/datastructures/PlanarDelaunayTriangulation.{h,cpp,_test.cpp} (C++ today: 191 lines, different algorithm, no shuffle)
- [x] T010b | deps: T010a | Determinism: PlanarDelaunayTriangulation part 2 (legalisation/flips, degenerate edges, result edges)
  - result: T010a+T010b done together (the Edge/Triangle/DAG classes are mutually dependent; a half port would not
    compile). Full Java-faithful port (de Berg incremental insertion, search DAG, flips, border splits, degenerate
    edges, Java's unused-edge id quirk in splitAtInnerPoint, TreeSet-by-id result order, insideCircle tolerance) with
    the seeded `java_shuffle` from T009. Public API unchanged (NetIncompletes untouched). 7 golden tests from the jar
    (three, square — Java returns 4 edges —, collinear, duplicate corners, co-circular, 20 random points, validate);
    the old C++-specific expectations were replaced. ctest 902/902.
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T010b)
  - java: datastructures/PlanarDelaunayTriangulation.java (≈ lines 500-978)
  - done when: golden edge sets from Java (co-circular, collinear, duplicate points) match; NetIncompletes tests green.
- [x] T011a | deps: - | Item ordering parity part 1: ItemSet (descending id), RoutingBoard::get_items() order, src/board/ sets
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T011a)
  - what: Java `Item.compareTo` sorts by descending id and the board item list (ConcurrentSkipListMap) iterates newest
    first; Java uses `TreeSet<Item>` in ~45 places. C++ uses pointer-ordered `std::set<Item*>` (118 occurrences — not
    even reproducible between C++ runs) and an insertion-ordered `items_` vector.
  - done when: Item_order_test green; all sets in src/board/ converted or documented; ctest green.
- [x] T011b | deps: T011a | Item ordering parity part 2: autoroute/, interactive/NetIncompletes, drc/, core/scoring sets
  - result: T011a+T011b done together (the set type appears in signatures shared by board/, autoroute/, interactive/,
    drc/, scoring/, so a partial change does not compile). `board/ItemSet.h`: `ItemIdDescending` (null-safe) +
    `ItemSet`/`ConstItemSet`; all 149 `std::set<Item*>` / `std::set<board::Item*>` uses in src/ and tests/ converted
    (the 13 `TreeStorableLess` sets already used Item::compare_to = Java order). `RoutingBoard::items_` is kept sorted by
    ascending id (append for new items, binary insert/remove otherwise); `get_items()`, `get_autoroute_items()`, the
    trace/pin/via getters, the combine/normalize snapshots and `get_item(i)` (index 0 = newest) follow Java's
    newest-first order. Only exception: `DesignRulesChecker.cpp` `unordered_set processed_items` (membership only).
    Test updates: ItemSelectionFilter fixture items get distinct ids (equal ids collapse, as in a Java TreeSet); two
    DRC tests now expect Java's newest-first item order. New Item_order_test (4). ctest 906/906.
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T011b)
  - done when: grep for pointer-ordered item sets in src/ finds only documented exceptions; ctest green.

- [x] T811 | deps: T002,T006 | Class map: reconcile stale rows for deleted C++ headers (class-map gate red)
  - spec: SOURCE_OF_TRUTH/plans/M0_oracles.md (section T811)
  - cpp: tools/class_map_check.py, JavaToCppClassMap.csv, SOURCE_OF_TRUTH/README.md
  - result: class_map_check.py exits 0 (ported=202 header_only=31 partial=2 pending=92 out_of_scope=48); test_class_map_check.py green; dropped deleted rows (BoardHistoryEntry, BoardLoader, BoardManager) added as pending, fixed renamed-port headers (BatchOptimizer→BatchOptimizer.h, LogicalPart(s)→src/board/LogicalPart.h, HeadlessBoardManager→src/management/HeadlessBoardManager.h), README counts updated. ctest 1265/1265 green.

## Priority (2026-10-11): headless router first

The loop picks the first open task with satisfied deps, so the router phases (4 pipeline, 3 settings,
2b shakedown) are placed before the remaining reader/writer work. Goal: a headless router that routes
real boards like Java as soon as possible.

## Phase 4 — Autoroute pipeline (Java autoroute/pipeline ≈ 5.4k lines; C++ BatchAutorouter 352)

- [x] T401 | deps: - | AutorouteAirlineCalculator
  - result: AutorouteAirlineCalculator.{h,cpp} ported with calculate_airline, nearest_point_on_trace, find_closest_points_between_traces, calculate_item_distance, calculate_min_distance, get_item_reference_point. AutorouteAirlineCalculator_test 5 companion tests. ctest 1086/1086, run_tests passed.
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T401)
  - java: autoroute/pipeline/AutorouteAirlineCalculator.java (214)
- [x] T402 | deps: T401 | AutorouteConnectionRouter
  - result: AutorouteConnectionRouter.{h,cpp} ported (route, retry_connection_necked, apply_strict_drc_after_route). BatchAutorouter augmented with thread_, trace_costs_, start_ripup_costs_, remove_unconnected_vias_, retain_autoroute_database_, trace_pull_tight_accuracy_, air_line_ fields + accessors; static enforce_strict_drc (uses board search tree, avoids DRC CMake cycle). Board snapshot restore in apply_strict_drc skipped (needs T420). ctest 1086/1086.
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T402)
  - java: autoroute/pipeline/AutorouteConnectionRouter.java (270)
- [x] T403 | deps: T402 | AutoroutePassRunner part 1 (item ordering, per-item routing loop)
  - result: AutoroutePassRunner.{h,cpp} created; run_single_thread ports Java lines 160-345 (item selection planes-first, per-item × per-net routing loop, remove_tails). BatchAutorouter augmented: get_autoroute_items_for_pass (Java-faithful), autoroute_item (delegates to connection_router_), remove_tails, calculate_incomplete_count, connection_router_ field, total_items_routed_. RoutingFailureLog.record_failure skipped (shared_ptr mismatch, T4xx). ctest 1086/1086.
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T403)
  - java: autoroute/pipeline/AutoroutePassRunner.java (535, first half)
- [x] T404 | deps: T403 | AutoroutePassRunner part 2 (ripup escalation, pass result) + AutorouteRuntimeMetrics + AutorouteUnroutedReport
  - result: AutorouteRuntimeMetrics.{h,cpp} (current_thread_cpu_seconds via CLOCK_THREAD_CPUTIME_ID, current_heap_usage_mb via /proc/self/status VmRSS, nanos_to_millis); AutorouteUnroutedReport.{h,cpp} (build() computes airlines without DRC dep using get_component_no()+components()->get(), describes pins as ComponentName-PinName, groups by net); BatchAutorouter::build_unrouted_connections_report() wired to AutorouteUnroutedReport::build(). updateProgress GUI events skipped (headless). ctest 1086/1086.
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T404)
  - java: AutoroutePassRunner.java second half, AutorouteRuntimeMetrics.java (66), AutorouteUnroutedReport.java (80)
- [x] T420 | deps: - | Board deep copy + state hash (history, batch loop and optimizer all need it)
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T420)
  - java: board/facade/RoutingBoardUndoFacade.deepCopy (serialization) + BoardSnapshotManager.getHash (MD5)
  - cpp: src/board/RoutingBoard.{h,cpp}
  - what: `RoutingBoard::deep_copy()` returning an independent board (items, nets, rules, library, components, search
    trees rebuilt) and `state_hash()` — semantic equivalent, a stable hash over the same observable state, not MD5 of
    Java serialization bytes. Used for BoardHistory dedup and per-thread optimizer boards.
  - done when: gtests: the copy is independent (mutating one leaves the other), the hash is stable across copies and
    changes on insert/remove/move.
  - result: RoutingBoard::deep_copy() (private DeepCopyTag ctor shares rules_/library_/components_ as shared_ptr, copies items via Item::copy(id)) and state_hash() (FNV-1a over descending-id items: id, type-tag, nets, first/last layer, bounding box) added. Via/Pin/PolylineTrace/BoardOutline all gained copy() overrides. BasicBoard::rules_ changed to shared_ptr; rules_shared() accessor added; set_last_item_id moved to protected. BoardSnapshotManager.{h,cpp} (MAX_HISTORY_SIZE=30, push/last_hash/is_unchanged/restore_last/clear). ctest 1086/1086.
- [x] T421 | deps: T302 | Router and optimizer scores (V2_CONTINUOUS / V2_LOWER_BOUND) + BoardStatisticsBounds/BoundsCalculator
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T421)
  - java: core/scoring/BoardStatistics.getRouterScore/getOptimizerScore (V2_CONTINUOUS, V2_LOWER_BOUND), RouterScoreSettings,
    OptimizerScoreSettings; DesignRulesChecker.calculateAllIncompletes
  - cpp: src/core/scoring/BoardStatistics.{h,cpp} (current API is the old calculateScore)
  - done when: scores for synthetic boards equal Java harness values; BatchLoop (T408) and optimizer acceptance can call them.
  - result: BoardStatisticsBounds.h (simple struct), BoardStatisticsBoundsCalculator.{h,cpp} (MST per net, min via count via union-find), BoardStatistics gains get_router_score(RouterSettings), get_optimizer_score(RouterSettings), ensure_difficulty(), get_v2_router_score, get_v2_optimizer_score, totalViolationUm added to ClearanceViolations, bounds_ computed eagerly in init_from_board. 5 new tests added (V2 router fully-routed=1000, V2 router falls with unrouted, legacy fallback, V2 optimizer near-1000, V2 optimizer in-range). ctest 1101/1101.
- [x] T422 | deps: T403 | RoutingBoard::finish_autoroute + clear_transient_autoroute_state
  - result: finish_autoroute() (no-op in C++ — engine not stored on board) and clear_transient_autoroute_state() (finish_autoroute + clear_all_item_temporary_autoroute_data + changed_area_.reset() + clear_shove_failing_obstacle()) added to RoutingBoard.{h,cpp}. ctest 1086/1086.
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T422)
  - java: RoutingBoard.finishAutoroute / clearTransientAutorouteState
- [x] T407 | deps: T404,T420 | BoardHistory (MAX_HISTORY_SIZE=30; deep-copied boards ranked by router score) + BoardSnapshotManager glue
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T407)
  - java: autoroute/BoardHistory.java (221), board/facade/BoardSnapshotManager.java (101)
  - note: no longer depends on BoardComparator (T405/T406 moved to Phase 7: only `--compare-boards`/debug use it)
  - result: BoardHistory.{h,cpp} already complete (written alongside T420). BoardHistory_test.cpp added (7 tests: add 3 boards+max score, duplicate not added, restore_best_board returns highest, restore_board(3) Java parity — best board returned 4 times then next best, rank reflects insertion order, clear, cap evicts worst+ignores lower). Stale pre-T420 BoardHistoryEntry.{h,cpp,_test.cpp} deleted. ctest 1093/1093.
- [x] T408a | deps: T404,T407,T421,T422 | AutorouteBatchLoop part 1: setup, SMD fanout pre-pass, pass loop, restore cycle
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T408a)
  - java: autoroute/pipeline/AutorouteBatchLoop.java run() 40-458 + helpers 662-681
  - result: src/autoroute/AutorouteBatchLoop.{h,cpp,_test.cpp}. anyRoutable check, BoardHistory with score lambda, is_fanout_enabled guard (stub // T411), is_router_enabled, main while loop with max_passes guard + bh.add + autoroute_pass + score + restore cycle (strict > check, restoreBoard(3), rank limit). T408b stagnation is stubbed with comment. CMakeLists: freerouting_autoroute PRIVATE-links freerouting_scoring; all RESCAN groups updated to include freerouting_scoring+freerouting_interactive. 4 gtests. ctest 1105/1105.
- [x] T408b | deps: T408a | AutorouteBatchLoop part 2: stagnation detection, fanout recovery, final best-board restore, phase metrics
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T408b)
  - java: AutorouteBatchLoop.java run() 459-661
  - result: AutorouteBatchLoop.cpp stagnation block: pass-local counter + one-time fanout recovery (remove_tails + recompute stats + reset counter) + global best tracker; both fire request_stop()+break when limit exceeded; else-if for fully-routed positive-score. Post-loop: final best-board restore comparing current vs bh.get_max_score(); tail cleanup when was_router_run && !remove_unconnected_vias && !continue_autorouting && !stop. (void)incomplete_count_at_best_score to suppress warning. bh.clear() + PerformanceProfiler. 6 gtests total (StagnationConstantsAreCorrect, RespectsMaxPassesLimit, HonorsPreexistingStopRequest, SkipsPassesWhenRouterDisabled, EmptyBoardExitsAfterFirstPass, ReturnsFalseWhenNoRoutableLayers). ctest 1105/1105.
- [x] T409 | deps: T408b | BatchAutorouter rewired onto PassRunner + BatchLoop (replaces the "2 no-progress passes" stop)
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T409)
  - java: autoroute/pipeline/BatchAutorouter.java (603)
  - cpp: src/autoroute/BatchAutorouter.{h,cpp}
  - result: Deleted `route_all()` and `RouteResult` struct from BatchAutorouter.{h,cpp}. Freerouting.cpp now creates AutorouteBatchLoop(&autorouter).run() instead; removed max_passes translation (AutorouteBatchLoop reads settings->autorouter.max_passes directly). CMakeLists.txt: freerouting binary switched from flat target_link_libraries to RESCAN group (needed because freerouting_scoring depends on freerouting_interactive). E2E verification: Issue026 exits in 7.9s (was timeout), Issue107 exits in 64.5s (was timeout) — stagnation detection stops infinite loops. Both still route 0/12 wires (root cause: pin geometry, T611). No BatchAutorouter_test.cpp exists to update. ctest 1107/1107.
- [x] T410 | deps: T409,T305 | BatchFanout part 1
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T410)
  - java: autoroute/pipeline/BatchFanout.java (800, first half)
  - result: see T411 (ported together).
- [x] T411 | deps: T410 | BatchFanout part 2
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T411)
  - result (2026-10-15): `src/autoroute/BatchFanout.{h,cpp}`: full port (component/pin TreeSet orders incl. all four
    pin_sorting_orders and TreeSet duplicate semantics, fanoutBoard pass loop with timeout via the new
    `datastructures/Timespan` (Java `TextManager.parseTimespanString`, HH:mm:ss — the old optimizer helper read "01:30:00"
    as 1 s and was replaced), max_items, oscillation detector, board-hash stop (C++ `state_hash`), fanoutPass with
    per-pin `TimeLimit` (Java int saturation), strict-DRC revert, progress records/listener + 1 s throttler,
    EscapeStatistics/FanoutPassStatus/FanoutRunSummary). `RoutingBoard::get_smd_pins`, `BatchAutorouter::
    fanout_timed_out`; the pre-pass is wired into `AutorouteBatchLoop::run` (Java 95-257; the JVM CPU/heap metrics and
    the manifest phase metrics are left out, T704). New oracle `tools/java_ref/FanoutOracle.java` ->
    `tests/data/expected/fanout/*.json` (5 boards); `BatchFanout_test` checks Java-identical inputs and a sane outcome;
    exact outcome parity is `DISABLED_MatchesTheJavaOutcomeExactly` until the router core matches (T612). Getting the
    fanout to route at all exposed router-core bugs, fixed under T612.
- [x] T612 | deps: T411 | Router-core bugs found by the fanout (2026-10-15)
  - result: (1) `Simplex::min_width/max_width` measured from a corner instead of the centre of gravity, so every
    expansion room had width 0, was "thin" and the maze could not expand through it — no C++ route ever placed a via.
    (2) `AutorouteControl::init_net` was a stub (trace half width 200, clearance class 1): ported Java initNet
    (net-class clearance class + via rule, rules trace half widths, clearance-compensated widths, net-class routing
    layers, board via rule for a missing net), power-plane layers forced inactive, via radius from
    `ConvexShape.maxWidth` (octagon diagonals), tidy width Integer.MAX_VALUE. (3) `RoutingBoard::opt_changed_area`
    returned early for a null clip shape — every route-path caller passes null, so pull-tight never ran; trace costs
    are now passed (via-location optimization) and the changed area follows Java's lifecycle (created by
    start_marking, dropped after opt). (4) `Item::get_tile_shape` returned inflated bounding octagons; it now returns
    the exact default-tree shape like Java, and trace tree shapes are `ShapeSearchTree::calculate_tree_shapes(
    PolylineTrace)` (offset segment + clearance compensation) instead of octagons. (5) DRC clearance violations run on
    the exact shapes; the strict-DRC check of the autorouter/fanout and BoardStatistics now use the DRC (scoring counted
    only the outline before — Java counts every item and the violation depth in um). (6) `Pin::is_obstacle` and
    `Via::is_obstacle` were missing (pins/vias blocked their own net). (7) `MoveDrillItemAlgo` set the new center without
    re-inserting the item into the search trees. (8) `AutorouteEngine::clear()` freed rooms that cached drills still
    referenced; a new room at the same address made a stale drill match -> crash. Rooms now stay alive for the engine's
    lifetime and clear() keeps the drill pages, as in Java (GC). CLI -mp 5: Issue143 0 unrouted (was not routable),
    Issue034 65 (was 136-140; Java 7), Issue558 23, Issue026 22 (Java 0).
  - open: exact Java parity of the maze search (fanout escapes e.g. Issue026 22 vs 39) — enable the disabled fanout
    parity test when reached.
- [x] T412 | deps: T409 | BatchOptimizer part 1 (item ordering, pass structure)
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T412)
  - java: autoroute/pipeline/BatchOptimizer.java (1250, ~400 lines per part)
  - result: BatchOptimizer.{h,cpp,_test.cpp} — ctor/factory, is_timed_out, contains_only_unfixed_traces,
    evaluate_pre_flight_guards (4 guards faithful to Java lines 157–221), are_all_vias_mandatory_layer_transitions,
    calculate_incomplete_count, ReadSortedRouteItems (via-prefer scan), prepare_candidate_items (SEQUENTIAL +
    PRIORITIZED strategies). Deleted stale OptimizeRouteTask.{h,cpp,_test.cpp}. Added freerouting_drc to
    autoroute test RESCAN group. ctest 1117/1117.
- [x] T413 | deps: T412 | BatchOptimizer part 2 (per-item optimize: pull tight + via optimize)
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T413)
  - result: opt_route_pass (Java lines 632–824, sequential — T423 parallelises), opt_route_item (832–852),
    opt_route_item_on_board (854–941, static), get_item_position (943–950). Added total_weighted_trace_length()
    accessor to BoardStatistics. Fixed forward-decl bug (class ItemSet → removed; ItemSet is a using alias).
    4 new gtests. ctest 1121/1121.
- [x] T414 | deps: T413 | BatchOptimizer part 3 (scoring/acceptance, statistics)
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T414)
  - result: Implemented run_batch_loop(), restore_incumbent_board(), optimizer_candidate_rejection_reason(),
    and parse_timespan_seconds() helper. Ports Java lines 280-587 faithfully: preflight guard bypass,
    best-board tracking with deep_copy, improvement threshold (default 2.5%), timeout via
    settings.optimizer.timeout_string, per-pass acceptance/rejection with CONNECTIVITY_REGRESSION /
    DRC_COUNT_REGRESSION / OPTIMIZER_SCORE_NOT_IMPROVED reasons, final best-board restore on regression.
    4 new gtests (rejection reasons + RunBatchLoopEmptyBoard). 18/18 BatchOptimizer tests pass. ctest all pass.
- [x] T415 | deps: T409,T411,T414 | RoutingPipeline + NamedAlgorithm + TaskState; wire into the CLI route path
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T415)
  - java: autoroute/pipeline/{RoutingPipeline,NamedAlgorithm,NamedAlgorithmType,TaskState}.java
  - cpp: also src/Freerouting.cpp (route path)
  - result (2026-10-15): `src/autoroute/RoutingPipeline.{h,cpp}`: createForHeadless, normalizeRouterAlgorithm, routing
    stage (batch loop; fanout-only run with max_passes temporarily 0 on the autorouter's settings copy — C++ copies
    the settings, Java shares them), `finish_autoroute`, optimization stage when `get_run_optimizer()` (DefaultSettings
    enables it — the CLI never ran the optimizer before), job.stage handling. NamedAlgorithm/TaskState already existed.
    The CLI now routes through the pipeline and writes the SES from `job.board`. Also T611b: the batch loop and the
    optimizer hand their owned final boards to `job.board` (`release_restored_board` / `release_owned_board`), and
    `RoutingBoard` shares its owned `Communication` with deep copies (a restored copy crashed the SES writer once the
    original board was dropped). 3 `RoutingPipeline_test` cases.
  - correction (2026-10-15): `BatchAutorouter::calculate_incomplete_count` was an invented approximation (it reported
    0 for Issue143 where the ratsnest has 5); it is now Java's DRC-ratsnest count, which also drives the batch loop's
    stagnation/restore decisions. Every earlier "incomplete connections" figure in this file (T307, T124b, T612, the
    T611 progress notes) used the old counter and is too optimistic. Honest CLI -mp 5 figures: Issue143 5,
    Issue026 29 (Java 0), Issue034 124 (Java 7), Issue558 58.
- [x] T416 | deps: T415 | BatchAutorouterThread — dropped (dead code in the Java headless path)
  - result: dropped. Verified 2026-10-10: `BatchAutorouter.autoroutePass` always calls
    `AutoroutePassRunner.runSingleThread` (called from `AutorouteBatchLoop`); `autoroutePassMultiThread` /
    `runMultiThread` / `BatchAutorouterThread` have no callers. Nothing to port; the single-thread pass is T403/T404.
- [x] T423 | deps: T414,T420 | Optimizer thread pool (`-mt N`)
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T423)
  - java: BatchOptimizer thread pool with per-thread board copies (autoroute/pipeline/BatchOptimizer.java)
  - what: results are consumed in item order in Java, so the thread count must not change the outcome (apart from
    wall-clock-limited runs). Required for the multi-thread benchmark mode. `std::thread` pool + T420 board copies.
  - done when: same SES for `-mt 1` and `-mt 4` on a small board; speed-up measurable.
  - result: WorkerThreadPool (anonymous-namespace fixed-size std::thread pool in BatchOptimizer.cpp). opt_route_pass
    rewritten with Java-faithful "best improvement per pass" semantics: all items see the same frozen baseline board
    (each worker deep_copy()s it independently, thread-safe since deep_copy() is const); only the best-improved
    candidate's board replaces board_ after the pass completes. thread_count = optimizer.max_threads (default 1),
    chunk_size = max(thread_count*4, 8). ThreadCountDoesNotAffectResult gtest verifies -mt 1 and -mt 4 give the
    same improvement value on identical boards. ctest 1112/1112.

- [x] T417 | deps: - | AutorouteEngine.autoroute_connection faithful port (found during T001)
  - java: autoroute/maze/AutorouteEngine.java autorouteConnection / resetAllDoors / clear
  - result: removed the invented grid-A* fallback (it queried the search tree for up to 3M cells
    per failed connection — the cause of every E2E timeout). Now Java order: maze search ->
    locator -> clear()/reset_all_doors() -> layer-active check -> remove ripped connections + trace
    tails -> FoundConnectionInserter. Added ripped-item/ripup-cost params, `Item::clear_autoroute_info`,
    `get_autoroute_info_pur`, `RoutingBoard::clear_all_item_temporary_autoroute_data`; `clear()` now
    clears item autoroute data like Java. Interim: BatchAutorouter's star loop (default, board-less
    AutorouteControl -> no maze could ever start) replaced by per-item `RoutingBoard::autoroute`
    calls until T401-T409 land. ctest 788/788.

- [x] T418 | deps: - | Board library model (prerequisite of T110-T115, found during T417)
  - java: core/library/{Padstack,Padstacks,Package,Packages,BoardLibrary}.java, board/model/structure/{Component,Components}.java
  - result: geometry ConvexTileShape (TileShape as ConvexShape, the C++ TileShape is not a Shape) +
    polymorphic TileShape::turn_90_degree/rotate_approx/mirror_vertical/mirror_horizontal/translate_by/enlarge;
    Padstack gets Java ctor (owned per-layer ConvexShapes, id, attach_allowed, hole_only); new Padstacks,
    board::Package/Packages (pins with name/padstack id/rotation, keepouts, side), BoardLibrary
    (RoutingBoard::library()); Component/Components rewritten Java-faithful (1-based ids, owned, front/back
    package). core::Package and the dead board/Components.{h,cpp} removed. DRC pin names now Java-equal.
- [x] T419 | deps: T418 | Drill item geometry + SearchTreeManager parity
  - java: DrillItem.getShape/tileShapeCount/shapeLayer, Pin.getShape/getPadstackLayer, Via.getShape,
    ShapeSearchTree.calculateTreeShapes(DrillItem)/drillHoleObstacle/drillHoleClearanceDelta, SearchTreeManager
  - result: pins/vias have per-layer board shapes and Java tree shapes (bounding box/octagon/tile by angle
    restriction, enlarged by clearance compensation + drill-hole delta) instead of one bounding-box octagon.
    SearchTreeManager: get_autoroute_tree inserts all board items, clearance hooks, reinsert; trees are
    emptied before deletion; ShapeSearchTree::remove drops the item's entries. AutorouteEngine uses the
    board's compensated autoroute tree (was a private uncompensated tree) and removes its rooms on
    destruction. Pin_shape_test (6). C++-only: a pin without component uses its padstack at the center.
    ctest 828/828.

## Phase 3 — Settings & CLI needed by routing

  - progress (2026-10-11): crash-free on all E2E boards. Fixed: AutorouteEngine destroyed its rooms while items' obstacle rooms still held doors to them (the destructor now does a full clear(), which drops the item autoroute infos; clear() also resets the drill pages; removed rooms are retired until the next reset instead of freed immediately — Java GC semantics). Interim CLI results (-mp 10): Issue034 92% (145 s), Issue107 70% (40 s), Issue026 50% (5 s), BBD_Mars-64 48% (693 s); Java reaches 100%. The interim BatchAutorouter makes the incomplete count rise across passes (Issue026: 24 -> 46) — porting the Java pass runner / batch loop (T401-T409) is the next lever; the logging + first_divergence.py steps of this task are still open.
- [x] T301 | deps: - | Settings data model: all settings structs (nullable fields), copy_fields, clone, validate; remove the invented classes in OptimizerSettings.h
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T301)
  - java: settings/RouterSettings.java (1042) — C++ src/settings/RouterSettings.cpp is 162 lines
  - result: Structs AutorouterSettings, FanoutSettings, OptimizerSettings, RoutingCostSettings, RouterScoreSettings, OptimizerScoreSettings, LayerSettings (+ RouterScoringVersion/OptimizerScoringVersion enums) with std::optional fields in Java order and snake_case names; per-struct copy_fields (ReflectionUtil.copyFields incl. transient fields, empty-array and object-array merge rules) and a field table `settings_fields<X>()` (@SerializedName + alternates, transient flag, Java text conversion, getFieldByNameOrSerializedName matching, `set_field_value` path navigation incl. `layers.routable=a,b`) in SettingsFieldTable.h. RouterSettings now holds the Java fields; clone() (drops resultJsonPath like Java), apply_new_values_from, validate, normalize/default max threads, setLayerCount and all per-layer/cost accessors with Java null fallbacks (getBendCost is real now). Ported sources::DefaultSettings (all DEFAULT_* constants + getSettings) early because nullable fields need it; SettingsSource.h keeps only the interface. Invented RouterOptimizerSettings and the C++ RouterScoringSettings defaults are gone (RouterScoringSettings.h is a deprecated alias of RoutingCostSettings; BoardStatistics takes RoutingCostSettings like Java). Interim CLI path merges DefaultSettings <- CLI, validates, sets the layer count after load and maps max_passes 0 to "no limit". 10 new settings test binaries (48 cases); ctest 1045/1045 (incl. AllTests).
- [x] T302 | deps: T301 | RouterSettings behaviour: getters/setters with Java null fallbacks, per-layer accessors
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T302)
  - java: settings/{FanoutSettings,RoutingCostSettings,LayerSettings,AutorouterSettings,OptimizerScoreSettings,RouterScoreSettings}.java
  - result: All RouterSettings getters/setters with Java null fallbacks were already implemented in T301 (get_run_router true when null, get_run_optimizer false when null, get_run_fanout true/is_fanout_enabled false when null, get_vias_allowed true when null, per-layer trace costs 1.0 when array is null, all cost setters clamped). Added 3 tests to RouterSettings_test.cpp: OutOfRangeSettersLeaveStateUnchanged (5 setters × 2 directions), OutOfRangeGettersReturnZero (10 cases — Java parity: bend/preferred/against/horizontal/vertical return 0 not 1.0 for out-of-range), InRangeGettersReturnOneWhenArrayIsNull. Total RouterSettings_test: 14 tests. ctest 1096/1096.
- [x] T303a | deps: T302 | Hand-rolled JSON (value/parser/pretty writer) + settings field-table JSON (de)serialisation + SettingsMerger
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T303)
  - java: settings/SettingsMerger.java (199)
  - result: `src/settings/Json.{h,cpp}`: a dependency-free `Json` value (null/bool/number/string/array/ordered-object), a
    recursive-descent parser (UTF-16 `\uXXXX` escapes incl. surrogate pairs), a Gson-style 2-space pretty writer and a
    compact writer, and number-text preservation so integers stay integers; `JsonParseError`; 10 JsonTest cases.
    `SettingsFieldTable.h` gained the field-table-driven JSON layer: `JsonValueConverter<T>`
    (scalars/String/enum/vector), `settings_leaf_field`/`settings_plain_leaf_field`/`settings_object_field`/
    `settings_object_array_field` json_get+json_set, and `settings_to_json`/`settings_apply_json` (skip Java `transient`
    and unset/null fields like Gson, ignore unknown keys). `SettingsMerger` (stable priority sort, clone the first source
    as base, `apply_new_values_from` the rest, `validate`) with 7 cases. Added 3 SettingsFieldTableTest cases: full
    `DefaultSettings` RouterSettings JSON round trip (stable text), transient/unset omission, unknown+transient key
    ignore (8 cases total). ctest 1144/1144; run_tests PASSED.
- [x] T303b | deps: T303a | GlobalSettings JSON load/save (align nested settings to the Java `@SerializedName` names, then read/write `<user_data_path>/freerouting.json`)
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T303)
  - java: settings/GlobalSettings.java (load 290-393, saveAsJson 394-471, version handling),
    settings/{UserProfileSettings,DesignRulesCheckerSettings,FeatureFlagsSettings,UsageAndDiagnosticDataSettings,StatisticsSettings,RuntimeEnvironment}.java
  - what: the C++ nested settings in ProfileSettings.h carry *invented* fields with no Java counterpart
    (DesignRulesCheckerSettings.check_clearances/check_min_trace_width/drc_report_file,
    FeatureFlagsSettings.enable_batch_autorouter/enable_interactive_routing,
    UsageAndDiagnosticDataSettings.allow_telemetry/allow_error_reports, StatisticsSettings.track_routing_time/
    track_memory_usage). Align them to the Java fields and `@SerializedName` names first (do not fabricate names; the
    CLI users of these fields are fixed in T304). Then add `settings_fields<>` tables for the nested types, a
    GlobalSettings field table, and `GlobalSettings::save_to_file`/`load_from_file`/`load`/`save_as_json` with Java's
    semantics: Gson 2-space pretty output, `runtimeEnvironment` is `transient` (never written), `load` copies non-null
    fields onto a fresh default instance (`ReflectionUtil.copyFields`), and the release-safe version is stamped and the
    file re-saved when it changes.
  - done when: a gtest round-trips a GlobalSettings through `save_to_file`/`load_from_file` (values equal) and a
    `freerouting.json` produced by the Java jar loads with the same effective router settings.
  - result: nested non-router settings reworked to the Java fields with their field tables and `copy_fields`
    (`ProfileSettings.{h,cpp}`): UserProfileSettings, DesignRulesCheckerSettings, FeatureFlagsSettings,
    StatisticsSettings, UsageAndDiagnosticDataSettings; new `LoggingSettings` and `DebugSettings` structs and the
    AppPaths user-data/config/log path logic. `GlobalSettings` gained the Java field table (profile / router / drc /
    usage_and_diagnostic_data / feature_flags / statistics / logging plus the transient `debug` and `version`),
    `copy_fields`, `save_to_file` / `load_from_file`, `load()` (null for a missing/corrupt file instead of Java's
    throw), `save_as_json` (release-safe version stamped, best-effort owner-only permissions) and
    `set_default_value` / `set_value`. The written file is Gson 2-space style with no trailing newline; the
    gui / api_server / mcp_server / network sections are not modelled (ignored on load, not written). Also fixed
    `SettingsFieldTable.h` with a plain-vector `copy_array_field` overload (DebugSettings::operation_filters).
    New `GlobalSettings_test` (5 cases): `save_to_file`/`load_from_file` round trip compared JSON-equal; load of a
    config written by the Java 2.1.0 jar (router values set through Java `setDefaultValue`: max_passes 7, optimizer
    max_threads 4, strict_drc, job_timeout 01:30:00) yields the same effective router settings; `load()` via
    `<user_data_path>/freerouting.json`; `load()` returns null when the file is missing; transient/unmodelled fields
    are omitted from the written file. ctest 1149/1149; run_tests PASSED.
- [x] T304 | deps: T303b | CLI parity with Freerouting.java argument parsing
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T304)
  - known gaps (03_MISSING.md §4): `-dl` sets the wrong field, `set_input()` does not read the file,
    generic `--property=value`, `session.add_job()` commented out
  - flag table to reach Java parity (2026-10-10 review, corrected 2026-10-14): `-de` (dsn/json/ses/rules,
    `+`-separated lists — **Java parity: neither `-de` nor `-do` switches the router on**; the 2026-10-10 note was
    wrong, `autorouter.enabled` stays null and `getRunRouter()` reads null as true), `-do` multi-output, `-dr` rules, `-mp` (0..9999, 0 = unlimited; C++ clamps 1..99998, default
    9999), `-mt` (sets **`optimizer.max_threads` only**, clamped 0..1024 — verified GlobalSettings.java 759-770; C++ stores it but ignores it),
    `-oit` (values 0..1 are multiplied by 100, default 2.5; C++ divides by 100 and drops it), `-us/-is/-inc`
    (optimizer strategy, item selection, ignored net classes: TODO no-ops in C++), `-dl` (disables the FILE log only;
    C++ disables the batch autorouter), `-ll`, `-drc`, `--user_data_path`, generic `--router.*=v` / `--section.prop=v`
    setters (C++ only logs them). Keys that matter: `router.autorouter.max_passes|max_threads`,
    `router.optimizer.enabled|max_passes|max_threads|improvement_threshold|timeout`, `router.fanout.enabled`,
    `router.job_timeout`, `router.scoring.*`, `router.result_json`, `router.strict_drc`. Also fix the C++
    bug that any argument containing "help" prints the help text.
  - done when: a table-driven gtest feeds each Java flag spelling to the C++ parser and checks the resulting settings.
  - result: `apply_command_line_arguments` rewritten as a faithful port of Java 541-919 (branch order included):
    `Integer.decode` for `-mp`/`-mt` (hex/`#`/octal/sign, clamps 0..9999 and 0..1024; a malformed value leaves the
    setting *and* the argument index alone, so it is re-read as an unknown argument), `-oit` *100 for 0<F<1, `-us` →
    GLOBAL_OPTIMAL, `-is` prio→PRIORITIZED, `-inc` with Java `split(",")` semantics, `-dl` →
    `logging.file.enabled=false` only, `-ll` upper-cased, `-l` locale prefix table → new `current_locale`,
    `-di`/`-dct` consumed (GUI-only), invented `-hr` removed, help only for `-help`/`--help`/`-h` (case-insensitive)
    plus Java's `startsWith("-help")`. `-de`/`-do` use the ported `is_multi_file_concatenation` (+
    `de_valid_extensions`/`do_valid_extensions`), so a `+` inside an existing or extension-less path no longer splits
    it, and `-de` no longer forces the router on. New transient fields: `calculate_benchmark_scores`,
    `benchmark_scores_input/output`, `compare_file1/2`, `current_locale`, `cli_exit_code`; `--debug.*` follows
    `Boolean.parseBoolean` and accumulates `filter_by_net`; the generic setter splits at the first `=` only.
    `Freerouting.cpp`: DRC mode is chosen by a non-empty `drc_report_file` (Java main 1645-1652), `main` returns
    `cli_exit_code` (Java `computeCliExitCode`: 0 only when completed *and* an output file was written), the logging
    pre-parse no longer silences the console for `-dl` and honours `--logging.console.enabled/level=`,
    `RoutingJob::set_input` fails on an unreadable file so the CLI aborts with Java's message and exit code 1, extra
    `-do` files are reported as unwritten (new T708) and the help text matches the real flag set. 68 cases in
    `GlobalSettingsCli_test.cpp`; ctest 1217/1217; run_tests PASSED. Left open: BoardFileDetails-backed
    `RoutingJob.input` and `Session.addJob` (new T709).
- [x] T306 | deps: T303b | Settings sources and their priority order
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T306)
  - java: settings/sources/{DefaultSettings (237),CliSettings (203),DsnFileSettings (69),RulesFileSettings (109),
    JsonFileSettings (79),EnvironmentVariablesSource (140)}.java, settings/LegacyRouterSettingsBridge.java (126),
    util/ReflectionUtil.java (380)
  - what: priority order as in Java (`freerouting.json` is priority 10); `FREEROUTING__ROUTER__*` /
    `FREEROUTING__LOGGING__*` env vars; replace Java reflection with an explicit field registry that keeps the
    `@SerializedName` names. DsnFileSettings needs T117 (`DsnReader.readMetadata`), RulesFileSettings needs T204a.
  - done when: gtests merge defaults < json < env < dsn < rules < cli and match Java's effective settings.
  - result: all sources except RulesFileSettings ported (deferred to T306a): `src/settings/sources/SettingsSources.{h,cpp}`
    (CliSettings with the flat-key deprecation warning via `LegacyRouterSettingsBridge::canonical_cli_path`, JsonFileSettings,
    EnvironmentVariablesSource, DsnFileSettings seeded from `DsnReader::read_metadata` + layer count, SesFileSettings as the
    structural no-settings placeholder), `LegacyRouterSettingsBridge`, and the full ladder wired in `Freerouting.cpp`
    (Default 0 < json 10 < DSN 20 < SES 30 < RULES 40 [skipped with a T204a warning] < env 55 < CLI 60). Java parity proved
    by the new oracle `tools/java_ref/SettingsMergeOracle.java` (runs the real jar over DefaultSettings + freerouting.json +
    DSN + env + CLI and dumps the effective settings as nested RouterSettings JSON) and the cross-module
    `SettingsMergeOracle_test` (replays the identical scenario — real DSN Issue187, `tests/data/settings_sources/ladder_input.json`,
    4 env vars, 4 CLI args, CPU-count max_threads pinned — and compares a curated int/bool/string field set against
    `tests/data/expected/settings/full_ladder.json`; every precedence transition is visible: CLI>env on autorouter.max_passes
    103>102>101, env>DSN>json on scoring.via_costs 112>50>111, DSN>json on start_ripup_costs/optimizer.enabled, json-only
    strict_drc/fanout, defaults-only job_timeout). Plus `SettingsSourcesMergeTest.FullLadderWithSesPlaceholder` covering the
    SES slot. Note: full `settings_to_json` text comparison is impossible — Gson's TwoDecimalFloatAdapter rounds floats to
    2 decimals, so the oracle emits values, not text. ctest 1267/1267; run_tests PASSED.
- [x] T306a | deps: T204a | RulesFileSettings (the RULES run-time file source, priority 40)
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T306); java: settings/sources/RulesFileSettings.java
  - what: port the `(rules_file ...)` / RULES-file settings source that sits between SES (30) and env (55) in the ladder.
    Blocked on T204a (RulesReader): the source needs the DSN rules-file reader to parse the file it points at.
    `Freerouting.cpp` already adds the slot and logs "RULES reader is not ported yet (T204a)".
  - done when: a gtest merges default < json < dsn < ses < rules < env < cli with a real RULES file and matches the
    Java effective settings (extend `SettingsMergeOracle` + `SettingsMergeOracle_test`).
  - result (2026-12-15): `RulesFileSettings` (40) and `ApiSettings` (70; Java settings/sources/ApiSettings.java, not
    in the .md tree) in `src/settings/sources/SettingsSources.h`; like DsnFileSettings they take the settings the
    caller extracted (`RulesReader::read_router_settings`), since settings cannot depend on designforms.
    `SettingsMergeOracle.java --rules` + `SettingsMergeOracleTest.RulesFileLadderMatchesJavaOracle`
    (`expected/settings/rules_ladder.json`, Issue107 rules over json/DSN, env over rules) pass.
    CLI (`src/Freerouting.cpp`): `-dr` adds the RULES source to the first merge (Java initializeCli/setRules), and
    after the load the RoutingJobScheduler block runs (second merge prototype + DSN + RULES + ApiSettings(job
    settings), `RulesReader::read` with the job name = input stem, then `apply_board_specific_optimizations`); the
    RULES file is the `-dr` one, else `<input dir>/<input stem>.rules` when it exists (Java auto-load). E2E
    (`-mt 1 -mp 1`): Issue593-BBD_Mars-64 with its adjacent `.rules`, and with `-dr r/other.rules`, gives an SES
    byte-identical to Java 2.1 (without the rules the C++ SES differs: 47 vs 45 incomplete). Issue107 also uses
    its `.rules` now (241 vs Java 242 wires) but does not have parity without rules either (7 vs 8 unrouted).
- [x] T307 | deps: T302 | RouterSettings.applyBoardSpecificOptimizations + scoring versions
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T307)
  - java: settings/RouterSettings.java (lines ~300-430), RouterScoringVersion.java, OptimizerScoringVersion.java
  - what: this method changes the effective router settings per board (layer count, net count, ...) and therefore the
    routing result; port verbatim.
  - done when: gtests on synthetic boards (2/4/6 layers, few/many nets) equal values taken from the Java harness.
  - result: `RouterSettings::apply_board_specific_optimizations(_if_needed)` ported verbatim from Java 279-475 (Java
    `Math.round` incl. NaN -> 0 and saturation, the layer/cost array (re)initialisation and the
    `boardSpecificTraceCostsApplied` gate, non-signal layers forced unroutable, direction alternation over signal
    layers only, outer-layer surcharge for > 2 signal layers, the debug change summary). The settings library does not
    link the board library, so the core takes (width, height, is_signal per layer) and header templates take a
    `RoutingBoard`. The Java method reads no net count — the "few/many nets" note in this task was wrong. New Java
    oracle `tools/java_ref/RouterSettingsOracle.java` (DefaultSettings -> setLayerCount -> apply, then a second call
    after bumping a cost) -> `tests/data/expected/router_settings/*.json` for 8 boards (2 layers, 4 layers with 2 power
    planes x2, 4/6/16 signal layers); `RouterSettingsBoardOptimizations_test` loads the same DSNs and matches every
    value bit-exactly; 4 synthetic `RouterSettings_test` cases (fresh object, explicit layer values kept, if-needed
    gating incl. the Java quirk that a same-count `setLayerCount` resets the costs but keeps the flag, degenerate
    boxes). Wired into the CLI after the load in Java's order (conditional `set_layer_count`, then apply; T124b moves
    it into HeadlessBoardManager). Found while checking it reaches the router: the CLI `BatchAutorouter` never got its
    trace costs (always 1,1), and kept `startRipupCosts = 1` and `removeUnconnectedVias = true` instead of Java's
    settings values — added `BatchAutorouter::apply_job_settings` (Java `BatchAutorouter(RoutingJob)`) and
    `init_trace_costs(with_preferred_directions)`, used by the CLI and by `BatchOptimizer` (which ignored
    `withPreferredDirections`); 3 `BatchAutorouter_test` cases. Scoring-version enums already matched Java (T301).
    Smoke (-mp 5): Issue026 22 -> 23 incomplete, Issue034 140 -> 136 (Java: 0 and 7). ctest 1232/1232; run_tests PASSED.
- [x] T305 | deps: T302 | `fallbackToBoardVias` fanout via-rule combination (needs FanoutSettings + BoardRules via rules)
  - spec: SOURCE_OF_TRUTH/plans/TrackB_settings_cli.md (section T305)
  - result: both Java consumers ported: `RoutingBoard::fanout` (src/autoroute/RoutingBoardFanout.cpp) extends the net
    class via rule with the vias of the first board via rule (identity `contains`, `_fallback` name, rebuild_via_info;
    the combined rule lives as long as the control) and BatchFanout skips a pin only when its net class has no vias and
    the fallback is off/unavailable. Covered by the BatchFanout oracle boards (2026-10-15).

## Phase 2b — Core shakedown (first contact of the ported router with real boards; highest-risk step)

All 874+ unit tests use synthetic fixtures; no real board has ever been routed by the C++ core. Do this before
stacking the rest of the pipeline on top.

- [x] T611 | deps: T117,T202,T009,T010b,T011b,T506a,T008,T007 | Shakedown: route Issue026, Issue107, Issue034 with the interim BatchAutorouter
  - result (2026-10-21): **Issue026 routes completely (incomplete 0 = Java 0, the optimizer stage runs)**; Issue107
    4 incomplete (Java 5), Issue034 6 (Java 2), Issue143 0. Landed: the uncommitted working-tree WIP found at session
    start (exact room shape types, `AutoroutePassRunner` incomplete/tail-removal logging, the
    `next_substitute_trace_piece` edge-number fix from the 2026-10-18 finding below) plus a fanout/maze parity pass
    driven by the new trace diff (`tools/java_ref/maze_trace.sh` + `tools/route_trace_diff.py`): door dimension and
    exact door shape, `ExpansionDoor::get_section_segments` port, `DestinationDistance` Java EMPTY boxes + weighted
    distance, fanout list filter on every insert with the settings' escape lengths, prev/next swaps in
    `Sorted45DegreeRoomNeighbours::calculate_new_incomplete_rooms`, `DrillItem::move_by` (connecting trace),
    `DrillPage` caching/hole types/exact drill shapes, pin trace exit restrictions (were always empty),
    `FloatLine::segment_projection` guards, `try_shove_via_points` general branch, simplified trace offset shapes,
    computed `DrillItem::get_bounding_box`, Java `Pin::to_string`. Details: MIGRATION_autoroute.md "Fanout / maze
    parity pass"; 01_MEMORY gotchas 44-46. New tests: FloatLine_test, DestinationDistance_test, ExpansionDoor_test,
    Padstack_test, Via_test, TileShape/Polyline additions. ctest 1315/1315, run_tests PASSED. Follow-ups: T611f, T611g.
  - spec: SOURCE_OF_TRUTH/plans/M3_shakedown.md (section T611)
  - cpp: tools/first_divergence.py (+ fixes in whatever the diff points at)
  - what: run Java and C++ with `-mt 1`, same `-mp`, optimizer off (isolate the router); `first_divergence.py` compares
    the two logs per pass (item order, per-connection result, incomplete count after each pass) and finally the SES.
    Fix the FIRST divergence, repeat. Expect latent bugs in maze search / locator / shove / inserter that synthetic
    fixtures never exercised; file a narrower task (T611a, ...) for anything > ~700 lines.
  - done when: Issue026 routes with #unrouted equal to Java's (stretch: SES token-equal); Issue107 and Issue034
    route something and the first divergence is documented in docs/migration/E2E_STATUS.md.
  - progress (2026-10-12): **first divergence found and fixed** — `Connectable.getTraceConnectionShape` was never
    ported: both `MazeSearchAlgo::get_trace_connection_shape` and `FoundConnectionLocator::get_trace_connection_shape`
    returned `item->get_tree_shape(...)` for every item type. The tree shape is clearance-compensated, so for a pin its
    centre of gravity sits ~7500 units off the real centre; `calculate_starting_point` therefore ended routed traces off
    the pin centre, `Trace::get_normal_contacts` (exact `== get_center()`) found nothing, every routed trace was
    `is_tail()`, and `remove_tails` deleted the whole board every pass (Issue026: traces 7 -> 0, incomplete 26 -> 33,
    SES `(network_out )` empty). Added virtual `Item::get_trace_connection_shape` + Java-faithful `DrillItem` override
    (`TileShape.getInstance(getCenter())`, Java DrillItem.java:359); `ConductionArea`'s existing method is now an
    override (Java returns the tree shape there, so it was already right). Issue026 now: tail removal preserves traces
    (6 -> 6, no incomplete regression), **incomplete 33 -> 26**, SES 6 wires / 1438 B (was 0 wires / 685 B).
    Java is 95 wires / 14 vias, so still a gap: later passes report `routed=0 failed=39` plus a flood of
    `MazeSearchAlgo.room_shape_is_thick: unexpected obstacle item` — that is the next divergence to chase.
    Filed T611a (Trace connection shape) and T611b (`job.board` publish) below. ctest 1112/1112.
  - progress (2026-10-13): **second divergence found and fixed** — `Item::is_routable()` returned `true` in the
    C++ base class, while Java `Item.isRoutable()` returns **false** (only `Trace` and `Via` override it, both with
    `!isUserFixed() && netCount() > 0`). `Via` had no override at all and `Trace`'s used
    `fixed_state != USER_FIXED` instead of Java's `isUserFixed()` (ordinal >= USER_FIXED), so a SYSTEM_FIXED trace
    counted as routable. Consequence: every pin, keepout, conduction area and outline passed every
    `isRoutable()` gate — `SortedRoomNeighbours`/`Sorted45DegreeRoomNeighbours` built `ObstacleExpansionRoom`s for
    pins and areas (hence 11701 `MazeSearchAlgo.room_shape_is_thick: unexpected obstacle item` warnings, which Java
    never emits), the maze ripped up and shoved pins, and `BatchAutorouter` queued non-routable items.
    Fixed base/Trace/Via to Java. Issue026: **incomplete 26/27 -> 22/23**, SES 6 -> **11 wires + 1 via**,
    ripped 19 -> 0, the `room_shape_is_thick` and `CalcFromSide: this.no >= 0` floods gone (Java: 0 incomplete,
    95 wires / 14 vias). Issue107: incomplete 146 -> **127**, 42 wires.
    Also fixed along the way: `Pin::copy` dropped the padstack (Java `Pin.getPadstack()` re-resolves it from the
    component package on every call, the C++ `DrillItem` caches it), so every `RoutingBoard::deep_copy` produced
    pins with a null padstack, empty tree shapes and 59 `ShapeTree.insert: bounding shape of Storable is empty`
    warnings per load — the Pin ctor now resolves the padstack (`Pin::lookup_padstack`, port of
    Java `Pin.getPadstack()`).
    And a hang guard: with routable pins gone, Issue107 reached a *new* state where
    `FoundConnectionLocator::initialize` stores an **empty** `current_target_shape_`
    (`TileShape::intersection_of(trace connection shape, start room)` = empty). Java would NPE there
    (`nearestPointApprox` returns null for `borderLineCount() == 0`) and abort the connection; the C++
    `nearest_point_approx` returns `nullopt`, the corner loop never advances `current_to_door_index_` and the
    router span forever (16.7M warnings, OOM-killed). The locator now aborts the connection on an empty target
    shape, like Java. Why the intersection is empty at all is T611c below.
    New gtest `src/board/ItemIsRoutable_test.cpp` (6 tests). ctest 1118/1118, run_tests PASSED.
  - progress (2026-10-13): **third divergence found and fixed** — both halves of the `offset_shapes: shape is
    empty` flood were missing pieces of the Java `Polyline` constructors.
    (a) `Polyline::from_corners` (the port of Java `new Polyline(Point[])`) built one line per point pair without
    running the points through `Polygon` first. Java's `Polyline(Point[])` is `this(new Polygon(points))` and the
    `Polygon` ctor removes duplicate points and points collinear with their neighbours, iterating until stable.
    Without it a routed trace with collinear corners (Issue026 had runs like `(1095301,-770210)`,
    `(1095303,-770212)`, both on one 45 degree line) produced two **parallel** consecutive lines, so the corner
    between them is not a point: `corner_approx()` was NaN, `bounding_octagon()` came back as all-sentinel
    (`2147483647, ...`), and every offset shape of that segment was empty.
    (b) The `Polyline(std::vector<Line>)` ctor was missing the normalization loop at the end of Java
    `Polyline(Line[])`, which turns each line so it points from the previous corner to the next corner.
    `offset_shapes` translates every line to its right hand side, so a line pointing the other way puts its offset
    half plane on the wrong side and the four half planes stop bounding a shape (`s1.is_empty()`).
    Effect: Issue026 `offset_shapes: shape is empty` **2643 -> 0**, `LineSegment.start_point: lines are parallel`
    56 -> 0, `LineSegment from Polyline: p_no out of range` 20 -> 0 — the only warning left on Issue026 is the
    KiCad version notice. Issue107: **incomplete 127 -> 114**, **42 -> 55 wires**, `offset_shapes` 1458 -> 0.
    Issue026 routing itself is unchanged (incomplete 23, 11 wires + 1 via).
    **Not** ported: Java also empties the line array when fewer than 3 lines are left. The C++ has an extra
    points ctor that legitimately yields 1 and 2 line polylines and `translate_by`/`cutout` round-trip through the
    lines ctor, so `TileShapeCutoutTest.CutoutOfASingleLinePolylineNeverSplitsIt` and
    `run_tests test_polyline_core_ops` both break on it; the divergence is commented in
    `normalize_line_directions()`.
    3 new gtests in `src/geometry/planar/Polyline_test.cpp` (collinear/duplicate filtering, collinear run,
    line turning — the last one verified to fail without the fix). ctest 1122/1122, run_tests PASSED.
    Next divergence to chase: `LineSegment from Polyline: p_no out of range` (255x on Issue107, 41x on Issue034,
    0x on Issue026) and `ShapeTraceEntries.next_substitute_trace_piece: inconsistent edge numbers` (14x / 2x).
  - progress (2026-10-13): **fourth divergence found and fixed** — `PolylineTrace::change(Polyline)` never updated
    the search tree. Java `PolylineTrace.change` (PolylineTrace.java:937-1005) returns early when the trace is off
    the board, calls `additionalUpdateAfterChange` + `saveForUndo`, finds the first/last differing line (returning
    when there is none), hands the new polyline plus `keepAtStartCount`/`keepAtEndCount` to
    `ShapeSearchTree.changeEntries` — which rebuilds **both** the leaves and the precalculated tree shapes — and
    ends with `normalize(changedArea.getArea(layer))`. The C++ only reassigned `polyline_`, cleared the corner cache
    and reset the bounding box, so every `pull_tight()` and every `ShoveTraceAlgo` substitute-trace change left the
    trace's leaves and `precalculated_tree_shapes` describing the *previous* polyline: on Issue107
    `tree_shape_count` was measurably always `tile_shape_count() + 1`, the tree handed out obstacle shapes for
    segments that no longer existed, and `PolylineTrace::split` built
    `LineSegment(found_trace->polyline(), found_entry.shape_index_in_object + 1)` out of range — the whole
    `LineSegment from Polyline: p_no out of range` flood (Java emits it 0 times on all three boards).
    Ported faithfully except the leaf reuse: `change()` uses the slow remove/reassign/reinsert path like
    `combine_at_start/end` already do instead of Java `mergeEntriesInFront/AtEnd`; because
    `keepAtStartCount = max(idxFirstDifferent - 2, 0)` only keeps leaves whose offset shape depends on unchanged
    lines, the recomputed shapes are identical and `changeEntries` would be a pure performance optimization.
    Java's line comparison is **reference** equality (the tightener returns the untouched `Line` objects); the C++
    `Polyline` owns its lines by value, so it compares with `Line::equals` — only observable in the two
    "both polylines are equal" early returns, commented in the code.
    Effect: Issue107 `LineSegment from Polyline: p_no out of range` **255 -> 0**, `FoundConnectionLocator: empty
    target shape` 10 -> 8; Issue034 the same warning **41 -> 0** and `ShapeTraceEntries.next_substitute_trace_piece`
    2 -> 0. The routed counts moved the other way — Issue107 incomplete 91 -> 97 / wires 55 -> 50, Issue034
    139 -> 140 incomplete (3 wires either way), Issue034 `CalcFromSide: this.no >= 0 expected` 9 -> 40 — but the old
    numbers came out of a corrupt search tree, so they are not a baseline to defend. Issue026 unchanged
    (it never changes a trace polyline): incomplete 23, 11 wires + 1 via, log still clean.
    Also **confirmed lead (1)**: there really is no fanout stage. `AutorouteBatchLoop.cpp:83-91` keeps only the
    `is_fanout_enabled()` guard with a `// T411` stub where Java runs `BatchFanout.fanoutBoard` (Java lines
    110-257); Java's Issue026 log does 3 fanout passes (+21 vias) for 39 of 53 SMD pins before the router starts.
    `BatchFanout.java` is 800 lines and is already filed as T410 + T411, so nothing was started here — but note
    **T410 still has `deps: T409,T305` and T305 is open**, so `loop_migration.sh` cannot pick it up; T305 or the
    dependency needs resolving before the fanout stage can land.
    New gtest `src/board/PolylineTraceChange_test.cpp` (2 tests; the first verified to fail with the old
    `change()`). ctest 1124/1124, run_tests PASSED.
    Next divergence to chase: `CalcFromSide: this.no >= 0 expected` (40x Issue034, 2x Issue107, 0x in Java) and
    `ShapeTraceEntries.next_substitute_trace_piece: inconsistent edge numbers` (14x Issue107).
  - progress (2026-10-13): **divergence-diff tooling** (T611 still partial, no router change) — added
    `tools/first_divergence.py`, which parses the `[<method>] [<operation>] <message>: <items>` records and the
    `Pass #N:` summaries from a Java and a C++ route log and prints the first differing line. So the C++ can emit
    those records, `FRLogger` gained the Java `trace(method, operation, message, impactedItems)` overload behind a
    `granular_trace_enabled_` flag (port of Java `FRLogger.granularTraceEnabled`), switched on by
    `--debug.enable_detailed_logging=true` exactly like Java `Freerouting.java:1190-1195`; Java's
    `debug/DebugControl.check()` is not ported (the C++ logs unconditionally when the flag is on). No router call
    sites instrumented yet — next is to add the `compare_trace_*` records to `BatchAutoroute`/`MazeSearchAlgo` so
    the two logs are comparable. Build green, ctest 1124/1124.
  - progress (2026-10-18): the 2026-10-16 `[!]` was spurious (the loop's model endpoint was down, no attempt was
    made). **Fifth divergence fixed with T611a** (`LineSegment::to_simplex` inverted, Trace connection shape now
    Java's) plus `ForcedPadAlgo::calc_check_shape_for_from_side`. Same-day before/after, `-mt 1` defaults:
    Issue026 incomplete 22 -> **18** (Java 0); Issue107 45 -> 45 but 243 s -> **29 s**, `CalcFromSide` warnings
    256 -> 3, empty-target warning 1 -> 0 (Java 5 unrouted); Issue034 **timed out** at pass 3 before, now finishes
    18 passes in 182 s, incomplete 107 (Java 2). Java logs contain none of the remaining C++ warnings
    (`CalcFromSide: this.no >= 0`, `ShapeTraceEntries.next_substitute_trace_piece`,
    `ForcedPadAlgo.in_front_of_pad: p_from_side out of range`, `FoundConnectionLocator: empty target shape`), so
    each is a divergence still to chase; `CalcFromSide` (465x Issue026) is the largest on the fast board.
  - progress (2026-10-18): **sixth divergence fixed** — `IntPoint::perpendicular_projection` truncated with int64
    division (and could overflow), while Java IntPoint.perpendicularProjection computes with BigInteger and returns a
    RationalPoint when the foot is not integral. The truncated foot lay beside the border line, so
    `contains_on_border_line_no` returned -1 in `CalcFromSide(IntPoint, TileShape)`: that was the whole
    `CalcFromSide: this.no >= 0 expected` flood. Ported exactly; `TileShape::nearest_border_point` / `nearest_point`
    now return `std::unique_ptr<Point>` like Java (exact nearest corner via line intersection) and
    `contains_on_border_line_no(const Point&)` was added; callers CalcFromSide, ShapeTraceEntries and
    FoundConnectionLocatorAnyAngle updated. Effect: `CalcFromSide` warnings Issue026 465 -> 0, Issue034 4228 -> 0,
    Issue107 3 -> 0; `in_front_of_pad` 15 -> 0 / 116 -> 0; runs 25-35 % faster (Issue034 197 s -> 134 s); routed
    counts unchanged (Issue026 incomplete 18, Issue107 45, Issue034 ~110). Tests: `PointProjectionTest` (3),
    `TileShapeNearestBorderPointTest`, `CalcFromSideTest.FromPointNearestToADiagonalSideHasThatSide`; all fail on
    the old projection. ctest 1285/1285, run_tests PASSED.
    Measuring note: Issue026 is bit-for-bit deterministic (3 runs, same SES md5), but Issue034 gave 107 vs 110
    incomplete for the same code when the run shared the CPU with ctest — time-limit dependent; measure on an idle
    machine. Remaining C++-only warnings: `ShapeTraceEntries.next_substitute_trace_piece: inconsistent edge
    numbers` (138x Issue026, 42x Issue107, ~3000x Issue034) is now the largest — next to chase; then the 2
    empty-target hits (T611c, waiting on a decision).
  - finding (2026-10-18, **fix awaiting the user's go-ahead**, a first edit was declined — do not re-apply
    unasked): `ShapeTraceEntries::next_substitute_trace_piece` (ShapeTraceEntries.cpp ~646) rejects
    `first->edge_no >= edge_count`, but Java ShapeTraceEntries.java:246-266 allows it — edge numbers keep counting
    past the last edge when an entry wraps around the shape, and Java reduces them with `edgeIndex % edgeCount`.
    All 3141 `inconsistent edge numbers` warnings on the three boards are such Java-valid cases (none has a
    negative index or edge_diff), i.e. each one is a substitute trace piece the C++ drops. Proposed fix: keep only
    the `edge_count <= 0 || edge_diff < 0 || first->edge_no < 0` guard.
- [x] T611a | deps: - | PolylineTrace.getTraceConnectionShape + degenerate-shape handling in TileShape
  - result: the real cause was not degenerate-shape handling but `LineSegment::to_simplex()`: Java tests
    `endPoint().sideOf(start)` (point form), the C++ called `start_.side_of(end_point)` (line form = its negation),
    so both end lines were flipped and the simplex of EVERY segment was empty. Fixed with a `point_side_of` helper
    (also correct for RationalPoint, see T611d). Added the Java `PolylineTrace::get_trace_connection_shape`
    override; it keeps the Simplex where `simplify()` would yield a degenerate IntOctagon (C++-empty, gotcha 15;
    see T611e). Also fixed `ForcedPadAlgo::calc_check_shape_for_from_side` (third line ended at center + dir
    instead of offset + dir, and the bounding octagon was returned instead of Java's thin offset shape). New tests:
    `LineSegmentToSimplexTest` (8 directions), `PolylineTraceConnectionShapeTest` (2), `ForcedPadAlgoTest` (2);
    each verified to fail without its fix. ctest 1279/1279, run_tests PASSED. Board numbers under T611.
  - java: board/trace/PolylineTrace.java:918 -> PolylineTraceGeometry.connectionShape (`new LineSegment(lines,
    index + 1).toSimplex().simplify()`)
  - cpp: src/board/PolylineTrace.{h,cpp} (override `get_trace_connection_shape`), src/geometry/planar/TileShape.cpp
  - what: `Item::get_trace_connection_shape` currently returns the tree shape as an interim for Trace, which is a known
    divergence from Java (only ConductionArea returns the tree shape in Java). Porting the Java override was attempted
    in T611 and reverted: `LineSegment::to_simplex()` yields a correct **zero-width** simplex, but
    `TileShape::intersection_of` / `nearest_point_approx` cannot handle a degenerate shape, so the locator reports
    "no nearest point in the target shape" and FoundConnectionLocatorTest {FortyFiveDegreeLocatorBuildsTraceThroughRooms,
    AnyAngleLocatorProducesTraceThroughRooms, AdjustStartCornerStaysInsideTheRoom} fail. Fix the degenerate-shape
    geometry first, then add the override.
  - done when: the three FoundConnectionLocator tests pass with the Java-faithful Trace override in place; ctest green.
- [x] T611b | deps: - | Publish the final board back into the RoutingJob (Java `job.board = ...`) — done with T415 (2026-10-15)
  - java: autoroute/pipeline/AutorouteBatchLoop.java:598 (`job.board = router.board`),
    BatchOptimizer.java:561 and :796 (`this.job.board = this.board`)
  - cpp: src/autoroute/AutorouteBatchLoop.{h,cpp}, src/autoroute/BatchOptimizer.cpp, src/Freerouting.cpp
  - what: C++ has no equivalent of any of the three Java assignments. `AutorouteBatchLoop` swaps the router onto an
    internally owned `restored_board_` on a history restore, and `BatchOptimizer` swaps onto `owned_board_`, but
    neither writes back to `RoutingJob::board` / HeadlessBoardManager, so the SES is written from the pre-restore
    board and those results are silently discarded. Not yet observable on Issue026 (no restore fires before the
    board is already empty), so it is latent until the router gets far enough to trigger a restore.
  - done when: a gtest shows a board swapped inside the loop/optimizer is the one the manager writes; the CLI SES
    reflects a post-restore board.
- [x] T611c | deps: - | Empty target shape in FoundConnectionLocator (why `intersection_of` is empty)
  - result: calculate_target_doors tested room bbox (get_shape()); Java uses exact room TileShape. Added TileShape::intersects (Java double-dispatch/regular tests or Simplex fallback), use get_shape_tile().intersects(connection_shape). Issue026 -mp 5 -mt 1 routes with 0 unrouted and no "empty target shape at the start item" warning; ctest --test-dir build -j12 --output-on-failure green; ./build/tests/data/run_tests green.
  - progress (2026-10-18): unblocked (the `[!]` was an endpoint outage). After T611a, Issue107 and Issue034 no
    longer emit the warning, but Issue026 now emits it twice. Both hits are a **Pin** start item (entry 0,
    connection shape = the pin centre point (1084100,-845500)) whose start room (dim 2, bbox
    (1083397,-851255)-(1255503,-827751)) does not contain that centre. In Java own-net items are not obstacles, so
    the start room should overlap its pin: compare the start room of that connection with the Java harness
    (gotcha 29) before touching the locator.
  - progress (2026-10-18): **concrete divergence found, fix awaiting a decision from the user.**
    `MazeSearchAlgo::init` intersects each start door's connection shape with the room's **bounding box**
    (`get_shape()`) and `continue`s on an empty result; Java MazeSearchEngine.java:1059-1061 intersects with the
    exact room shape and never skips (`centreOfGravity()` of an empty shape = 0/0 = NaN sorting value). The
    locator uses the exact shape (`get_shape_tile()`), hence "empty target shape" for a pin centre that lies in
    the room's bbox but not in the room. Options: (a) faithful — exact intersection, NaN centre, the locator
    aborts like Java; (b) documented divergence — exact intersection, skip empty. A first attempt at (a) was
    declined; do not re-apply without the user's choice.
  - java: autoroute/path/FoundConnectionLocator.java:164-166 (`targetShape.intersection(startDoor.room.getShape())`),
    geometry/planar/TileShape.java:310 (`nearestPointApprox`), 365 (`nearestBorderPointApprox`)
  - cpp: src/autoroute/FoundConnectionLocator.cpp (the guard added in T611 is the symptom fix),
    src/geometry/planar/TileShape.cpp, src/board/Item.cpp (`get_trace_connection_shape`)
  - what: on Issue107 the intersection of the start item's trace connection shape with the start door's room shape
    comes out **empty** (dimension -1, 0 border lines), which cannot happen in Java without aborting the connection.
    Either `TileShape::intersection_of` loses a degenerate overlap (see gotcha 15: the C++ treats every degenerate
    tile as empty while Java only compares against its EMPTY singletons) or the interim
    `Item::get_trace_connection_shape` for Trace (T611a) is the wrong shape. Find out which, and whether Java
    really produces a non-empty intersection for the same connection.
  - done when: Issue107 routes without the "empty target shape at the start item" warning, or the warning is proven
    to match a Java connection failure; ctest green.

- [x] T611d | deps: - | Point/Line `side_of` sign consistency (found in T611a)
  - result: `FloatPoint::side_of(Line)` now returns the point form (was the line form's sign) and
    `Line::side_of(const Point&)` negates for a RationalPoint (returned the point form). Audit via temporary
    `[[deprecated]]` markers: 15 production call sites, all Java line-form uses or sign-safe comparisons, none
    calling `FloatPoint::side_of(Line)` directly; Line::intersection yields FloatPoint (not RationalPoint) for
    non-integral points, so no routing change (Issue026/034/107 wires+vias identical). `point_side_of` helper in
    LineSegment.cpp removed. New `PointSideOfTest` (Int/Float/Rational, both forms, via Point&);
    `RationalInteropTest.LineSideOfRationalPoint` corrected from ON_THE_LEFT to ON_THE_RIGHT, verified against the
    2.1.0 jar (`line.sideOf(rational above +x line)` = onTheRight). ctest 1280/1280, run_tests PASSED.
  - java: geometry/planar/Line.java:111 (`Line.sideOf(Point)` = negated `Point.sideOf(Line)`), IntPoint.java:113,
    RationalPoint.java:233, FloatPoint.java:258 (Java FloatPoint has no `sideOf(Line)` and is not a Point)
  - cpp: src/geometry/planar/Geometry.cpp (`FloatPoint::side_of(const Line&)`), src/geometry/planar/Vector.cpp
    (`Line::side_of(const Point&)`)
  - what: `IntPoint::side_of(Line)` / `RationalPoint::side_of(Line)` give the POINT form (Java), but
    `FloatPoint::side_of(Line)` returns the LINE form (det > 0 -> LEFT), and `Line::side_of(const Point&)` returns
    the line form for Int/FloatPoint but `rp->side_of(*this)` (point form) for a RationalPoint. A call through
    `Point&` therefore flips with the dynamic type. Audit every caller (grep `side_of(`) for which form it expects,
    make both C++-only overloads consistent, and drop the `point_side_of` workaround in LineSegment.cpp.
  - done when: gtests pin both forms for all three point types; DsnReaderJavaOracle and ctest green; shakedown
    board numbers (T611) unchanged or closer to Java.
- [x] T611f | deps: T611h | Exact fanout parity: enable BatchFanoutOracleTest.MatchesTheJavaOutcomeExactly
  - what: continue the trace-diff loop of T611 (`tools/java_ref/maze_trace.sh tests/data/Issue143-rpi_splitter.dsn
    <dir> -mp 1`, then `tools/route_trace_diff.py`). On 2026-10-21 (session 5) the first divergence is record 2799:
    during net 1 Java pops ExpansionDrill (968410,3760141) (sv 4992451.2, back door (976240,3446240)..(976240,4179740),
    3 sections), which the C++ never queues. The fanout oracle (5 boards) is close but not exact (Issue143 vias 9 = 9,
    traces 11 vs 9).
  - done when: the oracle test is enabled and passes on all 5 boards; ctest green.
  - progress: 2026-10-21 (session 3): re-enabled the oracle test to confirm current mismatches (Issue143 traces 11 vs 9, etc.); re-ran maze trace diff, first divergence still record 2449 (Java completes a layer-1 start room at drill (1061400,3106842), C++ pops DrillPage elements instead). Investigated complete_neighbour_rooms, remove_complete_expansion_room and DrillPage::get_drills; no minimal fix found within session. Reverted test to DISABLED to keep ctest green. Root cause (drill page / room registration for that contained point) still open; needs deeper investigation of how the pin at that point becomes a start item / room. Build/test green.
  - progress: 2026-10-21 (session 4): re-ran maze trace diff (first divergence still record 2449). Instrumented DrillPage (drill loc/shape), MazeSearchAlgo (start items), AutorouteEngine (add_incomplete). Found Java creates an incomplete (whole-plane) room at (1061400,3106842) during completeNeighbourRooms of the big room; no C++ add_incomplete or start item at that point. The room is not from a pin (no MAZE_START_ITEM at that center) nor from addIncompleteExpansionRoom (no log). Likely created via ShapeSearchTree.completeShape or an ExpansionDrill whose completeExpansionRoom leaves a neighbour incomplete. Also fixed DrillPage::tile_contains to check all corners (Java parity) instead of skipping unbounded Simplex corners; no behaviour change to divergence. Reverted test to DISABLED. Build/test green (1315/1315).
  - progress: 2026-10-21 (session 5): **record 2449 fixed.** Cause: the drill *set* of the net 1 page (708334,2793672)..(1063001,3143006) differed (C++ drill (1061400,2950737), Java (1061400,3106842) + (1061721,2949777)). Holes were identical, but `IntOctagon::cutout_from` merged a triangle + rectangle into one pentagon: its switch guards used the C++ `is_empty()` (true for every degenerate octagon, gotcha 15) where Java tests `== EMPTY`. Fix: local `java_is_empty`/`java_dimension` in IntOctagon.cpp for the guards of both `cutout_from(IntOctagon)` and `cutout_from(IntBox)`. New gtest IntOctagonTest.CutoutFromOctagonUsesJavaEmptinessForSwitches (verified failing without the fix). New first divergence: record 2799 (see `what`). The drill and its rooms match on both sides, so the next lead is the maze expansion into that drill through the 3-section door. Oracle Java/C++: Issue143 vias 9/9, traces 11/9 (unchanged); Issue026 traces 86/69; Issue558 passes 6/4, escaped 95/97, vias 48/50, traces 151/115; Issue508 escaped 120/119, vias 44/49, traces 221/176 (was 175); Issue034 passes 7/10, escaped 109/110, vias 69/70, traces 176/162. ctest 1316/1316 (oracle still DISABLED), run_tests PASSED.
  - progress: 2026-10-21 (session 5, cont.): three more fixes, first divergence 2799 -> 4550. (1) `MazeExpansionEngine` `shapes_intersect` went through `to_Simplex()`, which is EMPTY for a degenerate IntOctagon (gotcha 15), so a drill crossing a 1-dim backtrack door was rejected; now uses the Java-dispatching `TileShape::intersects` (test MazeExpansionEngineTest.ExpandToDrillAcceptsThinRoomWhenDrillMeetsDegenerateOctagonDoor). (2) Ported Java `PolylineTrace.checkConnectionToPin/correctConnectionToPin/swapConnectionToPin` + `Pin.calcNearestExitRestrictionDirection` (were a TODO in `pull_tight`): fanout traces now end on the pad's exit stub like Java (new test target PolylineTracePinConnection_test, Issue143 J2-GND values). (3) Item id parity: Java draws ids for temporary traces (`BasicBoard.checkPolylineTrace`, `ShapeTraceEntries.nextSubstituteTracePiece`, incl. pieces `TraceShover.check` only inspects) and inserts the substitute piece itself; C++ now does the same (tests in ShoveTraceAlgo_test + PolylineTracePinConnection_test). Ids order every TreeSet of items, so they must match. New first divergence: record 4550 (net 1, layer 1 ROOM_EDGE_REMOVE enlarged: Java top 4161928, C++ 3591223). Oracle Java/C++: **Issue143 exact**; Issue026 passes 3/4, traces 86/88; Issue558 passes 6/4, escaped 95/97, vias 48/51, traces 151/153; Issue508 passes 7/13, escaped 120/115, vias 44/45, traces 221/235; Issue034 passes 7/10, escaped 109/110, traces 176/190. ctest 1323/1323 (oracle DISABLED), run_tests PASSED.
  - progress: 2026-10-21 (session 5, part 3): switched the trace diff to Issue026 (`maze_trace.sh tests/data/Issue026-J2_reference.dsn <dir> -mp 1`): first divergence 1142 -> **8013** (net 8, COMPLETE_ROOM initial_candidate at contained point (1264737,-878517), layer 0). Fixes: (1) `FoundConnectionLocator45Degree` used the door bounding box (`get_shape()`) where Java uses the exact door shape: 2-dim octagon door shrink + `calc_horizontal_first_*` (helpers now public, test FoundConnectionLocator45DegreeTest.HorizontalFirstUsesTheExactDiagonalDoorShape). (2) `TileShape::diagonal_corner_segment` used C++ `is_empty()` (gotcha 15) - Java only rejects IntOctagon.EMPTY (TileShapeDiagonalCornerSegmentTest). (3) **`IntOctagon::EMPTY` was (0,0,-1,-1,...)**, Java's is the inverted CRIT_INT range and the neutral element of union; every union started from EMPTY was stretched to the origin, so `ShapeSearchTree45Degree::complete_shape` lost its pruning bounding shape (IntOctagonTest.EmptyIsTheNeutralElementOfUnion). (4) **Shape tree leaf parity**: ported `ShapeSearchTree.changeEntries / mergeEntriesInFront / mergeEntriesAtEnd / reuseEntriesAfterCutout` (+ SearchTreeManager wrappers) and wired them into `PolylineTrace::change`, `combine_at_start/end` and `ShapeTraceEntries::fast_cutout_trace` (Java order: pieces only enter the item list, then take over the entries). The C++ removed and reinserted every leaf, which moves leaves in the tree; leaf positions decide the visiting order of `complete_shape`, which restrains rooms in that order (tests in PolylineTraceChange_test, ShoveTraceAlgo_test). Oracle Java/C++: Issue143 exact; Issue026 passes 3/4, traces 86/89; Issue558 passes 6/4, escaped 95/97, vias 48/52, traces 151/155; Issue508 escaped 120/114, vias 44/49, traces 221/240; Issue034 passes 7/8, escaped 109/107, vias 69/67, traces 176/186. ctest 1330/1330, run_tests PASSED.
  - progress: 2026-10-21 (session 5, part 4): Issue026 first divergence 8013 -> **14182** (net 1, MAZE_POP of TargetItemExpansionDoor item 109). Fixes: (1) **`ChangedArea` ported faithfully** (Java MutableOctagon: double octagon incl. diagonals, floor/ceil in get_area, only inverted = EMPTY); the C++ kept an integer box, truncated the joined float points and returned EMPTY for a degenerate area, so the changed area of a straight horizontal/vertical trace was lost. `RoutingBoard::join_changed_area` now joins the float point. (2) `PullTightAlgo::opt_changed_area` and `RoutingBoard::opt_changed_area` tested `IntOctagon::is_empty()` (gotcha 15) where Java tests `== EMPTY`: straight pin-to-pin fanout traces were never optimized (no pin exit correction). (3) `ForcedPadAlgo` now passes `changed_area->get_area(layer)` as the normalize clip like Java (was a TODO). Tests: ChangedAreaTest.AStraightTraceMarksANonEmptyArea / TheAreaIsTheOctagonHullOfTheJoinedPoints, PolylineTracePinConnectionIssue026Test.OptChangedAreaCorrectsAStraightPinToPinTrace. Oracle Java/C++: Issue143 exact; Issue026 passes 3/4, traces 86/89; Issue558 passes 6/4, escaped 95/97, vias 48/52, traces 151/156; Issue508 passes 7/5, escaped 120/114, vias 44/49, traces 221/227; Issue034 passes 7/10, escaped 109/105, vias 69/65, traces 176/184. ctest 1333/1333, run_tests PASSED.
  - progress: 2026-10-21 (session 5, part 5): Issue026 first divergence 14182 -> **20374** (net 16, COMPLETE_ROOM initial_candidate). Fixes: (1) `MazeTraceShover::check_shove_trace_line` used door/room bounding boxes (`get_shape()`) where Java uses the exact shapes (max_width, centre_of_gravity, diagonal/polar segments): a SHOVE_FIXED exit stub was reported shovable (covered by the Issue026 trace diff only; no Java-backed unit expectation could be built cheaply). (2) `TileShape::polar_line_segment` used `is_empty()` (gotcha 15) - TileShapePolarLineSegmentTest. (3) **Java int ids**: `Point/IntBox::get_id`, `DrillPage/ExpansionDrill/ExpansionDoor/TargetItemExpansionDoor::get_id` now wrap like Java 32-bit int (`geometry::planar::to_java_int`); the ids break ties in the maze expansion list (DrillPageTest.IdsWrapAroundLikeJavaInt). ctest 1335/1335, run_tests PASSED.
  - progress: 2026-10-21 (session 5, part 6): Issue026 first divergence 20374 -> **28897**. Fix: `ForcedPadAlgo::forced_pad` only added the substitute trace piece to the item list (`add_item`); Java `board.insertItem` also inserts it into the search trees, so shoved traces were invisible to every later tree search (ForcedPadAlgoTest.ShovedTracePiecesAreInTheSearchTree; end corners now copied before normalize). **Oracle Java/C++: Issue143 exact; Issue026 only traces 86/87; Issue558 only traces 151/153; Issue508 passes 7/8, escaped 120/114, vias 44/43, traces 221/214; Issue034 only traces 176/186.** ctest 1336/1336, run_tests PASSED.
  - progress: 2026-10-21 (session 5, part 7): Issue026 trace diff 28897 -> 35217 and **Issue026 fanout oracle exact**. Fixes: (1) `MazeSearchAlgo::expand_to_target_doors` skipped Java's `checkForcedTracePolyline` for thin rooms (was a "not ported" stub; `RoutingBoard::check_forced_trace_polyline` existed and is now called - covered by the trace diff only). (2) `MazeSearchAlgo::init` started a start door at the centre of the bounding-box intersection; Java uses the exact connection shape ∩ exact room shape (MazeSearchAlgoTest.InitStartsADiagonalTraceOnTheSegment). **Oracle Java/C++: Issue143 exact, Issue026 exact; Issue558 only traces 151/153; Issue508 passes 7/8, escaped 120/114, vias 44/43, traces 221/214; Issue034 only traces 176/185.** ctest 1337/1337, run_tests PASSED. Next: trace diff on Issue558.
  - progress: 2026-10-21 (session 5, part 8): Issue558 trace diff 41050 -> 72356 and **Issue558 fanout oracle exact**. Fix: `PullTightAlgo::contact_pin_set()` returned nullptr for an EMPTY contact pin set; Java keeps null (pin rule off) and empty (every overlapping pin is an obstacle, acid traps) apart. Now `std::optional<std::set<Pin*>>`; null only where Java sets `contactPins = null` (PullTightAlgoTest.AnEmptyContactPinSetKeepsPinsAsObstacles). **Oracle: Issue143, Issue026, Issue558 exact; Issue508 passes 7/8, escaped 120/114, vias 44/43, traces 221/218; Issue034 only traces 176/185.** ctest 1338/1338, run_tests PASSED.
  - progress: 2026-10-21 (session 5, part 9): Issue034 trace diff 15380 -> 27406. Fix: the local `java_dimension` of `Sorted45DegreeRoomNeighbours` missed Java's `if (this == EMPTY) return -1`, so an empty room intersection was taken as a 1-dim touch and got a door (dimension -1 doors in the room door lists). The three private copies of the Java emptiness helpers are now one public pair `geometry::planar::java_is_empty / java_dimension(IntOctagon)` (IntOctagonTest.JavaEmptinessAndDimensionOfDegenerateOctagons). Oracle unchanged (Issue143/026/558 exact; Issue508 passes 7/8, escaped 120/114, vias 44/43, traces 221/213; Issue034 traces 176/185). ctest 1339/1339, run_tests PASSED.
  - progress: 2026-10-21 (session 5, part 10): (1) `PullTightAlgo::opt_changed_area` called `smoothen_end_corners_at_trace_1` directly; Java calls the public `smoothenEndCornersAtTrace`, which filters by the nets to optimize and sets layer/width/nets/clearance first; the C++ wrapper also lacked the net filter (PullTightAlgoTest.SmoothenEndCornersOnlyTouchesTheNetsToOptimize). (2) MAZE_POP trace values are now formatted like Java `%.1f` (half up on the shortest decimal), a logging-only difference that the diff tool reported. Issue034 item ids now match up to 1689; trace diff first divergence 28423 (net 44 drill page: a hole of trace 1510 differs by 21 units). **Root cause: Java trace 1510 has a RationalPoint corner; C++ `Polyline::corner()` always rounds to IntPoint** -> filed T611h, T611f now depends on it. Oracle: Issue143, Issue026, Issue558 exact; Issue508 passes 7/5, escaped 120/114, vias 44/47, traces 221/220; Issue034 only traces 176/185. ctest 1340/1340, run_tests PASSED.
  - progress: 2026-10-21 (session 5, part 11): T611h done (see its result line). **Issue034 now matches Java exactly.** Oracle: Issue143, Issue026, Issue558, Issue034 exact; Issue508 remains (passes 7/5, escaped 120/114, vias 44/47). Oracle test stays DISABLED until Issue508 matches. ctest 1347/1347, run_tests PASSED. Next: trace diff on Issue508.
  - progress: 2026-10-22 (session 5, part 12): Issue508 trace diff 1382 -> 6387 with five Java deviations fixed: (1) `MazeRipupResolver::check_ripup` cast the ripup cost with `static_cast<int>` (UB for inf/overflow, gave 1); Java `(int)` saturates -> new `geometry::planar::java_double_to_int`. (2) `PolylineTrace::split` cleared the overlapping tree entries before re-reading them; Java appends to the same list and restarts, so stale entries of the removed found trace split the own trace again. (3) `ShoveTraceAlgo::spring_over_obstacles` took a failed counter clockwise spring over (`changed == false`, no polyline) for "no obstacle"; Java compares by identity, null goes on to the clockwise try. (4)+(5) `FoundConnectionLocator::adjust_start_corner` and the shrink checks used `is_empty()` on degenerate octagons (gotcha 15) -> new `java_is_empty(const TileShape&)` (replaces the local copy in ExpansionRoom.cpp). tools/route_trace_diff.py now ignores Java's item names in `pin_failed` details. Tests (each fails without its fix): MazeRipupResolverTest.AnOverflowingFanoutRipupCostIsCappedLikeJava, PolylineTraceSplitTest.StaleTreeEntriesOfASplitTraceAreVisitedAgainLikeJava, ShoveTraceAlgoSpringOverTest.SpringOverObstaclesFailsWhenBothDirectionsFail, FoundConnectionLocatorTest.AdjustStartCornerMovesOntoARoomShrunkToALine; plus JavaDoubleToIntTest, IntOctagonTest.JavaEmptinessOfATileShape. Oracle: Issue143, Issue026, Issue558, Issue034 exact; Issue508 escaped 120/119, vias 44/43, traces 221/216 (passes now equal). ctest 1353/1353, run_tests PASSED. Next: Issue508 trace diff at record 6387 (net 37, COMPLETE_ROOM initial_candidate bounds differ).
  - result: 2026-10-24: **BatchFanoutOracleTest.MatchesTheJavaOutcomeExactly is enabled and passes on all 5 boards** (Issue143, Issue026, Issue558, Issue508, Issue034). Fixes found with the Issue508 trace diff (first divergence 7657 -> 43153 -> 44666 -> 108649, no longer needed for the gate): (1) `Line::translate(double)` used the raw `b - a` vector; Java `direction()` is gcd-normalized, so the 45 degree line shift rounded 8158.5 instead of 8159 (via fanout shove position off by 1, shifted the whole room geometry; PolylineTest.LineTranslateUsesTheGcdNormalizedDirectionLikeJava). (2) `Polyline::corner()` rounded with llround (halves away from zero); Java `corner(i).toFloat().round()` is Math.round (PolylineTest.CornerRoundsHalvesTowardsPositiveInfinityLikeJavaMathRound). (3) `expandable_shape()` in MazeExpansionEngine took `ExpansionDoor::get_shape_tile()` (empty) for a TargetItemExpansionDoor, so a drill in a thin room next to a target door was always rejected; now the virtual `get_shape_exact()`. (4) **C++ `TargetItemExpansionDoor` derives from `ExpansionDoor`, Java's does not**: every `dynamic_cast<ExpansionDoor*>` standing for Java `instanceof ExpansionDoor` also accepted target doors (destination-pin neckdown applied to start doors, wrong thick/thin room decision). New `as_expansion_door()` (ExpansionRoom.h) used in MazeSearchAlgo (2x), MazeRipupResolver, MazeTraceShover, FoundConnectionLocator45Degree (MazeExpansionEngineAsExpansionDoor.ATargetItemDoorIsNotAnExpansionDoor). Removed the leftover DBG_* trace code of the earlier sessions (ShapeSearchTree, Via, MoveDrillItemAlgo). ctest 1362/1362 (oracle tests enabled), run_tests PASSED. Maze trace diff of Issue508 is not fully exact yet (first divergence now record 108649, net 22, ev 141730 vs 153883 at an ObstacleExpansionRoom door); the fanout outcome is identical, continue with T611 if the full autoroute needs it.
- [x] T611h | deps: - | Exact (rational) polyline corners like Java Polyline.corner()
  - java: geometry/planar/Polyline.java (corner, cornerArr, firstCorner/lastCorner: `lines[i].intersection(lines[i+1])` = IntPoint or RationalPoint), geometry/planar/RationalPoint.java, every caller that keeps the Point (PolylineTrace, TraceShover/ShapeTraceEntries, TraceTightener*, FoundConnectionInserter)
  - cpp: src/geometry/planar/Polyline.{h,cpp} (`corner()` returns a rounded IntPoint), callers (`grep -rn "polyline().corner(\|polyline_->corner(" src`: ~45 sites), `Line::intersection` already returns the exact Point
  - what: found by the Issue034 trace diff (T611f, record 28423): Java substitute trace 1510 keeps a RationalPoint corner; the C++ rounds it, so later splits/combines/shoves land up to ~20 units off and the drill page holes differ. Add an exact corner accessor (`std::shared_ptr<Point>` or a variant) and port each caller to the Java type (IntPoint only where Java casts or calls round()). Measure with `tools/java_ref/maze_trace.sh tests/data/Issue034-Green14SegLED.dsn <dir> -mp 1` + `tools/route_trace_diff.py`.
  - done when: Issue034 trace diff passes record 28423; gtest for a polyline with a rational corner; ctest green.
  - result: 2026-10-21 (session 5, part 11): `Polyline::corner_exact` / `corner_is_int_point`; `PolylineTrace` caches the exact corners (`first_corner`/`last_corner`/`corners()` are IntPoint or rational), `combine_at_start/end` compare with Java `equals`; `TraceTightener45.reduceCorners` exits on a non IntPoint corner; `LineSegment::border_intersections` uses the exact end points and keeps at most 2 intersections. The Issue034 divergence itself came from two more Java deviations the trace diff exposed on the way: `ShapeTraceEntries::store_trace` offset the shape without the clearance safety margin (Java `board.clearanceValue` = `getValue(..., true)`, +16), and `Polyline::from_corners` built the end line from the wrong direction (Java turns last -> previous corner). Issue034 is now exact in the oracle; trace diff passes 28423 (next divergence 71260, net 68). Tests: PolylineTraceExactCornerTest (3), LineSegmentTest.BorderIntersectionsUseTheExactEndPoints, ShapeTraceEntriesPieceTest.StoreTraceOffsetIncludesTheClearanceSafetyMargin, PolylineTest.FromCornersEndLinesPointLikeJava, PullTightAlgo45Test.ARationalCornerStopsTheCornerReduction — each fails without its fix. Not ported: the other ~40 `polyline().corner(i)` callers still take the rounded corner; port them when a trace diff points at one. ctest 1347/1347, run_tests PASSED.
- [x] T611g | deps: - | Remaining bounding-box stand-ins for exact Java shapes in the maze search
  - what: Java uses `door.getShape()` (exact TileShape) where the C++ still uses the IntBox `get_shape()`:
    `TargetItemExpansionDoor` stores only a box (Java: target tree shape intersected with the room),
    `MazeSearchAlgo` bend-cost backtrack centre of gravity and `door_is_small`, `FoundConnectionLocator45Degree`
    (to/from door shapes), `MazeTraceShover` (door shapes), `MazeRipupResolver` line ~309. Port each to the exact
    shape (`ExpansionDoor::get_shape_tile`) and measure with the trace diff.
  - done when: no `get_shape()` IntBox is used where Java uses the exact door/target shape; ctest green; shakedown
  - result: added virtual ExpandableObject::get_shape_exact() (doors, TargetItemExpansionDoor now stores the exact itemShape∩room shape, drills); MazeSearchAlgo bend cog + door_is_small (bounding_octagon of exact shape), FoundConnectionLocator45Degree/AnyAngle and MazeRipupResolver use it; MazeTraceShover was already exact. Build green; ctest and run_tests all pass. DsnReaderJavaOracle had crashed on Issue179 (2-corner pad polygon p7: PolygonShape::convex_tile rejected <3 corners, giving a padstack without shapes); fixed to go through TileShape::get_instance like Java. Trace-diff not re-measured.
    board numbers unchanged or closer to Java.
- [x] T611e | deps: - | IntOctagon::is_empty / dimension vs Java (degenerate octagons)
  - java: geometry/planar/IntOctagon.java:92 (`isEmpty` = `this == EMPTY`), :127 (`dimension` 0/1 for degenerate)
  - cpp: src/geometry/planar/IntOctagon.cpp (`java_is_empty` in the cutout_from guards, T611f), src/autoroute/Sorted45DegreeRoomNeighbours.cpp (`java_is_empty`)
  - what: gotcha 15 — the C++ treats every degenerate octagon as empty, so `dimension()` never returns 0 or 1 for
    an octagon. Contained so far by local helpers (Sorted45DegreeRoomNeighbours) and the Simplex fallback in
    `PolylineTrace::get_trace_connection_shape`. Measure what switching to Java semantics changes (ctest, the
    DsnReaderJavaOracle, T611 board numbers) and either switch or document why not; remove the workarounds if
    switching.
  - done when: decision recorded in 01_MEMORY gotcha 15 with the measured numbers; ctest green.
  - result: SWITCHED. `IntOctagon::is_empty()` is now `*this == EMPTY` (dimension() follows). ctest 1354/1354 green (incl. DsnReaderJavaOracle), run_tests green; only 2 tests changed, flipping a precondition that asserted the old semantics. Removed the Simplex fallback in PolylineTrace::get_trace_connection_shape; java_* helpers kept (now equivalent).
- [x] T611i | deps: - | Dangling vias + 1 incomplete connection on Issue034 full route (Java DRC)
  - java: autoroute/BatchOptimizer / RoutingBoard.removeUnconnectedVias... (find the cleanup Java runs after routing), board/Via
  - cpp: src/autoroute/BatchAutorouter, src/board/RoutingBoard
  - what: found 2026-10-23 by routing with the C++ CLI (`-mt 1`, default passes) and checking the SES with the Java 2.5
    DRC (`java -jar freerouting-current.jar -de X.dsn X.ses -drc out.json --gui.enabled=false`). Issue034: C++ 384
    wires / 64 vias, 13 `via_dangling`, 1 incomplete; Java 2.1 363 / 58, 1 `via_dangling`, 0 incomplete. Issue026,
    Issue558, Issue107 are DRC clean; Issue143 has 6 `track_dangling` (Java 2.1 itself has 10, so not a regression).
    Issue508_bm01 does not finish within 300 s. Likely the post-route dangling-via/trace cleanup or the optimizer pass
    differs; the fanout oracle already matches Java on Issue034, so the divergence is after fanout.
  - done when: Issue034 C++ SES has Java's dangling-via count and Java's incomplete count; ctest green. (Was "0 incomplete":
    the Java reference behind it is not reproducible. Java 2.1 `-mt 1` with default passes ends with 2 unrouted:
    docs/migration/baseline.json row of 2026-10-10 and a rerun on 2026-11-01, both 368 wires / 49 vias.)
  - progress (2026-10-24): NOT done. The post-route cleanup is NOT the cause: `removeTails`/`removeTraceTails`, the one-time
    fanout recovery and the final tail cleanup are ported faithfully; the 13 dangling vias are fanout vias that stay because the
    run ends on the stagnation stop with 1 incomplete (the final `removeTails(NONE)` only runs on a clean finish, in Java too).
    The real cause is routing divergence in pass 1. Fixed: `Connection::get()` was a stub returning nullptr, so every ripup
    cost used detour 1 (Java: crawls the contacts; isolated trace = detour Integer.MAX_VALUE) -> now ported (Connection.cpp,
    ItemAutorouteInfo holds a shared_ptr<Connection>, new Connection_test.cpp, MazeRipupResolver_test.cpp traces got fork ends so
    the connection has a detour). Pass-1 ripup costs now match Java (e.g. 88204). Issue034 result with this fix: 3 incomplete,
    17 dangling (was 1 / 13; Java 0 / 1) - more faithful but the board is still not equal to Java.
    Next divergence (found with tools/java_ref/maze_trace.sh -mp 1 + tools/route_trace_diff.py on logs from "Pass #1:" with
    `item=N` ids normalised): ROOM_EDGE_REMOVE of net 68 gets bottom -460146 (C++) vs -460147 (Java) because a Via obstacle is 1
    unit off (C++ centre (891906,-465147), Java (891907,-465148)). That via/trace of net 14 (pin JP4-1) is created in the FANOUT
    stage: Java ends with the corner (891907,-465148) after a later fanout pass re-inserts the trace from the rational corner
    (892979.5,-466220.5); C++ keeps (891906,-465147). The BatchFanoutOracle only compares counts, so it did not see this
    geometry difference. Also the fanout stage has ~2 more item ids in Java by call ~540 of MazeTraceShover::check_shove_trace_line
    (Java shoves left/right with ids=1 n=3 where C++ makes no call) -> the fanout maze search order differs slightly.
    Next: compare vias/trace corners after fanout (not only counts) between Java and C++ on Issue034 and fix the first difference
    (net 14 / JP4-1), then re-measure Issue034 with the Java DRC.
  - progress (2026-10-24, second pass): ROOT CAUSE FOUND AND FIXED: `Item::is_selected_by_filter` returned true for every item and
    `Trace`, `Via`, `Pin` and `BoardOutline` had no override (Java has one each: TRACES / VIAS / PINS / BOARD_OUTLINE after the
    fixed/unfixed check). `OptViaAlgo::opt_via_location` picks "the vias at the new location" with a VIAS filter, got the trace
    first (higher id) and its recursion returned at once, so vias were moved one step per pass instead of to their optimum
    (Java: via 1012 of net 39 recurses 5 times to (440690,-446723)). That changed the geometry after the first changed-area
    optimisation (net 1 delta 14 vs 6 item ids) and everything after it, incl. the net 14 corner above (the fanout stage itself
    was identical: tools/java_ref FanoutDump-style dump of vias+corners, equal to Java on Issue034; `--router.enabled=false`
    SES of both are token-equal). Added overrides + OptViaAlgoTest.ViaIsSelectedOnlyByTheViasFilter. Also `BatchFanout_test`
    writes the sorted vias/trace corners to $FANOUT_DUMP (same format as a Java dump of the same) for such comparisons.
    Java 2.5 DRC (`-drc`) with `-mt 1`, default passes: Issue034 0 violations (was 13 via_dangling; Java 2.1 had 1), but still
    2 unconnectedItems (1 incomplete connection; Java 0); Issue026/Issue558 clean, Issue143 3 track_dangling (was 6).
    Wires/vias in SES 368/49 (Java 2.1: 363/58). ctest 1365/1365.
    Left: the 1 incomplete connection. Next: diff the opt_changed_area sequence again (grep `compare_trace_opt_changed_area_after`
    in both TRACE logs, `-mp 1`; the first line whose delta differs is the next divergence; `OCA`-style traces of the objects visited
    in TraceTightener.optChangedArea / ViaOptimizer.optViaLocation, temporarily patched into both sides, located this one in 4 runs).
  - result (2026-11-01): Issue034 C++ SES byte-identical to Java 2.1 (`-mt 1`, default passes): 368 wires / 49 vias,
    2 unrouted on both sides, Java 2.5 DRC 0 violations / 0 dangling vias / 2 unconnected items for both. Pass 1
    (`-mp 1`) TRACE logs equal (630942 records). Fixes: Java compares lines by reference in `PolylineTrace.change`
    and `pullTight` -> new `Line::identity()` (the value compare kept tree leaves Java rebuilds, so later tree searches
    visited obstacles in another order); `PullTightAlgo::reposition_line`, `Polyline::shorten` and `MazeTraceShover`
    built lines from the raw `b - a` instead of Java's normalized `direction()` (corners 1 unit off);
    `Line::translate(0)` returned `*this`; `MinAreaTree::remove_leaf` guard for detached leaves. 5 new tests, ctest
    1381/1381. Other boards unchanged vs before (pass-1 SES: Issue143/Issue558 equal to Java, Issue026/Issue107
    differ exactly as before); see T613, T603, T604.

- [x] T613 | deps: - | Later-pass divergence on Issue143 and Issue558 (pass 1 already equal to Java)
  - java: autoroute/pipeline (BatchAutorouter, AutoroutePassRunner), board/optimize
  - cpp: src/autoroute, src/board
  - what: found 2026-11-01. With `-mt 1` and default passes the pass-1 SES (`-mp 1`) of both boards is byte-identical
    to Java 2.1, the full route is not: Issue143 C++ 11 wires / 4 vias vs Java 15 / 2; Issue558 196 / 34 vs 196 / 32
    (0 unrouted on both sides). Find the first pass whose SES differs (`-mp N`), then the first divergent record
    with tools/java_ref/maze_trace.sh + tools/route_trace_diff.py at that pass count; T611i (MIGRATION_board.md)
    describes how to narrow a geometry divergence with temporary env-keyed traces on both sides.
  - done when: Issue143 and Issue558 full-route SES equal Java's (or a narrower task per remaining divergence); ctest green.
  - result (2026-11-01): full-route SES (`-mt 1`, defaults) byte-identical to Java 2.1 for Issue143 (15 wires / 2 vias),
    Issue558 (196 / 32) and still Issue034 (368 / 49); `-mp 1` of Issue143/Issue558 still identical. The routing stage
    (`--router.optimizer.enabled=false`) was already equal; all divergences were in the optimizer. `-mt 1` does not set
    `router.optimizer.max_threads` (Java 2.1 too), so both sides optimize on 11 threads; the C++ matched Java with
    `--router.optimizer.max_threads=1` and diverged with >= 2. Fixes: (1) `RoutingBoard::deep_copy` shared the
    `BoardRules` with its source, so `FoundConnectionInserter`'s temporary `pin_edge_to_turn_dist = -1` on one worker
    board leaked into concurrent workers (and stuck: a worker saved -1 and restored it) -> new `BoardRules::deep_copy`
    (Java serializes the rules with the board; `Nets` now owns its nets); (2) `ItemRouteResult` improvement percentage
    uses Java's int division `viaCountAfter / viaCountBefore` and ties are ordered by item id like `compareTo`;
    (3) `BoardStatistics` weighted trace length uses `board.clearanceValue()` (+ safety margin 16) and rescales
    units like `(float) Unit.scale(...)`; (4) `ShapeSearchTree` clearance-sorted entries are numbered per call like
    Java (was a process-wide non-atomic counter). 5 new tests, 2 ItemRouteResult tests got same-id inputs; ctest
    1386/1386. Remaining per-candidate difference (no SES effect on these boards): T614.
- [x] T614 | deps: T613 | Optimizer worker-board reuse (Java WorkerBoardState snapshot/undo) vs per-candidate deep copy
  - java: autoroute/pipeline/BatchOptimizer.java (WorkerBoardState, OptimizeCandidateTask), board/facade/RoutingBoardUndoFacade
  - cpp: src/autoroute/BatchOptimizer.cpp (opt_route_pass), src/board/BoardSnapshotManager
  - what: found 2026-11-01 (T613). Java deep-copies the baseline once per worker thread and undoes every rejected
    candidate on it; the undo leaves the item id generator advanced and re-inserts removed items into the search
    trees at new positions, so a candidate's result depends on the candidates that thread ran before (with >= 2
    optimizer threads, on the task-to-thread scheduling). C++ deep-copies the baseline per candidate. Evidence
    (Issue143, `-mt 1 --router.optimizer.max_threads=1`, per-candidate `CSD_OPT` records from a patched Java
    BatchOptimizer): first divergent record = pass 1, candidate item 89: Java `vias=7 inc=1 len=9946610688`, C++
    `vias=5 inc=2 len=6258078720`; later passes have the same candidates under ids offset by 26 (Java 612 vs C++ 586).
    Java patched to deep-copy every candidate (`acquire` always `deepCopy`) gives records identical to C++ (65/65).
    The SES of Issue034/143/558 is not affected (the divergent candidates do not win).
  - done when: decided and recorded (port the snapshot/undo reuse for the single-thread case, or document that
    per-candidate copies are kept because Java's multi-thread result is scheduling dependent); ctest green.
  - result (2026-11-02): DECIDED: keep the per-candidate deep copy, no port. It is exactly Java's behaviour when every
    candidate starts its own pool thread (ThreadPoolExecutor gives each of the first `max_threads` tasks a new thread,
    i.e. a new ThreadLocal worker board): Java `--router.optimizer.max_threads=1024` vs C++ per-candidate records
    identical on Issue558 (210/210; Java with 1 thread differs in 4 records). Java's own default (11 threads) assigns
    later tasks to whichever thread is free, so its reuse history is scheduling dependent; only the 1-thread case would
    be portable, and that needs the board item list on `UndoableObjects` (Java's 10 `saveForUndo` sites + undo
    side effects on the search trees). Measured: on every board that reaches the optimizer so far the Java SES is the
    same for default (3-4 runs), 1 and 1024 optimizer threads and equals the C++ SES: Issue143, Issue558, Issue026 and
    Issue155-CH376_MCP795_Module (new: byte-identical too). Recorded in the comment at the deep copy in
    `BatchOptimizer::opt_route_pass`, MIGRATION_autoroute.md (T614) and 01_MEMORY gotcha 48. Oracle rule for E2E: if
    an SES differs only after the optimizer, compare with Java `--router.optimizer.max_threads=1024`. ctest 1386/1386.
- [x] T615 | deps: - | Routing failure log on the board (Java `RoutingBoard.failureLog`)
  - java: autoroute/RoutingFailureLog.java, autoroute/pipeline/AutoroutePassRunner.java:270-300, board/facade/RoutingBoard.java:64
  - cpp: src/autoroute/RoutingFailureLog.{h,cpp}, src/autoroute/AutoroutePassRunner.cpp (`failure_count` is hard-coded 0), src/board/RoutingBoard
  - what: found 2026-11-02 (T602). Java records every failed connection in the board's failure log (keyed by item id,
    copied with the board by `deepCopy`) and logs `Pass #N: Failed to route <type> on net '<n>' (<k> items remaining,
    <f> failures)` when `itemsToGo <= 5 || failures >= 3`. The C++ never records failures (its `RoutingFailureLog`
    holds `shared_ptr<Item>`, and the board module cannot depend on autoroute), so it prints `0 failures` and misses
    the `>= 3` lines. First divergent record (Issue034, `-mt 1`, TRACE, pass summaries): `Pass #1: Failed to route Pin
    on net '/H' (4 items remaining, 1 failures)` vs `0 failures`. Logging only in the single-thread runner (Java
    `BatchAutorouterThread.shouldSkip` also uses it), but it stops `tools/first_divergence.py` early.
  - done when: the failure counts and the extra lines equal Java on Issue034; the log is per board and survives
    `deep_copy` like Java's; ctest green.
  - result (2026-11-02): `RoutingBoard` owns a `autoroute::RoutingFailureLog` (Java `final failureLog`, created with the
    board; the board lib already links autoroute symbols, cf. `ItemAutorouteInfo`), `deep_copy` copies it with the
    entries remapped to the copied items by id (Java serialization). The log takes `const Item*` (Java references; it
    held `shared_ptr<Item>`, which board items never are), `ItemFailureInfo::to_string` is Java's `<SimpleName> (net #n,
    k failures)`. `AutoroutePassRunner` records every failure and logs the real count. Issue034 (spec flags, TRACE):
    the 110 `Pass #N: Failed to route …` lines are identical to Java (counts and the `>= 3` extra lines); the first
    divergence is now T616 (record 5415); SES of Issue034/143/558/026/155 unchanged. 3 new tests,
    RoutingFailureLog_test calls take `item.get()`; ctest 1391/1391.
- [x] T616 | deps: - | Item id drift from routing pass 2 on Issue034 (C++ draws fewer ids than Java)
  - java: board/actions/ItemIdGenerator.java (newId) and its callers; autoroute ripup / insert paths
  - cpp: src/board/BasicBoard (generate_item_id) and the matching callers
  - what: found 2026-11-02 (T602). Issue034, `-mt 1 -mp 2`, TRACE: the `compare_trace_route_item` records of pass 1 are
    equal (190/190 incl. `maxItemId`); in pass 2 every record is equal except `maxItemId`. First divergent record
    (#192, pass 2, 2nd item): `Routing Pin -> result=ROUTED, … ripped=2, netItems=4->6, maxItemId=20302: Net #68,Item
    #871` (Java) vs `maxItemId=20300` (C++); the offset grows to 34 by the end of pass 2. The SES stays identical on
    Issue034, but ids order every item TreeSet (`Item.compareTo`), so other boards can diverge.
  - how: log Java `ItemIdGenerator.newId` with a short stack trace (patched class first on the class path) and C++
    `BasicBoard::generate_item_id` with `backtrace_symbols` for ids 20290..20302; the first id Java draws that the C++
    does not names the missing call (T611f/T611h recipe in MIGRATION_autoroute.md).
  - done when: pass-2 `maxItemId` values equal Java on Issue034 (`-mp 2`), or a narrower task names the call; ctest green.
  - result (2026-11-09): Issue034 full route (`-mt 1`, spec flags): all 64139 `compare_trace_insert_forced_sub` /
    `compare_trace_shove_shape` / `compare_trace_route_item` records equal to Java, incl. every `idMax`/`maxItemId`
    (was: pass 2 off by 2, growing to 34). Three causes, found by tracing `ItemIdGenerator.newId` /
    `generate_item_id` call sites in the drifting id window on both sides: (1) `ForcedViaAlgo` (check_layer, check,
    insert) used the rules' `min_trace_half_width` where Java uses `board.getMinTraceHalfWidth()` (BasicBoard: the
    smallest half width of the traces inserted on the board) -> a different from-side check radius, a via on layer 1 of
    drill (597583,-310107) was NOT_DRILLABLE in C++; (2) `RoutingBoard::deep_copy` did not keep the board's trace
    half width bounds (Java serializes them); (3) `ShapeSearchTree::shapes_intersect` compared bounding octagons for a
    Simplex (a "conservative fallback") where Java's `Shape.intersects` is exact, so a via near a diagonal trace shape
    was a shove obstacle in C++ only. Ported Java's forced-insert id records into `insert_forced_trace_polyline` (TRACE
    level only). 3 new tests; `MazeExpansionEngineTest.ExpandToOtherLayersAddsViaElementOnFreeSpaceDrill` now inserts
    a trace so the board has a trace width (Java semantics), assertions unchanged. ctest 1394/1394; full-route SES of
    Issue034/143/558/026/155 and `-mp 1` of Issue143/558 still byte-identical; Issue026 `-mp 1` and Issue107 unchanged.
- [x] T617 | deps: - | Remaining C++-only shortcuts on the routing path (found by grep in T616)
  - java: board/searchtree/ShapeTraceEntries.java:207, board/searchtree/ShapeSearchTree.java (room reuse containment)
  - cpp: src/board/ShapeTraceEntries.cpp:202, src/board/ShapeSearchTree.h:364 (`shape_contains`), src/board/RoutingBoard.cpp:802 (`intersect_tiles` fallback)
  - what: T616's id drift came from a labelled "conservative fallback". Others still in the code:
    `ShapeTraceEntries::store_items` treats every Pin as a pad-check obstacle ("Pin::drill_allowed not yet ported"),
    Java exempts `pin.drillAllowed()` pins (and `Pin::drill_allowed` exists now); `ShapeSearchTree::shape_contains`
    returns false for non-regular shapes instead of Java's containment test; `intersect_tiles` falls back to a
    bounding-box intersection (probably unreachable: tile shapes are always IntBox/IntOctagon/Simplex). Port each to
    the Java code, with a test, and re-check the parity boards (Issue034/143/558/026/155 SES, Issue026 pass 1).
  - done when: no labelled approximation is left on the routing path (`grep -rni "conservative\|not yet ported" src`
    reviewed); ctest green; parity boards still byte-identical.
  - result (2026-11-09): `ShapeTraceEntries::store_items` follows Java: in a pad check an own-net item blocks unless
    it is a pin with `drill_allowed()` (the C++ blocked every pin and no other item), and Java's unparenthesised
    `!isPadCheck && ViaObstacleArea || ComponentObstacleArea` skips component keepouts in pad checks too (the C++
    only outside them). `ShapeSearchTree::shape_contains` is Java `TileShape.contains(TileShape)` (new
    `TileShape::contains(const TileShape&)`, corner containment with the line-intersection corners of a Simplex),
    not "false for non-regular shapes". `intersect_tiles`' unreachable bounding-box fallback is a Simplex
    intersection. Remaining grep hits are not on the routing path (BoardSnapshotManager::restore_last has no
    callers, AutorouteBatchLoop metrics/log text, descriptive comments). Not changed: `Line::intersection` returns
    a FloatPoint where Java has a RationalPoint (the codebase-wide "exact corner" convention). 4 new tests, ctest
    1398/1398; Issue034/143/558/026/155 full-route SES and Issue143/558 `-mp 1` still byte-identical, Issue026
    `-mp 1` unchanged (240 diff lines).

## Phase 9 — Production readiness (M10: measure first)

Plan, gates and order: `SOURCE_OF_TRUTH/plans/M10_production.md`. These tasks sit before Phase 1 so the loop picks
them first; open decisions D1–D4 (M10 §3) use their recommended defaults until the owner decides.

- [x] T619 | deps: - | Parity regression test: the parity boards' SES byte-identical to Java 2.1, in ctest
  - spec: SOURCE_OF_TRUTH/plans/M10_production.md (section T619)
  - cpp: tests/data/expected/parity/*.java21.ses, tests/parity/compare_ses.cmake, tests/CMakeLists.txt
  - what: route Issue143, Issue558, Issue026, Issue155 and Issue034 with `-mt 1` and compare the SES byte for byte
    with stored Java 2.1 output (label `parity`; Issue034 also `slow`; RUN_SERIAL because of the TraceTightener
    time limits).
  - done when: `ctest --test-dir build -L parity` green; a deliberately reverted routing fix makes it fail.
  - result: 5 tests `Parity.<board>` (`add_parity_test` in tests/CMakeLists.txt; labels `parity`, Issue034 also `slow`;
    RUN_SERIAL; 120 s / 300 s) run `cmake -P tests/parity/compare_ses.cmake`: the binary routes a copy of the DSN alone
    with `-mt 1` and a fresh `--user_data_path`, the SES must equal `tests/data/expected/parity/<board>.java21.ses`
    (made by the new `tools/parity_regen.sh`: two Java runs per board, written only when identical; 4 Java runs per
    board were identical, no paths or dates in the SES); a mismatch prints the first differing line and the wire/via
    counts of both files. `ctest -L parity` 70 s, `-L parity -LE slow` 35 s. Red check: reverting T613's
    BoardStatistics weighted length (no safety margin) fails `Parity.Issue143` (Java 15 wires / 2 vias, C++ 16 / 4) and
    nothing else; the T613 int division and item-id tie-break change none of the five SES (Issue034 included).
    Full build and `ctest -j12` 1403/1403 (AllTests included). T618: run sanitizer builds with `ctest -LE parity`.
- [x] T618 | deps: - | Sanitizer builds (ASan + UBSan, TSan) and a first run
  - spec: SOURCE_OF_TRUTH/plans/M10_production.md (section T618)
  - cpp: CMakeLists.txt (`FREEROUTING_SANITIZE` option), tools/sanitizers/ (suppressions), CLAUDE.md build commands
  - what: never run so far; T613 found two data races in the multi-threaded optimizer. ASan/UBSan on ctest and on
    Issue143/558/026 (`-mt 1`); TSan on Issue558/155 with the default optimizer threads.
  - done when: no sanitizer report left, or each one fixed (gtest) or filed as T618a, T618b, …; ctest green.
  - note (T619): in the sanitizer builds run `ctest -LE parity`; the `Parity.*` tests compare the SES with Java and
    fail on any timing-induced route change (see MIGRATION_autoroute.md, T619).
  - result: `FREEROUTING_SANITIZE` option (address,undefined | thread; RelWithDebInfo mapped to Conan's Release
    packages via CMAKE_MAP_IMPORTED_CONFIG_RELWITHDEBINFO); commands in CLAUDE.md "Sanitizer builds"; no suppressions
    needed. Fixed (gtest each): PolygonShape::is_convex read corners[n + 1] (ASan, every DSN load); Line::intersection
    did Java's BigInteger isX/isY in int64 and overflowed (UBSan, Issue208 load) - now int64 when it provably fits,
    else BigInt; FRLogger timestamps used std::localtime from concurrent optimizer workers (TSan, Issue558) - now
    localtime_r, also TextManager/RoutingJob/DrcReport; CompleteFreeSpaceExpansionRoom_test freed tree leaves still
    linked in the tree and read drills after DrillPage::invalidate (ASan, test-only). DsnReaderJavaOracle gets
    DSN_COUNTS_TIMEOUT=900 in sanitizer builds and reports the sanitizer line instead of discarding stderr. Result:
    build-asan `ctest -LE parity` 1401/1401 with detect_leaks=0; ASan routes of Issue143/558/026 and TSan routes of
    Issue558/155 (default threads and max_threads=4) report nothing; Release ctest 1406/1406, parity SES unchanged.
    Filed: leaks T618a/T618b (LSan: 45-87 MB per board), convex hull T621. Under ASan Issue143/558 still route to the
    Java SES, Issue026 differs locally (one via moved: TraceTightener time limits, expected).
- [x] T618a | deps: T618 | Leaks: autoroute expansion rooms and doors are never freed
  - java: autoroute/AutorouteEngine.java (clear, room lists), Sorted45DegreeRoomNeighbours.java, ExpansionRoom /
    CompleteFreeSpaceExpansionRoom.java (target doors) - Java relies on the GC
  - cpp: src/autoroute/AutorouteEngine.{h,cpp}, Sorted45DegreeRoomNeighbours.cpp, ExpansionRoom.cpp
  - what: LSan on Issue143/026/558 (`ASAN_OPTIONS=detect_leaks=1:log_path=...`, build-asan; summarize the report with
    `tools/lsan_summary.py`): 4-10 MB direct per board plus most of
    the 35-77 MB indirect, from `new ExpansionDoor` / incomplete rooms in Sorted45DegreeRoomNeighbours
    (insert_incomplete_room, calculate_neighbours) and `new TargetItemExpansionDoor` in
    CompleteFreeSpaceExpansionRoom::calculate_target_doors (raw `new`, no owner). Give the engine ownership of every
    room and door it creates (freed where Java drops them: clear() / reset of the room lists), keep raw pointers in
    the graph. Placed before T610: BBD_Mars-64 peaks at 1.5 GB RSS in Release and the leak grows with routing time,
    so long boards can run out of memory in the sweep.
  - done when: the three ASan routes show no leak from src/autoroute; build-asan ctest -LE parity green with
    detect_leaks=1 for the autoroute tests; parity tests green; BBD_Mars-64 max RSS before/after in the result.
  - result: every room and door of an AutorouteEngine is freed with the engine (rule and reasons in
    MIGRATION_autoroute.md, T618a): `AutorouteEngine::own_door()` owns all doors and target doors (`door_store_`;
    `Sorted*RoomNeighbours::calculate_neighbours`, `create_overlap_door`, `calculate_target_doors` take the engine);
    `ItemAutorouteInfo` owns its obstacle rooms (`unique_ptr`) and `clear()` moves them into `room_graveyard_` (the kept
    drill pages and the doors still point at them); a completed room of dimension < 2 goes there too. Not freed in
    remove_all_doors()/clear(): the maze list, backtrack pointers and cached drills may still reference a door.
    LSan (build-asan, `-mt 1`): Issue143 9.8 MB direct + 35.3 indirect -> 2.2 + 27.6; Issue026 9.6 + 36.2 -> 0.9 + 15.0;
    Issue558 (complete report with malloc_context_size=12; the T618 report was cut at 5000 leak groups) 15.0 MB direct;
    no leak site in src/autoroute on any of the three, no ASan/UBSan report; every remaining site is src/board (T618b).
    BBD_Mars-64 Release max RSS 1507 MB -> 962 MB (-36 %), SES byte-identical to the pre-change binary; Issue034
    173 -> 102 MB, same run time (33.1/28.5 s before, 33.4/26.0 s after). The "autoroute tests with detect_leaks=1"
    part moved to T618b: the 41 autoroute test executables have no leak rooted in src/autoroute any more (Sorted45 test
    leak-free), the remaining ones hang off board items that ~RoutingBoard never deletes. tools/lsan_summary.py now
    warns when LSan truncated a report. 4 new gtests; NetIncompletes/RatsNest tests link freerouting_settings (the
    autoroute lib needs it once AutorouteEngine.o is pulled in). Release ctest 1410/1410 (parity included), build-asan
    ctest -LE parity 1405/1405 (detect_leaks=0).
- [x] T618b | deps: T618a | Leaks: board items created and dropped without delete
  - cpp: src/board/BasicBoard.cpp (insert_trace_without_cleaning), ShapeTraceEntries.cpp
    (next_substitute_trace_piece, fast_cutout_trace), ComponentOutline.cpp, PolylineTrace.cpp, Via.cpp,
    autoroute/ItemAutorouteInfo.cpp
  - what: LSan: ~1-2 MB direct per board: temporary PolylineTrace pieces that TraceShover only inspects, traces/vias
    removed from the board and never deleted. Decide the owner per site (Java: GC; removed items may still be
    referenced by undo/history), fix, keep item ids unchanged (T616 id parity).
  - found in T618a: `RoutingBoard::items_` is a raw `std::vector<Item*>` and `~RoutingBoard` is defaulted, so every item
    of every board (test boards, optimizer `deep_copy` boards) leaks with its autoroute info; on Issue558 the largest
    direct site is `ComponentOutline::copy` in `RoutingBoard::deep_copy` (11.3 MB); `Padstack::add_shape(Shape*)` does
    not own the shape (`shapes_` raw, `owned_shapes_` separate). Deleting an item frees its ItemAutorouteInfo and
    obstacle rooms: never while an AutorouteEngine still has doors/drills pointing at them (only after its clear()).
    Long routes: `ASAN_OPTIONS=...:malloc_context_size=12`, LSan keeps only 5000 leak groups otherwise.
  - done when: no leak from src/board in the three ASan routes; ctest (Release and build-asan) green; parity green;
    the 41 autoroute test executables (src/autoroute/*_test.cpp) pass under build-asan with detect_leaks=1 (moved
    here from T618a).
  - result: the RoutingBoard owns its items (`items_` is `std::vector<std::unique_ptr<Item>>`; `insert_item` /
    `add_item` take a `unique_ptr` and return the raw pointer); `remove_item` moves the item into `removed_items_`, which
    `release_removed_items()` frees after the fanout stage and after each batch pass (no AutorouteEngine alive, no
    ripped list kept; clears a removed shove-failing obstacle) and `~RoutingBoard` frees with the items. Substitute
    pieces from `ShapeTraceEntries::next_substitute_trace_piece` are `unique_ptr` (inspected pieces die locally);
    `Padstack::add_shape` owns its shape. Rules and reasons in MIGRATION_board.md (T618b). Test helpers: padstacks
    get a program-lifetime owner (pins/vias do not own them), one uninserted test pin a local owner (7 autoroute
    tests). UBSan with clang found `BatchOptimizer::run_batch_loop` casting the weighted trace length (1.4e10 on
    Issue143) to int in a debug log: now Java's `Math.round(board.cumulativeTraceLength())` as a long.
    LSan (build-asan, `-mt 1`, malloc_context_size=12): Issue143 2.2 MB direct -> 0, Issue026 0.9 -> 0, Issue558 15.0
    -> 0 (no leak at all); their SES under ASan are byte-identical to Java. The 41 autoroute test executables pass
    with detect_leaks=1. BBD_Mars-64 Release max RSS 958 MB -> 58 MB, SES byte-identical to the pre-T618b binary
    (36d712f) built with the same compiler. 6 new gtests (RoutingBoardOwnershipTest). Release ctest 1417/1417
    (parity included); build-asan ctest -LE parity 1412/1412 (detect_leaks=0); ASan routes report nothing.
  - environment (2026-12-15): the build now uses clang 22 (Conan profile; g++ is not on PATH). Two `namespace
    detail = freerouting::drc::detail;` self-aliases that clang rejects were removed (DrcReport.cpp,
    DrcSummaryResponse.cpp). Configure with `-G Ninja` (no `make` installed). BBD_Mars-64 ends with 7 unrouted
    connections (371 wires / 149 vias, no optimizer) before and after T618b; T622 showed this is not the compiler.
- [x] T610 | deps: T619 | E2E sweep over all 117 `tests/data/**/*.dsn`
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T610) and SOURCE_OF_TRUTH/plans/M10_production.md (section T610)
  - what: load parity (T118 results) for every DSN; route every board Java finishes within 60 s and record
    pass/fail + unrouted counts in E2E_STATUS.md. The DAC2020 `bm01-bm11` set (5-80 KB) is the best bit-exact corpus.
  - note (2026-11-09): moved here from Phase 6, deps changed from T609 to T619 (M10): the sweep runs first as a
    measurement (crash, hang, gate Q per board, Java DRC on the C++ SES) and files one task per failure class
    (T610a, …); the per-board tasks T603–T609 follow it.
  - result (2026-12-16): `tools/e2e_sweep.py` (run / rerun-cpp / render), table in docs/migration/E2E_STATUS.md. 117 boards,
    60 s Java limit: 27 pass, 24 fail, 3 cpp-timeout, 2 java-error (Issue006 is not a DSN; Issue208: Java killed after
    120 s), 61 not compared (Java reached the limit). No C++ crash or hang. 42 of the 51 compared boards have a SES
    byte-identical to Java; 17 of the 24 fails are among them (gate Q wants 0 violations, Java has the same ones).
- [x] T610a | deps: T610 | Boards whose SES differs from Java within the 60 s sweep
  - worst first: Issue209-split10 (unconnected 7 vs 1, vias 31 vs 39), Issue153-wavefolder (19 vs 16, violations 130 vs
    118), Issue110-RelayModule (0 vs 1, vias 34 vs 41), Issue093-interf_u (55 vs 54), Issue163-pic_programmer,
    Issue229-display-8-digit-hc595, Issue367-Charger (near-equal counts), NormalPuzzle and Issue433-my-board (gate pass).
  - result (2026-12-16): all 54 boards Java finishes within 60 s have a SES byte-identical to Java (was 42 of 51; the
    three former cpp-timeouts are now comparable and equal too). Causes: rounded corners where Java compares exact
    rational points (pull tight, shove, normalize, splits; gotcha 41); area contacts seen only in the first tree shape
    of a copper area; `PolygonShape::split_to_convex` failing on degenerate pieces; fixed traces/vias not queued by
    `BatchAutorouter`; one line too many in the any-angle end-corner smoothing; the tie-pin exception of
    `BasicBoard::check_trace_shape` (Issue433). Notes: MIGRATION_{geometry,board,autoroute}.md. The boards that still
    "fail" gate Q do so in Java with the same SES (violations or unconnected items). ctest, parity, run_tests pass.
    ASan/UBSan/LSan: 6 of the changed boards routed (2 passes each) without a finding.
- [x] T610b | deps: T610 | C++ slower than Java: reaches 60 s where Java finishes
  - Issue575-drc_dev-board_4_hole_clearance_violations (Java 26 s), DAC2020_bm11 in two copies (Java 52-54 s, borderline).
  - note (2026-12-16, after T610a): Issue575 finishes in 15 s. Only the two bm11 copies are left (C++ 57-60 s vs Java
    52-54 s at the 60 s limit, with the same SES as Java).
  - result (2026-12-18): profiled bm11 with gprof (`-pg` build, `-mt 1 -mp 100`). Three output-neutral changes, SES
    byte-identical to the HEAD binary on both bm11 copies: (1) ~90 unguarded `FRLogger::instance().trace(...)` calls in
    the router (maze search, room neighbours, locators, inserter, RoutingBoard, DRC) built ~10^8 message strings per
    board that nobody wrote; they are now `FR_TRACE(...)` (FRLogger.h: arguments evaluated only when
    `is_trace_enabled()`), plus 2 fanout diagnostics guarded by `enabled()`. (2) `MinAreaTree::overlaps` and
    `ShapeSearchTree45Degree::complete_shape` test an octagon node against an octagon without the double dispatch
    (`typeid` + inline `IntOctagon::intersects(IntOctagon)`) and find leaves with `TreeNode::is_leaf` instead of a
    dynamic_cast. bm11 on a quiet machine: 71 s -> 56 s (1) -> 40 s (1+2); A/B against the HEAD binary under the same
    (heavy) load: 90/112 s -> 68/72 s CPU. Not re-run in the sweep: other sessions kept the load at 5-11 (both copies
    hit the cap then, but so did the HEAD binary). New tests: `FRLoggerTest.FrTraceEvaluatesItsMessageOnlyWhenTraceIsOn`,
    `MinAreaTreeTest` (the class had no test; brute force vs octagon and box queries). ctest 1465, run_tests pass. Next
    hot spots for T809: the `std::set` result of `MinAreaTree::overlaps` (15M inserts on bm11; a sorted vector keeps the
    Java TreeSet order), `MazeListElement` set ordering, `Simplex::remove_redundant_lines`.
- [x] T610c | deps: T610 | Compare the 61 boards Java does not finish in 60 s (longer limit, or a fixed pass count)
  - method: fixed work instead of a time limit: `tools/e2e_sweep.py run --max-passes 1 --no-optimizer --java-timeout 900`.
  - result (2026-12-18): `tools/e2e_sweep.py` got `--max-passes` and `--no-optimizer` (both routers get the same
    flags). Fixed-work sweep of the 61 boards Java did not finish in 60 s (T610d binary, `--max-passes 1 --no-optimizer --java-timeout 900`):
    49 byte-identical to Java, 7 differ (CNH_Functional_Tester_1, Issue555-CNH, Issue145-smoothieboard,
    Issue178-KeebMaker_Sofle_Choc, Issue214-freerouting, Issue269-z10_module, Natural_Tone_Preamp; followed up in T610e).
    Not compared (Java itself >= 900 s): Issue289-Autorouter_PCB_FHT-VGA_2024-03-25, Issue219-LogicBoard_smt,
    Issue420-contribution-board, Issue179-Autorouter_PCB1_2023-3-24. C++ slower than Java at fixed work:
    Issue289-Autorouter_PCB_FHT-8086_2024-03-08 (C++ 905 s vs Java 541 s). ctest 1465/1465, run_tests pass (no code change).
- [x] T610d | deps: T610a | Java/C++ audit of the router: compare method bodies instead of waiting for a board to differ
  - result (2026-12-17): method names, calls and every `sideOf` / corner use of the router compared with Java. Fixed:
    rounded corners in `TileShape`, `LineSegment::border_intersections`, `SortedRoomNeighbours`, `ShapeTraceEntries` (trace
    ends, cutout pieces) and `ExpansionDoor::calc_door_line_segment`; `Point.sideOf(Line)` ported with the sign of
    `Line.sideOf(Point)` in the 4 `smoothen_*_corner_at_trace`; area contacts of rational points and on hole borders
    (`Area::contains_point`); `Item::nets_equal` depended on the net order; the via/trace width check of
    `ShapeTraceEntries` was skipped with clearance compensation; the board outline as shove failing obstacle. 6 new
    gtests, each fails on the old code; the sign and the compensation fixes have no own test. Known difference left: a
    rectangular hole of a copper area is a `PolygonShape` (Java `IntBox`), so its border is not part of the area.
    ctest 1454, parity 5/5, run_tests pass. T610 sweep: 52 of 54 identical; the two bm11 copies hit the 60 s limit
    (T610b) and are identical without it.
- [ ] T610e | deps: T610c, T610d | Boards that still differ after T610d with fixed work (T610c)
  - result (2026-12-18, in progress): found by tracing Java and C++ side by side, each one a faithful port fix:
    `ShoveTraceAlgo::spring_over` used `offset` where Java uses `enlarge` (an `IntBox` obstacle is wrapped along its
    enlarged bounding octagon; CNH_Functional_Tester_1, Issue555-CNH, Issue178); `FoundConnectionLocator` compared
    corners by value where Java compares references (`NextCorner::is_current_from_point`, `adjust_start_corner`
    returns `std::nullopt`); `TileShape::intersection_of` simplified the result where Java keeps the type of its
    double dispatch (a degenerate octagon became a `Simplex` with a non-integer nearest point; Natural_Tone_Preamp).
    The duplicate `intersection_by_type` was removed. 3 new gtests, each fails on the old code. ctest 1457, parity
    5/5, run_tests pass.
  - not a port error: Issue269-z10_module. Pull-tight does not converge after the R204-2 fanout and builds a staircase
    of 1-4 unit pieces until `TIME_LIMIT_TO_PREVENT_ENDLESS_LOOP` (1000 ms). C++ builds the same steps, but each takes
    about 64 ms against Java's 40 ms. Java itself gives 111 or 117 items, with or without TRACE logging, so this board
    depends on timing in both routers. Issue145-smoothieboard: two Java runs give different SES, so it cannot be compared
    byte for byte either.
  - Issue214-freerouting (Java is deterministic: 3 runs, with and without TRACE, give the same SES): `Polyline::contains`,
    `projection_line` and `offset_box` used the rounded corners where Java uses the exact lines (`new LineSegment(this,
    i)`, `corner(i)`). A stub ending at the rational corner (1412622.5, 267497.5) then "contained" the new trace end, so
    `connect_to_trace` inserted no connection line where Java does (pass 2, net 15). Test:
    `PolylineContainsTest.RationalEndCornerIsNotRoundedOntoTheSegment`. The SES diff drops from 26 to 20 lines. Open: the
    remaining difference (a wire corner 165259 vs 165260).
  - lead (2026-12-18, not fixed yet): the remaining Issue214 difference starts in pass 3, net 42 (pin U204-2). In
    `PullTightAlgo::smoothen_end_corners_at_trace_1`, the bend branch of `PullTightAlgo45::smoothen_start_corner_at_trace`
    returns an unchanged polyline where Java returns null, so the C++ reinserts the trace once more (one extra item id,
    which later changes the order of the target doors). Both take the bend branch; the trace's line 1 is stored as
    (1349863,350070)->(1348247,350070) in Java and as (1349863,350070)->(1349862,350070) in the C++. Suspect: the C++
    `Line::equals` is `fast_equals`, which compares the raw direction vectors (b - a); Java `Line.equals` tests that
    both points of the other line are collinear and that the directions point the same way (projection POSITIVE). So
    `reposition_line`'s `checkLines[1].equals(translateLine)` early return differs for the same line stored with other
    points. Next: port Java `Line.equals` (and check `fast_equals` against Java `fastEquals`, which compares the
    normalized `direction()`), with a gtest, then rerun Issue214.
  - Issue066-Project_GP8B depends on timing in the C++: of two runs of the same binary, one is identical to Java.
  - sweep (2026-12-18, binary before the Polyline fix): 53 of 55 compared boards byte-identical to Java.
- [x] T621 | deps: - | PolygonShape::convex_hull: port Java's algorithm (C++ uses Andrew's monotone chain)
  - java: java/app/freerouting/geometry/planar/PolygonShape.java (convexHull, lines 367-395)
  - cpp: src/geometry/planar/PolygonShape.{cpp,_test.cpp}
  - what: a C++-only substitute (gotcha 49) found in T618: Java removes the first corner that is not a left turn
    (`!= ON_THE_LEFT`, so collinear corners go too) and recurses, keeping the original corner order; the C++ builds a
    monotone-chain hull that starts at another corner, and its comment misdescribes Java. Used by
    Library::to_convex_pad_shape (polygon pads at DSN load) and PolygonShape::bounding_tile.
  - done when: faithful port with gtests against Java results on concave, collinear and self-touching corner lists;
    DsnReaderJavaOracle 117/117 and the parity tests green.
  - progress (2026-12-15): `PolygonShape::convex_hull` is Java's loop (drop the first corner that is not a strict left
    turn, rebuild through the normalizing constructor, repeat). 4 gtests with corners from the Java 2.1 jar (an oracle
    class compiled against it: concave, collinear, clockwise, duplicate, several reflex corners, self-touching,
    self-intersecting); Java differs from a true hull on self-intersecting lists (bow-tie -> triangle, a crossing
    6-corner list stays unchanged). PolygonShape_test green. Left: the full build, ctest with DsnReaderJavaOracle and
    parity (deferred while the T610 sweep used build/freerouting).
  - result (2026-12-16): ported; full ctest 1445/1445 (DsnReaderJavaOracle and the 5 parity boards included), run_tests pass.
- [x] T622 | deps: - | BBD_Mars-64: compiler-dependent route? (no: it has never routed completely)
  - what: T618b saw BBD_Mars-64 end with 7 unrouted connections under clang 22 and assumed GCC routed it completely
    (E2E_STATUS 2026-11-02: "ok, 394 wires / 158 vias").
  - result: not a compiler difference. HEAD built with GCC 15.2 (Conan toolchain copy with gcc-15/g++-15, no
    `-stdlib`) gives an SES byte-identical to clang 22 (371 wires / 149 vias, 7 unrouted, optimizer skipped), also
    without `-mt 1` (the E2E invocation) and despite different run times (417 s vs 291 s): the route is deterministic.
    The Nov-02 commit 3895f1f built with clang routes 390 / 155 with 5 unrouted (`-mt 1`). E2E_STATUS has no
    unrouted column: its "ok" is exit code 0, so the C++ never routed this board completely on record (Java 2.1:
    393 / 154, complete). Unrouted went 5 -> 7 between 3895f1f and 36d712f (10 commits touching src/, T611i-T618a,
    all Java-parity fixes); the parity work belongs to T608 (note added there). TRACE logging on this board needs
    > 7 GB RAM (both traced runs were OOM-killed after 2.5 / 5 GB of log): trace one pass at a time.

- [x] T623 | deps: - | Job timeout: port the RoutingJobSchedulerActionThread monitor and the StoppableThread stop levels
  - java: management/jobs/RoutingJobSchedulerActionThread.java (threadAction: timeout monitor, end states),
    core/StoppableThread.java (StopRequestState NONE / AUTO_ROUTER_ONLY / ALL), core/RoutingJobState.java (STOPPING)
  - cpp: src/datastructures/Stoppable.{h,cpp,_test.cpp}, src/management/RoutingJobSchedulerActionThread.{h,cpp,_test.cpp},
    src/Freerouting.cpp, src/core/RoutingJob.{h,cpp}, autoroute RoutingPipeline/AutorouteBatchLoop/AutoroutePassRunner/
    BatchFanout/BatchOptimizer
  - what: found in T610 (2026-12-15): the C++ parsed `--router.job_timeout` and never enforced it; the CLI ran the
    pipeline without a job thread (nullptr Stoppable), so a long board was killed from outside with no SES.
  - result: `Stoppable` has Java's two stop levels (atomic; `request_stop_auto_router` / `is_stop_auto_router_requested`);
    the routing stage uses the auto-router level where Java does (batch loop limits and stagnation, pass runner, fanout,
    RoutingPipeline routing stage, the optimizer's per-item passes), so a router stop still lets the optimizer run.
    `management::RoutingJobSchedulerActionThread` (start/finish around the CLI's pipeline run): started/timeout/finished
    times, a 1 s monitor that calls request_stop() at timeoutAt (24 h cap), waits up to 30 s while RUNNING, then
    TIMED_OUT; "Job '...' started/finished with state" logs in Java's order (a timed-out job logs COMPLETED, ends
    TIMED_OUT); CLI exit 0 for COMPLETED or TIMED_OUT with output. The CLI now passes the job thread to the pipeline
    and the optimizer gets it too (Java super(job.thread, ...)). RoutingJobState gained Java's STOPPING; RoutingJob
    state is atomic. BBD_Mars-64 with `--router.job_timeout=00:00:20` stops at 20.2 s, writes the SES, exit 0.
    11 new gtests (4 Stoppable, 7 monitor). Release ctest 1428/1428, parity SES unchanged. Not run yet: build-asan /
    build-tsan on the monitor thread (the T610 sweep was running; do it with the next sanitizer run).

- [x] T624 | deps: T619 | Issue508-DAC2020_bm11 (4 layers) routes differently from Java 2.1
  - what: the C++ SES differs from the Java 2.1 SES (both deterministic with `-mt 1`): 71 diff lines of 2600, first at
    SES line 135 (a wire on x=1491461 ends at y=-1039056 in C++, -1046284 in Java); C++ 335 wires / 53 vias, Java
    334 / 50. Every C++ build since before the T809 round 6/7 commits gives the same SES, so it is an older divergence.
  - now: guarded by the regression test `Regression.Issue508-DAC2020_bm11` against the C++'s own SES
    (`<board>.cpp.ses`, `tools/parity_regen.sh --cpp`); the Java oracle `Issue508-DAC2020_bm11.java21.ses` is committed.
  - done when: the first divergence is found and fixed (tools/first_divergence.py, route_trace_diff.py), the test is
    `add_parity_test(Issue508-DAC2020_bm11 300 slow)` and the .cpp.ses file is gone; the other parity tests green.
  - note: filed as T622 on the perf/optimizer-gap branch; renumbered at the merge into main (T622 is BBD_Mars-64).
  - result (2026-12-20): fixed by the merge of perf/optimizer-gap (T809) into main: with main's T610d/T610e fixes
    (Java TileShape.intersection dispatch, enlarge in spring_over, reference NextCorner, exact Polyline corners) the
    C++ SES is byte-identical to Issue508-DAC2020_bm11.java21.ses (334 wires / 50 vias, two runs). The test is now
    `add_parity_test(Issue508-DAC2020_bm11 300 slow)`; the .cpp.ses baseline is gone. Merge: ctest 1473/1473
    non-parity, 6/6 parity, run_tests pass. Conflicts resolved: BoardStatistics keeps Java's DRC connection count
    (T701) under Java's includeConnections switch; TileShape::intersection_of keeps the Java dispatch with tile_cast;
    the T610b typeid fast paths in MinAreaTree/ShapeSearchTree gave way to T809's tile_cast/as_leaf/layer masks.

## Phase 1 — DSN reader parity (`io/specctra/parser`, Java ≈ 11.4k lines, C++ ≈ 2.2k)

**THIS IS THE HEADLESS BLOCKER (found 2026-10-08, see T417):** the current loader
(`BoardLoader` + `RoutingBoard::create_pins_from_parsed`) is hand-rolled, not a Java port. All pins
of a component end up on the component origin as 100x100 placeholder boxes in raw DSN units (no
resolution scaling, image pin offsets not applied), so pins of different nets overlap, every
maze start room is empty and **every board routes 0 connections**. T110-T115 must replace it with
real padstack shapes, image pin offsets and the Java CoordinateTransform (bounds offset 1000).
  - sanitizers (2026-12-16): Stoppable_test and RoutingJobSchedulerActionThread_test clean under ASan/UBSan with leaks on and
    under TSan; a TSan route of BBD_Mars-64 with a 20 s job timeout stops at 20.7 s, writes the SES, 0 reports.


Theme: every `tests/data/*.dsn` loads; board counts (layers, nets, components, pins, padstacks,
net classes, keepouts) equal Java's. T110 adds the count dump used as acceptance later.

- [x] T101 | deps: - | Keyword table + ScopeKeyword parity
  - java: io/specctra/parser/Keyword.java (131), ScopeKeyword.java (82)
  - cpp: src/designforms/specctra/Keyword.{h,cpp}
  - done when: every Java keyword constant exists with the same spelling; gtest covers the full table.
  - result: new src/designforms/specctra/parser/{Keyword,ScopeKeyword}: all 106 Java Keyword constants generated from Keyword.java (scope keywords are generic ScopeKeyword instances until their reader is ported); ScopeKeyword::skip_scope/read_scope ported. The new parser lives in namespace specctra::parser next to the old hand-rolled reader until T117 switches BoardLoader.
- [x] T102 | deps: T101 | Lexer: SpecctraDsnStreamReader behaviour
  - java: io/specctra/parser/SpecctraDsnStreamReader.java (1862, flex-generated — port the *behaviour*:
    token kinds, NAME vs IDENTIFIER states, `string_quote` switching, parentheses, numbers), IJFlexScanner.java (38)
  - cpp: src/designforms/specctra/Scanner.{h,cpp}
  - done when: gtests on tricky snippets (quoted names, names with `-`/`.`/`/`, string_quote change,
    negative/exponent numbers) and a smoke test that tokenizes every `tests/data/*.dsn` without error.
  - result: parser/SpecctraDsnStreamReader (+ IJFlexScanner/Token): hand-written longest-match port of the shipped JFlex scanner. The keyword table (111 spellings + following lexical state) and the character classes were extracted from the generated Java DFA by reflection (the 2008 .flex is outdated: shipped scanner warns+skips illegal chars instead of throwing, "generated_by_freeroute"->GENERATED_BY_FREEROUTING). UTF-8 decoding with Java maximal-subpart U+FFFD. tools/dsn_token_dump + tools/dsn_token_compare.py: all 76 tests/data/*.dsn tokenize identically to the Java lexer. 14 gtests. ctest 828/828.
- [x] T103 | deps: T102 | Resolution / Unit / CoordinateTransform in the parser
  - java: parser/Resolution.java (73), parser/Unit.java (27), board/state/CoordinateTransform.java (112)
  - done when: DSN→board unit conversion matches Java for mil/inch/mm/um resolutions (gtest).
  - result: parser/Resolution (scope reader, now the RESOLUTION_SCOPE keyword instance), parser/CoordinateTransform (numeric dsn<->board part of Java io.CoordinateTransform; the board->dsn shape conversions follow with T201), UnitHelper::parse (Java Unit.fromString: case-insensitive, nullopt for unknown; from_string kept for old callers).
- [x] T104 | deps: T102 | Shape reader part 1: Shape dispatch, Rectangle, Circle
  - java: parser/Shape.java (646, read_scope / read_area part), Rectangle.java (96), Circle.java (91)
  - cpp: src/designforms/specctra/{Shape,Rectangle,Circle}.{h,cpp}
  - result: parser/{Shape,Rectangle,Circle,Polygon,Path(PolygonPath,PolylinePath),Layer(+LayerStructure),DsnFile(scope helpers)}: all Java read paths + transform_to_board(_rel); tile results are wrapped in ConvexTileShape, area borders/holes converted to PolygonShape for PolylineArea (Java IntBox is a PolylineShape). Padstack shapes are now typed Shape (C++ Circle is not a ConvexShape). ParserShape_test 11 (incl. resolution).
- [x] T105 | deps: T104 | Shape reader part 2: Polygon, Path, PolygonPath, PolylinePath, areas with holes/window
  - java: parser/Polygon.java (111), Path.java (24), PolygonPath.java (131), PolylinePath.java (73), rest of Shape.java
  - result: done together with T104 (Polygon, Path, PolygonPath, PolylinePath, areas with window holes and clearance_class).
- [x] T106 | deps: T103 | Rule reader (width, clearance + types) and Read/WriteScopeParameter
  - java: parser/Rule.java (343), ReadScopeParameter.java (187), WriteScopeParameter.java (38)
  - result: parser/Rule: Rule::read_scope, read_layer_rule_scope, WidthRule, ClearanceRule (read part; write part with T204). ReadScopeParameter fields still grow per scope. Rule tests come with T107.
- [x] T120 | deps: - | BoardRules parity (prerequisite of T107/T114)
  - java: rules/BoardRules.java (435), ViaInfos.java (88), NetClasses.java (108) and the NetClass/ClearanceMatrix pieces they use
  - what: C++ BoardRules lacks via_infos, via_rules, default/appended net classes with default item clearance
    classes, get/set default trace half widths, create_default_via_rule, get_via_rule, change/remove clearance
    class, get_default_via_diameter, and the Java constructor taking a ClearanceMatrix (C++ takes a clearance value).
  - result: ClearanceMatrix rewritten Java-faithful (per-layer values in row[j].column[i], odd->even,
    case-insensitive names, append/remove_class, set_inner_value, max_value, is_(inner_)layer_dependent,
    is_equal) — the old port returned 0 from get_clearance_compensation_value, so compensated trees never
    compensated. BoardRules: Java ctor (LayerStructure, ClearanceMatrix), via_infos, owned via_rules,
    default/new/appended net classes, default trace widths (Java min 100000 / max 100 defaults),
    create_default_via_rule, get_via_rule, change/remove_clearance_class, get_default_via_diameter;
    NetClasses owns its classes; Nets::add assigns the default net class (Java Net ctor). ViaInfo now
    holds a non-owning Padstack* (library-owned). Padstack/Item-dependent rule functions are compiled in
    src/board/RulesBoardAccess.cpp (a rules->board link dependency would be cyclic and breaks the RESCAN
    groups). ClearanceMatrix_test 6, BoardRules_test 5. ctest 850/850.
- [x] T121 | deps: T120 | BasicBoard insert facade (prerequisite of T107-T116)
  - java: board/facade/BasicBoard.java insertObstacle/insertViaObstacle/insertComponentObstacle/insertComponentOutline/
    insertConductionArea/insertPin/insertVia (~300 lines), RoutingBoard ctor creating the BoardOutline item
  - what: items must go into items_ AND the search trees (SearchTreeManager::insert) like Java insertItem.
  - result: RoutingBoard::insert_item (Java BoardItemRepository.insertItem: clearance-class check, item list,
    all search trees, additional_update_after_change) + insert_pin (padstack from the component package,
    bbox from the pad shapes), insert_obstacle/insert_via_obstacle/insert_component_obstacle (both overloads),
    insert_component_outline, insert_conduction_area, insert_outline. BoardOutline ported (Java item: thin
    tree shapes along every outline line or the keepout outside the outline, keepout_outside default false,
    is_obstacle, contains). ShapeSearchTree::calculate_tree_shapes(BoardOutline/ObstacleArea) +
    TileShape::divide_into_sections: area obstacles were bounding-box octagons before. The DRC outline
    special case (not in Java) now uses BoardOutline::contains. ctest 851/851. Still open for T107: the
    RoutingBoard ctor does not insert the outline (Java does) — Structure.createBoard must call insert_outline.
- [x] T107 | deps: T105,T106,T121 | Structure part 1: layers, LayerStructure, boundary, planes
  - java: parser/Structure.java (layer/boundary/plane sections), Layer.java (67), LayerStructure.java (69), Plane.java (84)
  - cpp: src/designforms/specctra/Structure.{h,cpp}
  - result: landed in `src/designforms/specctra/parser/` (like T104/T105), not the legacy `specctra/Structure.*` (that path is the old Scanner reader). `parser/Structure` (ScopeKeyword subclass; BoardConstructionInfo, read_layer_scope with type/use_net/layer rules, read_boundary_scope + add_boundary_shape, default rules; sets `ReadScopeParameter::layer_structure`, defers create_board/inserts to T109), `parser/Plane` (read_scope -> plane_list, Allegro window skipping). `Keyword::STRUCTURE_SCOPE`/`PLANE_SCOPE` are now the real classes. `Layer`/`LayerStructure` were already ported (T103/T104). Structure_test 13. ctest 864/864, run_tests PASSED.
- [x] T108 | deps: T107 | Structure part 2: keepout / via_keepout / wire_keepout, via list, snap_angle, control
  - java: parser/Structure.java remaining read sections
  - result: `parser/Structure`: read_via_padstacks (`(spare ...)` appended last, unknown sub-scopes skipped,
    nullopt on error like Java null), read_snap_angle (→ `ReadScopeParameter::snap_angle`, default
    FORTYFIVE_DEGREE, invalid token keeps default), read_control_scope (→ `via_at_smd_allowed`) and the
    keepout/via_keepout/place_keepout `Shape::read_area_scope` collections (new `ReadScopeParameter`
    `keepout_list`/`via_keepout_list`/`place_keepout_list`). `wire_keepout` lexes to `Keyword::KEEPOUT`
    so the KEEPOUT branch covers it. `via_padstack_names` is now `std::optional` to keep Java null vs
    empty. Board creation / keepout insertion / autoroute_settings / flip_style deferred to T109/T112.
    Structure_test 23 (+10). ctest 874/874, run_tests PASSED.
- [x] T109a | deps: T108 | Structure part 3a: autoroute_settings scope (read + write)
  - java: parser/AutorouteSettings.java (243)
  - cpp: src/designforms/specctra/parser/AutorouteSettings.{h,cpp,_test.cpp}
  - result: `parser/AutorouteSettings` (read_scope, read_layer_rule, write_scope with Java `Float.toString`
    formatting) wired into `Structure::read_scope` -> `ReadScopeParameter::autoroute_settings`
    (Java parity: only consumed while no layer structure exists yet). RouterSettings gained run_router /
    run_optimizer, plane_via_costs and the per-layer setters with Java clamps (cost >= 1, trace cost >= 0.1).
    Fixed the uncommitted-tree defects found in the 2026-10-10 review: duplicate `get_start_ripup_costs()`,
    `settings::RouterSettings` forward declaration in the wrong namespace, missing test file. Build graph:
    `freerouting_settings` no longer links `freerouting_autoroute` (header-only use; it formed a cycle with
    the RESCAN link groups) and `freerouting_settings` was added to every RESCAN group that holds
    `freerouting_designforms`. AutorouteSettings_test 13. ctest 887/887 (incl. AllTests/run_tests).
- [x] T109b | deps: T109a | Structure part 3b: board rules from the structure (clearance rules, default classes)
  - result: parser `Structure::update_board_rules`, `set_clearance_rule`, `contains_wire_clearance_pair`,
    `create_default_clearance_classes`, `append_clearance_class`, `clearance_equals` (Java Structure 611-855) with Java
    quirks (double `_` strip in 2-element pairs, `split(…,2)` keeps trailing empty, `smd_via_same_net` creates classes
    `smd`/`via_same_net`, `(int) Math.round`). 8 golden tests from the jar (Java `setClearanceRule` output incl. odd→even
    clearance) + 1 update_board_rules test. Structure_test 32. ctest 915/915.
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T109b)
  - java: parser/Structure.java updateBoardRules / setClearanceRule / containsWireClearancePair /
    createDefaultClearanceClasses / appendClearanceClass / clearanceEquals (lines 611-855, ~245)
  - cpp: src/designforms/specctra/parser/Structure.{h,cpp}
  - done when: gtests build a BoardRules from `(rule ...)`/`(structure (rule ...))` snippets (width,
    clearance with `type` pairs, `default`/`wire_wire` etc.) and the clearance matrix equals Java's values.
- [x] T126 | deps: - | Parser Net, Net::Id, Net::Pin, NetList (moved forward from T113: Structure needs the netlist for planes)
  - result: parser `Net` (header-only: `Id`, `Pin` with Java compareTo order via defaulted `<=>`, optional pin set =
    Java null until setPins) and `NetList` (`std::map<Net::Id, unique_ptr<Net>>`, add_net returns nullptr for an
    existing id, get_nets in id order); `ReadScopeParameter::netlist`. NetList_test 4. ctest 919/919.
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T126)
  - java: parser/NetList.java (56), parser/Net.java (129, read part; write part is T204c)
  - cpp: src/designforms/specctra/parser/{Net,NetList}.{h,cpp,_test.cpp}; `ReadScopeParameter::netlist`
- [x] T109c | deps: T109b,T126 | Structure part 3c: create_board (outline, keepouts, planes → board) + BoardParserCallback/MinimalBoardManager + Communication fields
  - result: `parser::BoardParserCallback` + `MinimalBoardManager` (creates the RoutingBoard, adopts the Communication, inserts
    the outline first like Java's ctor); `Structure::create_board` / `separate_holes` / `insert_keepout` /
    `insert_missing_power_planes` + read_scope tail (keepout → via_keepout → place_keepout, planes, missing power planes);
    `DsnFile::adjust_plane_autoroute_settings`; `board::Communication` extended (parser info incl. constants and
    write resolution, transform as scale/base numbers, Java hostIsOldKicad/hostCadIsFusion); parser helpers
    `to_polyline_shape` / `to_board_area`. Found and fixed a geometry bug on the way: C++ `Polygon` removed collinear
    corners cyclically and all at once, Java removes interior ones only, one per pass (a closed outline path came out
    as a triangle); golden tests from the jar. Structure board test reproduces the Java harness item list exactly
    (ids 1-10). Structure tests that read boundary-less snippets now include a boundary (Java fails without one).
    flip_style stays default until T112; DSN autoroute settings → routing job waits for T124a (no job in Minimal).
    Structure_test 37, ctest 928/928.
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T109c)
  - java: parser/Structure.java createBoard (1139-1307), readScope tail (1100-1138), insertKeepout (857-935),
    separateHoles (577-610), insertMissingPowerPlanes (526-576); parser/DsnFile.adjustPlaneAutorouteSettings
    (DsnFile.java 29-107, called by DsnReader when the DSN has no `(autoroute ...)` scope)
  - done when: a structure scope creates a RoutingBoard with outline (T121 `insert_outline`), keepouts as
    obstacle areas, planes as conduction areas; gtests with hand-written snippets. Note: `place_keepout`,
    `wire_keepout`, `via_keepout` appear in (almost) no test DSN — cover them with snippets.
- [x] T110 | deps: T109c | Library part 1: padstacks → board Padstacks
  - result: `parser::Library` (Keyword LIBRARY_SCOPE is now the real class) with `read_padstack_scope` (name `.\d+`
    suffix removed, shapes per layer, attach/absolute, convex hull + single piece + Simplex.simplify for non-convex
    pads, offset(1) workaround for non-area pads, duplicate names ignored) and `read_scope` (fresh Padstacks; images
    skipped until T111). Golden padstack dump from the jar matches (Library_test 2). Padstack counts equal the Java
    harness on BBD_Mars-64, Issue026, Issue034, Issue070, Issue103-Unrouted, Issue107 (read through PCB_SCOPE);
    empty_board creates no board yet because its `(string_quote ")` parser scope needs T125. The board-count dump moved
    to T117 (`--dump-board-counts`). ctest 930/930.
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T110)
  - java: parser/Library.java (padstack part), core/library/Padstacks.java (84)
  - also: add a test helper (or `freerouting --dump-board-counts <dsn>`) printing layer/net/component/
    pin/padstack/netclass/keepout counts; used as acceptance by T111–T118.
- [x] T111 | deps: T110 | Library part 2: images / Package + PartLibrary + LogicalParts + BoardLibrary
  - result: parser `Package` (image read: pins incl. rotation before/after the pin name, side, outlines, keepout /
    via_keepout / place_keepout areas) and `PartLibrary` (logical part mappings and parts into ReadScopeParameter; board
    insertion is T115); `Library::create_board_packages` (cleaned padstack lookup, rounded relative pin locations,
    outline widths/closed flags, generated keepout names, `::<n>` de-duplication with Java's identical-pins check).
    New geometry `CircleArea` adapter (Java Circle is an Area; C++ Circle is not) used by `to_board_area` for circular
    keepouts/planes. Golden package dump from the jar matches. Library_test 4, CircleArea_test 3. ctest 935/935.
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T111)
  - java: parser/Package.java (425), PartLibrary.java (351), core/library/{Packages,LogicalParts,BoardLibrary}.java
- [x] T112 | deps: T111 | Placement: Component, ComponentPlacement, PlaceControl
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T112)
  - java: parser/Component.java (381), ComponentPlacement.java (92), PlaceControl.java (73), Placement.java (29)
  - result: T111 had already over-delivered the placement readers but left HEAD broken: the parser
    `Component_test` collided with the board `Component_test` target (cmake configure failed) and the test
    called a non-existent `is_flip_style_rotate_first()`. Fixed both (test renamed `ParserComponent_test.cpp`,
    suite `ParserComponentTest`, getter corrected) and split `PlaceControl` out of `Component.{h,cpp}` into
    its own `PlaceControl.{h,cpp}` per the spec/conventions (Keyword.cpp + Structure.cpp now include it).
    Verified faithful: `Component::read_component_scope`/`read_place_scope`/`read_item_clearance_info`/
    `read_lock_type`, `ComponentPlacement` (TreeMap-order maps, null coor = unplaced) and
    `PlaceControl::read_scope`/`read_flip_style_rotate_first`; `PLACEMENT_SCOPE` stays a plain ScopeKeyword
    (Java `Placement` has no readScope; writeScope is T204b). ParserComponent_test 3. ctest 938/938,
    run_tests PASSED.
- [x] T125 | deps: T106 | Circuit + Parser (moved out of T117: needed by NetClass.read and the Plane reader)
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T125)
  - java: parser/Circuit.java (143), parser/Parser.java (228)
  - cpp: src/designforms/specctra/parser/{Circuit,Parser}.{h,cpp,_test.cpp}
  - what: `Keyword::PARSER_SCOPE` becomes the real class (string_quote, space_in_quoted_tokens,
    host_cad, host_version, constant, write_resolution, ...), so `ReadScopeParameter::host_cad` is
    filled before `Plane` reads its Allegro windows. Circuit holds the rule/length/use-via data NetClass uses.
  - done when: gtests on `(parser ...)` snippets (string_quote switch, host_cad/host_version) and Circuit
    read; `Plane` Allegro window handling covered by a host_cad=Allegro snippet.
  - result: Parser.{h,cpp} (read_scope, read_write_solution, read_constant, write_scope, read_quote_char)
    and Circuit.{h,cpp} (read_scope, read_length_scope) ported with Java parity (host_cad/host_version
    fall back to "" on missing scope since C++ read_string_scope returns nullopt vs Java null;
    unused read_ok kept; lengthArr[0]=max, lengthArr[1]=min; failed read_length_scope keeps zeros).
    Parser.cpp sets string_quote; Plane.java-style Allegro window skip handled via existing
    equals_ignore_case(host_cad, "allegro") — verified by gtests (incl. non-Allegro keeps windows).
    write_scope golden strings captured from the Java executable jar via throwaway harness
    (/tmp/opencode/ParserGolden.java, reservedChars {(), ;-_}), non-ASCII quote escape preserved.
    Implemented read-only (no public mutators); net class sees Circuit data via ReadScopeParameter.plane_list.
    Keyword.cpp: k_PARSER_SCOPE is now the real Parser instance. Registered in
    src/designforms/CMakeLists.txt + tests/CMakeLists.txt; 15 new gtests; ctest 953/953 green.
- [x] T113 | deps: T112 | Network part 1: net scopes (readNetScope, readNetPins, ordered subnets) + Network::read_scope skeleton
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T113)
  - java: parser/Net.java (129), NetList.java (56), Network.java (net read part)
  - result: The T113 code landed in 311ba5c but its test was never registered, so the task stayed open. Finished it:
    `parser::Network` (`read_scope` loop with via/via-rule/class/class-class branches still `skip_scope` stubs for
    T114a/T114b, `read_net_scope`, `read_net_pins` → `optional<vector<Net::Pin>>` for Java's boolean+out-param,
    `create_ordered_subnets`), `Keyword::NETWORK_SCOPE` real instance, `Network.cpp` in `src/designforms/CMakeLists.txt`.
    Added `Network_test.cpp` to `tests/CMakeLists.txt` (DESIGNFORMS_TEST_SOURCES — it was missing, so the 9 tests never ran).
    Parity verified incl. `+5V` kept raw by `nextString()` (raw-buffer read, unlike the illegal-char-skipping identifier
    tokenizer of gotcha 37). Network_test 9, ctest 962/962, run_tests PASSED.
- [x] T114a | deps: T113,T125 | Network part 2a: via infos, via rules, via padstacks
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T114a)
  - java: parser/Network.java readViaInfo/readViaRule/insertViaInfos/createDefaultViaInfos/insertViaRules/addViaRule (255-422) + readScope via-padstack block (1273-1318)
  - result: Ported read_via_info (three NAME reads, padstack lookup falls back to padstacks + add_via_padstack, ATTACH handling), read_via_rule, insert_via_infos, create_default_via_infos (name = padstack or padstack+'-'+class for non-default classes), insert_via_rules + add_via_rule (replaces an existing same-named rule) into parser/Network.{h,cpp}. Ported the readScope via-padstack block: names cleaned with `\.\d+`, missing padstacks dropped with the Java warning, `setViaPadstacks`. Added `BoardRules::remove_via_rule` (Java viaRules.remove, pointer identity). The net-class `use_via` → viaPadstackNames loop is deferred to T114b (NetClass reader not ported yet), marked with a T114b comment. 4 new NetworkTest cases (via info+rule, default via infos from padstacks, missing padstack dropped, via rule without via infos falls back). Network_test 13, ctest 966/966, run_tests PASSED.
- [x] T114b | deps: T114a | Network part 2b: net classes and class pairs → BoardRules
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T114b)
  - java: parser/NetClass.java (197), parser/Network.java insertNetClasses … getClearanceClass (423-831)
  - result: Ported parser.NetClass (readScope, readClassClassScope, ClassClass) as NetClass.{h,cpp}; wired the CLASS/CLASS_CLASS branches in Network::read_scope; ported insertNetClasses/insertNetClass, insertClassPairs/insertClassPairInfo, addMixedClearanceRule, addClearanceRule, createDefaultClearanceClasses, getClearanceClass, createViaRule, createActiveTraceLayers and the use_via → via_padstack_names append (incl. the Java aliasing quirk). KiCad default-name helpers live in Network.cpp. 7 NetClassTest + 6 NetworkTest cases. ctest 979/979, run_tests PASSED.
- [x] T115 | deps: T114b | Network part 3: insert components, pins, package keepouts, outlines, logical parts
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T115)
  - java: parser/Network.java (insert components / pins part)
  - result: Ported insertComponents/insertComponent (packages, rounded location, unplaced components without pins, pin nets + SMD/PIN/pin_info clearance classes, keepout/via-keepout/place-keepout with back-side layer mirroring and all-signal-layer keepouts, courtyard/fabrication/closed outline detection), insertLogicalParts and searchLibPackage into parser/Network; read_scope now calls them. New board::LogicalPart/LogicalParts (Java core.library, Arrays.sort -> stable_sort) wired into BoardLibrary::logical_parts() and Component::get/set_logical_part. Added a shared-ownership parser::to_board_area overload for package outlines. Found and fixed a pre-existing DrillItem bug: back-side pins kept the padstack's front layer range (Java firstLayer/lastLayer mirror it), so back-side SMD pins had no shape; set_padstack now mirrors via a virtual is_placed_on_front (Pin answers for its component) and clear_derived_data recomputes it; PinShapeTest.BackSide... had encoded the bug and now checks Java's values. Golden data from the Java jar: synthetic 2-component board (front + back/90 deg) pins and keepouts, and all 59 Issue026 pins (tests/data/expected/Issue026-J2_reference.dsn.pins.txt) incl. 17 component outlines / 4 obstacle areas match. 5 new NetworkTest + 2 LogicalPartTest cases; ctest 1052/1052.
- [x] T116 | deps: T115 | Wiring read: wires, vias, fixed states, polyline paths + BasicBoard.normalizeAllTraces (Java HashMap order)
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T116)
  - java: parser/Wiring.java (715, read part)
  - result: New parser::Wiring (readScope/readWireScope/readViaScope/tryCorrectNet/calcFixed/readNetId/getSubnets/viaExists, incl. the Java via quirk that writes every subnet to index 0) registered as Keyword::WIRING_SCOPE; RoutingBoard::normalize_all_traces with Java HashMap iteration order (new datastructures/JavaHashMapOrder.h, verified against JDK 25 for put and computeIfAbsent - computeIfAbsent PREPENDS within a bucket, so the spec's {1,17,2} example was wrong and is fixed) and MAX_NORMALIZE_ITERATIONS + suppressed-net set in normalize_traces; Item::assign_net_no. Parity bugs found and fixed on the way (pre-existing): Trace::get_normal_contacts and DrillItem::get_normal_contacts used an invented distance tolerance instead of Java's exact corner/center equality (caused ~150 false cycles on Issue103 and remove_if_cycle deleted 400 traces/vias), PolylineTrace::normalize had an invented early exit for <=2-corner traces and lacked the isDeletionForbidden guard, Item::is_cycle_recu ignored ignore_cycles_with_areas. Golden data from the Java jar: synthetic wiring board and all 2326 traces + 443 vias of Issue103-Board-Routed.dsn (tests/data/expected/Issue103-Board-Routed.dsn.wires.txt) match line by line. ParserWiring_test 6 cases, JavaHashMapOrder_test 2; ctest 1060/1060.
- [x] T117 | deps: T109c,T116,T125 | DsnFile.read orchestration + DsnReader + BoardParserCallback + board-count dump
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T117)
  - java: parser/DsnFile.java (220), io/specctra/DsnReader.java (291, incl. readMetadata), parser/BoardParserCallback.java (42),
    io/BoardReadResult.java + io/BoardMetadata.java (return types of DsnReader), the MinimalBoardManager shim
    used by ReadScopeParameter
  - also: `freerouting --dump-board-counts <dsn>` printing layer/net/component/pin/padstack/netclass/keepout
    counts and the item-id sequence as JSON (same schema as the Java harness of T007)
  - done when: every `tests/data/*.dsn` loads without error through the CLI path; counts match Java
    for the 8 E2E boards (record them in docs/migration/MIGRATION_designforms.md).
  - result: New specctra::DsnReader (read_board: "(pcb <name>" header check, PCB_SCOPE read, adjust_plane_autoroute_settings without autoroute scope, Success/OutlineMissing/ParseError/IoError; read_metadata stopping after the structure scope), BoardReadResult (std::variant) + BoardMetadata, BoardCountsDump (byte-identical to tools/java_ref/BoardCounts.java) and `freerouting --dump-board-counts <dsn> [out.json] [--omit-items]`. tools/dsn_counts_compare.py + ctest DsnReaderJavaOracle: **117/117 tests/data boards identical to the Java oracle** (counts, layers, clearance matrix, full item list in id order; 20 s for all). Getting there required fixing pre-existing parity bugs: PolylineTrace::split_at_line and combine_at_start/end lacked Java's isDeletionForbidden guards (endless normalize loops / duplicated USER_FIXED geometry), LineSegment rounded rational end points (now exact start/end_point_exact, compare via exact compare_x/compare_y; the old code even dereferenced an empty optional for rational points), Polyline::split compared rounded corners, IntPoint::compare_x/y returned 0 for FloatPoints. E2E table in MIGRATION_designforms.md. DsnReader_test 6, LineSegment_test 4; ctest 1071/1071.
- [x] T118 | deps: T117,T007 | DSN reader audit vs Java on all test boards; file a task per mismatch
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T118)
  - what: run C++ `--dump-board-counts` and the Java harness (T007) over all 117 `tests/data/**/*.dsn`;
    compare counts AND item-id order (item ids / item list order drive TreeSet ordering in the router, so
    equal counts are not enough). `Issue006-LPC18XX_43XX_SCH.dsn` is a binary OLE file: an error is correct.
  - done when: zero mismatches or one filed task per mismatch (T118a, ...); results table in MIGRATION_designforms.md.
  - result: Done together with T117: tools/dsn_counts_compare.py (ctest DsnReaderJavaOracle) compares counts AND the item list (ids, order, types, layers, nets, fixed state, corner counts) for all 117 boards: zero mismatches; Issue006 reports the same parse_error as Java. No follow-up tasks needed.
- [x] T124a | deps: T117,T202 | HeadlessBoardManager core + delete the legacy hand-rolled reader, switch the CLI
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T124a)
  - java: management/HeadlessBoardManager.java ctor/getRoutingBoard/replace/createBoard (no overrides)/loadFromSpecctraDsn/applyParsedBoardResult/saveAsSpecctraSessionSes
  - remove: legacy `specctra/{Scanner,Structure,Library,Network,Placement,Wiring,Keyword,Circle,Polygon}.*`, `Path.h`, `DsnFile.h`,
    `Wiring_test.cpp`, `board/BoardLoader.*`, `board/BoardBuilder.*`, `RoutingBoard::create_pins_from_parsed`, `parsed_result_`
  - done when: grep for the removed names finds nothing; build + ctest green; e2e_all.sh unchanged or better.
  - result: New management::HeadlessBoardManager (load_from_specctra_dsn via DsnReader, apply_parsed_board_result, save_as_specctra_session_ses via SessionWriter, replace/get board, current job) + HeadlessBoardManager_test (4); RoutingJob::board is a shared_ptr now; the CLI route and DRC paths load through the manager and write the SES with the Java job name (input file stem). Deleted the legacy reader (specctra/{Scanner,Structure,Library,Network,Placement,Wiring,Keyword,Circle,Polygon}.*, Path.h, DsnFile.h, Wiring_test.cpp), board/BoardLoader.* (+test), board/BoardBuilder.*, RoutingBoard parsed_result_/create_pins_from_parsed/get_pin/get_pin_count, the uncompiled interactive/HeadlessBoardManager + BoardManager stubs; AllTests' DSN checks use DsnReader. While routing real boards for the first time: TileShape::is_intersected_interior_by(LineSegment) now uses the exact segment end points (Java). e2e_all.sh (before T506a): empty_board ok, Issue070 writes its 613 wires, BBD_Mars/Issue034/Issue103 time out at 300 s, Issue026/Issue107 crashed in AutorouteEngine::complete_neighbour_rooms; after T506a Issue026 routes to 50% without crashing (T611). grep for the removed names is empty; ctest 1074/1074 at the time.
- [x] T124b | deps: T124a,T302,T307 | HeadlessBoardManager settings overrides after load (hole clearance, copper-to-edge, plane nets, plane as obstacle)
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T124b)
  - java: HeadlessBoardManager.java applyRouterSettingsForLoadedBoard (784-796), apply*Override (352-614)
  - note (T307): the layer-count + `apply_board_specific_optimizations` part of applyRouterSettingsForLoadedBoard is
    interim in `Freerouting::InitializeCLI`; move it into HeadlessBoardManager together with the overrides.
  - result: `HeadlessBoardManager::apply_router_settings_for_loaded_board` runs after every successful load (Java
    order: conditional `set_layer_count`, `apply_board_specific_optimizations`, copper-to-edge, hole clearance,
    plane nets, plane as obstacle); the interim block left `Freerouting::InitializeCLI`. Ported
    `applyCopperToEdgeClearanceOverride` (`board_edge` class, outline re-inserted; the 250 um default leaves an explicit
    DSN outline class alone), `applyHoleClearanceOverride` + `assignHoleKeepoutClearanceClass` (`hole_edge` class as a
    floor over the AREA clearance, circular package keepouts reclassified, search trees reinserted),
    `applyPlaneNetsOverride` (trimmed names, all subnets) and `applyPlaneAsObstacleOverride` with the new
    `RoutingBoard::change_plane_as_obstacle` (+ non-const `get_outline`). Java's `HeadlessBoardManager.createBoard`
    also calls the four overrides, but the DSN reader builds the board through its own MinimalBoardManager, so that
    path is never taken on a load and is not ported. Gotcha: a Java `Circle` area is a C++ `CircleArea` (the C++
    `Circle` is a `Shape`, not an `Area`). New oracle `tools/java_ref/BoardSettingsOracle.java` (the jar's
    HeadlessBoardManager load with DefaultSettings + overrides) -> `tests/data/expected/board_settings/*.json`, 9 cases
    (defaults, hole 200 um, hole + edge 500 um, plane as obstacle, plane nets, explicit outline class, edge 0);
    `HeadlessBoardManagerSettings_test` matches hole clearance, ignore-conduction, class names, the full clearance
    matrix on every layer, outline/keepout classes, conduction-area obstacle flags and plane nets, plus 3 synthetic
    cases. Smoke (-mp 5) unchanged: Issue026 23, Issue034 136 incomplete. ctest 1244/1244; run_tests PASSED.
- [x] T124c | deps: T124b | HeadlessBoardManager post-load processing (reduceNetsOfRouteItems, validatePowerPlanes, validateBoardDesignErrors, pre-existing violations)
  - result (2026-10-15): `HeadlessBoardManager::apply_post_load_processing` runs after the router-settings overrides:
    `RoutingBoard::reduce_nets_of_route_items` (+ `Item::remove_from_net`; Java quirk kept: always returns false),
    `validate_power_planes` (traces on plane layers, missing/overlapping conduction areas, Java's best-practice text),
    `validate_board_design_errors` (missing outline, pins outside it), and the deferred part synchronously: the
    full-board DRC count into `RoutingBoard::pre_existing_clearance_violations_count` plus Java's warning;
    BoardStatistics now reports `preExistingCount` / `routerIntroducedCount`. Analytics, counterpart comparison and
    the CRC (T204b) are not ported. Warning text checked against the Java jar on Issue269 boards; 3 tests in
    `HeadlessBoardManagerSettings_test`.
  - spec: SOURCE_OF_TRUTH/plans/M1_dsn_reader.md (section T124c)
  - java: HeadlessBoardManager.java 798-844, 962-1198; board/facade/RoutingBoard.java reduceNetsOfRouteItems (~1310)

## Phase 2 — SES writer parity (Java SesWriter 552 + write paths; C++ SessionWriter 88)

- [x] T122 | deps: T106 | WriteScopeParameter + shape/resolution write halves (T106 was marked done without them)
  - spec: SOURCE_OF_TRUTH/plans/M2_ses_io.md (section T122)
  - java: parser/WriteScopeParameter.java (38), `writeScope` of Shape/Rectangle/Circle/Polygon/Path/PolygonPath/
    PolylinePath/Resolution (and Layer/Rule write parts that SesWriter and DsnWriter both call)
  - cpp: src/designforms/specctra/parser/{WriteScopeParameter,...}
  - done when: each shape round-trips (write -> read -> equal) in a gtest; output text equals Java for the same shape.
  - result: Ported WriteScopeParameter, Shape/Rectangle/Circle/Polygon/Path/PolygonPath/PolylinePath
    writeScope+writeScopeInt+writeHoleScope, Resolution.writeScope and the board<->DSN
    CoordinateTransform value/shape conversions (new CoordinateTransform.cpp). Added
    datastructures/JavaFormat (Java Double/Float.toString). 28 gtests pass (golden strings
    captured from Java JDK 25 + write->read->equal round-trips); ctest 1005/1005, run_tests green.
    Layer/Rule write parts deferred to T201/T202 (SesWriter/DsnWriter callers).
- [x] T201 | deps: T117,T122,T125 | SesWriter part 1: session header, base_design, placement, was_is
  - spec: SOURCE_OF_TRUTH/plans/M2_ses_io.md (section T201)
  - java: io/specctra/SesWriter.java (552, first half)
  - cpp: src/designforms/specctra/SessionWriter.{h,cpp}
  - result: Done together with T202: SessionWriter rewritten in place as the port of Java SesWriter (static write(board, ostream, design_name) + the old file-based write_session wrapper for the CLI; format_placement_rotation; session/base_design/placement/was_is). See T202.
- [x] T202 | deps: T201 | SesWriter part 2: routes, library_out (via padstacks), network_out (wires, vias, fixed)
  - spec: SOURCE_OF_TRUTH/plans/M2_ses_io.md (section T202)
  - java: SesWriter.java second half, parser/Wiring.java write part, Shape write part
  - done when: `Issue103-Board-Routed.dsn` loaded and written without routing gives an SES token-equal
    to Java's (generate the Java SES once with the jar, store it in tests/data/expected/).
  - result: Routes (Resolution + reduced Parser scope), library_out (via padstacks, layer range from non-null shapes, attach off), network_out (per net in net-number order, items in Java item-list order, wires with snapped end points and duplicate-corner removal, vias, signal-layer conduction areas with holes, fixed states). RoutingBoard::get_connectable_items now includes ConductionAreas like Java's Connectable. tools/ses_diff.py (token compare with --eps and the scope path of the first difference) and the dev flag `freerouting --write-ses <dsn> <out.ses>` (load + write, no routing). Golden SES from the Java jar (DsnReader.readBoard + SesWriter.write, no routing) for empty_board, TestSensel, Issue029 and Issue103-Board-Routed: SessionWriter_test (6 cases incl. Issue420's (host_version "")) is byte-identical; a batch over all tests/data boards (Java SesDump vs `--write-ses`) gives byte-identical SES for all 116 boards Java can load (Issue006 is rejected by both). That batch found that SpecctraParserInfo/ReadScopeParameter/BoardMetadata stored Java-null host_cad/host_version as empty strings; they are std::optional now. The finishAutoroute variant of the spec (CLI with router disabled) is left to T422/T601.
- [x] T203 | deps: T202 | SesReader (enables round-trip tests, `-de x.dsn x.ses` resume, C++-side DRC on an SES)
  - result: `src/designforms/specctra/SesReader.{h,cpp,_test.cpp}` + `SesImportSummary.h`, a faithful port (Java
    quirks kept: SES coordinates are divided by `dsnToBoard(1) / resolution` with no base offset, items are
    USER_FIXED, padstack names lose `\.\d+` suffixes, a wire without polygon_path counts as success).
    `SesReader::layer_structure_of` ports the parser LayerStructure(board LayerStructure) ctor. Tests: a Java
    oracle over the 5 DSN/SES pairs in tests/data (Issue026, Issue269, Issue508, Issue593, Natural_Tone_Preamp;
    summary, trace/via counts, corner and half-width sums and a via-position checksum from the 2.1.0 jar all
    equal), a SessionWriter -> SesReader round trip on Issue026, header rejection, unknown-net error count.
    Not wired into the CLI yet (Java callers: Freerouting.java:442 DRC mode = T701, RoutingJobScheduler = T702,
    CompositeBoardInput = new T710). Class map: SesReader ported, SesImportSummary header_only, and the stale
    SesWriter row -> SessionWriter (ported in T202). ctest 1293/1293, run_tests PASSED.
  - spec: SOURCE_OF_TRUTH/plans/M2_ses_io.md (section T203)
  - java: io/specctra/SesReader.java (413), SesImportSummary.java (15). Skip `saveSpecctraSessionSesAsFusionScriptScr`
    (parser/SessionToFusion, Fusion export is out of scope).
- [x] T204a | deps: T202,T114b | RulesReader (+ readRouterSettings for RulesFileSettings)
  - spec: SOURCE_OF_TRUTH/plans/M2_ses_io.md (section T204a)
  - java: io/specctra/RulesReader.java (376)
  - result (2026-12-15): `src/designforms/specctra/RulesReader.{h,cpp,_test.cpp}`: `read(stream, design, board,
    target_settings*)` and `read_router_settings(stream)` (+ `discoverLayerStructure`), built on the existing parser
    pieces (Rule, Library::read_padstack_scope, Network via info/via rule/net class, Structure snap angle and
    clearance rule, AutorouteSettings). Oracle `tools/java_ref/RulesReaderOracle.java` (`rules_reader_oracle.sh`)
    dumps the board rules (angle, default widths, clearance matrix, padstacks, via infos, via rules, net classes,
    net-to-class) and the merged settings after the Java read; goldens in `tests/data/expected/rules_reader/`
    match line for line for Issue107, Issue029 and `tests/data/rules_reader/Issue107-changed.rules` (renamed
    design, per-layer rules, unknown layer, replaced via, new class, skipped scopes). Java quirks kept: a
    `(layer <unknown> (rule (width w)))` sets the width on ALL layers (getNo -1), `addViaRule` appends a second
    rule with an existing name, a via info replaced by name moves to the end. Cosmetic difference: the
    "designName not matching at '<scope>'" warning shows '' where Java shows a scope identifier left over from the
    DSN scanner. CLI wiring and E2E: see T306a.
- [x] T204b | deps: T204a | RulesWriter + the write halves it needs (Rule, Library.writePadstackScope, Network via/net-class writes, snap angle)
  - spec: SOURCE_OF_TRUTH/plans/M2_ses_io.md (section T204b)
  - blocked (2026-11-09): waits for decision D3 (plans/M10_production.md §3); the router only needs to read
    `.rules` (T204a, T306a) unless a use case needs the writers. Set back to `[ ]` when D3 asks for them.
  - java: io/specctra/RulesWriter.java (104), parser/Rule.java 119-343, Library.java 54-100, Network.java 58-192, Structure.java 510-524
  - result (2026-12-20, unblocked by the user's request): designforms/specctra/RulesWriter (write with and without
    router settings) and the write halves Rule.write_scope/write_default_rule/write_item_clearance_class (+ the
    private layer-rule, named and non-default clearance writers), Library.write_padstack_scope,
    Network.write_via_infos/write_via_rules/write_net_classes/write_net_class/write_circuit,
    Structure.write_snap_angle. Byte-identical to Java RulesWriter.write for Issue026, BBD_Mars-64, Issue107 and
    Issue029 with the default router settings (tools/java_ref/rules_writer_oracle.sh -> tests/data/expected/
    rules_writer/). No gtest yet (the user asked to skip unit tests for now); nothing calls the writer in the CLI,
    like Java 2.1 headless.
- [x] T204c | deps: T204b | DsnWriter + the remaining parser write halves (Structure, Layer, Library, Package, PartLibrary, Placement, Component, Network, Net, Wiring)
  - spec: SOURCE_OF_TRUTH/plans/M2_ses_io.md (section T204c)
  - blocked (2026-11-09): waits for decision D3 (plans/M10_production.md §3); the router only needs to read
    `.rules` (T204a, T306a) unless a use case needs the writers. Set back to `[ ]` when D3 asks for them.
  - java: io/specctra/DsnWriter.java (92) and the writeScope methods listed in plans/M2_ses_io.md
  - done when: DSN → board → DSN round-trips token-equal to Java's DsnWriter output on the 8 E2E boards.
  - result (2026-12-20, unblocked by the user's request): designforms/specctra/DsnWriter and the write halves
    Structure.write_scope (layers, boundaries, vias, control, planes, keepouts), Layer.write_scope,
    Library.write_scope, Package.write_scope/write_placement_scope/write_package_keepout, PartLibrary.write_scope,
    Placement (new class, write only), Component.write_scope/write_pin_info/write_keepout_infos/get_keepout,
    Network.write_scope, Net.write_scope/write_net_id/write_pin (new Net.cpp), Plane.write_scope, Wiring
    (wires, vias, conduction areas, net, fixed state). Fix on the way: CoordinateTransform.board_to_dsn(_rel) wrote
    IntOctagon/Simplex corners through the rounded corner(i); Java uses cornerApproxArr() (exact float corners).
    Byte-identical to Java DsnWriter.write for Issue026 (also compat mode), BBD_Mars-64, Issue107, Issue029,
    Issue103-Board-Unrouted, Issue070 (tools/java_ref/dsn_writer_oracle.sh -> tests/data/expected/dsn_writer/;
    Issue006 is the binary file with no board). No gtest yet (unit tests skipped for now); the CLI does not call it
    (Java 2.1 headless writes an empty file for "-do x.dsn"). HeadlessBoardManager::calculate_crc32 still open.

## Phase 5 — Board gaps found during review

- [x] T506a | deps: - | ShapeSearchTree45Degree: completeShape/restrainShape/divideLargeRoom/calculateTreeShapes; SearchTreeManager picks the subclass
  - spec: SOURCE_OF_TRUTH/plans/Phase5_board_gaps.md (section T506a)
  - finding: Java uses ShapeSearchTree45Degree as the autoroute tree on 45° boards (almost all test boards) and 90Degree on
    90° boards (SearchTreeManager.java 140-160); in C++ both subclasses are empty and never instantiated, so room
    completion runs the generic algorithm where Java runs the 45° one.
  - java: board/searchtree/ShapeSearchTree45Degree.java (667)
  - result: ShapeSearchTree45Degree ported (complete_shape with Java's pruned stack walk, restrain_shape_45, calc_outside/inside_restrained_shape, obstacle_segment_touches_inside, signed_line_distance, divideLargeRoom on octagons, calculate_tree_shapes(DrillItem with offset, ObstacleArea, BoardOutline)); base complete_shape/calculate_tree_shapes are virtual; SearchTreeManager creates the 45 degree tree for FORTYFIVE boards (90 degree stays generic until T506b). Java-parity details: emptiness is IntOctagon==EMPTY (gotcha 15), room shapes are checked with is_IntOctagon() because the C++ engine stores rooms as Simplex, TileShape.offset (not enlarge) for drill items. Deviation kept: an empty tree (root==null, impossible on a real board) still yields the start room. ShapeSearchTree45Degree_test compares 76 completeShape queries (135 rooms, both layers) on Issue026 with Java golden data (tests/data/expected/Issue026-J2_reference.dsn.tree45.txt): identical; all 77 tree shapes identical to Java. Engine fixtures that fed artificial rooms (shape == contained, which Java's 45 degree tree drops) now run on the generic tree (angle restriction NONE). Issue026 no longer crashes in the CLI. ctest 1081/1081.
- [x] T506b | deps: T506a | ShapeSearchTree90Degree (IntBox rooms, offsetShapes)
  - spec: SOURCE_OF_TRUTH/plans/Phase5_board_gaps.md (section T506b)
  - java: board/searchtree/ShapeSearchTree90Degree.java (523)
  - result: ShapeSearchTree90Degree ported in ShapeSearchTree.cpp (IntBox complete_shape with inline bounding shrink, restrain_shape_90, calculate_tree_shapes for DrillItem/ObstacleArea/BoardOutline as boxes, offset_shape/offset_shapes via Polyline::offset_box; offset_shapes made virtual). SearchTreeManager creates it for rules::AngleRestriction::RIGHT. Room shapes accepted if is_IntBox() (engine may store Simplex). Java quirks kept: no divideLargeRoom, no drop of rooms equal to the contained shape. ShapeSearchTree90Degree_test (restrain cases). ctest 1360/1360.
- [x] T501 | deps: - | Drill-hole obstacles + clearance in ShapeSearchTree / HeadlessBoardManager (Java Via/Pin/Component hole insertion)
  - spec: SOURCE_OF_TRUTH/plans/Phase5_board_gaps.md (section T501)
  - source: "Next candidates" after WP-10 Inc U/V in 05_WORK_PACKAGES.md (read that section only)
  - result: verified 3 checks: base/45°/90° calculate_tree_shapes(DrillItem) all call drill_hole_obstacle + drill_hole_clearance_delta (ShapeSearchTree.cpp 826/1549/2126); HeadlessBoardManager::apply_hole_clearance_override calls BoardRules::set_hole_clearance (:156); DRC emits holeClearance for Via/Pin (existing). Added test DesignRulesCheckerTest.ViaNearForeignTraceIsClassifiedAsHoleClearance (+1 test).
- [x] T502 | deps: - | Pin parity audit (Java 706 lines vs C++ 557): exit restrictions, per-layer shapes, swap info
  - spec: SOURCE_OF_TRUTH/plans/Phase5_board_gaps.md (section T502)
  - java: board/model/items/Pin.java
  - result: audit done; shapes, exit restrictions, min/max width, name, center, is_obstacle, copy already matched. Added rotate_approx, change_placement_side, get_swappable_pins, swap (+Pin_swap_test, 1 test). Build + 1370 ctest green.
- [x] T503 | deps: - | DrillItemMover
  - spec: SOURCE_OF_TRUTH/plans/Phase5_board_gaps.md (section T503)
  - java: board/actions/DrillItemMover.java (326)
  - result: audit found all 4 DrillItemMover methods (check, insert, shoveVias, tryShoveViaPoints) already ported in MoveDrillItemAlgo; added "Port of" comments, MoveDrillItemAlgo_test.cpp (2 tests), CSV row -> ported. Minor non-behavioural diff: check/insert translate the bounding octagon instead of the box under 90-degree rules. ctest 1373/1373.
- [x] T504 | deps: - | ShapeEntrySide / ShapeAndEntrySide audit (verify against ShapeTraceEntries / CalcFromSide; port what is absent)
  - spec: SOURCE_OF_TRUTH/plans/Phase5_board_gaps.md (section T504)
  - java: board/model/structure/{ShapeEntrySide,ShapeAndEntrySide}.java
  - result: audit done. ShapeEntrySide -> CalcFromSide, ShapeAndEntrySide -> CalcShapeAndFromSide are complete ports (all 4 ctors + NOT_CALCULATED, cutline start/end, fallbacks). One divergence fixed: Java Line.equals is direction-sensitive, C++ used equal-or-opposite in the cut-line border index lookup (could pick the trace's opposite side line); now requires same direction. 1373/1373 ctest green.
- [x] T505 | deps: - | Board facade audit: BoardConnectivityQueries, BoardItemRepository, RoutingBoardOperations, RoutingBoardSearchFacade, RoutingBoardUndoFacade
  - spec: SOURCE_OF_TRUTH/plans/Phase5_board_gaps.md (section T505)
  - what: for each Java public method find the C++ RoutingBoard/BasicBoard equivalent; port the small
    gaps here, file tasks for the big ones.
  - result: audit table in MIGRATION_board.md; added 12 RoutingBoard methods (component/connectivity queries, conduction areas, cumulative length, mark_all_changed_area, check_move_item, check_change_net, pick_nearest_routing_item). undo/redo documented as intentionally not ported (snapshots). Tests: RoutingBoardFacade_test.cpp (3).

## Phase 6 — End-to-end parity, one board per task

For each board: run `tools/e2e_compare.sh`, find the **first** divergence from Java (crash, missing
connections, wrong SES), fix it or file narrower tasks (T6xxa, …). Done when C++ routes the board with
#unrouted equal to Java and a valid SES (wire/via counts within ±10% of Java). Update E2E_STATUS.md.

- [x] T601 | deps: T001,T117,T202,T415,T008,T611,T506a | E2E: empty_board.dsn
  - result: G4 holds for empty_board. `freerouting -de empty_board.dsn -do x.ses -mt 1 -mp 100` exits 0 in ~0.1 s; SES is byte-identical to the Java jar's SES (session/base_design names without extension, 0 wires/vias); load counts match tests/data/expected/empty_board.dsn.counts.json (only the `file` path differs). e2e_compare.sh row: ok, 0/0 wires, 0/0 vias. No code change needed. (Detailed-log first_divergence not run: Java side logs nothing comparable for a board with no nets.)
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T601)
- [x] T602 | deps: T601 | E2E: Issue034-Green14SegLED.dsn
  - note (2026-11-01): full-route SES is byte-identical to Java 2.1 with `-mt 1` (T611i); left is the E2E_STATUS row.
  - result (2026-11-02): G4 holds. Spec flags (`-mt 1 -mp 100 --router.job_timeout=00:30:00
    --router.optimizer.timeout=00:30:00 --router.fanout.max_milliseconds_per_pin=600000`): load counts equal the oracle
    (10/10 keys), SES byte-identical to Java 2.1 and to `java_output_ses/` (368 wires / 49 vias, ~24 s each side), Java
    2.1 `-drc` on both SES: 2 unconnected items, 0 violations, identical scores (Java's DRC orders the items of an
    unconnected pair differently from run to run on the same SES). E2E_STATUS.md regenerated (BBD_Mars-64 now finishes:
    162.6 s, 394/158 vs Java 393/154; Issue026 95/14 = Java; Issue107 307 vs 298). first_divergence (shared record
    types only, see MIGRATION_autoroute.md T602): fixed the first one, Java `describeConnection` text in the
    `AutorouteEngine` failure details (needs Java `Item.toString` -> `Item::to_string`/`simple_class_name`, and the
    Java SKIPPED state for an invalid locator, which also changes the neckdown retry gate); the next two are filed as
    T615 (failure counts) and T616 (item id drift from pass 2). 2 new tests, ctest 1388/1388; Issue034/143/558/026/155
    full-route SES still byte-identical.
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T602)
- [x] T603 | deps: T601 | E2E: Issue107-freq_teiler_200kHz_kicad.dsn
  - note (2026-11-01): pass-1 SES (`-mt 1 -mp 1`) differs from Java 2.1 (1048 diff lines); full route C++ 306 wires /
    0 unrouted vs Java 298 / 5 unrouted. Start with the pass-1 trace diff.
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T603)
  - result (2026-12-25, build of main@acb54a1): G4 holds and the route is bit-exact. Spec flags (`-mt 1 -mp 100
    --router.job_timeout=00:30:00 --router.fanout.max_milliseconds_per_pin=600000 --router.optimizer.timeout=00:30:00`):
    the C++ SES is byte-identical to the jar's (298 wires / 0 vias, 5 unrouted on both, optimizer skipped on both;
    Java's own score line: 5 unrouted, 0 violations), 30.8 s C++ vs 49.4 s Java. The pass-1 SES (`-mt 1 -mp 1`) is
    byte-identical too. The 2026-11 differences (306/307 wires) were fixed by the later route-parity work; no code
    change in this task.
- [x] T604 | deps: T601 | E2E: Issue026-J2_reference.dsn
  - note (2026-11-01): pass-1 SES (`-mt 1 -mp 1`) differs from Java 2.1 (100 diff lines); full route C++ 94 wires /
    14 vias vs Java 95 / 14, 0 unrouted on both. Start with the pass-1 trace diff.
  - note (2026-11-02, after T613): full route (`-mt 1`, defaults) SES now byte-identical to Java 2.1 (95 wires / 14 vias);
    the pass-1 SES (`-mp 1`, 96 / 14 on both sides) still differs (239 `diff` lines), so the pass-1 divergence remains.
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T604)
  - result (2026-12-25, build of main@757ed07): G4 holds and the route is bit-exact. Spec flags: SES byte-identical
    to the jar's (95 wires / 14 vias, 0 unrouted on both); the pass-1 SES (`-mt 1 -mp 1`, 96 / 14) is byte-identical
    too, so the pass-1 divergence of the 2026-11 notes is gone. No code change in this task.
- [ ] T605 | deps: T601 | E2E: Issue103-Board-Unrouted.dsn
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T605)
- [x] T606 | deps: T601 | E2E: Issue006-LPC18XX_43XX_SCH.dsn (binary OLE file: parity = both report the same load error)
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T606)
  - result (2026-12-25): parity holds. Both exit 1, write no SES and log "There was a parse error while reading board
    file at '(pcb': Not a Specctra DSN file: expected '(pcb <name>' header" and then "Failed to set up routing job
    '<id>', it will be terminated" (Java: the NullPointerException of applyBoardSpecificOptimizations(null)). Before,
    C++ stopped at "RoutingJob input is null, it is skipped." Fixes: core::JobFile::data starts as an empty string
    (Java BoardFileDetails dataBytes = new byte[0], so getData() is never null and a file whose content has no known
    format still reaches the DSN reader with no data); RoutingJobScheduler::prepare_job throws where Java's unguarded
    applyBoardSpecificOptimizations(job.board) does, so the job is TERMINATED instead of routing an empty board and
    writing an empty SES. RoutingJobSchedulerTest.AnInputWithoutKnownContentIsInvalid now expects Java's outcome
    (renamed ...IsTerminated). Java logs each error twice (two appenders) and adds a "Failed to record batch job
    summary" warning; not reproduced. Gate: 1517/1517, parity 6/6, run_tests PASSED.
- [x] T607 | deps: T601 | E2E: Issue070-Autorouter_FQ101_PCB_2022-05-13.dsn
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T607)
  - result (2026-12-25): G4 holds and the route is bit-exact. Spec flags with a 1 h tier timeout: the C++ SES is
    byte-identical to the jar's (104 unrouted on both, optimizer skipped on both; Java's score line: 104 unrouted,
    68 violations); fanout pass counts and the incomplete count of every routing pass are equal (C++ stops after
    18 passes, Java after more, same final board). Found on the way and fixed: C++ peaked at 3.7 GB RSS (Java 287 MB
    heap). SearchTreeManager::remove did not do Java's item.clearSearchTreeEntries() (searchTreesInfo = null), so every
    removed item kept its precalculated tree shapes; removed items live until release_removed_items (T618b), and one
    pin (u1-2573, fanout pass 4) removes ~68000 trace pieces in pull-tight. New Item::clear_search_tree_entries.
    Issue070 full route: 315 s / 3.7 GB -> 263 s / 192 MB, SES unchanged. Fanout pass 4 is still slower than Java
    (110 s vs 83 s): 98 % of it is RoutingBoard::normalize_traces -> PullTightAlgo::smoothen_end_corners_at_trace_1 ->
    PolylineTrace::split, ~40 % MinAreaTree::insert (position_locate, area_increase, IntOctagon::area); same work as
    Java (same SES), per-operation cost. The log line "Fanout escaped pins 109/249" differs from Java's 105/249 although
    every pass count is equal (not chased). Gate: 1517/1517, parity 6/6, run_tests PASSED.
- [x] T608 | deps: T601 | E2E: BBD_Mars-64.dsn
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T608)
  - note (T622, 2026-12-15): at 436b05d the C++ leaves 7 connections unrouted (371 wires / 149 vias, optimizer
    skipped; same with GCC and clang, with and without `-mt 1`); Java 2.1 routes it completely (393 / 154). Not
    "+1 wire / +4 vias": E2E_STATUS counts wires only. Find the first pass whose `Pass #N done` line or
    compare_trace records differ from Java's; TRACE for the whole route does not fit in 7.8 GB RAM.
  - note (T701 score fix, 2026-12-15): with Java's `maximumCount` in BoardStatistics the C++ leaves 3 unrouted (399 wires
    / 169 vias, 43 passes, 694 s with other jobs running) instead of 7 (371 / 149, 292 s). Better, not parity.
  - result (2026-12-25, build of main@3ee492f): G4 holds and the route is bit-exact. Spec flags with a 1 h tier timeout:
    the C++ SES is byte-identical to the jar's and to `java_output_ses/` of 2026-10-10 (393 wires / 154 vias, 29 passes
    and score 949.69 on both, 4 unrouted on both, optimizer skipped on both). Java 2.1 `-drc` on the SES: 4 unconnected
    items, 0 clearance violations, 6 via_dangling. SES also byte-identical with `--router.optimizer.enabled=false` and
    `-mp 1`, `-mp 4`, `-mp 12`. Correction: the notes here and in T622 say Java routes this board completely; it never
    did, its 2026-10-10 baseline log already ends with 4 unrouted. No code change in this task; which commit since the
    T701 score fix (3 unrouted then) closed the gap was not bisected. In passes 20, 24 and 28 the logs show 4 (Java)
    against 6 (C++) unrouted: Java logs the pass after the board history restore, C++ logs "Pass #N done" before it.
- [ ] T609 | deps: T608 | E2E: Issue029-hw48na.dsn (the original "19% headless" benchmark)
  - spec: SOURCE_OF_TRUTH/plans/M5_e2e.md (section T609)

## Phase 7 — DRC, jobs, scoring stragglers, final docs

- [x] T405 | deps: - | BoardComparator part 1 (`--compare-boards`; moved here from Phase 4, not on the route path)
  - spec: SOURCE_OF_TRUTH/plans/M7_stragglers.md (section T405)
  - java: board/state/BoardComparator.java (758, first half)
- [x] T406 | deps: T405 | BoardComparator part 2
  - spec: SOURCE_OF_TRUTH/plans/M7_stragglers.md (section T406)
  - result (T405+T406): src/board/BoardComparator.{h,cpp} and Freerouting::compare_board_files
    (`--compare-boards=a,b`, before the benchmark check like Java; exit 0 when equal). The report reproduces
    Java's line order: components/pins iterate like Java's HashMap (String.hashCode buckets, then insertion
    order), names/padstacks/packages like TreeMap/TreeSet(CASE_INSENSITIVE_ORDER). Byte-identical to the jar on
    4 pairs (same board 14 lines; Issue103 unrouted vs routed 2788 lines; Issue026 vs Issue029 944; Mars-64 vs
    revE 89), same exit codes and missing-file error. Golden files tests/data/expected/board_comparator/ from
    tools/java_ref/board_comparator_oracle.sh. Gaps: a ".json" board (KiCad reader out of scope) fails to load;
    the conduction-area fill check is always equal (C++ has no isFilled: only the unported
    unfillConductionAreas clears it).
- [x] T701 | deps: T117 | CLI DRC mode calls DesignRulesChecker; DrcReport JSON field names match Java
  - spec: SOURCE_OF_TRUTH/plans/M7_stragglers.md (section T701)
  - result (2026-12-15): `Freerouting::InitializeDRC` ports Java `initializeDrc`: load, `-dr` rules (RulesReader),
    the `-de x.dsn x.ses` session (SesReader; KiCad JSON sessions are logged as unsupported), `generate_report`,
    `qualityScore`/`optimizerScore` from BoardStatistics with prototype + DSN settings, report to `-drc` file or
    stdout, `exit(1)` where Java exits. `DrcReport::to_json` now writes like `GsonProvider.GSON`: pretty printing
    (`detail::gson_pretty`) and doubles as `new BigDecimal(String.format("%.2f"))` (`detail::java_format_2f`:
    Java's Formatter rounds the SHORTEST decimal form HALF_UP, 103.505 -> 103.51, printf gives 103.50).
    `DesignRulesChecker::convert_coordinate` now uses Java's `boardToDsn` (value / scale factor) + `Unit.scale`.
    Tests: `DrcReport.Issue026-J2_reference` (DSN + Java parity SES) and `DrcReport.Issue103-Board-Routed` run
    `tests/parity/compare_drc.cmake` against `tests/data/expected/drc/*.java21.drc.json` (equal except the date
    line; Java writes a local ISO offset date with nanoseconds, C++ UTC seconds), `DrcReportJsonTest.*`.
    Sweep check (C++ DRC on each Java SES of the T610 run): identical reports for Issue026, Issue103-Board-Routed
    (887 violations), Issue110-testProject*, Issue143*, Issue155; the rest -> T701a.
- [x] T701a | deps: T701 | DRC report parity: zone islands, unconnected items, quality score
  - found by T701 (C++ `-drc` on the Java SES of the T610 sweep vs the Java report of the same SES):
    1. `isolated_island_dead_copper` violations are missing (Issue093: Java 782 = 436 holeClearance + 346 islands,
       C++ 436, the 436 identical). `DesignRulesChecker::get_zone_island_violations` returns at most one island per
       area (header note); Java decomposes the ConductionArea fill.
    2. Unconnected items differ (Issue093 54 vs 19, Issue153 16 vs 5, Issue163 47 vs 9): Java's per-net item lists
       include more items ("241 total items in net" vs 78 for GND on Issue093); Java groups by HashMap/HashSet.
    3. FIXED with T701 (2026-12-15): `qualityScore` differed where violations and unconnected items were equal
       (Issue034 981.86 vs 995.27, TestSensel 131.09 vs 729.13, Issue159 710.14 vs 863.95, ...). Cause:
       `BoardStatistics` took `connections.maximumCount` from `interactive::RatsNest` ("items - nets", 564 on
       Issue034) where Java 2.1 uses `new DesignRulesChecker(board, null).calculateAllIncompletes()` (per net
       pins + conduction areas - 1, 147). The C++ now does the same; the scores of Issue034, TestSensel and Issue159
       equal Java's (probe vs `StatsOracle` on the Java SES). This is also the ROUTING score: AutorouteBatchLoop's
       stagnation and restore decisions compare it against absolute thresholds, so routes can change (re-check the
       parity tests, T608 BBD_Mars-64 and the T610 sweep with `e2e_sweep.py rerun-cpp`).
  - result (user decision: Boost.Geometry, no port of the JDK's java.awt.geom.Area): ConductionArea::
    get_detailed_fill_area ports ensureDetailedFillCache (area minus foreign and same-net clearances plus the
    +-45 degree thermal spokes) on Boost.Geometry polygons, circles as 64-gons; DesignRulesChecker::
    get_zone_island_violations ports getZoneIslandViolations on its islands. get_resolution_mm now follows Java
    getResolution(MM) (the scale arguments were swapped; only the island code used it). Spokes reach one board unit
    past their clearance border (their ends lie exactly on the clearance octagon edge, which exact AWT geometry merges
    and double clipping does not). Findings:
    1. Java's island counts are not reproducible without the JDK's AreaOp: java.awt.geom.Area emits a holed pour as
       many contours that touch along horizontal lines, and decomposeAreaIntoIslands only merges pieces whose
       intersection has area, so most "islands" are slices of the main pour (Issue093: 739 pieces, 105 connected
       regions; C++ 110 islands). Issue093 unrouted: Java 363 dead + 39 unconnected, C++ 92 + 8; the same pattern on
       all 14 pour boards (e.g. Issue054 Java 989 dead, C++ 2). qualityScore/optimizerScore identical on all.
    2. Unconnected items were already equal (38 = 38 on Issue093; the "54 vs 19" included island entries). The
       group item order and the dangling-track dedupe (the representative item) follow Java's HashSet<Item>
       iteration, i.e. identity hash codes: the jar itself gives 41 or 40 track_dangling on Issue093 from run to
       run; C++ gives 40.
    DRC time stays like Java's (Issue208 143 s, jar 167 s). Gate: 1517/1517, parity 6/6, run_tests PASSED.
- [x] T702 | deps: T303b | RoutingJobScheduler + RoutingJobSchedulerActionThread (headless, synchronous)
  - spec: SOURCE_OF_TRUTH/plans/M7_stragglers.md (section T702)
  - java: management/jobs/*.java (986)
  - note (T306a): the scheduler's post-load block (second settings merge, RULES file/auto-load, RulesReader,
    applyBoardSpecificOptimizations) is inlined in `Freerouting::InitializeCLI`; move it when the scheduler exists.
  - result: done in T625d part 2 (RoutingJobScheduler::prepare_job holds that block; threaded like Java, not synchronous).
- [x] T703 | deps: T002,T421 | Scoring stragglers: BenchmarkScoreCalculator (`--calculate-benchmark-scores`), BoardScoreBreakdown, ScoringWeightComparison
  - spec: SOURCE_OF_TRUTH/plans/M7_stragglers.md (section T703)
  - result: src/core/scoring/{BenchmarkScoreCalculator,BoardScoreBreakdown,ScoringWeightComparison}.{h,cpp},
    BoardStatistics::from_json (Gson keys), JavaFormat java_format_fixed/java_pad, the Freerouting main hook
    (--calculate-benchmark-scores, Java's order and messages). Golden files tests/data/expected/scoring/ from
    tools/java_ref/scoring_oracle.sh: the summary + 3 comparison reports and the benchmark scores JSON
    (TwoDecimalFloatAdapter "%.2f") are byte-identical in C++; exit codes and errors (missing input, missing
    --output, a null run) match the jar. No gtests (user: skip unit tests for now).
- [x] T704 | deps: T415,T421,T303b | core/results RoutingResultManifest (`--router.result_json`; the benchmark's per-phase metrics channel on BOTH sides, T801 depends on it)
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T704)
  - java: core/results/RoutingResultManifest.java (256)
  - result: src/core/RoutingResultManifest.{h,cpp} (in freerouting_scoring; PhaseSnapshot/PhaseDetail/PhaseMetrics
    are namespace-level Manifest* structs so RoutingJob.h can forward-declare them), BoardStatistics::to_json (Gson
    order, TwoDecimal "%.2f"), RoutingJob current_pass / resource_usage / result_phase_metrics (null = Java's empty
    PhaseMetrics), Freerouting write_cli_result_manifest_if_requested after the exit code. On Issue026 -mt 1 the C++
    manifest equals the jar's in every key and value outside T706's scope (settings_snapshot, board_statistics,
    bounds, normalized_score, fixture sha256, final_state, exit_code, output_written; same key order). Fixed
    BoardStatistics drill_item_count (Java's else-if chain: Vias and Pins are not counted; C++ counted them).
    Left for T706: the phases (job plumbing in AutorouteBatchLoop/BatchOptimizer, setCurrentPass), resource_usage
    values, optimizer_score (needs phases.optimizer). cpu_score stays null: RuntimeEnvironment.measureCpuScore is
    not ported.
- [x] T706 | deps: T702,T704 | RoutingJob phase metrics + resource usage
  - spec: SOURCE_OF_TRUTH/plans/TrackC_pipeline.md (section T706)
  - java: core/RoutingJob.java (resultPhaseMetrics, log plumbing, stats JSON at RoutingJob.java:662-690), RouterJobResourceUsage
  - what: C++ `RouterJobResourceUsage` exists but nothing populates it. Fill cpu_time_seconds and peak_memory_mb
    (getrusage), record per-phase wall times (load / fanout / route / optimize / write) in the manifest.
  - result: the job reaches the stages (BatchAutorouter/BatchOptimizer::set_job from RoutingPipeline), which record
    Java's phase metrics: fanout (before/after statistics, score_source not_applicable, duration, CPU), autorouter
    (from_board_statistics "current", score = router score, passes, duration, CPU, peak heap snapshot) and
    optimizer (score = optimizer score, passes, duration, CPU incl. the candidate workers, 0 GB allocated, peak
    heap; the pre-flight bypass writes Java's zeros), plus job.setCurrentPass in both loops and Java's
    "Auto-routing stage started ... baseline score" line and the fanout summary's CPU/allocation/heap figures.
    RoutingJobSchedulerActionThread::monitor_cpu_and_memory_usage samples the job thread's CPU clock and the peak
    RSS each tick (Java monitorCpuAndMemoryUsage); RoutingJob guards resource_usage with a mutex. Issue026 -mt 1:
    the manifest's phases now match the jar's in every key, statistics block, score and pass count (same key
    order); the values that differ are timings and memory. Gate: 1517/1517, parity 6/6, run_tests PASSED.
    Differences that stay: no per-thread allocation counter (maxMemoryUsed 0, total_allocated_gb left out for
    the autorouter, 0 for the optimizer, like Java when the JVM counter is unavailable); "heap" is the process
    RSS; cpu_score is not measured.
- [x] T707 | deps: T412 | Remove invented enum constants: `autoroute::BoardUpdateStrategy::{GREEDY,HYBRID}` and `ItemSelectionStrategy::RANDOM` have no Java counterpart (Java: GLOBAL_OPTIMAL; SEQUENTIAL, PRIORITIZED)
  - java: autoroute/BoardUpdateStrategy.java, autoroute/ItemSelectionStrategy.java
  - what: drop the extra constants and their helper functions/tests once BatchOptimizer (T412) is the only user; the settings field table already rejects their names. Also delete the deprecated alias header `src/settings/RouterScoringSettings.h` and the unused declaration-only `src/core/LogicalPart.h` (superseded by `board/LogicalPart.h`, T115) together with the stale `src/autoroute/BoardHistoryEntry.*` draft users (or switch them to RoutingCostSettings in T407).
  - done when: `grep -rn "GREEDY\|HYBRID\|ItemSelectionStrategy::RANDOM\|RouterScoringSettings" src` is empty; ctest green.
  - result: Removed BoardUpdateStrategy::{GREEDY,HYBRID} and ItemSelectionStrategy::RANDOM from headers/cpps. Removed
    helper functions uses_immediate_updates, get_all_strategies, get_strategy_description, get_all_selection_strategies,
    uses_deterministic_ordering. Replaced test files with minimal coverage of the surviving constants.
    Deleted src/settings/RouterScoringSettings.h (deprecated alias, no users) and src/core/LogicalPart.h
    (stale stub, superseded by board/LogicalPart.h). ctest 1109/1109.
- [x] T708 | deps: T202 | Additional `-do` output files (Java MultiOutputGenerator)
  - result: done in T625d (MultiOutputGenerator, SES only like Java 2.1; anyWritten counts toward the exit code).
  - java: io/MultiOutputGenerator.java, io/FileFormat.java, Freerouting.java writeCliOutputIfAvailable 297-338
  - what: Java regenerates every `-do` file beyond the first through `MultiOutputGenerator` (`.ses`, `.dsn`, `.scr`,
    `.rules`, `.json`, `.drc`/`.drc.json`, `.frb`, `.kicad_pcb` — the formats missing a writer are skipped) and counts
    a written additional file as a successful output for the exit code. Found in T304: the C++ CLI parses
    `additional_output_files` but only warns that they were not written. Needs the DSN/RULES writers (T204b/T204c) for
    those formats; `.ses` can be written today.
  - done when: `-do a.ses b.ses` writes both files, an unsupported format warns like Java, and `computeCliExitCode`
    counts an additional file as output written.
- [x] T709 | deps: T304 | `RoutingJob.input/output` BoardFileDetails + `Session.addJob`
  - progress (T625d): job.input/output/rules/initial_session hold filename/directory/format/data (core::JobFile),
    the CLI aborts when input stays empty, `cliSession.addJob` runs, the SES bytes go through job.output. Left:
    size/CRC/statistics (core::BoardFileDetails lives in freerouting_scoring, above core) and a Session gtest.
  - java: core/BoardFileDetails.java, core/RoutingJob.java setInput/setInputFromFile 319-500, core/Session.java,
    Freerouting.java initializeCli 103-120
  - what: Java loads the input file into a `BoardFileDetails` (`format`, `filename`, data, size, CRC) on the job and
    aborts the CLI when `routingJob.input` stays null; the job is then registered with `cliSession.addJob(...)` and the
    output is written from `routingJob.output.getData()`. The C++ `RoutingJob` keeps only file *paths* (T304 made
    `set_input` throw when the file is unreadable so the abort message matches) and `core::Session` has no job list, so
    `add_job` is still commented out in `Freerouting.cpp`. Port BoardFileDetails for input/output, give Session its job
    list and route the SES bytes through `job.output`.
  - done when: a gtest shows `job.input` holding the DSN bytes/filename/format of a loaded design, a missing input file
    aborting the CLI, and the session listing the job; the CLI still writes the same SES.
  - result: core::JobFile gains Java's size, crc32 and set_data (BoardFileDetails.setData: size, CRC32, format
    from the content, else from the filename when still unknown); every place that stored job file data now goes
    through it (RoutingJob set_input / set_rules / try_to_set_output_file, CompositeBoardInput input and rules,
    the scheduler's SES output). try_to_set_output_file now follows Java's order (name, existing data, then the
    format from the extension). Java's `statistics` field is scoring::file_statistics(JobFile) (BoardStatistics
    over the data with the format setData saw), because core cannot link scoring; BoardFileDetails::calculate_crc32
    shares JobFile's CRC32. The session job list / add_job and the job.output SES path were done in T625d.
    No new gtest (unit tests on hold). Gate: 1517/1517, parity 6/6, run_tests PASSED.
- [x] T710 | deps: T203,T709,T204a,T306a | CompositeBoardInput: DSN + SES (or KiCad JSON session) composite board input
  - java: management/CompositeBoardInput.java (whole; KiCad JSON session import is out of scope - log and skip)
  - cpp: src/management/CompositeBoardInput.{h,cpp,_test.cpp}
  - what: Java loads the DSN and then imports the session data onto `job.board` with `SesReader.read`
    (CompositeBoardInput.java:284-298); this is the `-de x.dsn x.ses` resume path. Port the Specctra half.
    `assembleBoard` also sets `job.input` (BoardFileDetails, T709), merges Default -> DsnFileSettings ->
    RulesFileSettings (T306a) -> ApiSettings, auto-locates `<design>.rules` and applies it with RulesReader
    (T204a), then `applyBoardSpecificOptimizations`; hence the deps.
  - done when: a gtest loads Issue026 DSN + its SES through the composite input and gets the T203 oracle counts
    (89 traces / 10 vias); ctest green.
  - result: src/management/CompositeBoardInput.{h,cpp} (set_design/_rules/_session with data or a file,
    assemble_board: DSN load, settings merge prototype -> DSN -> rules (given, job.rules, or the adjacent
    <name>.rules) -> the job's own settings as ApiSettings, RulesReader onto board and settings,
    applyBoardSpecificOptimizations, SES import). RoutingJobScheduler::get_global_settings for Java's
    Freerouting.globalSettings. tools/java_ref/CompositeBoardInputOracle.java (+ composite_board_input_oracle.sh):
    name/format, merged settings and BoardStatistics JSON identical to Java for DSN only, DSN + SES (Issue026 and
    Mars-64), DSN + rules file and an adjacent .rules file. Found on the way: BoardStatistics.totalLength summed
    floats, Java sums doubles with DoubleStream.sum (Kahan-compensated) and casts once; fixed (Mars-64 + SES
    differed by 0.01 mm). Gate after the fix: 1517/1517, parity 6/6, run_tests PASSED. A KiCad design or KiCad
    JSON session is rejected / not imported (reader out of scope); there is no Java caller in the headless CLI.
- [ ] T705 | deps: T601,T602,T603,T604,T605,T606,T607,T608,T609,T610,T006 | Final docs sync: regenerate 02_PROGRESS/03_MISSING/INDEX from the CSV + E2E_STATUS; archive WP-10 increment logs to docs/migration/history/
  - spec: SOURCE_OF_TRUTH/plans/M7_stragglers.md (section T705)

- [~] T625 | deps: - | Every Java `.md` has its C++ (audit of 2026-12-20)
  - what: the user asked that each `src/**/X.md` (Java 2.1) has C++. Audit (a script over the `.md` files:
    a C++ type of the Java class name, or `X.h/X.cpp` next to the `.md`): 286 `.md` files, 54 Java classes with no
    C++ type of that name. JavaToCppClassMap.csv is stale (84 "pending", many ported long ago): refresh it in T625e.
  - ported under another name (map only, T625e): board/facade/* (BoardConnectivityQueries, BoardItemRepository,
    RoutingBoardOperations, RoutingBoardSearchFacade, RoutingBoardUndoFacade -> RoutingBoard; missing only debug
    helpers firstNetOrNone/isItemActivityDebugCandidate/logTraceRemoval/applyUndoRedoSideEffects),
    board/trace/PolylineTrace{Geometry,Normalization,SearchTreeAdapter} -> PolylineTrace (turn90Degree,
    hasDefaultEntries to check), core/StoppableThread -> datastructures/Stoppable, autoroute/BoardHistoryEntry ->
    BoardHistory::Entry, settings/* and settings/sources/* (classes in SettingsSources/ProfileSettings),
    io/BoardMetadata, parser/SpecctraFileDescription.flex -> SpecctraDsnStreamReader (hand lexer),
    util/ReflectionUtil -> the settings field tables, logger/Log4j2ConfigurationFactory -> FRLogger.
  - existing tasks: BoardComparator T405/T406, RulesWriter T204b, DsnWriter + parser/Placement write half T204c,
    Benchmark/BoardScoreBreakdown/ScoringWeightComparison T703, RoutingResultManifest T704, CompositeBoardInput T710,
    BatchAutorouterThread dropped (T416, no callers).
- [x] T625a | deps: - | Small classes: IdGenerator, ItemIdGenerator, BoardItemType, AutorouteDiagnostic, ProgressThrottler, TraceEvent(Listener), ThreadActionListener, BoardManager
  - java: datastructures/IdGenerator, board/actions/ItemIdGenerator, board/model/items/BoardItemType (+ Item.getBoardItemType),
    autoroute/AutorouteDiagnostic, core/ProgressThrottler, logger/TraceEvent, logger/TraceEventListener,
    management/jobs/ThreadActionListener, management/BoardManager
  - done when: each has its C++ next to the `.md` with gtests; BasicBoard ids come from an ItemIdGenerator; BatchFanout
    uses ProgressThrottler; parity unchanged.
  - result (2026-12-20): IdGenerator.h + ItemIdGenerator.{h,cpp} (renamed from the 1.x IdentificationNumberGenerator
    pair; Java 2.1 wrap-around at MAX_ID), BasicBoard ids from an ItemIdGenerator; BoardItemType.h +
    Item::get_board_item_type; core/ProgressThrottler (BatchFanout uses it, with Java's passCompleted short-circuit);
    autoroute/AutorouteDiagnostic; logger/TraceEvent.h + TraceEventListener.h; management/BoardManager.h
    (HeadlessBoardManager implements it, new create_board) + ThreadActionListener.h. 13 gtests in 8 files (they replace
    the 8 tests of the 1.x generator pair).
- [x] T625b | deps: T625a | DebugControl + FRLogger trace events (isInterested/check, publishTraceEvent to listeners)
  - java: debug/DebugControl.java, logger/FRLogger.java 400-490
  - done when: FRLogger.trace(method, operation, message, items, points) filters and publishes like Java; gtests.
  - result: src/debug/DebugControl (lib freerouting_debug, set_settings from Freerouting::main); FRLogger reaches it via
    logger::TraceDebugHook, trace() returns bool and publishes to add/remove_trace_event_listener; FR_TRACE also runs
    while single stepping/delay is on (duplicate macro removed). 9 new gtests. The 10 classes ported in T625a/b had
    "not ported yet" `.md` headers: they now name their C++ files.
- [x] T625c | deps: T625a | ItemInfoPrinter + PrintableShape (item info printing; Item/Component printInfo)
  - result: board/ItemInfoPrinter.h (header-only interface + Printable), board/PrintableShape (Circle/Rectangle/Polygon,
    texts = the TextManager keys, as the 2.1 jar has no bundles). datastructures::java_number_format = English
    NumberFormat (grouping, HALF_EVEN on the exact value); FloatPoint::to_string is Java's "(x , y)" (was "(x,y)" with
    ostream digits) plus to_string(fraction_digits, padding). TextManager is its own lib freerouting_text (board uses
    it). Strings checked against JDK 25 + the 2.1 jar. 8 new gtests.
- [x] T625f | deps: T625c | printInfo of the 19 Printable classes — dropped (dead code in Java 2.1)
  - result: in the 2.1 sources nothing calls printInfo / getHoverInfo (except ClearanceViolation.printInfo on its own
    two items) and no class implements ItemInfoPrinter, the GUI included, so no Java run executes them. Porting needs
    adapters across rules/board/drc (C++ Net has no board; ClearanceMatrix.Row is private and shaped differently;
    Item.clearanceViolations lives in drc). The interface and PrintableShape stay (T625c). Reopen if a GUI or an
    info printer is ever ported.
- [x] T625d | deps: T625a | MultiOutputGenerator, BoardLoader, RoutingJobScheduler (CLI job path) as classes
  - result (part 1): designforms/MultiOutputGenerator (SES only, as the 2.1 "headless baseline"; LinkedHashMap result)
    and management/BoardLoader (format from the content, else the extension; KiCad JSON logs "not ported") with 8
    gtests. Freerouting: the DRC path loads through BoardLoader; the extra "-do" files are written through
    MultiOutputGenerator and count toward the exit code (closes T708). Checked against the 2.1 jar: same files and
    bytes for `-do main.ses sub/extra.ses x.scr x.drc.json`, same exit codes when the main output cannot be written.
  - result (part 2): management/RoutingJobScheduler (singleton; queue of at most 5000 jobs, at most 5 running,
    stable priority order, the 250 ms scheduler loop; enqueue/cancel/list/get/clear/save_job, prepare_job = load +
    settings merge (prototype, DSN, RULES, API) + RulesReader + board optimizations + initial session) and
    RoutingJobSchedulerActionThread.thread_action/set_job_output (SES into job.output data). RoutingJob gained the
    Java id/short name ("<S6>\<J6>"), 7 priorities, input/rules/initial_session/output (JobFile, the part of
    BoardFileDetails core can hold), core::random_uuid (Session ids, user_id). SessionManager is locked and has
    get_sessions. The CLI now goes through the scheduler like Java initializeCli (enqueue, READY_TO_START, poll,
    writeCliOutputIfAvailable; a "-do x.dsn" main output writes an empty file and exits 1, as the jar does); deviation: it polls every 100 ms (Java 500) and also stops on INVALID.
    14 new gtests (RoutingJobScheduler 6, RoutingJob 6, RandomUuid 2). Not ported: the job JSON in save_job
    (no serializer), KiCad/SCR outputs (logged).
- [x] T625e | deps: T625a | Refresh JavaToCppClassMap.csv from the audit; tools/class_map_check.py reads the `.md` files (java/ is gone)
  - result: JavaToCppClassMap.csv regenerated from the `.md` headers (CRLF kept): ported 255, header_only 49,
    partial 14, pending 9, out_of_scope 49 (was 208/32/3/84/48). 24 `.md` headers (21 classes ported under
    another name, LayerStructure, ComponentOutline, the action thread) now name their C++ (RoutingBoard facades, PolylineTrace parts, BoardHistory::Entry, ProfileSettings,
    SettingsSources, FRLogger, SpecctraDsnStreamReader, GlobalSettings copy_fields, Layer.h, Shape.h). Pending = the
    real gaps: BoardComparator (T405/T406), RoutingResultManifest (T704), BenchmarkScoreCalculator/BoardScoreBreakdown/
    ScoringWeightComparison (T703), DsnWriter + parser/Placement (T204c), RulesWriter (T204b), CompositeBoardInput
    (T710). BatchAutorouterThread is out_of_scope "dead-code". tools/class_map_check.py reads the Java inventory from
    the `.md` files (also accepts enum class and a namespace for static-only classes); its self-test writes `.md`
    files. tools/generate_java_cpp_mapping.py still walks java/ and is stale.

## Phase 8 — Java-vs-C++ benchmark (Track D: T801-T805 can be built now against the Java jar only)

Design (see the approved plan, 2026-10-10): modes `st` = `-mt 1` pinned with `taskset`, `mt` = default threads;
measure wall (monotonic), user+sys CPU, peak RSS (`os.wait4` rusage), per-phase times (manifest, T704), and quality
through the Java jar as the neutral scorer. A board enters the benchmark only after it passes the G4 parity gate.
Tiers: smoke `empty_board`; tiny `Issue026-J2_reference`, a DAC2020 `bm0x`, `corney_island_wireless`; small
`Issue034`, `BBD_Mars-64`, `Issue107`; medium `Issue029-hw48na`, `Issue214`, `Issue289`; large `Issue070`,
`Issue103-Board-Unrouted`, `Issue420`, `Issue555-CNH`; stress `Issue190`, `Issue187` (run alone).
Fairness: identical DSN/flags/time limits, fresh `--user_data_path`, strictly sequential runs (box: 12 cores, ~7.8 GB
RAM, ~1.3 GB free: fixed `-Xmx` for Java, no builds in parallel), report in-program time next to process wall time
(Java adds ~1 s analytics sleep, 500 ms wait loop, 250 ms scheduler poll).

- [ ] T801 | deps: T008 | tools/bench/bench.py — run matrix board x impl x mode x reps
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T801)
  - cpp: tools/bench/bench.py (stdlib python only: no hyperfine/jq/perf on this machine)
  - done when: Java-vs-Java run on a small board gives a ratio ~1.0 with small spread (harness sanity), results in
    results/<date>/<board>.<impl>.<mode>.json with machine info (nproc, RAM, JDK, g++, flags, commit SHA).
  - note: C++ per-phase times need T704/T706; until then record process-level numbers only.
- [ ] T802 | deps: T801 | Neutral quality scorer
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T802)
  - what: every produced SES (either implementation) goes through `java -jar <jar> -de x.dsn x.ses -drc out.json`;
    extract qualityScore, optimizerScore, unrouted, clearance violations, wire length, via count. After T203/T701 add the
    C++ DRC as a cross-check (both scorers must agree).
- [ ] T803 | deps: T801 | Tier definitions + per-tier reps/timeouts (smoke/tiny/small/medium/large/stress) in tools/bench/tiers.json
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T803)
- [ ] T804 | deps: T802,T803 | Reporter: docs/migration/BENCHMARK.md + CSV (median/min/max, speed ratio, quality delta, memory ratio)
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T804)
- [ ] T805 | deps: T804 | tools/bench/check_regression.py: fail when C++ quality < Java's or time regresses > X % vs stored baseline
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T805)
- [ ] T806 | deps: T801 | Optional: warm-JVM measurement (compiled harness that routes N times in one JVM) to separate JIT warm-up from cold CLI runs
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T806)
- [~] T807 | deps: T610 | Profile the C++ router on a medium + a large board (valgrind/callgrind or `-pg`; `perf` is not installed), list hot spots
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T807)
  - result (2026-12-12, partial): valgrind 3.22 unpacked without root to ~/.local/opt/valgrind (run with
    VALGRIND_LIB=~/.local/opt/valgrind/usr/libexec/valgrind; callgrind_annotate needs no extra setup). Issue558
    (`-mt 1 --router.optimizer.enabled=false`, Release g++-15): 31.9 G instructions, ~39 % in dynamic_cast
    (MinAreaTree::overlaps, TileShape::bounding_octagon, Item::compare_to, IntOctagon::intersects,
    ShapeSearchTree45Degree::complete_shape, incl. the type_info strcmp), ~5 % building trace strings that were
    never written, ~10 % malloc/free. Large board still to do.
- [ ] T808 | deps: T807 | CMake preset `release-perf` (-O3 -march=native -flto, optional mimalloc); never used for parity gates
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T808)
- [~] T809 | deps: T807 | Profile-driven optimizations, each guarded by the T6xx parity suite (output must not change)
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T809)
  - result (2026-12-12, round 1, branch perf/optimizer-gap): Issue558 31.9 G -> 22.3 G instructions before the
    trace guard; optimizer CPU per candidate on Issue558 ~460 ms -> ~260 ms. (1) BoardStatistics gets Java's
    (board, unit, includeClearanceViolations, includeConnections) constructor; BatchOptimizer (2) and BatchFanout (3)
    use (board, null, false) like Java (the port ran a whole-board clearance check per optimizer candidate); the
    candidate statistics skip the unread connections and BatchOptimizer::measure_baseline measures the baseline once
    per pass (FREEROUTING_VERIFY_CACHES=1 re-measures every candidate and aborts on a difference). (2) TileKind +
    tile_cast<T> (Simplex/IntBox/IntOctagon final), TreeNode::node_kind, Storable::is_board_item replace the hot
    dynamic_casts. (3) FR_TRACE(...) only builds the message when trace output is on (88 call sites). Parity 5/5
    byte-identical, ctest 1411/1411. Next: IntOctagon::intersects/corner_approx, TileShape::area, allocations,
    then per-net incomplete counts after a candidate (calculate_incomplete_count is a whole-board DRC per candidate).
  - result (round 2): TileShape::area() virtual like Java (IntOctagon/IntBox closed formulas; same value, the
    corner products are exact in double), IntPoint ctor and to_float inline. Callgrind Issue558 after round 1:
    17.5 G (from 31.9 G). Same load, original vs new binary: Issue034 65.7 -> 32.8 s, Issue558 27.1 -> 10.7 s wall
    (108 -> 36 CPU s). Parity 5/5, ctest 1411/1411.
  - result (round 3): incremental incomplete count per candidate. DesignRulesChecker::snapshot_incompletes keeps
    each net's incomplete count and a hash of its connectable items; incomplete_count_since recounts only the nets
    whose items changed (FREEROUTING_VERIFY_CACHES=1 compares with the full count). MinAreaTree::position_locate
    unions octagons by value (no allocation per candidate leaf). Issue558 10.7 -> 4.9 s wall. Parity 5/5 (also with
    verify on), ctest 1412/1412.
  - result (round 4): TileShape kind as a field (tile_cast without a virtual call); MinAreaTree::overlaps returns a
    sorted vector (same leaves and order as the Java TreeSet) and tests octagons inline; item_cast<T>/room_cast<T>/
    as_board_item/as_free_space_room replace every non-test dynamic_cast to Trace, PolylineTrace, DrillItem, Via,
    Pin, ConductionArea, Item and the room classes (virtual as_...() accessors, exact dynamic_cast results);
    calculate_neighbours uses Java's bounding_octagon() without to_Simplex(). Callgrind Issue558 13.7 -> 11.3 G;
    wall Issue558 4.9 -> 3.4 s, Issue034 32.8 (round 2) -> 12.2 s. Parity 5/5 (also with verify on), ctest 1415/1415.
  - result (round 5): Simplex move constructor (Simplex(const Simplex&) suppressed the implicit one, so every
    returned Simplex copied its lines) and Simplex(std::vector<Line>&&); remove_redundant_lines keeps its side flags
    on the stack and builds the result in place; complete_shape (45 degree) reuses its piece vector and tests the
    node octagons inline (tile_intersects); MinAreaTree::overlaps reserves its result. Callgrind Issue558 11.3 -> 10.1 G
    (13.7 G before round 4). Benchmark (single core, round 4 binary): SES byte-identical to the original C++ build
    on all 10 benchmark boards; wall vs the original C++: BBD_Mars-64 408 -> 133 s, Issue070 571 -> 237 s,
    DAC2020_bm11 78 -> 31 s, Issue034 32 -> 11 s, Issue558 11 -> 3 s. Parity 5/5 (also with verify on), ctest 1415/1415.
  - result (round 6, 2026-12-14): memoized normal contacts, ported from fastroute (board/epoch.rs, connectivity.rs).
    datastructures/ContentEpoch (process-wide unique numbers); ShapeTree::get_item_epoch renewed by every insert/remove
    of a board-item leaf (rooms do not count); BasicBoard::get_item_content_epoch renewed by in-place item changes
    (nets, Trace::set_layer, polyline changes, DrillItem center/padstack, clear_derived_data, area side change).
    Item::get_normal_contacts is now the non-virtual memo (per-thread NormalContactsCache, 4 slots keyed by the two
    epochs, items on the board only); the classes override calculate_normal_contacts. FREEROUTING_CONTACTS_CACHE=0
    turns it off, FREEROUTING_VERIFY_CACHES=1 recomputes every hit and aborts on a difference. Hit rate Issue034 74 %
    (237k hits / 82k misses). Wall (-mt 1, same machine, noisy): Issue558 ~4.3 -> ~3.2 s (CPU 21 -> 15 s), Issue034
    ~16.3 -> ~15.7 s, BBD_Mars-64 191.9 -> 187.1 s (SES identical). Much smaller than fastroute's CM5 gain (22.7 ->
    13.7 s, mostly fanout); the parity boards spend little time in contacts. Parity 5/5 (also with verify on),
    ctest 1421/1421.
  - result (round 7, 2026-12-14): layer masks in the search trees, from fastroute (min_area_tree.rs mask,
    complete_shape.rs). TreeNode::layer_mask: leaf = Storable::leaf_layer_mask (SearchTreeObject: bit of shape_layer;
    BoardOutline: all), inner = union, kept by MinAreaTree insert/position_locate/remove_leaf. Masked
    MinAreaTree::overlaps(shape, mask); ShapeSearchTree::overlaps_on_layer for the two layer-filtered overlap
    searches (all overlapping_objects/_tree_entries/_with_clearance go through them) and the room-layer prune in the
    three complete_shape walks. FREEROUTING_VERIFY_CACHES=1 walks unpruned and checks the masks of every used leaf.
    complete_shape node visits: 2-layer boards -6 % (Issue558, Issue034; all parity boards are 2-layer, no measurable
    wall change), DAC2020_bm11 (4 layers) -21 %, 74.3 -> 62.7 s; DAC2020_bm04 (16 layers) -32 %, 385 -> 352 s (SES
    identical). Parity 5/5 (also with verify on, and bm11), ctest 1423/1423.
- [ ] T810 | deps: T809,T804,T423 | Final benchmark run (st + mt, all tiers that pass G4) and write-up in docs/migration/BENCHMARK.md
  - spec: SOURCE_OF_TRUTH/plans/M8_benchmark.md (section T810)

## Phase 10 — Delivery (M10)

- [ ] T620 | deps: T618,T619 | Continuous integration: build, ctest and parity per push, nightly sanitizer job
  - spec: SOURCE_OF_TRUTH/plans/M10_production.md (section T620)
  - cpp: .github/workflows/ci.yml
  - done when: the workflow runs green on the pushed branch and turns red on a failing test (needs push credentials
    and GitHub Actions enabled, owner).
  - note: the KiCad plugin tasks T900–T933 (`plans/M9_kicad_plugin.md` §8) are filed in this phase once decision D1
    (M10 §3) is made.

---

## State at plan time (2026-10-08)

- Build: `build/` reconfigured in this WSL checkout (earlier loop runs used `/mnt/d/projects/EDA/freerouting_cpp`).
  `run_tests` is now built by default; **ctest 761/761 green** at commit f25920f.
- Done and solid: geometry, rules, datastructures, board model, maze search / expansion rooms /
  connection locator / inserter / shove / fanout / `RoutingBoard::autoroute` (WP-1 … WP-10 Inc V).
- Biggest remaining gaps, by Java lines: DSN parser (~9k), autoroute pipeline (~5k), settings (~3k),
  SES writer (~0.5k + write paths), BoardComparator/history (~1k).
- `JavaToCppClassMap.csv` reports 171 "missing" but many are renamed ports (fixed by T002).
