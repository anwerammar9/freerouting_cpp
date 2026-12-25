# Autoroute Module - Migration Status

**Module**: `src/autoroute/`
**CMake Target**: `freerouting_autoroute`
**Java Files**: 35 | **C++ Impls compiled**: 26 | **Tests registered**: 16 (gtest, via FetchContent)

---

## Compiled, linked & tested (2026-09)

The full routing engine now builds into the `freerouting_autoroute` static library and is covered by
gtest-based companion tests registered in `tests/CMakeLists.txt` (googletest pulled in via FetchContent).

| C++ Class | Test | Notes |
|-----------|------|-------|
| AutorouteAirlineCalculator | AutorouteAirlineCalculator_test | Port of Java `autoroute/pipeline/AutorouteAirlineCalculator.java`: `calculate_airline`, `nearest_point_on_trace`, `find_closest_points_between_traces`, `calculate_item_distance`, `calculate_min_distance`, `get_item_reference_point` (T401) |
| AutorouteBatchLoop (part 1) | AutorouteBatchLoop_test | Port of Java `AutorouteBatchLoop.run()` lines 40–458 + helpers 662–681 (T408a). anyRoutable check, BoardHistory with score lambda, fanout guard (stub // T411), is_router_enabled, main while loop with max_passes + bh.add + autoroute_pass + restore cycle (strict >, restoreBoard(3), rank limit). CMakeLists: freerouting_autoroute PRIVATE-links freerouting_scoring; all RESCAN groups updated to include freerouting_scoring+freerouting_interactive. 4 gtests. |
| AutorouteBatchLoop (part 2) | AutorouteBatchLoop_test | Port of Java `AutorouteBatchLoop.run()` lines 459–661 (T408b). Stagnation detection: pass-local counter + one-time fanout recovery (remove_tails + recompute stats + reset) + global best tracker; both fire request_stop()+break at STAGNATION_PASS_LIMIT. Post-loop: final best-board restore (bh.get_max_score() vs current), tail cleanup condition, bh.clear() + PerformanceProfiler. 6 gtests total. ctest 1105/1105. |
| BatchAutorouter (T409 rewire) | — | Deleted interim `route_all()` loop and `RouteResult` struct. `Freerouting.cpp` now calls `AutorouteBatchLoop(&autorouter).run()` directly — stagnation detection stops infinite loops. CMakeLists.txt: `freerouting` binary uses RESCAN link group (freerouting_scoring ↔ freerouting_interactive circular dep). E2E: Issue026 7.9s exit (was timeout), Issue107 64.5s exit (was timeout). ctest 1107/1107. |
| BatchOptimizer (T414 part 3) | BatchOptimizer_test | Port of Java `autoroute/pipeline/BatchOptimizer.java` lines 280–587: `run_batch_loop()` (preflight bypass, `best_board_` init via `deep_copy`, pass loop with 2.5% improvement threshold, `timeout_string` parsing, per-pass accept/reject), `restore_incumbent_board()` (`owned_board_ = best_board_->deep_copy()`), `optimizer_candidate_rejection_reason()` (CONNECTIVITY_REGRESSION / DRC_COUNT_REGRESSION / OPTIMIZER_SCORE_NOT_IMPROVED), `parse_timespan_seconds()` helper (s/m/h units). 4 new gtests. 18/18 BatchOptimizer tests pass. ctest all pass. |
| BatchOptimizer (T413 part 2) | BatchOptimizer_test | Added `opt_route_pass` (Java 632–824, sequential — T423 parallelizes), `opt_route_item` (832–852), `opt_route_item_on_board` (854–941, static, rips+reroutes item using a temporary BatchAutorouter), `get_item_position` (943–950). Added `total_weighted_trace_length()` to BoardStatistics. Fixed `class ItemSet` forward-decl bug. 4 new gtests. ctest 1121/1121. |
| BatchOptimizer (T412 part 1) | BatchOptimizer_test | Port of Java `autoroute/pipeline/BatchOptimizer.java` lines 73–107 (ctor/factory, `createForHeadless`, `normalizeAlgorithm`), 108 (`isTimedOut`), 112 (`containsOnlyUnfixedTraces`), 157–221 (`evaluatePreFlightGuards`, 4 guards), 227–279 (`areAllViasMandatoryLayerTransitions`), 589–631 (`prepareCandidateItems`, SEQUENTIAL + PRIORITIZED), 1146–1157 (`calculateIncompleteCount`), 1158–1250 (`ReadSortedRouteItems` via-prefer ascending-x scan), 1117–1145 (NamedAlgorithm metadata). Deleted stale `OptimizeRouteTask.{h,cpp,_test.cpp}`. Added `freerouting_drc` to autoroute test RESCAN group. 10 gtests. ctest 1117/1117. |
| AutorouteAttemptState | AutorouteAttemptState_test | Enum + helpers (C++ adds NOT_ROUTED vs Java) |
| AutorouteControl | - | Routing parameters |
| AutorouteEngine | - | Routing coordinator |
| BatchAutorouter | - | Batch routing |
| BoardUpdateStrategy | BoardUpdateStrategy_test | Enum + helpers |
| Connection | - | Connection handling |
| DestinationDistance | - | Cost functions |
| DrillPage | DrillPage_test | Port of drill/DrillPage.java: obstacle cutouts -> convex pieces -> ExpansionDrill per piece; net-no caching + invalidate; attach_smd pin-center locations |
| DrillPageArray | DrillPageArray_test | Port of drill/DrillPageArray.java: page grid, overlapping_pages, invalidate/reset |
| ExpandableObject | ExpandableObject_test | Interface; `get_shape()` returns `IntBox` (C++ port uses IntBox everywhere) |
| ExpansionDrill | ExpansionDrill_test | Port of drill/ExpansionDrill.java: real calculate_expansion_rooms via engine complete_expansion_room |
| ExpansionRoom | - | Expansion grid (canonical: Complete/FreeSpace/Obstacle/Incomplete rooms + ExpansionDoor) |
| SortedRoomNeighbours | SortedRoomNeighbours_test | Base any-angle room neighbour collection + 1-D/2-D door creation; `calculate` uses `select_calculation_mode` to dispatch to the 45° (8 directions) or orthogonal (4 directions) variant (WP-10 Inc E/F/G) |
| Sorted45DegreeRoomNeighbours | Sorted45DegreeRoomNeighbours_test | 45° room completion: touching sides, door creation, room enlargement, new incomplete rooms (WP-10 Inc F) |
| SortedOrthogonalRoomNeighbours | SortedOrthogonalRoomNeighbours_test | 90° room completion: 4 touching sides, door creation, room enlargement, new incomplete rooms (WP-10 Inc G) |
| CompleteFreeSpaceExpansionRoom | CompleteFreeSpaceExpansionRoom_test | implements `board::SearchTreeObject` (Storable: tree_shape_count==1, get_tree_shape=IntBox, compare_to by reversed id / -1 for non-rooms; is_obstacle/is_trace_obstacle true; shape_layer=layer) + net_dependent flag + remove_from_tree (WP-10 Inc A) |
| FoundConnectionInserter | FoundConnectionInserter_test | Port of Java `autoroute/path/FoundConnectionInserter.java`: `get_instance`, `insert_trace` (spring-over + forced polyline insert with the stub-tail cleanup), `insert_neckdown`, `try_neck_down`, `insert_fanout_micro_neckdown`, `insert_via` (via-mask search + `ForcedViaAlgo::check`), the fanout diagnostics, and the two `connect_to_trace` calls on `first_corner`/`last_corner` (WP-10 Inc P). Replaces the deleted `InsertFoundConnectionAlgo` stub. |
| ItemAutorouteInfo | ItemAutorouteInfo_test | Item routing state; `get_expansion_room` (WP-10 Inc D), `reset_doors` |
| ItemRouteResult | ItemRouteResult_test | Fields made non-const for assignability; `operator<=>`/`operator==` explicit |
| ItemSelectionStrategy | ItemSelectionStrategy_test | Enum + helpers |
| LocateFoundConnectionAlgo | - | Locate connection algo |
| MazeSearchAlgo | - | Core maze search |
| MazeSearchElement | - | Search nodes |
| MazeSearchRoute | - | Trace construction |
| NamedAlgorithmType | NamedAlgorithmType_test | Enum + helpers |
| PerformanceProfiler | PerformanceProfiler_test | Uses FR_LOG_DEBUG macros |
| RoutingFailureLog | RoutingFailureLog_test | Uses `board::Item` (get_id/get_net_nos); thread-safe with per-info mutex |
| TaskState | TaskState_test | Enum + helpers (to_string/get_task_description/is_active_state added) |

## Not yet compiled (blocked on unported dependencies or stale drafts)

| Class | Reason | Depends on |
|-------|--------|------------|
| BoardHistoryEntry | missing deps | settings/RouterScoringSettings, core/scoring/BoardStatistics (not ported) |
| IncompleteFreeSpaceExpansionRoom | stale shared_ptr draft | FreeSpaceExpansionRoom (draft; canonical lives in ExpansionRoom.h) |
| OptimizeRouteTask | missing dep | BatchOptimizer/BatchOptimizerMultiThreaded (Java only) |
| TargetItemExpansionDoor | stale shared_ptr draft, conflicts | canonical TargetItemExpansionDoor lives in ExpansionRoom.h |

## WP-9 porting notes (2026-09-19)

- `DrillPage::get_drills()` clusters the obstacle tree entries, cuts convex holes out of the page
  (`split_to_convex_with_holes` replicates `PolylineArea::split_to_convex`; equal obstacle shapes are
  deduped via the bounded-corner `tile_contains` check), then creates one `ExpansionDrill` per piece.
- `ExpansionDrill` stores the piece `bounding_box()` (documented IntBox simplification; the exact piece
  shape is only needed for the drill location and attach_smd pin centers).
- `AutorouteEngine::complete_expansion_room()` is a minimal port of Java `completeExpansionRoom`:
  full `ShapeSearchTree.complete_shape()` free-space expansion is not ported (blocker #6). Sub-2D room
  shapes are inflated with `IntBox::offset(1)` so drill-location units produce 2D rooms. Owns rooms via
  `unique_ptr`, and `get_autoroute_search_tree()` now auto-initializes the lazy tree.
- `Pin::drill_allowed()` added to `src/board/Pin.h` (`first_layer() == last_layer()`); Java
  `Item.isDrillable` semantics confirmed to match C++ for Trace/ConductionArea/DrillItem.
- `ShapeSearchTree` stores only Items, so `ExpansionDrill` always creates rooms (no existing-room search);
  newly added obstacles must be inserted into the engine tree explicitly (as the router does).
- The autoroute test link group now also links `freerouting_settings` (AutorouteControl.cpp needs
  `RouterSettings::is_layer_active`).

## WP-10 Increment A porting notes (2026-09-19): rooms storable in the search tree

- `CompleteFreeSpaceExpansionRoom` now derives from `CompleteExpansionRoom` AND `board::SearchTreeObject`
  (mirrors Java `implements CompleteExpansionRoom, SearchTreeObject`). `get_tree_shape()` returns the
  stored `IntBox` directly (`&shape_`, no heap allocation). `compare_to` mirrors Java: reversed room id
  for rooms, `-1` for any non-room storable (so rooms sort before items, matching Java's TreeSet order).
- `ShapeSearchTree::insert(SearchTreeObject&)` delegates to `ShapeTree::insert(Storable&)` which wires
  `set_search_tree_entries`. `clear()` now removes ALL leaves generically (`ShapeTree::remove(to_array())`);
  the old version did `static_cast<Item*>(leaf->object)` which is UB now that rooms occupy leaves.
- `AutorouteEngine::complete_expansion_room` inserts each completed room into the engine tree (Java
  `addCompleteRoom()` line 535). `clear()` removes every room from the tree first. `init_connection`
  purges `is_net_dependent()` rooms when `maintain_database` is set and the net changes (Java
  `initConnection`); `remove_complete_expansion_room` is the minimal version (no neighbour split — C++
  rooms currently have no doors).
- `ExpansionDrill::calculate_expansion_rooms` now finds and reuses a previously stored room, but only
  when the stored room contains the drill location. This containment guard is a C++-side addition:
  Java's complete rooms are maximal free spaces so the location is always contained, whereas the C++
  interim rooms are ~3x3 boxes around the drill location (complete_shape not ported). Without the guard a
  neighbouring drill could wrongly reuse a foreign micro-room.
- Net-dependent tests also confirmed the existing drill tests stay green: rooms are skipped as cutouts by
  `DrillPage` (non-Item entries) and by `calc_pin_center_in_drill` (non-Pin entries).

## WP-10 Increment B porting notes (2026-09-22): `ShapeSearchTree::complete_shape()`

Ported `ShapeSearchTree.completeShapeUnlocked()` as a tested **board-level** API (board lib cannot depend on
autoroute; the engine rewiring is the next iteration). New public structs in `ShapeSearchTree.h`:

- `CompleteShapeInput { const TileShape* shape; const TileShape* contained_shape; int layer; int net_no;
  SearchTreeObject* ignore_object; const TileShape* ignore_shape; }` — `shape == nullptr` means "whole board box".
- `CompleteShapePiece { unique_ptr<TileShape> shape; unique_ptr<TileShape> contained_shape; }`.

`complete_shape()` flow (mirrors Java):
1. `start_shape = board.getBoundingBox()`, intersected with `input.shape` when present; pushed as one piece.
2. Deterministic leaf walk over the tree using a local `std::vector<TreeNode*>` stack. **Documented deviation**:
   Java returns empty when `root == null`; here an empty tree completes the room to the whole board box
   (matches expected empty-board drill behaviour — the old engine shortcut).
3. Leaves sorted by `compare_to` before processing (Java `Collections.sort(overlappingLeaves)`).
4. Obstacle loop: skip objects that are not a trace obstacle on the input net / different layer / the ignore
   object. Compute `intersection_of_two_shapes`; if 2D and it is a free-space room fully inside the ignore
   shape, ignore (reuse); else `restrain_shape` into `new_result` and union the pruned
   `IntOctagon` bounding shape.
5. `divide_large_room(board_box, result)` before returning.

Private helper ports with comments on fidelity:
- `intersection_of_two_shapes`: `to_Simplex()` both, `Simplex::intersection`, `simplify()`.
- `shape_contains`: exact containment via `RegularTileShape::contains(RegularTileShape)` when both operands
  are regular shapes; otherwise conservative `false` (only used to decide free-space-room reuse).
- `restrain_shape`: obstacle → `Simplex`; iterate `border_line(i)` segments where the room shape is
  intersected in its interior; pick cut line by max `distance_to_the_left` (Java `distanceToTheLeft`,
  verified byte-identical to C++ `TileShape::distance_to_the_left`); intersect room with the opposite
  halfplane; else-branch looks for a collinear cut, splits contained shape, recurses on the rest.
- `divide_large_room`: sections via `IntBox::divide_into_sections` when `width/height > max_section_width_`
  (Java `divideLargeRoom`, Production board only).

Supporting ports:
- `TileShape::is_intersected_interior_by(const LineSegment&)` + 3-arg overload (TileShape.java:923-1022).
- `LineSegment(const TileShape&, int p_no)` constructor (mirrors the PolylineShape ctor).
- `BasicBoard::get_bounding_box()` virtual (defined in the .cpp — header only forward-declares IntBox), plus
  `RoutingBoard` by-value override. Fixed a downstream break in `core/scoring/BoardStatistics.cpp` that bound
  the by-value result to `const auto&`.
- `SearchTreeObject::is_free_space_room()` virtual (default `false`), overridden `true` in
  `CompleteFreeSpaceExpansionRoom`.

Testing notes:
- `ShapeSearchTree_complete_shape_test.cpp` (9 gtests). `FakeObstacle` must retain the leaves the tree
  hands to `set_search_tree_entries` (the tree only references them; a no-op impl leaves a dangling root →
  segfault — the same Storable contract the real `CompleteFreeSpaceExpansionRoom` already honours).
- Invariant-based assertions used where exact piece geometry is hard to hand-derive (pieces must not overlap
  the obstacle interior, contained-shape corners covered).
- A free-space-room obstacle with the *contained* shape strictly inside it yields an empty result — this is
  faithful Java behaviour (`restrainShape` finds no cut line), not a bug.

## WP-10 Increment C porting notes (2026-09-22): engine rewiring onto `complete_shape`

`AutorouteEngine::complete_expansion_room` is now a port of `AutorouteEngine.completeExpansionRoom()` running
through `ShapeSearchTree::complete_shape()`, instead of the interim empty-board inflation (was "must be exactly 1
room = the raw box").

Flow (mirrors Java):
1. Door scan: first door with `get_dimension() == 2` to a neighbour `CompleteFreeSpaceExpansionRoom` supplies
   `ignore_object` (the other room) and `from_door_shape` (`door.get_shape()`).
2. `CompleteShapeInput` built with `complete_shape`'s bounded start/contained shapes, the room layer, `net_no_`
   (obstacle filtering in the leaf walk) and the ignore fields.
3. `remove_incomplete_expansion_room(p_room)` — Java `removeIncompleteExpansionRoom()`, but only the engine-list
   erase (no neighbour-tool removal, C++ rooms have no doors); no-op for the stack-allocated rooms the drill
   passes in.
4. First/rest loop over the returned 2-D pieces: the first is added directly, every further piece is re-run
   through `complete_shape` (the Java recalc — the first completion may have changed its shape such that it now
   intersects the others); every resulting 2-D piece becomes a `CompleteFreeSpaceExpansionRoom(layer,
   generate_room_id_no(), piece.shape->bounding_box())` inserted into the engine search tree (Java
   `addCompleteRoom()`).

Starting shape mapping (documented deviation, keeps empty-board drill behaviour identical):
- dimension ≥ 2 room: `CompleteShapeInput.shape = contained = room box` — the completion cannot grow beyond the
  room's own free space. Java's whole-board start would split an *empty* board into 4 sections via
  `divideLargeRoom`; bounding by the room box keeps "exactly one room" for the empty-board drill cases, while
  still splitting around obstacles that the room box intersects.
- sub-2-D room (the unit `TileShape::get_instance(location)` drill shape): start = `room_shape.offset(1.0)`
  (small 3x3 box), contained = the original degenerate point — same observable result as the old inflation, but
  routed through `complete_shape`.

Testing notes:
- `CompleteFreeSpaceExpansionRoomTest.RoomIsRestrainedAroundObstacle`: whole-board room (0,0,10000,10000) vs a
  net-2 wall (4000,0,6000,10000) → non-empty completion, every 2-D piece must avoid the wall interior
  (Simplex intersection dimension < 2), at least one piece differs from the raw box. The old passthrough
  implementation returns the raw box (overlapping the wall) and fails.
- `ctest 482/482` (6 CompleteFreeSpaceExpansionRoom tests, 9 complete_shape tests) + `run_tests` PASSED.

## WP-10 Increment D: net-connectable room doors (2026-09-22)

Port of the door-mechanics prerequisites for the room/door maze search (`ItemAutorouteInfo.getExpansionRoom`,
`ObstacleExpansionRoom.createOverlapDoor`, `CompleteFreeSpaceExpansionRoom.calculateTargetDoors`,
`AutorouteEngine.removeAllDoors`).

- `ItemAutorouteInfo::get_expansion_room(p_index, ShapeSearchTree*)` — was a stub returning nullptr. Room array
  is sized to `item->tree_shape_count(tree)`, resized preserving already created rooms (`std::vector::resize(count,
  nullptr)`), out-of-range index logs an `FRLogger` warning and returns nullptr, lazy creation of
  `new ObstacleExpansionRoom(item, index, tree)`. `reset_doors()` walks the array; the destructor frees the rooms.
- `ObstacleExpansionRoom` — new tree-based constructor `(Item*, int, ShapeSearchTree*)` computing layer
  (`item->shape_layer(index)`), shape (bounding box of `item->get_tree_shape(tree, index)`) and the Java room id
  `(item->get_id() << 10) | index`; the 4-arg constructor previously hard-coded room id 0 and is now fixed to the
  same formula.
- `ObstacleExpansionRoom::create_overlap_door(ObstacleExpansionRoom*)` — port of Java `createOverlapDoor()`:
  existing-door guard (`door_exists`) → both items `is_routable()` → `shares_net` → for rooms of the same item the
  item must be a `PolylineTrace` and the shape indices consecutive (`|index_a - index_b| == 1`) →
  `new ExpansionDoor(this, other, 2)` stored on both sides.
- `CompleteFreeSpaceExpansionRoom::calculate_target_doors(TreeEntry, net_no, ShapeSearchTree*)` — port of Java
  `calculateTargetDoors()`. `set_net_dependent()` is called unconditionally first (Java does the same). The Java
  `instanceof Connectable` guard is mapped to `board::Item` (documented divergence — the C++ `Connectable`
  interface is a dead draft implemented by no real item): the entry object must be a trace/via/pin or
  `ConductionArea`, must `contains_net(net_no)`, and its tree shape must intersect the room shape
  (`IntBox::intersects(tree_shape->to_Simplex())`). The connection shape is approximated by the item's tree shape
  instead of Java's exact `Connectable::getTraceConnectionShape` (drills return a center point there). Creates a
  `TargetItemExpansionDoor` and stores it via `add_target_door`.
- `TargetItemExpansionDoor` — ctor now takes the `ShapeSearchTree*` and computes the real door shape
  `room.get_shape().intersection(item tree shape bounding box)`; `get_shape()` overridden (was inheriting
  `EMPTY` from the base door shape computation of two rooms, the second room being null); dimension now 2
  (Java `getDimension()==2`); `item` stays public — `MazeSearchAlgo::is_destination` reads `target_door->item`.
- `AutorouteEngine::remove_all_doors(ExpansionRoom*)` — public port of Java `removeAllDoors()`; wired as the
  first step of `remove_incomplete_expansion_room` (Java `removeIncompleteExpansionRoom()` line 368). Because the
  C++ incomplete rooms are owned by the engine's `unique_ptr` vector (Java relies on the garbage collector), the
  door-transitive walk collects every door-connected incomplete free-space room and destroys them only after the
  whole walk, so no door iteration touches a deleted room; the walk removes each door from both sides
  (`other->remove_door(door)`, then `current->clear_doors()`).
- Deliberately NOT ported in this increment (all closed later): the Java `SortedRoomNeighbours` door-*creation*
  family (base class in WP-10 Inc E, 45° variant in Inc F, `SortedOrthogonalRoomNeighbours` in Inc G) and the
  neighbour-split half of Java `removeCompleteExpansionRoom` (WP-10 Inc H) — these needed the `TileShape` +
  `contained_shape` room generalization of Increment E.

## WP-10 Increment E: `SortedRoomNeighbours` (base) — 2026-09-26

Port of `java/app/freerouting/autoroute/expansion/SortedRoomNeighbours.java` (806 lines) as
`src/autoroute/SortedRoomNeighbours.h` / `.cpp`. This is the class that actually *creates* the doors of a room
shape; the 45°/orthogonal subclasses and the room-enlargement half are still missing.

### Ported

- `SortedRoomNeighbour` (Java inner class) — `compare_to()` in four stages (side number, distance to the side
  corner, distance to the last corner, neighbour-corner line direction for the "short 1-dim. touch at a fork link"
  tie-break), the Java `c_dist_tolerance` of 1, and the lazily precalculated `first_corner()`/`last_corner()`
  (`std::optional<IntPoint>` mirrors the Java `precalculatedFirstCorner` cache).
  **Deviation:** when the tie-break resolves to 0 the C++ comparator falls back to the search tree object ids
  (`SearchTreeObject::get_id()`), because the Java `TreeSet` would otherwise keep an arbitrary one of several
  geometrically equal neighbours.
- `calculate_neighbours(ExpansionRoom*, net_no, ShapeSearchTree*, room_id_no)`:
  - creates a `CompleteFreeSpaceExpansionRoom` when the from room is an `IncompleteFreeSpaceExpansionRoom`
    (borrowed by the result, handed to the caller via `release_completed_room()`), uses the room itself for an
    `ObstacleExpansionRoom`, warns and returns `nullptr` for any other type (Java throws);
  - walks `overlapping_tree_entries` sorted by `(get_id(), shape_index)` for determinism, skipping the room itself;
  - own-net objects that are no trace obstacle go into `own_net_objects` (the door calculation for them is
    delayed until the room shape stops changing);
  - intersection dimension 2 → `ObstacleExpansionRoom::create_overlap_door()` for routable items (a free-space
    room overlapping a tree object only produces a trace log, as in Java);
  - dimension 1 → `TileShape::touching_sides`, a sorted neighbour entry, then `insert_door_ok` and a
    dimension-1 `ExpansionDoor` added to both rooms;
  - dimension 0 → `equals_corner`/`contains_on_border_line_no` corner classification with the Java preference
    for the *previous* border line of the neighbour corner;
  - dimension < 0 → debug log and skip.
- `insert_door_ok` overloads: `(ExpansionRoom*, ExpansionRoom*, const TileShape&)` — `door_exists` guard, both
  obstacle rooms ⇒ `shares_net`, both free-space rooms ⇒ true, mixed ⇒ fork-parallelity check on the door line;
  `(ObstacleExpansionRoom*, const Line&)`. Java's nullable door line is `std::optional<Line>`; a disengaged one
  is rejected with a warning (a point-shaped door has no door line). `Polyline::arr` holds the closing start
  line at index 0 and the closing end line last, so `arr[room_index + 1]` is the trace line following the room.
- `calculate_incomplete_rooms_with_empty_neighbours(ObstacleExpansionRoom*, AutorouteEngine*)`: per border line
  of the room shape that passes `insert_door_ok`, a half-plane room shape (`line.opposite()`) plus the
  intersection with the room shape as contained shape are registered with the engine and connected by a
  dimension-1 door. Null arguments return early (Java has no such guard).

### Supporting ports required by the above

- `ExpansionRoom::get_shape_tile()` — the Simplex view of the room shape (Java returns a `TileShape`);
  `CompleteFreeSpaceExpansionRoom`/`ObstacleExpansionRoom`/`IncompleteFreeSpaceExpansionRoom` gained Simplex
  constructors, `set_shape_tile()` and the override. `get_tree_shape()` therefore returns the exact Simplex
  instead of the old `IntBox` (the room bounding box is still available through `get_shape()`).
- `SearchTreeObject::get_id()` — deterministic comparator tie-break (test fakes updated).
- `TileShape::equals_corner`, `TileShape::prev_no`, `TileShape::next_no`, `TileShape::touching_sides`, and the
  static `TileShape::intersection_of` (which `ShapeSearchTree::intersection_of_two_shapes` now delegates to).

### Divergence found and fixed while porting

`TileShape::intersection_of` simplified *every* result, but Java `Simplex.intersection()` does not simplify.
`Simplex::simplify()` only tests whether the border lines are 45° multiples and whether the corners are
bounded, so a valid 0/1-dimensional intersection (for example an octagon room shape intersected with the
opposite half-plane of its own border line, which is exactly the empty-neighbour case) was converted into a
degenerate `IntOctagon` reporting `dimension() == -1` and `is_empty() == true`. The result was that
`calculate_incomplete_rooms_with_empty_neighbours` silently created no rooms at all. Only 2-dimensional results
are simplified now; sub-2-D results stay `Simplex`, which is what Java returns.

### Testing notes

- `SortedRoomNeighbours_test.cpp` (15 tests): empty board, unexpected room type, 1-D neighbour with door on both
  sides and ownership release, 2-D free-space overlap ignored, point touch with corner flags and no door,
  counterclock sorting across three sides, own-net objects vs. trace-obstacle neighbours, obstacle-room 2-D
  overlap door for a same-net item / ignored other net / 1-D door to a same-net item room, all `insert_door_ok`
  branches (net check, free-space pair, point-shaped door, existing door), fork-parallelity for both trace
  segments, incomplete rooms for empty neighbours (2 parallel border lines of the octagon room shape) incl.
  `remove_all_doors` cleanup, null-argument guard, and corner accessor caching.
- **ctest 515/515 + run_tests PASSED.** The 4 previously failing `RatsNestTest` cases are fixed as well: they
  modelled unrouted pins as isolated vias, while Java `NetIncompletes` skips `item->is_tail()` and an isolated
  via is a tail (SMD pins are `DrillItem`s without that restriction).
- Gotcha: `ExpansionDoor::other_room` is overloaded on `ExpansionRoom*` and `CompleteExpansionRoom*`; for an
  `ObstacleExpansionRoom*` argument the *complete*-room overload wins and returns `nullptr` for an incomplete
  neighbour, so the base overload has to be selected explicitly.

Testing notes:
- `ItemAutorouteInfo_test.cpp` (10 tests): room creation/caching/out-of-range; per-shape rooms for a two-segment
  trace; overlap doors (same net ↔ created, different nets ↔ denied, same trace consecutive ↔ created,
  non-adjacent ↔ denied), each with the existing-door guard; target doors for an overlapping same-net item incl.
  door shape and dimension, and skips for disjoint rooms / other nets / non-item Storables; engine
  `remove_all_doors` clearing both door sides and `complete_expansion_room` removing the registered incomplete
  room from the database.
- **ctest 495/499** (4 failing tests are the pre-existing untracked `DesignRulesChecker_test.cpp` from the
  in-progress DRC rework — no autoroute dependency) + `run_tests` PASSED.

## WP-10 Increment F: `Sorted45DegreeRoomNeighbours` — 2026-09-27

Port of `java/app/freerouting/autoroute/expansion/Sorted45DegreeRoomNeighbours.java` (810 lines) as
`src/autoroute/Sorted45DegreeRoomNeighbours.h` / `.cpp`. 45° is the default route angle of the Java autorouter,
so this is the variant the maze search needs.

### Ported
- `Sorted45DegreeRoomNeighbour`: the 8 border lines (0 bottom, 1 lower-right diagonal, 2 right, 3 upper-right
  diagonal, 4 top, 5 upper-left diagonal, 6 left, 7 lower-left diagonal), `calculate_first_touching_side()` /
  `calculate_last_touching_side()` with the Java `equals_corner` + `corner_distance` rules, and the
  `edge_interior_touches_obstacle` bit vector filled during the tree walk
- `calculate_neighbours()`: completed room creation, deterministic entry order, immediate
  `calculate_target_doors` for own-net free-space entries, 2-D overlap doors for obstacle rooms, dimension-1
  doors for the touching neighbours
- `add_sorted_neighbour()`: counterclock insert with the Java `TreeSet` duplicate drop; a neighbour that
  contains the room shape (`last_touching_side < 0`) is dropped
- `remove_not_touching_border_lines()` + `try_remove_edge_line()`: free room sides are set to `±CRIT_INT` and
  re-normalized, the result is completed with `ShapeSearchTree::complete_shape` (largest 2-dimensional door as
  `ignore_shape`) and applied only when the area grows (endless-loop guard)
- `calculate_new_incomplete_rooms()` (free space, 8 `first_touching_side` cases),
  `calculate_new_incomplete_rooms_for_obstacle_expansion_room()`,
  `calculate_edge_incomplete_rooms_of_obstacle_expansion_room()`
- `calculate()`: Java recursion — `try_remove_edge_line` restart, `complete_shape` fallback for a completed from
  room, retry loop over the new incomplete rooms, ownership release of the completed room

### Dispatch

`SortedRoomNeighbours::calculate()` selects the 45° implementation when the autoroute search tree has
8 bounding directions, using the new public `datastructures::ShapeTree::get_bounding_directions()`.
A 4-direction tree dispatches to `SortedOrthogonalRoomNeighbours` (WP-10 Inc G).
`AutorouteEngine::add_complete_room` needed no change because it already calls the base `calculate`.

### Divergences

- C++ `IntOctagon::is_empty()` treats degenerate octagons as empty, while Java compares against the
  `IntOctagon.EMPTY` singleton; C++ `dimension()` therefore returns -1 for 1-dimensional shapes where Java
  returns 1. The port uses local `java_is_empty()` / `java_dimension()` helpers, so the Java branch behaviour
  is preserved without changing the shared geometry class.
- The C++ `ExpansionDoor` has no own door shape, so `try_remove_edge_line` passes the intersection box of the
  door rooms as the `ignore_shape` of `complete_shape`.
- Java `ShapeSearchTree.completeShape()` returns an empty result for a tree without a root; the C++
  `complete_shape()` uses the whole board, so the empty-tree case is handled explicitly in the port.

### Testing notes

- `Sorted45DegreeRoomNeighbours_test.cpp` (11 tests): empty tree, unexpected room type, left neighbour with
  first/last touching side 5/7 and the interior-touch flag 6 plus its dimension-1 door, containing neighbour
  (door created, neighbour dropped), non-overlapping neighbour skipped, counterclock sorting of the 4 axis-side
  neighbours, room enlargement by edge removal, second enlargement rejected, new incomplete rooms between
  neighbours (2-dimensional doors, bounded by the board), `calculate` enlargement + completion, and the
  base-class dispatch to the 45° implementation.
- Verified values for the 30-unit cut-square room: the left neighbour shares the edge `x == 0` between
  `y == 30..70`, `first_touching_side == 5`, `last_touching_side == 7`, only side 6's interior touches.
- Note: rooms inserted into a test search tree must outlive the tree (the tree keeps pointers to them).
- **ctest 526/526** + `run_tests` PASSED.

## WP-10 Increment H: `AutorouteEngine` room-database housekeeping — 2026-09-27

Port of the three remaining room-database methods of `java/app/freerouting/autoroute/maze/AutorouteEngine.java`
(the C++ engine is the post-refactor counterpart of the Java `MazeSearchAlgo`).

### Ported
- `remove_complete_expansion_room()` (Java `removeCompleteExpansionRoom`, `AutorouteEngine.java:377-412`), now
  public like in Java, with the neighbour-split half: for every door the door is removed from the neighbour, the
  room/neighbour intersection is computed from the exact Simplex shapes, and a **1-dimensional** intersection
  creates a new incomplete free space room — shape = half plane behind the neighbour's `touching_sides` border
  line (`border_line().opposite()`), contained shape = the intersection, registered with
  `add_incomplete_expansion_room()` and connected to the neighbour by a dimension-1 `ExpansionDoor` on both
  sides. Afterwards `remove_all_doors()`, `remove_from_tree()`, the database erase (with the Java warning when
  the room is not registered) and the engine-owned `unique_ptr` release
- `complete_neighbour_rooms()` (Java `completeNeighbourRooms`, `AutorouteEngine.java:567-592`): completes the
  incomplete free space neighbours and restarts the door iteration on the updated door list; an obstacle room
  neighbour gets its doors calculated only once (`all_doors_calculated()` / `set_doors_calculated()`)
- `get_first_incomplete_expansion_room()` (Java `getFirstIncompleteExpansionRoom`)

### Gotchas and divergences
- `ExpansionDoor::other_room()` **must** be called through an `ExpansionRoom*`: the `CompleteExpansionRoom*`
  overload `dynamic_cast`s the result and therefore returns `nullptr` for a door to an incomplete room. This is
  the C++ counterpart of the explicit `(ExpansionRoom) room` cast in the Java `completeNeighbourRooms()` code,
  and the reason the naive port silently completed nothing.
- Java additionally calls `drillPageArray.invalidate(roomShape)`. The C++ engine does not own a `DrillPageArray`
  (wiring one needs `rules::BoardRules::get_default_via_diameter()`, still missing), so that line is not ported.
- A 1-dimensional room intersection is created as an `IncompleteFreeSpaceExpansionRoom` with a half-plane
  shape and the segment as contained shape — the same pattern as
  `SortedRoomNeighbours::calculate_incomplete_rooms_with_empty_neighbours()`.

### Testing notes

- `AutorouteEngine_test.cpp` (8 tests): first incomplete room `nullptr` on an empty database / added /
  cleared, neighbour split creates the half-plane incomplete room with a dimension-1 door and empties the search
  tree, 2-D overlap neighbour skipped, `nullptr` room ignored, unregistered room handled (warning path),
  `complete_neighbour_rooms()` completes an incomplete free space neighbour into the tree,
  `complete_neighbour_rooms()` calculates an obstacle neighbour's doors only once, `nullptr` room ignored.
- The half-plane result relies on the engine's default 45° search tree: the `touching_sides` border line of a
  45° room yields a diagonal half plane.
- **ctest 547/547** + `run_tests` PASSED.

## WP-10 Increment I — `MazeSearchAlgo` room/door expansion core (2026-09-27)

Port of `java/app/freerouting/autoroute/maze/MazeSearchEngine.java` (1258 lines) into
`src/autoroute/MazeSearchAlgo.h/.cpp` (247 + 1175 lines). The 227-line grid-based A* is
**deleted**, not patched.

### Ported surface
| C++ | Java |
|-----|-------|
| `MazeSearchAlgo::get_instance(start, dest, engine, ctrl, stoppable)` | `MazeSearchEngine.getInstance` |
| `init()` | same, incl. the tie-pin reduction (WP-10 Inc T) |
| `find_connection()` / `occupy_next_element()` | same |
| `expand_to_room_doors()` | `expandToRoomDoors` |
| `expand_to_target_doors()` | `expandToTargetDoors` |
| `expand_to_door()` / `expand_to_door_section()` | same |
| `door_is_small()` / `room_shape_is_thick()` | same |
| `check_neck_down_at_dest_pin()` | same |
| `segment_projection()` | `segmentProjection` |
| `describe_expandable()` / `describe_room()` | same (logging) |
| `MazeSearchAlgo::Result::destination_door` is an `ExpandableObject*` | `Result.destinationDoor` |

`MazeListElement` (the second class of `MazeSearchElement.h/.cpp`) is the Java class:
`ExpandableObject* door`/`backtrack_door`, `CompleteExpansionRoom* next_room`, `FloatLine
shape_entry`, `ripup_cost`, and `compare_to()` with the Java tie-break chain
**sorting value → expansion value → door id → section number**. The queue is a
`std::set`, the counterpart of the Java `TreeSet`: equal elements collapse into one entry
and `begin()` is the cheapest element.

### New prerequisite APIs
`IntPoint::get_id()`, `IntBox::get_id()`, `ExpandableObject::get_id()` (pure virtual),
`ExpansionDoor::get_id()` (order-independent room-id pair), `TargetItemExpansionDoor::get_id()`
and `is_destination_door()`, `ExpansionDrill::get_id()`, `DrillPage::get_id()`,
`IncompleteFreeSpaceExpansionRoom::get_room_id()` (`31 * shape_id + layer`),
`TileShape::min_width()`/`max_width()` (dispatched to IntBox/IntOctagon/Simplex),
`AutorouteControl::bend_costs`, `RouterSettings::get_bend_cost(int)`,
`Pin::min_width(int)`, `Pin::get_trace_neckdown_halfwidth(int)`,
`AutorouteEngine::get_maintain_database()`, `AutorouteEngine::get_rooms_with_target_items()`
(room-id ordered), and a const `CompleteExpansionRoom::target_doors()` overload.

### Gotchas and divergences
- **Java compares `FloatPoint` by reference** in `segmentProjection` (`firstProjection.a ==
  toSegment.a`). The only way that is true is the endpoint reuse inside
  `FloatLine::segment_projection`, so the C++ port uses value equality, which expresses the
  same intent and is the only sane translation for a value type.
- `TileShape` has no `bounding_octagon()`. `door_is_small()` derives the octagon from the
  bounding box, which is identical for the `IntBox`-based C++ doors.
- The C++ `Connectable` interface is a dead draft implemented by no real item. As in
  `calculate_target_doors()`, "connectable" means `is_trace() || is_via() || is_pin() ||
  ConductionArea`, and the connection shape is the item tree shape.
- `FloatLine` has no default constructor (Java has no no-arg `FloatLine` either), so
  `MazeListElement` is not default-constructible: `occupy_next_element()` holds the popped
  element in a `std::optional` and `expand_to_door()` holds the new shape entry in one too.
- The C++ `AutorouteControl` default constructor leaves the per-layer arrays empty, where Java
  would raise an exception. `MazeSearchAlgo` therefore reads them through bounds-checked
  accessors (`is_layer_active`, `compensated_trace_half_width_for_layer`,
  `bend_cost_for_layer`, `trace_costs_for_layer`) that log and fall back to the neutral value.
- `rules::AngleRestriction::NINETY_DEGREE` is spelled `RIGHT` in the C++ rules module.

### Deliberately deferred (documented in the code, never silently stubbed)
- `MazeExpansionEngine` — `expand_to_other_layers`, `expand_to_drill_page`,
  `expand_to_drill`, `expand_to_drills_of_page`. Until then a drill reached from a
  non-drill door is not expanded.
- `MazeRipupResolver` — ported in WP-10 Increment J.
- `MazeTraceShover` — ported in WP-10 Increment K.
- `RoutingBoard::check_forced_trace_polyline` — the thin-room line check in
  `expand_to_target_doors` is logged and skipped.
- ~~`ShapeSearchTree::reduce_trace_shape_at_tie_pin`~~ — ported in WP-10 Increment T (2026-10-06).
- Fanout: the `mazeExpansionList.add` escape-length filter needs
  `AutorouteControl::fanout_start_pin_center`, which does not exist in C++ yet. The Java seed of
  the RNG from `ctrl.ripupCosts` is ported in Increment J (`MazeRandom`).

### Current end-to-end status
The target-door calculation **is** wired: `calculate_target_doors()` is called from all three
`Sorted*RoomNeighbours::complete_expansion_room()` (`SortedRoomNeighbours.cpp:648`,
`Sorted45DegreeRoomNeighbours.cpp:435`, `SortedOrthogonalRoomNeighbours.cpp:336`) and unit-tested —
task 3.14 was verified done in WP-10 Increment J, the old blocker text was stale. Phase 4.4 landed in WP-10 Increment P: `FoundConnectionInserter` is ported
(`FoundConnectionInserter.h/.cpp`, the stale `InsertFoundConnectionAlgo` stub is deleted) and the
`RoutingBoard` forced-trace prereqs (`check_forced_trace_polyline`, `insert_forced_trace_polyline`,
`insert_forced_trace_segment`, `connect_to_trace`) are in. What still blocks a maze route from
reaching the board is the `AutorouteEngine::autoroute_connection()` rewiring off the legacy grid
A* — that is now the only remaining wiring gap.

### Testing notes
- `MazeSearchAlgo_test.cpp` (12 tests): `Result` defaults, `ALREADY_RIPPED_COSTS`, construction
  state, control round-trip, `get_instance` rejecting a missing engine, `get_instance` failing
  without start doors, `init()` failing without an engine, `find_connection()` without an
  expansion list, `occupy_next_element()` on an empty list, and `reconstruct_path()` following a
  backtrack chain / stopping on a self-reference.
- `MazeSearchElement_test.cpp` (12 tests): element defaults, `reset()`, `reset_section_array`,
  the full `compare_to` tie-break chain, the `TreeSet` duplicate collapse in a `std::set`, the
  sorting order, and insertion-order-independent determinism.
- `IncompleteFreeSpaceExpansionRoomTest.Construction` was updated: it asserted the old
  placeholder `get_room_id() == 0`, which the ported Java `getId()` (`31 * shape_id + layer`)
  replaces.
- **ctest 572/572** + `run_tests` PASSED.

## WP-10 Increment J — `MazeRipupResolver` (2026-09-27)

### Ported surface
- NEW `src/autoroute/MazeRipupResolver.h/.cpp` (74 + 385 lines) — the 269-line Java
  `MazeRipupResolver` with `check_ripup()`, `check_leaving_ripped_item()`,
  `calc_fanout_via_ripup_cost_factor()` (`FANOUT_COST_CONSTANT = 20000`) and the private
  `enter_through_small_door()`, including the `CHECK_RIPUP` trace line.
- NEW `src/autoroute/MazeRandom.h` — header-only 48-bit LCG, a bit-exact `java.util.Random` port
  (`0x5DEECE66D` / `0xB`, `next(bits)` on the post-increment state, `nextDouble()` from 26+27 bits).
- `MazeSearchAlgo` owns the resolver and exposes `ripup_resolver()`, `search_tree()` and
  `random_generator()`; `set_control()` re-seeds the generator from `control.ripup_costs`, the
  counterpart of the Java constructor's `randomGenerator.setSeed(ctrl.ripupCosts)`.
- `MazeSearchAlgo::expand_to_room_doors()` now uses the resolver on both paths: a thick free space
  room behind a small door is entered only when `check_leaving_ripped_item()` allows it, and an
  obstacle room is entered with the calculated ripup costs.
- `RouterSettings::get_start_ripup_costs()` — needed by the `preserveFanoutProtection` threshold.

### Gotchas and divergences
- **The shove branch is emulated, not skipped**: Java tries `shoveTraceRoom()` and, when it fails,
  enqueues a delayed `MazeListElement` (`already_checked = true`, `room_ripped = true`,
  `ripup_cost = ripupCosts`) so the room can be shoved through another door section, then returns.
  The C++ port keeps that whole path; since WP-10 Increment K the shove attempt itself is real
  (`MazeTraceShover::shove_trace_room`).
- `Connection::get()` is still a C++ stub (returns the precalculated connection or `nullptr`), so
  an uncalculated connection contributes no detour discount — `detour` stays 1 and the ripup cost
  is not divided. This is the one numeric divergence of `check_ripup()`.
- The C++ doors/rooms carry `IntBox` shapes, so the small-door check polyline is derived from the
  door bounding box rather than the exact Java `TileShape`.
- `RouterSettings` holds a plain `int start_ripup_costs = 100` where Java has a nullable `Integer`
  (unset = 1); the resolver falls back to 1 when the settings pointer is null.
- The ported `Trace::get_normal_contacts(point, ...)` only detects a contact at the corners of a
  trace, so fanout-protection tests must place the contact's end corner on the contact point.

### Testing notes
- `MazeRipupResolver_test.cpp` (31 tests, 3 suites): the `MazeRandom` sequences of the workspace
  JDK 25 for 6 seeds plus `next(32)`/`next(8)`; fanout protection for a shove-fixed 2-corner
  contact and its rejection for 1 or 3 corners; the ripup costs 50000 (plain), 5000 (fanout
  protected), 49782 (randomized, pass 4, seed 1000) and 49838 (seed 1001) — all taken from a
  throwaway Java program running the Java cost formula; already-ripped and shoved-room rejections;
  the small-door guards.
- **ctest 603/603** + `run_tests` PASSED; `tests/data/Issue022-AutoRouter_interrupted.dsn` still
  routes end to end (23%, 12 nets in the SES).

## `MazeTraceShover` (WP-10 Increment K, 2026-09-30)

- **Port**: `src/autoroute/MazeTraceShover.h` (61 lines) + `MazeTraceShover.cpp` (454 lines) from
  the 316-line Java `freerouting/autoroute/maze/MazeTraceShover.java`. Public surface:
  `check_shove_trace_line()` (static), `shove_trace_room()` (static) and `end_points_matching()`
  (static), plus the `DoorSection { ExpansionDoor* door; int section_index; FloatLine line; }`
  result struct that the caller expands into.
- **Wiring**: `MazeSearchAlgo::expand_to_room_doors()` previously logged a "shove not ported"
  divergence and unconditionally enqueued the delayed ripup element. It now calls
  `MazeSearchAlgo::shove_trace_room()` (declared in the header, implemented right after
  `room_shape_is_thick()`), which tries the left door section and then the right one via
  `expand_to_door_section()`. The delayed element with `already_checked = true`,
  `room_ripped = true` and the calculated ripup cost is enqueued only when a section returns
  `false`, which is the Java `shoveTraceRoom` contract.
- **Porting traps hit** (both cost a build cycle):
  1. The canonical C++ `DrillItem` is defined in **`src/board/Via.h`**; the stale
     `src/board/DrillItem.h` is not in any target and does not even compile. The shover needs the
     real `DrillItem` for `end_points_matching()`, so the include must be `board/Via.h` and the
     center comes from `item->get_center()`.
  2. `ExpansionDoor::other_room()` is **overloaded** (`ExpansionDrill*`, `CompleteExpansionRoom*`,
     `ExpansionRoom*`). Java's `(ExpansionRoom) room` cast means the base overload, so both call
     sites need `static_cast<ExpansionRoom*>(p_obstacle_room)`; without it the C++ overload
     resolution picks the `CompleteExpansionRoom*` variant and returns `nullptr` for drill
     pages, which would have silently disabled the shove for every drill-page door.
- **Divergences** (documented in the code and pinned by tests):
  1. `board::ShoveTraceAlgo::check` is only an approximation of the Java `TraceShover.check` — it
     has no via/spring-over recursion — so a shove Java accepts can be refused here. The port
     keeps the Java structure and the "refused = return true" contract, so the difference only
     changes *which* door sections are produced, never the control flow contract.
  2. The C++ expansion doors carry an `IntBox` shape instead of an exact `TileShape`, so
     `diagonal_corner_segment()` is the bounding box diagonal and `polar_line_segment()` snaps to
     a border line. For a door that is seen almost edge on this no longer reproduces the Java
     geometry, and the `from_door_compare_distance` filter then rejects every candidate, so the
     C++ shover typically returns an empty door list.
  3. Building the shove line from `tracePolyline.lines[traceCornerNo + 1]` and `[+ 2]` degenerates
     for a *straight* trace — all three lines are collinear and the `LineSegment` constructor
     runs off to infinity. This is a property of the Java construction, not of the port, so the
     end-to-end test uses an L shaped trace.
- **Tests**: NEW `src/autoroute/MazeTraceShover_test.cpp`, 14 gtests, registered in
  `tests/CMakeLists.txt`:
  - 6 for `end_points_matching`: the trace itself, a drill item at a trace end (and one mid-trace
    which must not match), a drill item of another net, a bending same-net continuation (both
    directions), a disjoint same-net trace, and a non-trace same-net item (`ConductionArea`).
  - 7 for the `check_shove_trace_line` guard chain, one per Java early return: a drill as the
    from door, a non-`PolylineTrace` obstacle item, a trace with another half width, a trace of
    another clearance class, `from_door_shape.max_width() < 2 * compensatedTraceHalfWidth`, a
    stale `trace_corner_no`, and an inner door section (which must return `false` so another
    section is tried).
  - 1 end-to-end: `AShoveIsAttemptedFromTheOuterMostDoorSection` drives the whole path (section
    check → `check_trace_segment` → `ShoveTraceAlgo::check` → the per-door loop) on an empty
    board, with three extra obstacle-room doors straddling / below / above the shove line, and
    pins both that the function reports success and that divergence 2 above yields an empty door
    list rather than a Java-matching collection.
- **ctest 617/617** + `run_tests` PASSED.

## WP-10 Increment L — `MazeExpansionEngine` (2026-10-01)

- `src/autoroute/MazeExpansionEngine.h/.cpp` ports the ~250-line Java
  `MazeExpansionEngine`: `expand_to_drill()`, `expand_to_drill_page()`,
  `expand_to_drills_of_page()`, `expand_to_other_layers()` and
  `check_layer_with_any_matching_via()`, wired into `MazeSearchAlgo::occupy_next_element()`
  and `expand_to_room_doors()`.
- Prerequisite ports in the same increment: `AutorouteEngine` owns the `DrillPageArray`
  (built with the Java page width `max(5 * via_diameter, 10000)`, invalidated when a
  complete expansion room is removed), `AutorouteControl::via_rule` + a Java-faithful
  `rebuild_via_info()`, `ForcedViaAlgo::check_layer()` with `p_trace_half_width` /
  `p_trace_clearance_class`, `BoardRules::get_default_via_rule()`, the three
  `Pin` trace-exit-restriction methods, and a non-owning
  `ViaRule::contains_padstack(Padstack*)` overload.
- `BoardRules::get_default_via_diameter()` was removed again: `freerouting_rules` may not
  depend on geometry or Boost, so the default via diameter is computed in the
  `AutorouteEngine` constructor.
- **Module-layering lesson (the drill cache).** Java caches the `ExpansionDrill` on the
  `Via`. `ExpansionDrill` is an autoroute type, so a `Via` in the board module may not hold
  one. A `std::unique_ptr<ExpansionDrill>` member on `Via` made every board TU that destroys
  a `Via` reference autoroute symbols, dragging `AutorouteEngine.o` → `AutorouteControl.o` →
  `freerouting_settings` into board-only test links and breaking 6 link targets. Caching in
  `ItemAutorouteInfo` hit the same cycle, because `ExpansionDrill.o` itself references
  `AutorouteEngine`. Final design: the cache lives in
  `MazeExpansionEngine::get_autoroute_drill_info(via, tree)`, keyed by via, so board never
  references autoroute.
- **Two real bugs found and fixed:**
  1. `ItemAutorouteInfo::get_expansion_room()` was still a `return nullptr` stub, so no
     obstacle expansion room was ever created. Now ported (room array resized on a changed
     tree shape count, the Java out-of-range warning, lazy room creation) together with
     `reset_doors()`. This also fixed 5 pre-existing failures in `ItemAutorouteInfoTest` and
     `SortedRoomNeighboursTest`.
  2. `AutorouteEngine::remove_complete_expansion_room()` read `p_room->get_shape()` *after*
     the owning `unique_ptr` had been erased — a use-after-free that segfaulted both new
     tests. The shape is now copied up front and `invalidate_drill_pages()` takes the
     `IntBox` directly.
- Tests: `src/autoroute/MazeExpansionEngine_test.cpp`, 11 gtests → **ctest 628/628** +
  `run_tests` (`AllTests`) PASSED.
- **Open divergences, documented in the code:** `MazeFanoutDiagnostics` is not ported
  (**superseded: ported, compiled and wired in WP-10 Increment R**, see the Increment R section
  above);
  `expand_to_drill()` omits Java's backtrack-door intersection exception in the thin-room
  condition; the C++ free-space rooms are still tiny interim boxes around the drill location,
  so `expand_to_other_layers()` finds no matching via on another layer in production
  (**resolved in WP-10 Increment U below**);
  `BoardRules` has no global via-rule list, so `get_default_via_rule()` falls back to the
  first net class; `Network.cpp` still skips DSN via-rule scopes.

## WP-10 Increment M — `FoundConnectionLocator` family (2026-10-01)

Port of the three Java `autoroute/path/FoundConnectionLocator*` classes:

- `src/autoroute/FoundConnectionLocator.h/.cpp` — `get_instance()` (dispatches on
  `AutorouteControl::angle_restriction`: 45° → `FoundConnectionLocator45Degree`, 90°/NONE →
  `FoundConnectionLocatorAnyAngle`), the door backtrack through the `BacktrackElement` array
  (`next_room`, `door`, `ripup_cost`, `room_ripped`, `section_no`), the ripped obstacle room
  collection, the `currentSectionNo` clamp to the door section count with the Java warnings,
  the start-corner adjustment into the start room and the `ItemRouteResult` construction.
- `src/autoroute/FoundConnectionLocator45Degree.h/.cpp` — the 45° corner generation including
  the 2-dimensional-door branch (`TileShape::shrink()` + `nearest_point_approx`).
- `src/autoroute/FoundConnectionLocatorAnyAngle.h/.cpp` — `calculate_next_trace_corners()` with
  the visibility-range advance over the doors, `calc_door_left_corner()` /
  `calc_door_right_corner()`, `left_turn_next_corner()` / `right_turn_next_corner()`,
  `right_left_tangential_point()` / `left_right_tangential_point()` and the clearance-violation
  corner correction.

Prerequisite ports in the same increment:

- `FloatPoint::tangential_points()` + `left_tangential_point()` / `right_tangential_point()`
  (Java `FloatPoint.tangentialPoints` incl. the 90° turn taken when `dy > dx`, and the
  `discriminant <= 0` "pole inside the circle" case returning nothing).
- `TileShape::index_of_left_most_corner()` / `index_of_right_most_corner()` / `shrink()`.
- `MazeSearchAlgo::describe_expandable()` / `describe_room()` — the Java diagnostic text.
- **`TargetItemExpansionDoor` fix**: Java returns a single `MazeSearchElement` for this
  expandable, but the C++ emulation returned an array-of-one whose element was never written
  (garbage `backtrack_door`, `section_no_of_backtrack_door`, `room_ripped`), and the class had
  no `shape_` member at all, so `ExpansionRoom.cpp` did not compile. It now owns one
  `MazeSearchElement` and overrides `maze_search_element_count()`, `get_maze_search_element()`
  and `reset()`.

Divergences, all documented in the code:

- `FoundConnectionLocator::is_valid()` replaces the Java nullable `connectionItems` — a
  `std::vector<ItemRouteResult>` cannot be null, so an unroutable connection is an empty
  vector.
- The dead C++ `Connectable` interface is replaced by the `is_trace()` / `is_via()` /
  `is_pin()` / `ConductionArea` guard already used by `MazeSearchAlgo::calculate_target_doors`,
  with the item tree shape as connection shape.
- `ExpandableObject::get_shape()` returns an `IntBox`, so the room door corners come from
  `get_shape_tile()`.
- `AutorouteDiagnostic` does not exist in C++, so every Java diagnostic callback is dropped.

**Test-fixture lesson (worth keeping):** a 1-dimensional door between *touching* rooms has
duplicated corners in the `IntBox` representation (`corner_approx` returns ll/ur combinations),
so `calc_door_left_corner()` and `calc_door_right_corner()` can return the same point and the
any-angle locator degenerates to a single corner. Real maze rooms overlap, so their doors are
2-dimensional. The any-angle test therefore uses overlapping rooms that are also clearly wider
than twice the trace half width — a door exactly as tall as the trace has no tangent line at
all, so Java would degenerate the same way.

Tests: `src/autoroute/FoundConnectionLocator_test.cpp` 13 gtests, `src/geometry/planar/Point_test.cpp`
6 gtests, `src/geometry/planar/TileShape_test.cpp` 8 gtests → **ctest 655/655** + `run_tests`
(`AllTests`) PASSED.

## Summary

- **Done**: 33 classes compiled & in the build; the `MazeSearchAlgo` expansion-room core
  (Increment I), the `MazeRipupResolver` ripup costs (J), `MazeTraceShover` trace shoving (K),
  `MazeExpansionEngine` drill-page / other-layer expansion (L), the `FoundConnectionLocator`
  family (M), the `FoundConnectionInserter` (P/Q), the fanout pass (R), the
  `ForcedViaInserter` hole-shape clearance branch (S) and the tie-pin trace shape reduction
  (`reduce_trace_shapes_at_tie_pins`, `ShapeSearchTree::change_item_shape` /
  `reduce_trace_shape_at_tie_pin`, T) are ported; the whole-plane `shape == null` free space
  rooms (`AutorouteEngine::complete_expansion_room` `WholePlaneShapeTag` overload, `ExpansionRoom`
  `is_whole_plane()`, whole-plane maze-start and expansion-drill rooms, U) are ported
- **Tests**: 29 gtest executables; **755/755 ctest** + run_tests PASSED (2 added by WP-10 Inc U)
- **Remaining blockers**: (1) Phase 4.4 — `FoundConnectionInserter` is ported (WP-10 Inc P) and the
  `AutorouteEngine::autoroute_connection()` rewiring (maze expansion path first, legacy grid A* as
  fallback) landed with it; multi-segment (3+ corner) route insertion is verified end to end as of
  **WP-10 Inc Q (2026-10-04)**, which also fixed the `ShapeTraceEntries::resort()` port, the nullable
  `CalcFromSide::border_intersection`, the `PolylineTrace::combine()` use-after-free and the inverted
  clearance safety margin (see `MIGRATION_board.md` / `MIGRATION_rules.md` porting notes),
  (2) ~~the tie-pin shape reduction~~ **is DONE (WP-10 Inc T, 2026-10-06)**;
  `check_forced_trace_polyline` landed with Inc P, (3) the `ForcedViaInserter` hole-only-layer /
  hole-shape clearance branch **is DONE (WP-10 Inc S, 2026-10-06)**, (6) the Java `fallbackToBoardVias` fanout via-rule combination
  (needs `RouterSettings::FanoutSettings` and a global `BoardRules` via-rule list), (4) ~~the free-space rooms are still tiny interim boxes, which limits
  `expand_to_other_layers()`~~ **is DONE (WP-10 Inc U, 2026-10-07)** — the drill / maze-start rooms are whole-plane
  `shape == null` rooms again, (5) `BatchOptimizer`/`BatchOptimizerMultiThreaded`, and the
  settings/scoring infra for `BoardHistoryEntry`
- **Note**: `MazeFanoutDiagnostics` is compiled (`src/autoroute/CMakeLists.txt`), instantiated by
  `MazeSearchAlgo` (constructor + `set_control()`, which must recreate it because it holds a
  control reference) with all six Java `MazeExpansionEngine` trace sites plus the two fanout
  expansion-list filter rejections, and it is also used by `FoundConnectionInserter`'s fanout
  diagnostics — all as of WP-10 Increment R (2026-10-05).

## WP-10 Increment R (2026-10-05) — fanout pass

### `RoutingBoard::fanout()`

Declared in `src/board/RoutingBoard.h`, **defined in the autoroute module**
(`src/autoroute/RoutingBoardFanout.cpp`), because the Java method needs `AutorouteControl` +
`AutorouteEngine` + `AutorouteAttemptResult` and the board module may not reference the autoroute
module. The header forward-declares `autoroute::AutorouteAttemptResult`, following the existing
convention already used for `settings::RouterSettings`, `datastructures::Stoppable` and
`datastructures::TimeLimit`.

Ported from Java `RoutingBoard.java:990-1122`: the `ALREADY_CONNECTED` guards (multi-layer pin,
multi-net pin, connected set that leaves the start layer), the `NO_UNCONNECTED_NETS` guard, the
distance-squared sort of the unconnected set, the `is_fanout` / `fanout_start_pin_name` /
`fanout_start_pin_center` / `fanout_start_pin_layer` / `remove_unconnected_vias = false` control
setup, the ripup settings, the closest-target-then-whole-set strategy for at most four targets and
the whole-set strategy above that, and the `opt_changed_area` pull-tight call.

### `MazeSearchAlgo::passes_fanout_filter()`

Port of the anonymous `mazeExpansionList` TreeSet of Java `MazeSearchEngine`, now called from
`add_to_maze_expansion_list()`: entries on the start layer farther than
`AutorouteControl::max_escape_length_um` (default 3000 um) are dropped, drills closer than
`AutorouteControl::min_escape_length_um` (default 500 um) are dropped, and both limits are scaled by
the board resolution (Java's `Communication.getResolution(Unit)` with its inverted `Unit.scale`
argument order, reproduced verbatim so the limits match Java). All other-layer entries pass
through, and a null control passes through like Java's empty control fields.

### Documented divergences

1. The Java `fallbackToBoardVias` branch is missing: the C++ `RouterSettings` has no fanout
   settings and `BoardRules` has no global via-rule list, so the via-rule combination cannot be
   reproduced yet.
2. Java's `init_autoroute(..., false)` always creates a new engine, so the C++ port creates a
   local `AutorouteEngine` instead of reusing a control member.
3. `RoutingBoard::opt_changed_area(...)` returns early when the changed area's tidy region is
   null, which is what the fanout call passes.
4. `MazeFanoutDiagnostics::enabled()` gates on a `fanout_start_pin_name` prefix (`U27-`), so the
   fanout traces only appear for that naming pattern, exactly like Java.

### Tests

`src/autoroute/RoutingBoardFanout_test.cpp` (6 gtests: null pin, multi-layer pin, multi-net pin,
connected multi-layer item, empty unconnected set, and a maze attempt that must leave the guard
clauses) plus 6 filter/diagnostics cases in `MazeSearchAlgo_test.cpp` →
**ctest 726/726** + run_tests PASSED.

## WP-10 Increment T (2026-10-06) — tie-pin trace shape reduction

Closes the last documented divergence of the `MazeSearchAlgo::init()` port (Java
`MazeSearchEngine.init` lines 970-971 call `reduceTraceShapesAtTiePins(startItems, ...)` /
`(destItems, ...)` before the item loops).

### Ported surface

| C++ | Java |
|-----|------|
| `reduce_trace_shapes_at_tie_pins(set<Item*>, net_no, search_tree*)` (anonymous namespace in `MazeSearchAlgo.cpp`), called for the start **and** dest item lists at the top of `init` | `MazeSearchEngine.reduceTraceShapesAtTiePins(Collection<Item>, int, ShapeSearchTree)` |
| `ShapeSearchTree::reduce_trace_shape_at_tie_pin(Pin*, PolylineTrace*)` + `ShapeSearchTree::change_item_shape(Item*, int, shared_ptr<TileShape>)` (in the **board** module, see `MIGRATION_board.md`) | `ShapeSearchTree.reduceTraceShapeAtTiePin` / `changeItemShapeUnlocked` |

The helper only reduces traces of **foreign** nets (`!trace->contains_net(control_.net_no)`)
that are normal contacts of a `Pin` with `net_count() > 1`; the own-net trace through the same
tie pin keeps its shape. Non-`Pin` items and single-net pins are skipped exactly as in Java.

### Documented divergences

1. Java throws a `NullPointerException` when the pin has no tree shape on the trace layer
   (`getTreeShapeOnLayer` returning null); the port logs a warning and returns without
   changing the trace (`DrillItem::get_tree_shape_on_layer` warns on an out-of-range layer).

### Tests

`MazeSearchAlgoTest.InitReducesForeignTraceShapesAtTiePins` in `src/autoroute/MazeSearchAlgo_test.cpp`
(foreign-net trace through a `{1,2}` tie pin loses the pin center in the engine search tree and
keeps the piece with its far corner; the own-net trace is untouched; `validate_entries` holds for
both) → **ctest 753/753** + run_tests PASSED.

## WP-10 Increment U — whole-plane free space expansion rooms (2026-10-07)

The `shape == null` cases of the Java `IncompleteFreeSpaceExpansionRoom` (the whole-board room a
drill or maze start completes against) are ported for real; the interim bounded micro-box mapping
from Increment C is gone.

### `ExpansionRoom` whole-plane support

- New internal `WholePlaneShapeTag` ctor set in `src/autoroute/ExpansionRoom.h/.cpp`: the room is
  constructed with shape `IntBox::EMPTY` and completes against the board box —
  `complete_room(ShapeSearchTree&)` special-cases `IntBox::EMPTY` through
  `IntBox::get_contained_box(this, tree)` → `get_board_box()`, and `is_whole_plane()` is true.
- The **public** resize arm of the ctor now creates a whole-plane room when the incoming box has
  grown to the board box (`IntBox` containment), so expansion recalculations that reach the board
  bounds fold back into the whole-board room exactly like Java's
  `IncompleteFreeSpaceExpansionRoom` constructors.
- `AutorouteEngine.h` merely **forward-declares** `ExpansionRoom` (the layout change is confined to
  the `.cpp`); this keeps the module layering from pulling the autoroute engine into board files.

### Wiring

- `AutorouteEngine::complete_expansion_room` gained a `WholePlaneShapeTag` overload (Java
  `completeExpansionRoom(ShapeSearchTree, WholePlaneShape, ...)`) and the real overload now
  rewrites the whole-plane null-shape case to a `CompleteShapeInput` with `shape_type == NULL`
  and `IntBox::get_contained_box` as the shape — i.e. the Java `completeShapeUnlocked` null-start
  path, whose `divide_large_room` run splits an obstacle-free whole-board room into 4 sections.
- `MazeSearchAlgo::init`'s maze-start rooms call the whole-plane overload;
  `ExpansionDrill::calculate_expansion_rooms` uses the whole-plane drill room (reuse a stored room
  at the same location, then the engine whole-plane call). The interim identical-mixture
  containment guard is removed.

### Java-parity consequence (a test "regression" that is actually the fix)

Java `DrillPage.getDrills` (~line 125) calculates the expansion rooms of a drill and keeps the
drill **only when each layer ends with exactly one complete free space room**. On an obstacle-free
board the whole-board incomplete room completes into **4 sections** — never one — so the drill is
dropped. The C++ port now reproduces this, so 10 previously-green empty-board drill tests
(`DrillPage`, `DrillPageArray`, `MazeExpansionEngine`) legitimately failed for the right reason.
They were reworked to **restrained** boards (a net-2 `FakeObstacle` wall inserted into the
`ShapeSearchTree`), not to a fake "always succeeds" path.

### Test-rework lessons (the valuable part)

1. **Fake obstacles must own the inserted leaves.** `ShapeTree::insert(ShapeSearchTreeObject&)`
   transfers the leaf `unique_ptr`s to the object through `set_search_tree_entries()`. A fake that
   ignores them leaves dangling pointers in `MinAreaTree` → SIGSEGV in `MinAreaTree::overlaps`
   during `complete_shape`. The `FakeObstacle` stores them in a `search_tree_entries_` member,
   mirroring `board::Item::search_trees_info_`. (A stale `FakeStorable` in `CompleteFreeSpaceExpansionRoom_test`
   kept its no-op `set_search_tree_entries` on purpose: its `tree_shape_count` is 0 by design.)
2. **`check_layer_with_any_matching_via` bails `NOT_DRILLABLE` when `search_->autoroute_engine()`
   is null** — the test that verifies via insertion through `expand_to_other_layers` therefore
   sets the search's engine through the new public `MazeSearchAlgo::set_autoroute_engine()`
   (also called by `get_instance`; the setter must live in the public section next to
   `set_control`, the private accessors area is for friend/internal use).
3. Wall geometry used for the restrained rooms: `IntBox(4000,0,6000,10000)` gives contained rooms
   `(0,0,4000,10000)` / `(6000,0,10000,10000)`. The sandwich walls `IntBox(0,0,10000,470)` +
   `IntBox(0,530,10000,10000)` with a drill at `(500,500)` give the thin room `(0,470,10000,530)`
   (`min_width()` 60 < 100 → thin → drill rejected), and thick walls give the thick room
   `(0,0,4000,10000)`.
4. **Stale-binary trap:** piping a build through `grep -E " error"` can hide a compile failure and
   leave the old test binary running. After a failing build, rebuild cleanly before judging a
   re-run; a misleading failure was traced to exactly this.

### Divergence (still documented, still parity-equivalent)

The C++ `complete_shape` on a **rootless** tree returns the whole board box while Java returns an
empty result for the same `ShapeSearchTree` when no root shape is set. Both paths still produce a
multipiece completion that never equals one room per layer, so the drill-drop outcome of
`DrillPage::get_drills` is identical.

### Tests

`CompleteFreeSpaceExpansionRoom_test.cpp` grew by 2 (`WholePlaneRoomCompletesToRestrainedFreeSpace`,
`WholePlaneRoomNeverCompletesToOneRoomOnObstacleFreeTree`), `MazeExpansionEngine_test.cpp` by 2
(`ExpandToDrillAddsElementForThickRoom`/`ExpandToDrillRejectsThinRoom`) with
`ExpandToOtherLayersAddsViaElementOnFreeSpaceDrill` renamed from `WaitsForCompleteRoomsOnFreeSpaceDrill`
inverting its expectation (+1 element) → **ctest 755/755** + run_tests PASSED.

- **2026-10-08 (T417)**: `AutorouteEngine::autoroute_connection` is now a faithful port of Java
  `AutorouteEngine.autorouteConnection` (+ `resetAllDoors`, item-data cleanup in `clear()`). The old
  grid-A* fallback after a failed maze search was not Java and caused every E2E timeout (a search-tree
  query per grid cell, up to 3M cells per connection). `BatchAutorouter` now routes each item through
  `RoutingBoard::autoroute` (interim until the T401–T409 pipeline port); its previous loop used a
  default, board-less `AutorouteControl`, so `MazeSearchAlgo::get_instance` could never succeed.
  Remaining reason for 0 routed connections: DSN pin geometry (see MIGRATION_designforms.md).

- **2026-10-10 (spec review, no code change)**: pipeline specs written in `SOURCE_OF_TRUTH/plans/TrackC_pipeline.md`.
  Facts verified in the Java source: the live pass path is `AutoroutePassRunner.runSingleThread` (multi-thread path is dead,
  T416 closed); `BoardHistory.MAX_HISTORY_SIZE = 30`; batch-loop constants `STOP_AT_PASS_MINIMUM = 8`,
  `STOP_AT_PASS_MODULO = 4`, `STAGNATION_PASS_LIMIT = 10`, `STAGNATION_SCORE_THRESHOLD = 0.5`,
  `MAXIMUM_TRIES_ON_THE_SAME_BOARD = 3`; default scoring is `V2_CONTINUOUS` (router) / `V2_LOWER_BOUND` (optimizer, needs
  `BoardStatisticsBounds`); Java emits `compare_trace_*` records (`--debug.enable_detailed_logging=true`) that the M3
  first-divergence tool consumes — C++ must emit the same records at the same call sites.

- **2026-10-13 (T611 shakedown, 2nd divergence)**: the maze search no longer builds `ObstacleExpansionRoom`s for pins
  and keepouts — see MIGRATION_board.md for the `Item::is_routable()` fix that caused the
  `MazeSearchAlgo.room_shape_is_thick: unexpected obstacle item` flood (11701x on Issue026, 0x in Java).
  Also `FoundConnectionLocator::initialize` now aborts the connection when
  `TileShape::intersection_of(trace connection shape, start room shape)` is **empty**. Java stores that intersection
  unchecked and then throws an NPE in `roundToInteger` (its `nearestPointApprox` returns null for
  `borderLineCount() == 0`), which aborts the connection; the C++ `nearest_point_approx` returns `nullopt` instead, so
  the corner loop of `calculate_next_trace` kept calling `calculate_next_trace_corners` without ever advancing
  `current_to_door_index_` — Issue107 span forever (16.7M warnings, OOM-killed) once pins stopped being routable.
  Why the intersection is empty at all is open as **T611c**. **T611c (2026-10-21):** Fixed. `CompleteFreeSpaceExpansionRoom::calculate_target_doors` used `get_shape()` (bounding box) to test intersection with the target item's trace connection shape; Java uses the exact room shape (`this.getShape()`). A pin centre can be inside the bbox but outside the exact room (cut by a 45° border) → a bogus target door was created whose room did not contain the pin centre, so `FoundConnectionLocator` saw an empty intersection with that start room. Added `TileShape::intersects(const TileShape&)` (regular double-dispatch for IntBox/IntOctagon, else Simplex fallback) and switched to `get_shape_tile().intersects(*connection_shape)`. Issue026 (`-mp 5 -mt 1`) now routes with no "empty target shape at the start item" warnings; ctest and `run_tests` remain green.
- **2026-10-18 (T611 shakedown, 5th divergence — T611a)**: the trace connection shape used by `MazeSearchAlgo` and
  `FoundConnectionLocator` is now Java's segment centre line instead of the clearance-compensated tree shape (the
  blocker was an inverted `LineSegment::to_simplex`, see MIGRATION_geometry.md), and the ForcedPadAlgo from-side check
  shape is Java's (MIGRATION_board.md). Same-day before -> after, default settings: Issue026 incomplete 22 -> 18
  (Java 0); Issue107 incomplete 45 -> 45, 243 s -> 29 s, `CalcFromSide: this.no >= 0` 256 -> 3; Issue034 timed out at
  pass 3 -> finishes 18 passes in 182 s with 107 incomplete (Java 2). The "empty target shape" warning left on Issue026
  (2x) comes from a **Pin** start item whose start room does not contain the pin centre — T611c.

## BatchAutorouter job settings (found during T307, 2026-10-14)

- The CLI `BatchAutorouter` was built with the default constructor plus `set_board`/`set_settings` and never received
  the Java constructor's derived values: its trace costs stayed empty (every layer (1, 1) in AutorouteControl, so the
  preferred directions and per-layer costs had no effect), `startRipupCosts` stayed 1 (Java: `getStartRipupCosts()`,
  100 from DefaultSettings) and `removeUnconnectedVias` stayed true (Java: `!isFanoutEnabled()`, false by default).
- `BatchAutorouter::apply_job_settings()` mirrors Java `BatchAutorouter(RoutingJob)`;
  `init_trace_costs(with_preferred_directions)` mirrors the trace-cost branch of the full constructor
  (without preferred directions every layer gets `(preferred, preferred)`). `BatchOptimizer` now passes its
  `with_preferred_directions` (odd passes on, even passes off) and `removeUnconnectedVias = true` like Java
  `autoroutePassesForOptimizingItem`.

## BatchFanout + router-core fixes (T305, T410, T411, T612 — 2026-10-15)

- `BatchFanout` is ported (see TASKS.md T411) and runs as the SMD fanout pre-pass of `AutorouteBatchLoop`.
- Router-core bugs it exposed (all fixed, details in TASKS.md T612): `Simplex::min_width/max_width` from the centre of
  gravity (rooms were all "thin"), faithful `AutorouteControl::init_net`, `opt_changed_area` with a null clip shape
  and trace costs, exact `Item::get_tile_shape` / trace tree shapes, Pin/Via `is_obstacle`, drill items re-inserted
  into the trees when moved, and expansion rooms kept alive for the engine lifetime (Java GC) so cached drills never
  see a recycled address.
- Gotchas: (a) a cached `ExpansionDrill` may hold rooms from an earlier search of the same engine — compare them, never
  dereference them; (b) Java `TraceShover.insert` requires an active changed area (`start_marking_changed_area`).


## Fanout / maze parity pass (T611, 2026-10-21)

Method: `tools/java_ref/maze_trace.sh <dsn> <dir> -mp 1` routes the board with the jar plus a patched
`MazeSearchEngine` (one `MAZE_POP` TRACE record per popped element, the same text as the C++) and with the C++ binary;
`tools/route_trace_diff.py java.log cpp.log` normalises both logs (room completion, `ROOM_COMPLETE_SYNC`, door
sections, pops, fanout pin outcomes) and prints the first divergence. `--router.enabled=false
--router.fanout.max_items=N` bisects the fanout pin by pin through the SES. On Issue143 the first divergence moved from
record 23 to record 2449 (Java 8345 records for `-mp 1`). Fixes, in the order the diff found them:

- Room shapes keep their dynamic type (IntOctagon in the 45 degree tree) instead of being converted to Simplex
  (`ExpansionRoom::get_shape_tile` returns `const TileShape&`); Java dispatches on it.
- `ExpansionDoor(room, room)` computes its dimension from the exact room intersection (Java semantics for degenerate
  octagons); `Sorted45DegreeRoomNeighbours` used the 2-arg ctor in Java but hard-coded 1 in C++, so 2-dim free space
  overlap doors (the ignore object of `tryRemoveEdgeLine` / `completeExpansionRoom`) never existed.
- `ExpansionDoor::get_shape_tile()` = Java `getShape()` (exact intersection, Java result type); `get_shape()` is now its
  bounding box (was the intersection of the room boxes, larger for octagons). Used for the ignore shape of
  `complete_shape`, `enter_through_small_door` and the drill-page overlap.
- `ExpansionDoor::get_section_segments` is a real port now (diagonal corner segment shrunk by offset + 2 for 1-dim
  doors, `calcDoorLineSegment` for 2-dim free space doors, centre of gravity otherwise; `allocateSections` keeps
  unchanged section arrays). The old code split the unshrunk box diagonal and used 1 centre section for 2-dim doors.
- `DestinationDistance`: unjoined boxes are Java's `IntBox.EMPTY` (+-CRIT_INT, so they are far away; the C++ used
  0 deltas, which made "via + 0" the minimum for every point = a constant sorting offset) and `IntBox::weighted_distance`
  (Euclidean for diagonal separation) instead of weighted Manhattan.
- The fanout expansion-list filter (`passes_fanout_filter`) existed but three inserts in `MazeSearchAlgo` bypassed it,
  and it never read `settings.fanout.min/max_escape_length_mm` (always 500/3000 um instead of 2500/4500).
- `Sorted45DegreeRoomNeighbours::calculate_new_incomplete_rooms`: the 8-case switch had prev/next swapped in 7 places;
  it is now a mechanical translation of the Java switch.
- `DrillItem::move_by` = Java `DrillItem.moveBy` (inserts a trace from the old to the new centre on every contacted
  layer); `MoveDrillItemAlgo::insert` only re-centred the via, so `opt_plane_or_fanout_via` left a stub and stopped.
- `DrillPage::get_drills`: Java caches an empty drill list too (`drills == null`), holes keep the Java intersection type
  (`TileShape::intersection_by_type`, an octagon hole cuts a box page into octagon pieces), drills keep the exact shape
  (`ExpansionDrill::get_shape_tile`); `expand_to_drill` uses the exact shape, `shrink(viaRadius)` and
  `nearest_point_approx` and ports the thin-room backtrack-door test; `check_layer_with_any_matching_via` uses the exact
  room shape and `ConvexShape::max_width`. `DrillPageArray::overlapping_pages` intersects the exact room shape.
- `Pin::get_trace_exit_restrictions` was always empty: `Padstack::get_trace_exit_directions` cast the `Shape*` to
  IntBox/IntOctagon, which never succeeds (tile shapes live in `ConvexTileShape`, gotcha 35).
- `FloatLine::segment_projection` had its two guards transcribed with swapped receivers.
- `MoveDrillItemAlgo::try_shove_via_points`: the general-shape branch returned the via's own centre (zero move ->
  "Polyline: must contain at least 2 different points" flood); ported `TileShape::nearest_relative_outside_locations`
  and Java rounding/clearance (`board.clearanceValue`), `shove_vias` bounds with the pad shape like Java.
- Not maze code but found on the way: `Polyline::offset_shapes` did not simplify (Java `intersectionWithSimplify`), so
  every trace obstacle was a Simplex; `DrillItem::get_bounding_box` is computed from the shapes (the stored box went
  stale on move and pins had `(0,0)` in it because C++ `IntBox::EMPTY` is `(0,0,-1,-1)`); `Pin::to_string` is Java's.

Board numbers (`-mt 1`, defaults, same machine): Issue026 incomplete 18 -> **0** (Java 0, optimizer now runs),
Issue107 45 -> **4** (Java 5), Issue034 ~107 -> **6** (Java 2; time-limit sensitive), Issue143 -> 0. The disabled
`BatchFanoutOracleTest.MatchesTheJavaOutcomeExactly` is much closer but not exact yet (Issue143: vias equal, traces 11
vs 9), so it stays disabled. Next divergence on Issue143 (`-mp 1`): record 2449, net 1 pops two DrillPage elements
that Java does not have at that point.

## T611f (2026-10-21)
Partial: located first trace divergence (Issue143 record 2449) - Java completes a layer-1 room at drill (1061400,3106842), C++ skips it; fanout oracle counts still off. No code change. Build/test green.

## T611f (2026-10-21 session 3)

Re-enabled the oracle test to confirm the current mismatches (Issue143 traces 11 vs 9, etc.) and
re-ran the maze trace diff; first divergence is still record 2449 (Java completes a layer-1
start room at drill (1061400,3106842), C++ pops DrillPage elements instead). Investigated
complete_neighbour_rooms, remove_complete_expansion_room and DrillPage::get_drills; no minimal
fix found within session. Reverted the test to DISABLED to keep ctest green. Root cause
(drill page / room registration for that contained point) still open.

## T611f (2026-10-21 session 4)

Re-ran maze trace diff (first divergence still record 2449). Instrumented DrillPage (drill
location + shape), MazeSearchAlgo (start items), AutorouteEngine (add_incomplete). Java creates
an incomplete (whole-plane) room at (1061400,3106842) during completeNeighbourRooms of the big
room; no C++ add_incomplete or start item at that center. Fixed DrillPage::tile_contains to
check all corners (Java TileShape.contains parity) instead of skipping unbounded Simplex
corners. Reverted test to DISABLED. Build/test green (1315/1315).

## T611f (2026-10-21 session 2)
Partial: re-ran trace diff; first divergence still record 2449 (Java completes a layer-1 room at drill
(1061400,3106842), C++ skips). Confirmed complete_neighbour_rooms port matches Java. Enabled
BatchFanoutOracleTest briefly to capture exact per-board mismatches (Issue143 traces 9 vs 11;
Issue026 traces 69 vs 86; Issue558 passes 4 vs 6 / escaped 97 vs 95 / vias 50 vs 48 / traces 115 vs 151;
Issue508 escaped 119 vs 120; Issue034 passes 10 vs 7 / escaped 110 vs 109 / vias 70 vs 69 / traces 162 vs 176).
Reverted test to DISABLED to keep ctest green. Root cause (DrillPage split / complete_expansion_room for
the drill point) not yet fixed. Build/test green (1315 passed).

## T611f (2026-10-21 session 5) — record 2449 fixed
Cause: the drill *set* of the net 1 page `(708334,2793672)..(1063001,3143006)` differed, not the
room lookup. Holes were identical on both sides, but `IntOctagon::cutout_from(IntOctagon)` split
the piece right of x=1060440 into one pentagon where Java gives a triangle + rectangle, so the
C++ got drill (1061400,2950737) instead of Java's (1061400,3106842) + (1061721,2949777). The cutout
switch guards `!(curr1.isEmpty() || curr2.isEmpty())` use Java `isEmpty()` (`this == EMPTY`); the
C++ `is_empty()` is true for every degenerate octagon (gotcha 15), so a switch fired when Java's
didn't. Fix: local `java_is_empty`/`java_dimension` helpers in `IntOctagon.cpp`, used in the eight
switch guards and the "overlap only at the border" guard of both `cutout_from(IntOctagon)` and
`cutout_from(IntBox)`. The shared `is_empty()` is unchanged (that's T611e). Test:
`IntOctagonTest.CutoutFromOctagonUsesJavaEmptinessForSwitches` (fails without the fix).
New first divergence: record 2799 (net 1). Java pops `ExpansionDrill (968410,3760141)` (back door
`(976240,3446240)..(976240,4179740)`, 3 sections) at sv 4992451.2, but the C++ never queues it. The
drill and its rooms are identical on both sides, so the next lead is the maze expansion into the
drill through that door (MazeSearchAlgo expand-to-drill / door section handling). Debugging
tip: patching `ExpansionDrill.java`/`DrillPage.java` into the maze_trace.sh javac step (like
MazeSearchEngine) and logging per-drill rooms, holes and drill shapes found this in a single run.
Oracle (Java vs C++): Issue143 vias 9/9, traces 11/9 (unchanged); Issue508 traces 221/176 (was 175);
other boards unchanged.

## T611f (2026-10-21 session 5, cont.) — Issue143 fanout exact
- `MazeExpansionEngine::shapes_intersect` used `to_Simplex()` on both shapes; C++ `IntOctagon::to_Simplex()`
  is EMPTY for a degenerate octagon (gotcha 15), so 1-dim backtrack doors never intersected a drill and
  `expand_to_drill` dropped drills in thin rooms. Now uses `TileShape::intersects` (Java type dispatch).
- Ported `PolylineTrace.checkConnectionToPin/correctConnectionToPin/swapConnectionToPin` and
  `Pin.calcNearestExitRestrictionDirection`. Java `PolylineTrace.pullTight` falls back to them when the
  pull tight algo cannot shorten a trace and `pinEdgeToTurnDist > 0`: the trace then ends on the offset pad
  border and a SHOVE_FIXED exit stub runs into the pin. Without it every fanout via was optimised to a
  different place.
- Item id parity: Java draws an id in every `Item` constructed with id 0 and a board, including the
  temporary traces of `BasicBoard.checkPolylineTrace` and `ShapeTraceEntries.nextSubstituteTracePiece` (also
  for pieces `TraceShover.check` only inspects), and inserts the substitute piece object itself. Ids order
  every item TreeSet (`Item.compareTo` = descending id), so the C++ now draws them at the same moments.
  Debugging tip: patch `ItemIdGenerator.newId` in the Java trace run to log id + a short stack trace.
- Fanout oracle: Issue143 exact; the other four boards are within a few traces/vias (see TASKS T611f).

## T611f (2026-10-21 session 5, part 3) — Issue026 trace diff 1142 -> 8013
- `IntOctagon::EMPTY` now has Java's values (inverted CRIT_INT range): it must be the neutral element of
  `union_with`, `ShapeSearchTree45Degree::complete_shape` starts its pruning shape from it.
- Shape tree leaf parity: `ShapeSearchTree::change_entries / merge_entries_in_front / merge_entries_at_end /
  reuse_entries_after_cutout` are ported (they were "performance optimisations" replaced by remove+reinsert).
  Reused leaves keep their tree position; the position decides the obstacle visiting order of every tree
  search, and `complete_shape` restrains rooms in that order, so this changes routing. Do not reintroduce a
  remove/reinsert shortcut for traces.
- 45 degree connection locator: use the exact door shape (`get_shape_tile()`), not the bounding box.
- Debugging tips that found these: dump the DFS leaf order of the 45 degree tree on both sides at the diverging
  `complete_shape` call; Java's `ShapeSearchTree45Degree.isCompleteShapeDebugAnchor` logs the visited leaves.

## T611f (2026-10-21 session 5, part 4) — Issue026 trace diff 8013 -> 14182
- `ChangedArea` is now a faithful port of Java's (MutableOctagon with doubles and diagonals). The old integer
  box lost the area of straight traces, which skipped their optimisation (pin exit correction).
- Gotcha 15 hits found in this part: `PullTightAlgo::opt_changed_area`, `RoutingBoard::opt_changed_area`
  (tidy region) and `TileShape::diagonal_corner_segment`. When a Java `isEmpty()` / `dimension()` on an
  IntOctagon is ported, compare with `IntOctagon::EMPTY` instead of calling `is_empty()`.

## T611f (2026-10-21 session 5, part 5) — Issue026 trace diff 14182 -> 20374
- Java `getId()` hashes are 32-bit int arithmetic; use `geometry::planar::to_java_int` on every ported id
  hash that can exceed int range (board coordinates do). The maze list breaks ties by door id.
- `MazeTraceShover` now uses exact door/room shapes; with exact (degenerate) octagon doors,
  `TileShape::polar_line_segment` needed the Java emptiness test as well.
- `ForcedPadAlgo` inserts the substitute piece with `insert_item` (item list + trees), like Java `insertItem`.

## T611f (2026-10-21 session 5, part 7) — Issue026 fanout oracle exact
- `MazeSearchAlgo::expand_to_target_doors` now calls `check_forced_trace_polyline` for thin rooms (was a stub).
- `MazeSearchAlgo::init` start entry = centroid of exact connection shape ∩ exact room shape.
- `PullTightAlgo` contact pins: null (no pin rule) vs empty set (all pins are obstacles) kept apart like Java (Issue558 exact).

## T611f (2026-10-21 session 5, part 10) — Issue034, rational corners (T611h)
- `PullTightAlgo::opt_changed_area` now calls `smoothen_end_corners_at_trace` (net filter + per-trace setup).
- MAZE_POP values are formatted like Java `%.1f` (half up on the shortest decimal), logging only.
- Blocker found: Java `Polyline.corner()` returns an exact `Point` (RationalPoint for non-integral line
  intersections); C++ `Polyline::corner()` rounds to IntPoint. Filed T611h.

## T611h (2026-10-21 session 5, part 11) — exact polyline corners; Issue034 exact
- `Polyline::corner_exact(i)` returns Java's `corner(i)` (IntPoint or rational); `corner_is_int_point(i)` is
  the Java `instanceof IntPoint` test. `corner(i)` still rounds, as before.
- `PolylineTrace` caches exact corners: `first_corner()`, `last_corner()` and `corners()` can be rational.
  `combine_at_start/end` compare them with `Point::equals` (exact, type sensitive like Java `equals`).
- `PullTightAlgo45::reduce_corners` returns the polyline unchanged at a non IntPoint corner (Java
  TraceTightener45 `instanceof IntPoint` checks).
- `LineSegment::border_intersections` uses the exact segment end points and keeps at most two
  intersections (Java warns and drops the rest).
- `ShapeTraceEntries::store_trace` offsets the shape by `board.clearance_value()` (includes the
  clearance safety margin 16), like Java `storeTrace`; the C++ used the plain matrix value.
- `Polyline::from_corners` end line: Java turns the direction last -> previous corner, so the line points
  the other way than a turn of the last segment's direction. Line directions decide offset sides.
- Debug method that found the last two: log `DBG_PTNEW id lines` in both PolylineTrace constructors
  (Java via the patched PolylineTrace.java) for an id window, and log Java `ItemIdGenerator.newId` /
  C++ `BasicBoard::generate_item_id` stacks (`backtrace_symbols` + `addr2line -f -C`).
- Result: Issue034 matches Java exactly in the BatchFanout oracle. Remaining: Issue508.

## T611f (2026-10-22 session 5, part 12) — Issue508 trace diff 1382 -> 6387
- `check_ripup`: Java `(int) ripupCost` saturates (fanout via factor of a zero length trace is
  infinite); use `geometry::planar::java_double_to_int`, never `static_cast<int>` on a double that
  can overflow.
- `PolylineTrace::split`: after splitting the found trace Java re-reads the overlapping tree entries
  into the same list (no clear) and restarts the iterator; the stale entries matter. Removed items
  stay alive in C++, so this is memory safe.
- `spring_over_obstacles`: "no obstacle" is Java `result == polyline`; a failed try (null) is not.
- `java_is_empty(const TileShape&)` (IntOctagon.h): Java `isEmpty()` for any tile shape; used by
  `FoundConnectionLocator::adjust_start_corner`, the target shape shrink and the 45 degree room
  shrink. A room shrunk to a line moves the start corner onto it in Java.
- Debug aids used: `DBG_NETTR` dumps of the net's traces at the end of `insert_trace` (Java via
  patched FoundConnectionInserter), per-segment spring over obstacle logs (patched TraceShover),
  and the Java FoundConnectionLocator trace records enabled for the net.

## T611g
Exact door/target shapes: `ExpandableObject::get_shape_exact()` replaces the IntBox `get_shape()` in the maze search (bend-cost cog, door_is_small), locators and ripup resolver; TargetItemExpansionDoor keeps the exact tile.

## T611i (partial)
Issue034 full route (13 dangling vias, 1 incomplete vs Java 1 / 0): the tail cleanup is not at fault, it is a routing divergence in pass 1. Ported `Connection::get()` (was a stub returning nullptr, so ripup costs used detour 1); `ItemAutorouteInfo` now owns the precalculated connection through a `shared_ptr`. Pass-1 ripup costs match Java now; the Issue034 board is still not equal (3 incomplete, 17 dangling). First remaining divergence: a fanout via of net 14 (pin JP4-1) is 1 unit off, (891906,-465147) vs Java (891907,-465148) after a later fanout pass re-inserts the trace from a rational corner; the fanout oracle compares counts only. See the progress line of T611i in TASKS.md for the exact trace-diff recipe.
## T611f (done)
Fanout oracle exact on all 5 boards. Java deviations found by the Issue508 trace diff: `Line::translate(double)` must use the gcd-normalized direction (rounding of exact .5 shifts); `Polyline::corner()` rounds like Math.round; `expandable_shape()` uses `get_shape_exact()` (target doors); `TargetItemExpansionDoor` is-a `ExpansionDoor` in C++ but not in Java, use `as_expansion_door()` instead of `dynamic_cast<ExpansionDoor*>` wherever Java has `instanceof ExpansionDoor`. Remaining trace-diff divergence on Issue508: record 108649 (net 22, ObstacleExpansionRoom door cost).

## T611i (done, 2026-11-01)
Issue034 full route (`-mt 1`, default passes) is byte-identical to Java 2.1: 368 wires / 49 vias, 2 unrouted on both
sides (the task's "Java 0 incomplete" was not reproducible; docs/migration/baseline.json has the same 368/49). The
pass-1 TRACE logs are equal over all 630942 records. The last divergences were not in the autoroute code itself but
in object identity and line construction (MIGRATION_board.md / MIGRATION_geometry.md, T611i): `PolylineTrace.change`
must compare `Line::identity()`, and lines built from a direction must use the normalized Java `direction()`
(`MazeTraceShover::check_shove_trace_line` had the raw-vector variant too). Pass-1 status of the other boards:
Issue143/Issue558 equal to Java (full route still differs, T613), Issue026/Issue107 differ in pass 1 (T604/T603).

## T613 (done, 2026-11-01) — optimizer parity on Issue143 / Issue558
Full route (`-mt 1`, defaults) byte-identical to Java 2.1: Issue143 15 wires / 2 vias, Issue558 196 / 32, Issue034
still 368 / 49. The routing stage was already equal (`--router.optimizer.enabled=false`); every divergence was in
`BatchOptimizer`.
- `-mt 1` sets only `router.max_threads`; `router.optimizer.max_threads` keeps its default (cores - 1) on both sides,
  so the optimizer runs candidates concurrently. Java gives the same SES with 1 or 11 optimizer threads, the C++
  did only with 1. Bisect with `--router.optimizer.max_threads=1` vs `2` before looking at routing records.
- Cause: `RoutingBoard::deep_copy` shared the `BoardRules` (Java serializes them with the board), and
  `FoundConnectionInserter` sets `pin_edge_to_turn_dist = -1` while it inserts: a concurrent worker pulled tight
  without pin exit correction, and a worker that saved -1 restored -1 for good. `BoardRules::deep_copy` (rules
  module) now gives every copy its own rules. Guard: `RoutingBoardFacadeTest.DeepCopyHasItsOwnRules`.
- `ItemRouteResult`: Java's improvement percentage divides the via counts as ints (8 / 9 == 0, i.e. one via less
  counts 50 %), and `compareTo` breaks a tie by item id. The percentage decides `useIncreasedRipupCosts` (0.0 ends
  it), which decides whether a non-improving pass stops the optimizer (Issue143 pass 6).
- `BoardStatistics` weighted trace length: `board.clearanceValue()` includes the safety margin 16 (gotcha 27), and
  the unit rescale is `(float) Unit.scale(value, ...)` in double, not float * float factor.
- `ShapeSearchTree::overlapping_tree_entries_with_clearance_exact` numbers its sorted entries per call (Java local
  `nextEntryId`); the process-wide non-atomic counter was a data race between optimizer workers.
- Method: a patched copy of Java `BatchOptimizer` (compiled against the jar, first on the class path) and the C++ both
  print one `CSD_OPT item=… imp=… vias=… len=… inc=… pct=…` line per candidate result in consumption order; diff
  them. Patching `WorkerBoardState.acquire` to deep-copy every candidate makes Java's records identical to the C++
  (65/65 on Issue143); unpatched Java still differs per candidate because its reused worker board is undone, not
  copied (T614).

## T614 (done, 2026-11-02) — optimizer worker boards: per-candidate copy kept
Java `BatchOptimizer.WorkerBoardState` deep-copies the baseline once per pool thread and undoes every rejected candidate
on it; the undo keeps the id generator advanced and re-inserts restored items at new tree positions, so a candidate's
result depends on what its thread ran before. The C++ copies the baseline per candidate. Decision: keep that.
- It is Java's own behaviour whenever each candidate starts a new pool thread (`ThreadPoolExecutor` starts a thread for
  each of the first `max_threads` tasks): Java `--router.optimizer.max_threads=1024` and the C++ write identical
  per-candidate records on Issue558 (210/210); Java with 1 thread differs in 4 records.
- Java's default (cores - 1 threads) hands later tasks to whichever thread is free, so the reuse history is scheduling
  dependent; exact emulation is only possible for 1 thread and needs the board item list on `UndoableObjects`.
- Measured: Java SES identical for default / 1 / 1024 optimizer threads and equal to the C++ SES on Issue143, Issue558,
  Issue026 and Issue155-CH376_MCP795_Module (the only screened mid-size board that reaches the optimizer; Issue367,
  Issue035, Issue163, Issue110-testPCB, Issue217 end with unrouted connections, Issue027/Issue297 take > 240 s).
- E2E oracle rule: when an SES differs only after the optimizer, compare against Java with
  `--router.optimizer.max_threads=1024` before hunting a C++ bug.

## T602 (done, 2026-11-02) — E2E Issue034
G4 holds and the SES is byte-identical to Java 2.1 with the M5 spec flags (see TASKS.md T602). First divergences of
the detailed logs:
- `tools/first_divergence.py` compares every `compare_trace_*` record type; Java writes several the C++ does not
  (`split_called`, `split_corners`, `remove_item`, `insert_forced_fail`, `dump_net_item(s)`, `found_trace_split`), so
  without a filter it stops at record 0. Count the types per side
  (`grep -o "\[compare_trace_[a-z_]*\]" log | sort | uniq -c`) and pass the shared ones with their full names:
  `--ops compare_trace_insert_segment,compare_trace_remove_tails,compare_trace_ripped_item,compare_trace_route_item,compare_trace_stub_cleanup`.
- Fixed: the `AutorouteEngine::autoroute_connection` failure details lacked Java's `describeConnection` ("between
  pin #3 of component #5 and pin #6 of component #37"). Ported as `AutorouteEngine::describe_connection` on Java's
  `Item.toString` (board: `Item::to_string` / `Item::simple_class_name`). An invalid locator is Java's
  `connectionItems == null`, i.e. SKIPPED with "No new connections were made between …", not FAILED; that also
  keeps the neckdown retry in `AutorouteConnectionRouter` (FAILED or INSERT_ERROR only) Java-like.
- Open: failure counts in "Failed to route" lines (T615) and item id drift from pass 2 (T616).
- Java's `-drc` report orders the two items of an unconnected pair differently from run to run on the same SES;
  compare DRC reports by counts and scores, not byte for byte.

## T615 (done, 2026-11-02) — routing failure log on the board
- Java `RoutingBoard.failureLog` (a `RoutingFailureLog`, keyed by item id, serialized with the board) is now
  `RoutingBoard::failure_log()`; `deep_copy` copies the entries and points them at the copied items. Optimizer
  candidates therefore start from the baseline's counts, as Java's worker boards do (per T614 the C++ copies per
  candidate, so counts never carry over between candidates, like Java with one thread per candidate).
- `AutoroutePassRunner` records each failed connection and logs Java's `Pass #N: Failed to route <type> on net '<n>'
  (<k> items remaining, <f> failures). State: <s>` whenever `itemsToGo <= 5 || failures >= 3`; on Issue034 all 110
  lines equal Java's.
- `RoutingFailureLog` takes `const Item*` (the board owns its items) and `ItemFailureInfo::to_string` is Java's format.

## T616 (done, 2026-11-09) — item id parity through the whole Issue034 route
The ids drifted from pass 2 on (C++ fewer). Causes and fixes in MIGRATION_board.md (T616). Recipe that found them:
1. Compare the `compare_trace_insert_forced_sub` / `compare_trace_shove_shape` / `compare_trace_route_item` messages
   (Java writes them as plain TRACE text; strip everything before `compare_trace_`); the first differing `idMax`
   bounds the id window.
2. Log every id in the window with its call stack on both sides: a patched copy of Java `ItemIdGenerator.newId`
   (`new Throwable().getStackTrace()`, first on the class path) and a temporary trace in
   `BasicBoard::generate_item_id` (`backtrace_symbols`; resolve the `(+0x…)` offsets with `nm -C` of the binary, the
   Release build has no line info). Compare the sequences of method names (lower case, no `_`) with difflib: the
   inserted/deleted run names the call that one side makes and the other does not.
3. Trace that call's decision points on both sides (exit number of every `return` in `TraceShover.check`, obstacle
   ids, from-side inputs) until the first differing value.
Result: all 64139 records equal to Java over the full route, SES unchanged (byte-identical).

## T619 (done, 2026-11-11) — parity regression test in ctest
`ctest --test-dir build -L parity` routes Issue143, Issue558, Issue026, Issue155 and Issue034 with `-mt 1` and compares
the SES byte for byte with `tests/data/expected/parity/<board>.java21.ses` (Java 2.1 output, made by
`tools/parity_regen.sh`). Test `Parity.<board>` runs `cmake -P tests/parity/compare_ses.cmake`: the binary sees a copy of
the DSN only (no sibling `.rules`/`.ses`), a fresh `--user_data_path` and a scratch dir `build/parity/<board>/`; on a
difference it prints the first differing line, line counts and the wire/via counts of both files. Labels: `parity` on all
five, `slow` on Issue034; `RUN_SERIAL` (TraceTightener's 1000 ms limit). Times: 4 fast boards 35 s, Issue034 35 s.
- **Sanitizer and other slow builds (T618):** run `ctest -LE parity`; 2–15x slower binaries change the routes.
- **Regenerating** (`tools/parity_regen.sh [board ...]`, no arguments = every existing expected file): needs the Java 2.1
  jar and JDK 25, runs Java twice per board with `-mt 1` and a fresh user data dir and refuses to overwrite the file
  when the two runs differ. Do it only for a deliberate behaviour change (a Java-parity fix that changes the route, a
  new Java version), review `git diff --stat tests/data/expected/parity`, and say in the commit message why the routes
  moved. Never regenerate to make a red test green without knowing which routing change caused the difference.
- **New parity board:** run `tools/parity_regen.sh <board>` once, add `add_parity_test(<board> <timeout> [slow])` in
  `tests/CMakeLists.txt`, check `grep -E '/home|/tmp|20[0-9][0-9]'` finds nothing the DSN did not put there (the SES
  holds no paths or dates; the session name is the DSN's design name, not the output file name).
- **Checked that it can fail:** reverting T613's `BoardStatistics` weighted trace length to the clearance matrix value
  (without the safety margin of `board.clearanceValue()`) turns `Parity.Issue143` red (Java 15 wires / 2 vias, C++
  16 / 4; first difference at line 37) and leaves the other three fast boards green. Reverting the T613 int division
  in `ItemRouteResult::calculate_improvement_percentage` or the tie-break by item id does *not* change any of the five
  SES (Issue034 included), so those two are guarded by `ItemRouteResult_test`, not by the parity set.
- **Timing:** the expected files hold on this machine because no TraceTightener call reaches its 1000 ms limit. Run
  times vary by 2x with machine load (Issue558: 8 s alone, 16 s after other jobs); if a parity test fails on a loaded
  or slower machine with a few lines of difference, rerun it alone before looking for a routing bug (T620: CI runners).

## T618a (done, 2026-11-21) — owners for the expansion rooms and doors
Java creates rooms and doors with `new` and leaves them to the garbage collector; the C++ leaked every door, every target
door and every obstacle room (LSan: ~10 MB direct + most of 35–77 MB indirect per board). Ownership rule now: **every
room and door created for an `AutorouteEngine` is freed with that engine, never earlier.**
- **Doors:** `AutorouteEngine::own_door(std::unique_ptr<ExpansionDoor>)` stores every door and target door in
  `door_store_` and returns the raw pointer the rooms keep. All creation sites go through it: the three
  `Sorted*RoomNeighbours` (their `calculate_neighbours` takes the engine as last parameter, nullptr = nothing
  calculated), `ObstacleExpansionRoom::create_overlap_door(other, engine)`,
  `CompleteFreeSpaceExpansionRoom::calculate_target_doors(…, engine)` and `remove_complete_expansion_room`.
- **Why not free a door in `remove_all_doors()` / `clear()` (Java's lifetime):** after a door leaves both rooms it can
  still be in the maze list, in a `MazeSearchElement::backtrack_door`, or reachable from a cached drill of the drill
  pages, which `clear()` keeps (Java parity, see `room_graveyard_`). Engines are locals that live for one connection
  (`AutorouteConnectionRouter`, `RoutingBoard::autoroute_item`; fanout reuses one for ≤ 3 searches), so the extra
  lifetime is bounded and nothing is ever freed while the search that made it still runs.
- **Obstacle rooms:** `ItemAutorouteInfo` owns them (`unique_ptr`); rooms dropped when an item's tree shape count shrinks
  stay in the info. `clear()` moves them into `room_graveyard_` (`ItemAutorouteInfo::release_expansion_rooms`) before
  `board->clear_all_item_temporary_autoroute_data()` drops the infos: via drills hold them in `room_arr`, and a freed
  room whose address is reused would make a stale drill compare equal to a new room (same trap as the free space rooms).
- **Completed room with dimension < 2** (`add_complete_room`): Java drops it, but the neighbours may already hold doors
  to it, so it goes into `room_graveyard_` too.
- Item deletion (T618b): an item deleted while an engine still has doors/drills pointing at its obstacle rooms would free
  them early. Today the board modifies items only after `clear()` (which harvests the rooms), keep it that way.
- Tests: `AutorouteEngineTest.OwnedDoorsLiveUntilTheEngineIsDestroyed` (counting door), `…RoomCalculationDoorsAreOwned…`,
  `…ClearKeepsTheObstacleRoomsOfTheItems…`, `ItemAutorouteInfoTest.ReleaseExpansionRoomsHandsOverTheRooms`; tests that
  call `calculate_neighbours` directly pass a board-less `AutorouteEngine door_owner(nullptr, 0, false)`.
- Result: no LSan site in src/autoroute on Issue143/026/558 (`-mt 1`, build-asan); BBD_Mars-64 Release max RSS
  1507 MB -> 962 MB with a byte-identical SES, no run-time change. The leaks left are board items (T618b).

## T610a: items queued per pass (2026-12-16)
- `BatchAutorouter::get_autoroute_items_for_pass` skips only routable items, so user-fixed traces and vias are queued as
  in Java (`!isRoutable()`), and items with ignored nets are left out (`Item.hasIgnoredNets`).
- Known difference, log text only: `AutorouteUnroutedReport` words its report differently from Java.

## T610d: exact corners in rooms and doors (2026-12-17)
- `SortedRoomNeighbours` compares exact neighbour corners; `ExpansionDoor::calc_door_line_segment` tests the exact door
  corners (a rounded corner could move into a room, which lost the diagonal of the door).
## T610e: reference equality in the found connection locator (2026-12-18)
- Java `FoundConnectionLocator` compares points with `!=`/`==` on the objects. A next corner is skipped only when it
  *is* `currentFromPoint` (the same object), and `adjustStartCorner` adds no corner when it returns `currentFromPoint`
  itself. A value comparison also dropped a new corner that happens to equal the from point. The C++ marks these
  corners instead: `NextCorner::is_current_from_point`, `adjust_start_corner` returns `std::nullopt`, and the any angle
  turn helpers set `turn_result_is_from_corner_`. Test:
  `FoundConnectionLocatorTest.NextCornersAreSkippedOnlyWhenTheyAreTheCurrentFromPointItself`. The any angle path is
  tested by this test only, not on a board.

## T610b: router speed on DAC2020_bm11 (2026-12-18)
- gprof (`-DCMAKE_CXX_FLAGS="-pg -g"`, own build dir) showed ~10^8 trace message strings per board: most router
  `trace(...)` calls built their message (`describe_expandable`, `describe_room`, shape strings) with TRACE logging off.
  Use `FR_TRACE(...)` (logger/FRLogger.h) for any trace message that costs more than a literal; its arguments must have
  no side effects. Guard `MazeFanoutDiagnostics::trace` calls with `enabled()`.
- The search-tree walks (`MinAreaTree::overlaps`, `ShapeSearchTree45Degree::complete_shape`) are the hottest loops:
  octagon/octagon node tests skip the virtual double dispatch, leaves are found by `TreeNode::is_leaf`.
- gprof names the `std::sort` comparator of `Simplex::intersection`/`get_instance` `Simplex::to_string` (folded code):
  that is not string building.
- bm11: 71 s -> 40 s on a quiet machine, SES byte-identical. Timing on this machine depends heavily on other jobs; compare
  binaries A/B in the same minute, not against an older log.

## T610c: fixed-work comparison of the 61 slow boards (2026-12-18)
- `tools/e2e_sweep.py` supports `--max-passes` and `--no-optimizer` so both routers do the same fixed work.
- Sweep (T610d binary, `--max-passes 1 --no-optimizer --java-timeout 900`) over the 61 boards Java did not finish in 60 s:
  49 byte-identical to Java; 7 differ (CNH_Functional_Tester_1, Issue555-CNH, Issue145-smoothieboard,
  Issue178-KeebMaker_Sofle_Choc, Issue214-freerouting, Issue269-z10_module, Natural_Tone_Preamp; T610e). Not compared
  because Java >= 900 s: Issue289-VGA, Issue219-LogicBoard_smt, Issue420-contribution-board, Issue179-Autorouter_PCB1_2023-3-24.
  C++ slower at fixed work: Issue289-8086 (C++ 905 s vs Java 541 s). No router code changed.

## T809 round 1: result-neutral speed-ups (2026-12-12)

Measured against fastroute (a Rust port of a later Freerouting master): on boards where both reproduce their Java
exactly, the C++ port was 1-3x faster than Java 2.1 and fastroute 2-8x faster than its Java. Callgrind on Issue558
showed the gap was mostly C++ overhead, not the algorithm:

- **Per-candidate statistics**: Java's optimizer builds `new BoardStatistics(routingBoard, null, false)` before
  and after each candidate (no clearance check); the port had no such constructor and ran a whole-board clearance
  check plus a ratsnest twice per candidate. Now ported, and used at the same call sites as Java (BatchOptimizer x2,
  BatchFanout x3). Where a board has clearance violations the scores at those sites now ignore them like Java.
- **Baseline once per pass** (C++ only): every candidate starts from a copy of the same baseline board, so its
  via count, weighted trace length and incomplete count are measured once (`BatchOptimizer::measure_baseline`).
  `FREEROUTING_VERIFY_CACHES=1` re-measures on every candidate board and aborts on a difference.
- **No dynamic_cast in the hot loops**: `TileKind`/`tile_cast<T>` for the final tile shapes, `TreeNode::node_kind`
  (`as_leaf()`/`as_inner()`), `Storable::is_board_item()` for `Item::compare_to`. A `tile_cast` from a type that is
  not a `TileShape` does not compile, so cross-casts from `Shape*` stay `dynamic_cast`.
- **FR_TRACE(...)**: trace messages are built only when trace output is on.

Not the cause: the per-candidate board copy (~3 % of candidate time) and expired time limits (9 of 7359 on
Issue107). Issue107 is slow for another reason: the C++ autoroute result differs from Java's there (optimizer
baseline 927.13 vs 924.09), so the optimizer finds improvements and never stops early.


## T809 rounds 3 and 4 (2026-12-12)

- **Incremental incomplete count** (C++ only): `DesignRulesChecker::snapshot_incompletes()` keeps, per net, the
  incomplete count and a hash of the net's connectable items (id, kind, layers, nets, bounding box, trace corners
  and half width). `incomplete_count_since(snapshot)` recounts only the nets whose hash changed. The optimizer takes
  the snapshot once per pass with the baseline metrics. `FREEROUTING_VERIFY_CACHES=1` compares the result with the
  full `calculate_incomplete_count` on every candidate.
- **MinAreaTree**: `position_locate` unions octagons by value. `overlaps` returns a vector sorted by `LeafLess`
  (stable sort, the first of equivalent leaves kept: the same leaves and order as the Java `TreeSet`) and tests
  octagon against octagon inline.
- **TileShape kind is a field**: `TileShape::tile_kind()` is no longer virtual; the constructors of `Simplex`,
  `IntBox` and `IntOctagon` set it, so `tile_cast<T>` is a load and a compare.
- **No dynamic_cast for items and rooms**:
  - `Item::as_trace/as_polyline_trace/as_drill_item/as_via/as_pin/as_conduction_area` (base `nullptr`, the class
    returns `this`, subclasses inherit it, so the result is the `dynamic_cast`'s) with `item_cast<T>(Item*)`.
    There is also an overload for `Storable*` that goes through `as_board_item()` (`is_board_item()`).
  - `ExpansionRoom::as_obstacle_room/as_incomplete_free_space_room/as_complete_free_space_room` with
    `room_cast<T>`.
  - `as_free_space_room(SearchTreeObject*)`: `CompleteFreeSpaceExpansionRoom` is the only search tree object that
    is a room.
  - All `dynamic_cast`s to these classes outside the tests were converted; a non-item or non-room operand does not
    compile.
- **Sorted45DegreeRoomNeighbours::calculate_neighbours** uses Java's `currentShape.boundingOctagon()`. The port
  computed it through `to_Simplex()` (4 % of Issue558); both gave the same octagon on 12 test boards.

Callgrind on Issue558 (optimizer off): 13.7 G instructions before round 4, 11.3 G after. Wall time with the
optimizer: Issue558 10.7 s after round 2, 4.9 s after round 3, 3.4 s after round 4; Issue034 32.8 s → 12.2 s.

## T809 round 5 (2026-12-12)

- `Simplex` had a user-declared copy constructor and so no implicit move constructor: every `Simplex` returned by
  value copied its line vector. Added `Simplex(Simplex&&) = default` and `Simplex(std::vector<Line>&&)`; local line
  vectors are moved into the result (`to_Simplex`, `intersection`, `translate_by`, `remove_border_line`,
  `IntBox::to_Simplex`).
- `Simplex::remove_redundant_lines`: side flags in a stack array up to 16 lines, result built in place.
- `ShapeSearchTree45Degree::complete_shape`: one piece vector reused per obstacle leaf (`swap` + `clear`), node test
  through `tile_intersects` (octagon against octagon inline).

Callgrind Issue558 (optimizer off): 13.7 G (before round 4), 11.3 G, now 10.1 G. A 10-board single-core benchmark
of the round-4 binary gives SES files byte-identical to the original C++ build on every board.

## T809 round 6: memoized normal contacts (2026-12-14)

Ported from fastroute (`board/epoch.rs`, `board/connectivity.rs`). C++ only, result-neutral.

- `datastructures/ContentEpoch.h`: `next_content_epoch()` hands out process-wide unique numbers (per-thread blocks of
  2^16 from one atomic). A number is never reused, so a cache keyed by epochs needs no invalidation.
- `ShapeTree::get_item_epoch()`: renewed in `MinAreaTree::insert(Leaf&)` / `remove_leaf` when the leaf stores a board
  item (`Storable::is_board_item`). Autoroute rooms in the default tree do not renew it, otherwise every maze search
  would empty the cache.
- `BasicBoard::get_item_content_epoch()`: renewed by `Item::content_changed()`, which the in-place mutators call:
  `remove_from_net`, `assign_net_no`, `clear_derived_data`, `Trace::set_layer`, the three polyline assignments in
  `PolylineTrace` (`change` renews it *after* the new corners are set, because `change_entries` runs first),
  `DrillItem::set_center` / `set_padstack`, `ObstacleArea::change_placement_side`.
- `Item::get_normal_contacts()` is non-virtual: it looks up the per-thread `NormalContactsCache` (4 slots keyed by
  the default tree's item epoch and the board's item content epoch) and otherwise calls the virtual
  `calculate_normal_contacts()` (Trace, DrillItem, ConductionArea). Only items with `is_on_board()` are cached:
  temporary items change without renewing anything. Item pointers are safe keys because an item leaves the tree
  (new epoch) before it can be deleted. `Trace` has `using Item::get_normal_contacts` for its point overload.
- Switches: `FREEROUTING_CONTACTS_CACHE=0` (off, A/B timing), `FREEROUTING_VERIFY_CACHES=1` (recompute every hit,
  abort on a difference).

Measured (`-mt 1`, noisy WSL machine): Issue558 4.3 -> 3.2 s wall (CPU 21 -> 15 s, the optimizer threads query
contacts a lot), Issue034 ~16.3 -> ~15.7 s, BBD_Mars-64 191.9 -> 187.1 s. Hit rate on Issue034: 74 %. fastroute got
CM5 22.7 -> 13.7 s from the same change, almost all of it in fanout; the C++ parity boards spend little time there.
Parity 5/5 byte-identical (also with verify on), ctest 1421/1421.

## T809 round 7: layer masks in the search trees (2026-12-14)

From fastroute (`datastructures/min_area_tree.rs` masks, `board/complete_shape.rs`). C++ only, result-neutral.

- `ShapeTree::TreeNode::layer_mask` (default `ALL_LAYERS`): a leaf gets `Storable::leaf_layer_mask(index)` in
  `ShapeTree::insert(Storable&, index)` - `SearchTreeObject` returns `layer_bit(shape_layer(index))`, `BoardOutline`
  all bits (its shape layer depends on the shape count); an inner node holds the union of its children:
  `MinAreaTree::insert` sets it on the new node, `position_locate` ORs the leaf into every node on the path,
  `remove_leaf` recomputes the ancestors while the mask changes (a separate loop: the bounding-shape loop stops early).
  `layer_bit` gives all bits outside 0..63, so such layers are never pruned.
- `MinAreaTree::overlaps(shape, mask)` skips subtrees without a common bit. `ShapeSearchTree::overlaps_on_layer`
  uses it for `overlapping_tree_entries` and `overlapping_tree_entries_with_clearance_exact` (both drop every leaf
  whose shape layer is not `p_layer`, so the remaining leaves and their order are unchanged).
- The three `complete_shape` walks (generic, 45 degree, 90 degree) skip nodes without the room layer's bit; they
  ignore those leaves anyway, and pruning does not change the DFS order of the others.
- `FREEROUTING_VERIFY_CACHES=1`: the walks run unpruned and check `layer_mask_covers` (leaf and all ancestors) for
  every leaf they use; `overlaps_on_layer` also compares the masked result with the filtered full search. The
  switch now lives in `datastructures/ContentEpoch.h` (`verify_caches_enabled`).

Measured with a temporary node-visit counter (`complete_shape` walks) and an env switch forcing all-bits masks:
Issue558 15.7 -> 14.9 M, Issue034 66.3 -> 62.5 M (-6 %; every parity board has 2 layers, wall time unchanged within
noise); DAC2020_bm11 (4 layers) 93.7 -> 74.0 M (-21 %), 74.3 -> 62.7 s; DAC2020_bm04 (16 layers) 1485 -> 1013 M
(-32 %), 385 -> 352 s, SES identical. fastroute saw CM5 13.4 -> 10.5 s. Parity 5/5 (also with verify on), bm11 with
verify on, ctest 1423/1423.

## Merge of perf/optimizer-gap (T809) into main (2026-12-20)

- Issue508-DAC2020_bm11 now matches Java 2.1 byte for byte (was 71 SES diff lines on the perf branch): the T610d/T610e
  Java-parity fixes on main closed it. The regression test became a parity test (T624).
- Conflicts: `BoardStatistics` connections = Java (`includeConnections` gate + `DesignRulesChecker.maxConnections`);
  `TileShape::intersection_of` = Java type dispatch, written with `tile_cast`; the tree walks use T809's
  `TreeNode::node_kind`/`as_leaf()` and layer masks (main's `is_leaf` flag and typeid tests removed);
  `IntOctagon::intersects(IntOctagon)` was inlined on both sides (one definition kept).

## T625a: AutorouteDiagnostic (2026-12-20)

- `AutorouteDiagnostic` (record + `Sink`): the constructor checks like Java (null shape, negative intensity ->
  `std::invalid_argument`). The `emitDiagnostics` methods of AutorouteEngine / DrillPageArray / ExpansionRoom /
  ItemAutorouteInfo are GUI visualisation without headless callers; not ported yet (T625).

## T706 phase metrics (RoutingResultManifest phases) and resource usage

- BatchAutorouter and BatchOptimizer hold a nullable `core::RoutingJob*` (set by RoutingPipeline). Without a job
  (unit tests, direct use) no phase metrics, current pass or extra BoardStatistics are computed.
- Java builds BoardStatistics before and after each stage; they only read the board (parity 6/6 unchanged).
- `AutorouteRuntimeMetrics::current_thread_allocated_mb()` is -1 (no per-thread allocation counter in C++), so
  the code takes Java's "not available" branches: the fanout summary falls back to the job snapshot (0.00 GB),
  the autorouter phase has no total_allocated_gb, the optimizer writes 0.
- Heap figures are the process RSS (`/proc/self/status` VmRSS), Java's are heap bytes used.
- The optimizer's CPU seconds add the workers' thread CPU per candidate (Java workerCpuNanos), measured from
  after the early-exit check to the routed candidate.
- Resource usage is sampled once per second by the scheduler monitor (like Java): a run shorter than a second
  reports 0 CPU and 0 peak memory, as Java would.

## T608 BBD_Mars-64 full route (2026-12-25)

No code change: the full-route SES is byte-identical to Java 2.1 (393 wires / 154 vias, 4 unrouted on both). When comparing
the pass lines of the two logs, expect differences in passes where the batch loop restores an earlier board (here 20, 24,
28): Java's "Auto-routing pass #N" line has the statistics of the restored board, the C++ "Pass #N done" line those of the
board before the restore. Compare the next pass or the SES (`-mp N`) before looking for a divergence there.
