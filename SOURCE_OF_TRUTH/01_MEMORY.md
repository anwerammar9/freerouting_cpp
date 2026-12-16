# Memory: Architecture, Conventions, and Patterns

## Project Structure

```
freerouting_cpp/
├── src/                          # C++20 migration (no Java here)
│   ├── main.cpp                  # Entry point
│   ├── Freerouting.cpp/.h        # Main application class
│   ├── autoroute/                # Auto-routing algorithms
│   ├── board/                    # Board model
│   ├── constants/                # Constants
│   ├── core/                     # Core data model
│   ├── datastructures/           # Generic data structures
│   ├── designforms/specctra/     # Specctra DSN/SES I/O
│   ├── drc/                      # Design rules checking
│   ├── geometry/planar/          # 2D geometry primitives
│   ├── interactive/              # Interactive/headless
│   ├── logger/                   # Logging
│   ├── management/               # Session/job management
│   ├── rules/                    # Design rules
│   └── settings/                 # Configuration
├── java/                         # Java baseline (Freerouting 2.1.0), source of truth
│   └── app/freerouting/          # package root (incl. gui/, api/, analytics/)
├── tests/                        # Integration tests + test data
├── docs/migration/               # Per-module migration status
├── templates/                    # Migration templates
├── SOURCE_OF_TRUTH/              # This folder — compiled knowledge
└── build/                        # Build output
```

The Java reference is the `.md` next to the C++ file (`src/<module>/ClassName.md`); for any other Java path grep `src/**/*.md` for it or look it up in `SOURCE_OF_TRUTH/JAVA_SOURCE_MAP.tsv`.

## Build System

- **CMake** 3.20+, **C++20**, **Conan** for deps
- Dependencies: Boost (multiprecision), GoogleTest 1.15, Threads
- Static libraries per module, linked into `freerouting` executable
- Tests: `ctest --test-dir build` (~377 tests registered)

### Build Commands
```bash
conan install . --build=missing -of build
cmake -B build -S . \
  -DCMAKE_TOOLCHAIN_FILE=build/build/Release/generators/conan_toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_DEFAULT_CMP0091=NEW \
  -DCMAKE_PREFIX_PATH=build/build/Release/generators
cmake --build build --target freerouting_board -j$(nproc)
ctest --test-dir build --output-on-failure
```

## Layering Constraints (CRITICAL)

- `freerouting_core` = leaf static lib (no target_link_libraries)
- `freerouting_interactive` links core + board
- `freerouting_board` links rules, geometry, logger, datastructures
- `freerouting_autoroute` links core + board
- **BoardStatistics** must go in a separate `freerouting_scoring` lib (core→interactive would be a cycle)

## C++20 Conventions

- Smart pointers (`unique_ptr`/`shared_ptr`), RAII, `std::optional`
- Naming: `PascalCase` classes, `snake_case` functions/variables, `kPascalCase` constants, trailing `_` for private members
- Each migrated class produces 3 files: `.h`, `.cpp`, `_test.cpp` (Java reference in `java/`)
- `#pragma once` headers
- Member initializer lists for constructors

## Key Gotchas (Verified, Do Not Rediscover)

1. **`Components` duplicate**: canonical is `board::Components` in `src/board/Component.h` (method `component_count()`). `src/board/Components.h/.cpp` is DEAD code.
2. **Java nets are 1-based** for RatsNest indexing (`get_net_no(i) - 1`)
3. **`Item::get_normal_contacts()`** default returns `{}`. Trace overrides with real implementation.
4. **`RoutingBoard::add_item`** only appends to `items_`; search-tree registration via `BasicBoard::insert_trace_without_cleaning`
5. **`DrillItem` canonical = `Via.h`** (DrillItem base, Via, Pin : DrillItem)
6. **`Trace::get_length()`** is pure virtual; PolylineTrace overrides
7. **`PlanarDelaunayTriangulation`**: turn Items into `shared_ptr<Storable>` adapters
8. **JSON**: hand-rolled; match Java `@SerializedName` exactly
9. **No JSON serializer** — BoardStatistics needs manual JSON string builder
10. **`run_tests`** (assert suite) is separate from ctest; both must pass
11. **DrillItem layer range comes from the padstack** (Java `DrillItem.firstLayer/lastLayer`) — `Via` ctor + `set_padstack` sync `from_layer_`/`to_layer_` from the padstack. `Padstack` is incomplete in `Via.h`, so `set_padstack` must be defined in `Via.cpp`.
12. **shared_ptr aliasing vs Java reference semantics (NetIncompletes.join_connected_sets)**: Java captures a set reference in a local before a loop that reassigns fields — the captured reference stays valid. Porting this to `const shared_ptr<...>&` params that alias **members the same loop reassigns** breaks: once the from-item is repointed mid-loop, `p_from` reads the new to-set and the rest of the from-group is skipped → too many airlines. **Pass shared_ptrs by value** for such join/union helpers. (3-island MST test would catch: 3 isolated vias must produce 2 airlines, gave 3.)
13. **dynamic_cast branch order matters (BoardStatistics item counting)**: `Pin` derives from `DrillItem`, so a `dynamic_cast<DrillItem*>` branch placed BEFORE the `Pin` branch silently swallows all pins (`pinCount` stays 0, which cascades into difficulty/fanout stats). Check `is-a` relationships before trusting an if/else-if chain — test classes before registering them. (Also: mirror Java's `RatsNest.max_connections = total_item_count - max_net_no`, which goes NEGATIVE on boards with empty registered nets — do not "fix" it, and make sure normalisation guards `maxScore <= 0`.)
14. **Same class name in two headers = landmine (RouterScoringSettings)**: `settings/RouterSettings.h` historically defined its OWN ad-hoc `RouterScoringSettings` (via_cost/corner_cost/length_cost) while `settings/RouterScoringSettings.h` defines the real Java-mirror struct — both in `freerouting::settings`. They only collide when a single TU includes both (e.g. a file using RoutingJob + BoardStatistics). Fixed by deleting the legacy struct and including the real header (legacy fields were never read). When migrating, always grep that a name isn't already defined elsewhere before reusing it. **Layering:** BoardFileDetails (needs scoring+board+RoutingJob) CANNOT live in the leaf `freerouting_core` — it lives in `freerouting_scoring`. `freerouting_core` stays dependency-free.

15. **[RESOLVED by T611e: `IntOctagon::is_empty()` now `== EMPTY` like Java; ctest 1354/1354 + DsnReaderJavaOracle unchanged-green, only 2 tests' preconditions flipped; PolylineTrace Simplex fallback removed; `java_is_empty`/`java_dimension` kept, now equivalent.]** Historic: C++ `IntOctagon::is_empty()` != Java `IntOctagon.isEmpty()` (45° port gotcha)**: Java tests identity against the `IntOctagon.EMPTY` singleton, while the C++ port treats every *degenerate* octagon (1-D segment or point, i.e. `right <= left` / `top <= bottom` after `normalize()`) as empty. So C++ `dimension()` returns -1 where Java returns 0/1, and any Java branch on `dimension` (door creation, skip of empty intersections) diverges. `Sorted45DegreeRoomNeighbours`, `IntOctagon::cutout_from`, `TileShape::diagonal_corner_segment`, `PullTightAlgo::opt_changed_area` and `RoutingBoard::opt_changed_area` (all T611f) use `geometry::planar::java_is_empty()` / `java_dimension()` (IntOctagon.h, Java semantics) instead of changing the shared member functions — don't "fix" `IntOctagon` under a parity port. **Verified in the 90-degree port (WP-10 Inc G):** `SortedOrthogonalRoomNeighbours` needs NO such helpers, because that Java variant only ever handles `IntBox` shapes (a non-box room shape or a non-box neighbour tree shape aborts the calculation exactly like in Java) — apply the `java_is_empty`/`java_dimension` workaround only to variants that really walk octagon geometry.
16. **Search-tree room lifetime**: `ShapeSearchTree::insert(SearchTreeObject&)` stores raw pointers to the object, so a room created as a temporary (or a `unique_ptr` that dies first) leaves dangling leaves → `MinAreaTree::overlaps()` segfaults, far from the real cause. In tests, hand the tree rooms that outlive it (e.g. `make_unique` results held in the test body, declared *after* the tree); in production code the engine owns its rooms. Also declare the room after the tree so destruction order never outlives it either.
17. **`ExpansionDoor::other_room()` overload trap**: `ExpansionDoor` has two overloads — `other_room(ExpansionRoom*)` and `other_room(CompleteExpansionRoom*)`. The second one **nulls the result when the other room is not complete** (a faithful port of Java `ExpansionDoor.otherRoom(CompleteExpansionRoom)`, which does the same `instanceof CompleteExpansionRoom` check). So `door->other_room(complete_room)` returns `nullptr` for a door to an `IncompleteFreeSpaceExpansionRoom` and the code silently does nothing. When walking the doors of a complete room, always go through a base `ExpansionRoom*` (e.g. `static_cast<ExpansionRoom*>(p_room)`), mirroring the explicit `(ExpansionRoom) room` cast in Java `AutorouteEngine.completeNeighbourRooms()`.
19. **`java.util.Random` LCG parity (maze ripup randomization)**: the JDK `next(bits)` returns the top `bits` of the state **after** the `seed = seed * 0x5DEECE66D + 0xB` step (verified: `new Random(1000).next(32) == -1244746321`), and `nextDouble()` is `((next(26) << 27) + next(27)) * 2^-53`. `MazeRandom` in `src/autoroute/MazeRandom.h` reproduces this bit for bit — do not "simplify" it to `std::mt19937`/`std::uniform_real_distribution`, the ripup costs of pass >= 4 would stop matching Java. Verify new ports against the workspace JDK (`/home/anwer/.local/jdk-25.0.4.1+1`) with a throwaway `java.util.Random` program, not against hand-computed constants.
20. **C++ contacts only at trace corners**: the ported `Trace::get_normal_contacts(point, ignore_net)` finds a contact item only if the point is within tolerance of the contact's **first or last corner** (or a drill center / a conduction area). A T-contact in the middle of a segment is not detected, so a test for `get_start_contacts()` must place the *other* trace's end corner on the point.
21. **Java gate ≠ C++ gate for the same removal (AutorouteEngine)**: Java `removeCompleteExpansionRoom()` warns only when the `completeExpansionRooms` collection is `null`, then calls `remove()` (a no-op for an unknown room). The C++ engine always has the `complete_expansion_rooms_` vector, so warn when the room is *not found* in it (the old port did an unguarded `erase(find(...))`, i.e. UB on `end()`) and otherwise erase.

22. **Java `Polyline` is a closed 3+-line object, not a corner list**: `new Polyline(Point[] points)` creates `points.length + 1` lines (the two corner-to-corner segments plus a 45-degree stub line at each end), and `cornerCount() == lines.length - 1`. `new Polyline(fromCorner, toCorner)` always creates exactly **3** lines and returns an **empty** polyline (`lines.length == 0`) when the corners are equal. Because `isEmpty()` is `lines.length < 3` and `RoutingBoard.insertForcedTracePolyline` bails out on `lines.length < 3`, getting this wrong makes every single-segment forced-trace insert silently return its from corner instead of inserting. In C++: Java `new Polyline(Point[])` → `Polyline::from_corners`, and `Polyline(const std::vector<IntPoint>&)` is a **C++-only** lines-between-points ctor that has no Java counterpart — never substitute it for `from_corners`.
23. **Test fixtures must anchor connection ends with a pin**: `FoundConnectionInserter::insert_trace` finishes with a stub-cleanup loop that removes every contact-free trace whose first/last corner sits on an intermediate connection corner (Java does the same). A synthetic route that starts in empty space therefore deletes its own freshly inserted trace and `get_instance` looks like it failed. Put a pin (or a pin-anchored trace) on the connection's end points in gtests.
24. **`ShapeTraceEntries::store_items` blocks `FixedState::SHOVE_FIXED`, not `USER_FIXED`**: a user-fixed trace is *not* by itself a blocker for the shove check (Java `currentItem.isShoveFixed()`). Do not write "blocked by user fixed" tests.
25. **`RoutingBoard::insert_forced_trace_polyline` passes a negative `CalcFromSide` index** (`corner_count() - trace_shapes.size() - 1 + i` = `i - 2` when no trace was picked for combining). Java computes the same expression; `ShapeEntrySide`/`CalcFromSide` silently fall back to the "first corner inside shape" branch for a negative index. Consequence: the in-loop shove check is weaker than `check_forced_trace_polyline`, which uses `i + 1` (Java parity, reproduce it, do not "fix" it).
26. **Java nullable floats must stay nullable in C++ ports**: `ShapeEntrySide.borderIntersection` is a nullable `FloatPoint`, and `ShapeTraceEntries.resort()` branches on `null` (own-net entry removal). The first C++ port used `(0,0)` as the sentinel, which collided with a legal intersection and left a sole own-net entry in the list, so `calculate_stack_levels()` returned `false` and every multi-segment forced-trace insert failed. Use `std::optional<FloatPoint>` + a `values()` factory mirroring `new ShapeEntrySide(no, null)`; `ShapeTraceEntries::from_side_` is likewise `std::optional<CalcFromSide>`.
27. **`clearance_safety_margin` is ADDED for safety checks, and `BasicBoard.clearanceValue()` always adds it**: `ClearanceMatrix::get_value(c1, c2, layer, /*p_for_safety_check=*/true)` is `value + clearance_safety_margin` (16), **not** `value - margin` — the port had the sign inverted, so every shove offset was 16 too small. `RoutingBoard::clearance_value()` is the port of Java `BasicBoard.clearanceValue()`, which calls the 4-arg overload, so it must request the safety-check value (Java `ShapeSearchTree` calls it with `false` at its `clearanceValue`/`drillRadius` sites and with `true` at line 568).
28. **Java trace corners must be copied, not referenced**: `PolylineTrace::first_corner()`/`last_corner()` return a `const Point&` into the `corner_points_` cache, and `combine_at_start()`/`combine_at_end()` call `clear_derived_data()` (which empties it) after taking the corner — so the reference dangles into `join_changed_area()` and segfaults. Java writes `Point startCorner = firstCorner()` (a copy). `PolylineTrace::own_corner(index)` (`-1` = last) returns an owned `IntPoint`. Java `PolylineTrace.combine()` also **loops** (`while (isOnTheBoard() && (combineAtStart(true) || combineAtEnd(true)))`) instead of recursing; keep the C++ version iterative.
29. **A C++ trace that should "always fail" is often a mis-ported Java branch**: `ShoveTraceAlgo::insert()` returning `false` for a crossing foreign trace was blamed on `calculate_stack_levels()` requiring end level 1; the real cause was the abbreviated `ShapeTraceEntries::resort()` (an early `return` for lists of fewer than two entries). Verify suspicious "documented Java parity quirks" against the actual Java before pinning them in a test — and drive the real Java with a throwaway harness (compile the whole `java/app/freerouting` tree with `javac` against `/home/anwer/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar`; set `board.changedArea = new ChangedArea(board.getLayerCount())`, otherwise the trailing `normalize()` NPEs into the log and the harness reports nothing).

30. **`RoutingBoard::fanout()` cannot live in the board module**: the Java method (`RoutingBoard.java:990-1122`) needs `AutorouteControl` + `AutorouteEngine` + `AutorouteAttemptResult`, which `freerouting_board` may not reference. Declare it in `src/board/RoutingBoard.h` (forward-declare `autoroute::AutorouteAttemptResult`, as is already done for `settings::RouterSettings` / `datastructures::Stoppable` / `datastructures::TimeLimit`) and define it in `src/autoroute/RoutingBoardFanout.cpp`.
31. **Java `Communication.getResolution(Unit)` scales with INVERTED arguments** (`Unit.scale(resolution, Unit.UM, unit)` — the target unit comes first). Reproduce it verbatim so the fanout escape limits match Java; do not "fix" the order.
32. **The compiled `board::Components` is index-based, Java's is id-based**: `src/board/Component.h` holds the `Components` used by `BasicBoard` (`get(int index)`), while `src/board/Components.h` is an unrelated shared-pointer class that is not compiled into anything. `Pin::get_component()` must follow the compiled C++ behaviour (index, `< 0` guard) and note the Java `Pin.getComponent()` 1-based id lookup as a divergence.
33. **`DrillItem`'s canonical C++ declaration is `src/board/Via.h`** (`board/DrillItem.h` is a stale uncompiled duplicate), and `center_is_set_`/`center` are mutable because Java's `Pin.getCenter()` fills a cached centre on demand (`Item.drillIsSet`); `Pin::get_center()` computes `component.location + relative_location()` and corrects against the **untransformed** padstack shape, since the C++ `Pin` has no precalculated board-coordinate shape like Java's.
34. **`MazeFanoutDiagnostics` holds an `AutorouteControl` reference**, so `MazeSearchAlgo::set_control()` must destroy and recreate it — a stale control reference otherwise breaks as soon as the control is replaced. Its `enabled()` gate is a `fanout_start_pin_name` prefix (`U27-`), so fanout traces only appear for that naming pattern (Java parity, not a bug).

35. **C++ `TileShape` is NOT a `Shape`** (Java: `TileShape implements ConvexShape`). A `dynamic_cast<const TileShape*>(shape_ptr)` on a `Shape*` always fails — several Pin methods had dead branches because of it. Padstack/pin shapes that are boxes/octagons/simplices are stored as `geometry::planar::ConvexTileShape` (adapter, `tile()` gives the TileShape); transform padstack shapes with `translate_pad_shape`/`turn_90_degree_pad_shape`/`rotate_approx_pad_shape`/`mirror_vertical_pad_shape` (`board/Padstack.h`). Java `IntBox.enlarge` returns an **octagon** even for offset 0 — use `TileShape::enlarge`, not `offset`, wherever Java calls `enlarge`.
36. **The AutorouteEngine search tree belongs to the board** (`SearchTreeManager::get_autoroute_tree(class)`, clearance-compensated, filled with all board items, like Java). Board items inserted via the board reach that tree automatically — tests must NOT also `tree->insert(trace)` (double insertion corrupts the tree). Fixture objects linked into the tree (FakeObstacle walls, stack ObstacleExpansionRooms) must outlive the engine's rooms: call `engine.clear()` at the end of such tests (Java clears after every connection too).
37. **DSN lexer facts (verified against the shipped 2.1.0 jar, not the 2008 `.flex`)**: illegal characters are warned and *skipped* (`+BATT` -> `BATT`); `|` `` ` `` `{` `}` backspace and non-Latin letters are illegal; `007` is a Double; `nextString` skips chars 8 and 32 (not tab). Regenerate Java reference token dumps with the reflection harness approach described in docs/migration/MIGRATION_designforms.md and compare with `build/dsn_token_dump` + `tools/dsn_token_compare.py`.
38. **Components are 1-based ids** (Java `Components.get(id)`), owned by `board::Components`; `Pin(component_no=...)` takes the id. `board::Package` (in `board/Package.h`) replaced the old `core::Package`.
39. **RouterSettings fields are nullable like Java (T301)**: `RouterSettings()` has every field null and the accessors return Java's fallbacks (via/plane/ripup costs 1, neckdown off, layer count 0). Anything that should behave like a real job must start from `settings::sources::DefaultSettings::create_settings()` and `apply_new_values_from` the other sources (Java SettingsMerger), then `set_layer_count`. `RoutingCostSettings` is the old C++ `RouterScoringSettings`; it carries no defaults. Field names/JSON names/CLI paths go through `settings_fields<X>()` in `settings/SettingsFieldTable.h` - extend that table, never hand-roll a second name map.
40. **Item contacts are exact, never tolerance-based (T116)**: Java `Trace.getNormalContacts(point)` and `DrillItem.getNormalContacts()` match only items whose end corner / drill center *equals* the point (the Java source even comments that tolerance matching causes false cycles). The C++ once used `half_width + 1` tolerances; on Issue103 that turned 150 traces into "cycles" and normalization deleted 400 items. When the C++ MinAreaTree needs a non-degenerate query box, grow it by 1 and filter with exact equality. Also: compare trace corners with Java through `corner_approx_arr()` + `floor(x + 0.5)` - Java keeps `RationalPoint` corners.
41. **Java points can be rational; C++ geometry often rounds (T117)**: Java `Line.intersection` returns a `RationalPoint` for non-integral intersections and compares exactly. Since T610a the C++ does too, but `Polyline::corner(i)` / `LineSegment::start_point()` still give *rounded* IntPoints. Any equality / ordering / side test that Java does on corners or segment end points must use the exact point (`Polyline::corner_exact(i)` / `corner_equals` / `corner_is_int_point`, `LineSegment::start_point_exact()`, `Point::equals`), otherwise split/normalize oscillate between p and round(p) forever. The DSN reader is guarded by ctest `DsnReaderJavaOracle` (117 boards vs the Java oracle, ~20 s) - run it after any geometry/board change.
42. **Expansion room lifetime = Java GC (T611)**: items' ObstacleExpansionRooms (ItemAutorouteInfo) outlive an AutorouteEngine and hold doors to its free-space rooms. Whenever an engine frees rooms (clear(), destructor) it must also drop the item autoroute infos (`clear_all_item_temporary_autoroute_data`) and the cached drills (`DrillPageArray::reset`); rooms removed during a search are retired, not freed, until the next reset. Violations show up as `__dynamic_cast` crashes in `AutorouteEngine::complete_neighbour_rooms`.

43. **Java has two opposite `sideOf`s (T611a)**: `Point.sideOf(Line)` is the side of the point relative to the line,
    `Line.sideOf(Point)` is its **negation**. C++ `Line::side_of(point)` ports the line form; when the Java code says
    `point.sideOf(line)` you must negate it (or use the point form), never swap the receiver silently - that bug
    made `LineSegment::to_simplex` empty for every segment. Since T611d every `Point::side_of(Line)` override is the
    point form and every `Line::side_of(point)` overload the line form, for Int/Float/RationalPoint alike
    (`PointSideOfTest` pins it).

44. **Shape type is behaviour in Java (T611, 2026-10-21)**: Java dispatches on the dynamic `TileShape` type
    (`IntOctagon.cutoutFrom(IntBox)` makes 8 pieces, `IntBox.cutoutFrom(IntBox)` 4; `contains`, `diagonalCornerSegment`,
    `isEmpty` differ by type). Keep the Java result type: `TileShape::intersection_by_type` (box x box = IntBox,
    other box/octagon pairs = IntOctagon, anything with a Simplex = unsimplified Simplex) where Java calls
    `intersection`, `simplify()` where Java calls `intersectionWithSimplify`, and never "simplify for safety" or convert
    to Simplex in between. Expansion rooms, doors and drills carry their exact shapes (`get_shape_tile()`); their
    `get_shape()` IntBox is only a bounding box for the `ExpandableObject` interface.
45. **C++ `IntBox::EMPTY` is `(0,0,-1,-1)`, Java's is `(CRIT_INT, CRIT_INT, -CRIT_INT, -CRIT_INT)`**: Java code that
    starts a union from `IntBox.EMPTY` or measures distances to an unjoined `EMPTY` box (DestinationDistance,
    DrillItem.boundingBox) must spell out the Java value (`union_with` does not special-case empty boxes, so a union
    from the C++ EMPTY contains (0,0)).
46. **Debug a routing divergence with the trace diff, not by reading code**: `tools/java_ref/maze_trace.sh` +
    `tools/route_trace_diff.py` (MIGRATION_autoroute.md, "Fanout / maze parity pass"). Add a record with the same text
    on both sides (patch the copied Java class the script compiles) when the existing records are not fine enough;
    `--router.enabled=false --router.fanout.max_items=N` compares the SES after N fanout pins.
    `tools/first_divergence.py` needs `--ops` with the full names of the `compare_trace_*` types both sides write
    (Java writes several the C++ does not, which stops it at record 0; recipe in MIGRATION_autoroute.md, T602).
47. **Java `Line` objects have identity; `Line::direction()` is not Java's `direction()` (T611i)**: Java
    `PolylineTrace.change`/`pullTight` compare lines and polylines with `==`; use `Line::identity()` (new per
    constructed line, kept by copies), never `equals`, or the reused tree leaves and hence the tree search order
    change. Java `Line.direction()` is gcd-normalized, C++ `Line::direction()` is the raw `b - a`: wherever Java
    builds a line from a direction (`Line.getInstance(p, l.direction())`, `new Line(p, dir)`), go through
    `Direction::get_instance(l.direction())` - the raw vector gives the same line through other points and later
    rounding drifts by 1 unit.
48. **The optimizer is multi-threaded even with `-mt 1` (T613)**: `-mt` sets only `router.max_threads`;
    `router.optimizer.max_threads` stays at cores - 1 on both sides, and the candidates run concurrently on
    `RoutingBoard::deep_copy` copies. Java's copy is a full serialization; whatever a C++ copy still shares with its
    source (components, library, communication; the `BoardRules` until T613) must never be written during routing,
    or workers see each other's state. If a C++ result changes with `--router.optimizer.max_threads=1` vs `2`, look
    for shared mutable state (shared objects, function `static`s) before reading routing records. The C++ copies
    the board per candidate, which equals Java only when each candidate gets its own pool thread (T614): if an SES
    differs only after the optimizer, compare against Java `--router.optimizer.max_threads=1024` first.
49. **C++-only shortcuts are parity bugs, and Java has two "min trace half widths" (T616)**: comments like
    "conservative fallback" / "not yet ported" mark places where the port approximates Java (e.g.
    `ShapeSearchTree::shapes_intersect` compared bounding octagons for a Simplex); they change obstacle sets and item
    ids without changing most SES files, so look there when ids drift (T617 removed the rest on the routing path). Java
    `board.getMinTraceHalfWidth()` is `BasicBoard`'s (smallest inserted trace, 10000 on an empty board), not
    `BoardRules.getMinTraceHalfWidth()`; check which one a Java call site uses.
50. **Sanitizer bugs leave the SES byte-identical (T618)**: an out-of-bounds read or an int64 overflow did not change a
    single parity route, so only build-asan / build-tsan find them (commands in CLAUDE.md). Port Java `BigInteger`
    arithmetic with `datastructures::BigInt` (int64 only where `__builtin_*_overflow` proves it fits, see
    `Line::intersection`); never call static-buffer libc functions (`std::localtime`, `gmtime`, `strtok`): the optimizer
    runs on several threads; and give every object Java leaves to the GC a C++ owner (raw `new` leaks, T618a/b).
    Owner of the autoroute room graph (T618a): the `AutorouteEngine`; rooms and doors die with it, never in
    `remove_all_doors()`/`clear()` (maze list, backtrack pointers and cached drills still point at them). LSan keeps only
    5000 leak groups and then drops the rest, SUMMARY included: on long routes add `malloc_context_size=12`.
    Owner of board items (T618b): the `RoutingBoard` (`insert_item`/`add_item` take a `unique_ptr`); `remove_item` keeps
    the item alive in `removed_items_` until `release_removed_items()` (only between batch passes, no engine alive).
    Never `delete` an item that was on a board. Clang's UBSan also checks float -> int casts (GCC's does not): use
    `java_double_to_int` (Point.h) wherever Java casts a double to int.

## Dependency Graph (What to Migrate Next)

```
DONE: geometry, rules, logger, constants, datastructures(core), board(100% headless), autoroute(83%)
                          │
                          ▼
   WP-1: Contact graph (Item contacts + DrillItem contacts)
   WP-2: NetIncompletes (full port)
   WP-3: RatsNest (full port)
                          │
                          ▼
   WP-4: BoardStatistics + scoring
                          │
                          ▼
   WP-5: Tests + CMake + docs
                          │
                          ▼
   WP-6: RoutingJob / Session / BoardFileDetails
                          │
                          ▼
   WP-7..15: Remaining modules (parallel)
```

## Critical Path for Headless Routing

1. `geometry/planar` — ✅ Done
2. `datastructures` — ✅ Core done
3. `rules` — ✅ Done
4. `board` — 84% headless (41/49)
5. `autoroute` — 83% (30/36 compiled)
6. `designforms/specctra` — 32% (DSN load works, SES write partial)
7. `drc` — 29%
8. `settings` — 29%
9. `core` — 19%
10. `management` — 11%
