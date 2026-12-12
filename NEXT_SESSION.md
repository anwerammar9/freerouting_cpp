# Next session: T618b (leaks: board items created and dropped without delete)

You are continuing the Freerouting Java → C++20 migration in /home/anwer/projects/freerouting_cpp
(branch migration/dsn-parser-foundations, HEAD f761cd8, 62 commits ahead of origin; the sandbox has no GitHub
credentials, so do not try to push). Java under java/app/freerouting/** is the source of truth. Goal: headless
DSN → route → SES parity, byte-exact where possible.

Your task this session: **T618b — board items created and dropped without delete**. Work on this task only.

## Read first
- CLAUDE.md (including "Sanitizer builds"), SOURCE_OF_TRUTH/01_MEMORY.md (gotchas 46–50; 50 now holds the T618a
  ownership rule and the LSan truncation trap), SOURCE_OF_TRUTH/CONVENTIONS.md
- "Rules for every task" at the top of SOURCE_OF_TRUTH/TASKS.md, the "Phase 9" header, the T618a result and the
  T618b entry (it is the spec; there is no plans/ section for it)
- SOURCE_OF_TRUTH/plans/M10_production.md: sections 1–2 and "T618"
- docs/migration/MIGRATION_autoroute.md: section "T618a" (how the room/door owners were chosen)
Do not read 02_PROGRESS–05_WORK_PACKAGES.

## Where things stand (2026-11-21)
- Release ctest 1410/1410 (AllTests and the 5 parity tests included); build-asan `ctest -LE parity` 1405/1405 with
  `detect_leaks=0`. cpp-router is at 034601e (export of f761cd8).
- T618a is done: every expansion room and door is owned by its AutorouteEngine and freed with it; LSan shows no leak
  site in src/autoroute on Issue143/026/558. BBD_Mars-64 Release max RSS 1507 MB -> 962 MB (SES unchanged).
- LSan after T618a (build-asan, `-mt 1`): Issue143 2.2 MB direct (total 29.8 MB), Issue026 0.9 MB (15.9 MB), Issue558
  15.0 MB (162.8 MB; complete report only with `malloc_context_size=12`, see Tools). All direct sites are src/board:
  - Issue558: `ComponentOutline::copy` <- `RoutingBoard::RoutingBoard` <- `RoutingBoard::deep_copy` 11.3 MB (the
    optimizer's worker/best boards: BatchOptimizer.cpp 526/778/812/888, also BoardSnapshotManager.cpp:20).
  - all three: `BasicBoard::insert_trace_without_cleaning` <- `insert_forced_trace_polyline` / `PolylineTrace::split_at_line`
    / `DrillItem::move_by`; `ShapeTraceEntries::next_substitute_trace_piece` <- `ForcedPadAlgo::check_forced_pad` and
    <- `ShoveTraceAlgo::insert`; `ShapeTraceEntries::fast_cutout_trace`; `PolylineTrace::copy` / `Via::copy` in deep_copy;
    `RoutingBoard::insert_via` <- `ForcedViaAlgo::insert`.
- Why: `RoutingBoard::items_` (RoutingBoard.h:528) is a raw `std::vector<Item*>`, `~RoutingBoard()` is defaulted
  (RoutingBoard.cpp:59), and `RoutingBoard::remove_item` (RoutingBoard.cpp:204) only unlinks the item from the trees
  and the list. So every board leaks all its items on destruction (test boards, deep_copy boards), and every removed
  item leaks. `Padstack::add_shape(Shape*)` stores a raw pointer it does not own (`shapes_` vs `owned_shapes_`).
  Precedent for a local delete: BasicBoard.cpp:184.
- Java: `BasicBoard.removeItem` -> `BoardItemRepository.removeItem` (board/facade/BoardItemRepository.java:170) ->
  `UndoableObjects.delete` (datastructures/UndoableObjects.java:76) keeps deleted items on `deletedObjectsStack` for
  undo until the snapshots are dropped; otherwise the GC frees an item once nothing references it.
- The 41 autoroute test executables (src/autoroute/*_test.cpp) leak only through board items, padstack shapes and
  deep_copy boards now (Sorted45DegreeRoomNeighbours_test is already leak-free). Their `detect_leaks=1` run is part of
  T618b's done-when.
- build-asan (19 GB) matches HEAD; build-tsan is older (rebuild before using it). java/ is untracked but complete.

## Tools
- Leak report of one board (ASan: Issue143 ~70 s, Issue026 ~60 s, Issue558 ~4 min):
  ```bash
  ASAN_OPTIONS=detect_leaks=1:malloc_context_size=12:log_path=$SCRATCH/leak UBSAN_OPTIONS=print_stacktrace=1 \
    build-asan/freerouting -de tests/data/Issue558-dev-board.dsn -do $SCRATCH/x.ses -mt 1 --user_data_path=$SCRATCH/ud
  python3 tools/lsan_summary.py $SCRATCH/leak.* --top 40   # warns if LSan truncated the report (5000 leak groups)
  ```
  Without `malloc_context_size=12` Issue558 hits the 5000-group cap and both the report and LSan's SUMMARY are
  incomplete (the T618 numbers for Issue558 were). Issue143/026 fit either way.
- Autoroute tests with leaks on (one line per leaking executable):
  ```bash
  for t in $(ls src/autoroute/*_test.cpp | xargs -n1 basename | sed 's/\.cpp$//'); do
    ASAN_OPTIONS=detect_leaks=1:log_path=$SCRATCH/t/$t build-asan/tests/$t >$SCRATCH/t/$t.out 2>&1 || echo "$t rc=$?"; done
  ```
- ASan/UBSan ctest: `ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ctest --test-dir
  build-asan -LE parity -j6` (~11 min). Rebuild with `cmake --build build-asan -j5`.
- Baseline binary for before/after comparisons (build/ already has your changes): `git archive HEAD CMakeLists.txt src
  conanfile.txt tools/dsn_token_dump | tar -x -C $SCRATCH/before_src`, configure like build/ plus `-DBUILD_TESTS=OFF`,
  `cmake --build <dir> --target freerouting -j6`. Then `/usr/bin/time -v <bin> -de tests/data/BBD_Mars-64.dsn ...`
  ("Maximum resident set size") and `cmp` the two SES files.

## Method
1. Reproduce the three leak reports (Issue558 with `malloc_context_size=12`) and keep them as the "before".
2. Sort the sites into owner classes and decide each from the code (write the decisions in MIGRATION_board.md):
   a. Items of a board that is destroyed (test boards, deep_copy boards): the board owns `items_`.
   b. Items removed from a live board (ripped connections, split/combined traces, shoved traces): who still holds them
      after `remove_item`? Candidates: callers that keep using the pointer, `ItemSet`s / ripped item lists, the
      routing failure log, optimizer comparisons. A board-owned list of removed items freed at a safe point is the
      T618a-style answer; freeing at `remove_item` is only safe where nothing can still reach the item.
   c. Temporary pieces that are created and never inserted (`ShapeTraceEntries` substitute/cutout pieces only
      inspected by the shover): a local owner.
   d. `Padstack::add_shape` raw shapes.
   If this is more than one session (rule 3), split: e.g. T618b = a + c + d, T618c = b (next free id T622, deps).
3. Fix with unique_ptr ownership; raw pointers stay where items reference each other. A gtest per ownership rule
   (e.g. destroying a board frees its items: count with a test item subclass whose destructor counts).
4. Rerun the three ASan routes (no direct leak from src/board) and the autoroute tests with `detect_leaks=1`. Any
   heap-use-after-free means something still holds the item: find the holder; never drop the delete to silence it.
5. Release ctest (parity included) and build-asan `ctest -LE parity` green; item ids unchanged (T616 parity: the
   parity SES show it). Record BBD_Mars-64 max RSS (after T618a: 962 MB).

## Pitfalls
- **Engine lifetime (T618a):** deleting an item frees its ItemAutorouteInfo, i.e. its obstacle rooms, unless the
  engine has already moved them into its graveyard in `clear()`. Even then the graveyard rooms keep `item_`, the
  drills of the kept drill pages hold those rooms, and the maze search calls `obstacle_room->get_item()`
  (MazeSearchAlgo.cpp 811/817/902/1241, MazeExpansionEngine.cpp:357). RoutingBoardFanout reuses one engine for up
  to three `autoroute_connection` calls and items are ripped in between, so a ripped item must outlive the engine
  that may still reach it. Free removed items only when no engine of that board is alive.
- **Address order:** `std::map<board::Item*, int>` ripup costs (AutorouteEngine, AutorouteConnectionRouter,
  AutoroutePassRunner.cpp:226, FoundConnectionLocator) and `std::set<Item*>* p_ignore_items` (RoutingBoard.cpp:2019)
  are ordered by address. Once items are freed, addresses get reused and the iteration order can change; check
  whether any of them is iterated where order matters (Java: which collection?). `ItemSet` is ordered by id, fine.
- Parity tests are RUN_SERIAL with TraceTightener time limits: `Parity.Issue143` failed once in T618a under a full
  `ctest -j12` while other tools loaded the machine (load 9) and passed 15 times alone; rerun alone before hunting
  a routing bug (T619 note). No CPU-heavy jobs while they run.
- Tests link the static libs through `$<LINK_GROUP:RESCAN,...>` lists in tests/CMakeLists.txt. A new reference from
  one object file to another can pull more objects (and their library deps) into a test; then add the missing
  library to that test's group (T618a had to add freerouting_settings for NetIncompletes/RatsNest).
- The VS Code clangd diagnostics are bogus (it uses another project's compile_commands); trust the compiler.
- Background processes are killed when a session ends. Use harness-tracked background commands; after an interrupted
  build scan for truncated objects: `find build-asan -name '*.o' | while read f; do readelf -S "$f" >/dev/null 2>&1 ||
  rm -v "$f"; done`.
- ASan builds need ~2x memory: `-j5`, never `-j12`. Do not build build-asan while an ASan route runs (8 GB RAM).
- Never wait with `while pgrep -f <pattern>`. Keep logs and scratch files in your scratchpad, never in the repo.
- Leave alone: loop_migration.sh (modified), loop_migration.sh.tmp.*, tools/local_llm/ (the owner's uncommitted
  work), this NEXT_SESSION.md (untracked) and the worktrees under /home/anwer/projects/freerouting_cpp-loop.

## Acceptance (T618b is done when)
- The three ASan routes show no direct leak from src/board (tools/lsan_summary.py, Issue558 with
  `malloc_context_size=12`).
- The 41 autoroute test executables pass under build-asan with `detect_leaks=1`.
- `cmake --build build -j12` and `ctest --test-dir build -j12` green (1410+ tests, parity included); build-asan
  `ctest -LE parity` green.
- Parity SES unchanged (item ids unchanged); BBD_Mars-64 max RSS recorded in the result line.

## Finish
- SOURCE_OF_TRUTH/TASKS.md: mark T618b [x] with an indented `- result:` line (what landed, test count, leak MB
  before/after, RSS), or [~] with a `- progress:` line. File new work as new tasks (next free id T622, with deps).
- Add a short note to docs/migration/MIGRATION_board.md. Add a gotcha to 01_MEMORY.md only if the trap applies
  generally.
- Do not commit unless the owner asks. If asked: one commit `migration(T618b): <title>` ending with the
  Co-Authored-By line from the session's attribution reminder, then refresh the router branch with
  `EXPORT_TRAILER="<that line>" tools/export_router.sh`.
- Next in the queue: T610 (117-board sweep), then T621; do not start them.
