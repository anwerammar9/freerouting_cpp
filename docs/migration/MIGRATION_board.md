# Board Module - Migration Status

**Module**: `src/board/` (headless)
**CMake Target**: `freerouting_board`
**Java Files**: 51 (headless scope: 49, excl. GUI `ObjectInfoPanel`/`PrintableShape`) | **C++ Headers**: 34 | **C++ Impls**: 29 | **Tests**: 7

---

## Completed (Fully Migrated)

| Java Class | C++ Header | C++ Impl | Test | Java Lines | Notes |
|------------|-----------|----------|------|-----------|-------|
| AngleRestriction | AngleRestriction.h | AngleRestriction.cpp | - | 23 | Angle restriction enum |
| FixedState | FixedState.h | - | - | 11 | Enum (header-only) |
| Unit | Unit.h | Unit.cpp | - | 39 | Unit enum with conversion |
| Connectable | Connectable.h | - | - | 46 | Interface (header-only) |
| Component | Component.h | Component.cpp | - | 242 | Board component |
| Components | Components.h | Components.cpp | Components_test.cpp | 171 | Component container |
| DrillItem | DrillItem.h | DrillItem.cpp | DrillItem_test.cpp | 448 | Drill item base class |
| Layer | Layer.h | Layer.cpp | - | 618 | Board layer |
| Via | Via.h | Via.cpp | - | 240 | Via implementation |
| Pin | Pin.h | Pin.cpp | - | 27060 | Pin implementation |
| Padstack | Padstack.h | Padstack.cpp | - | 149 | Padstack implementation |
| Item | Item.h | Item.cpp | - | 42289 | Base item class |
| Trace | Trace.h | Trace.cpp | board_shape_search_tree_test.cpp | 15440 | Trace implementation |
| PolylineTrace | PolylineTrace.h | PolylineTrace.cpp | board_shape_search_tree_test.cpp | 2600 | Multi-segment trace variant |
| BoardOutline | BoardOutline.h | BoardOutline.cpp | - | 8710 | Board outline |
| ObstacleArea | ObstacleArea.h | ObstacleArea.cpp | ObstacleArea_test.cpp | 328 | [added this session] Keepout/conduction item with a relative `Area`. `get_area()` computes and caches the absolute area (mirror if `side_changed`, then `turn_90_degree`/`rotate_approx` per `rotation_in_degree`, then `translate_by`), mirroring Java ObstacleArea.java. `copy(int id)`, `translate_by`/`turn_90_degree`/`rotate_approx`/`change_placement_side` (rotation wraps, side flip also mirrors translation about the pole and flips the layer), `is_obstacle` (not obstacle for shared nets, obstacle only for Trace/Via), `tile_shape_count`/`get_tile_shape` via `Area::split_to_convex`, `is_selected_by_filter` (KEEPOUT). `BasicBoard` gained `flip_style_rotate_first` (C++ `Components` port is out of sync, so the flag lives on the board). UI methods (draw/print_info/serialization) not ported |
| ConductionArea | ConductionArea.h | ConductionArea.cpp | ObstacleAreaSubclass_test.cpp | 148 | [added this session] Conducting obstacle area. Carries a Java-parity `is_obstacle` flag: `is_obstacle(Item*)` delegates to `ObstacleArea` only when set, `is_trace_obstacle(int)` = flag && other net, `is_drillable(int)` = !flag || same net, `get_is_obstacle`/`set_is_obstacle`. `get_normal_contacts()`: for each tile shape, `BasicBoard::overlapping_objects`, keeping same-net same-layer traces whose first/last corner is inside the shape and drill items (Via/Pin) whose center is inside it. `get_trace_connection_shape` delegates to the tree (`tree_shape_count`/`get_tree_shape`), `get_ratsnest_corners` from `Area::corner_approx_arr`, selection filter CONDUCTION. `copy(int)` warns & returns nullptr for multi-net. Note: the C++ `Connectable` interface is NOT implemented (same decision as Trace) |
| ViaObstacleArea | ViaObstacleArea.h | ViaObstacleArea.cpp | ObstacleAreaSubclass_test.cpp | 80 | [added this session] Via keepout. `is_obstacle(Item*)` = other is a real `Via` (not a ViaObstacleArea) on a foreign net; `is_trace_obstacle` always false; both net-array ctor overloads (with/without nets), `copy(int)` keeps nets; filter VIA_KEEPOUT |
| ComponentObstacleArea | ComponentObstacleArea.h | ComponentObstacleArea.cpp | ObstacleAreaSubclass_test.cpp | 66 | [added this session] Component keepout. `is_obstacle(Item*)` = other is a ComponentObstacleArea of a different component_no (dynamic_cast, never self); `is_trace_obstacle` always false; ctor forwards an empty net array; filter COMPONENT_KEEPOUT |
| LayerStructure | LayerStructure.h | LayerStructure.cpp | - | 2238 | Layer structure |
| CoordinateTransform | CoordinateTransform.h | CoordinateTransform.cpp | - | 3813 | Coordinate transform |
| BasicBoard | BasicBoard.h | BasicBoard.cpp | - | 49597 | Basic board impl |
| RoutingBoard | RoutingBoard.h | RoutingBoard.cpp | - | 49705 | Routing board impl |
| Communication | Communication.h | Communication.cpp | - | 4307 | Board communication |
| ChangedArea | ChangedArea.h | ChangedArea.cpp | - | 3427 | Changed area tracking |
| SearchTreeManager | SearchTreeManager.h | SearchTreeManager.cpp | - | 10270 | Search tree manager |
| ShapeSearchTree | ShapeSearchTree.h | ShapeSearchTree.cpp | board_shape_search_tree_test.cpp | 45906 | Shape search tree |
| ShapeSearchTree45Degree | ShapeSearchTree45Degree.h | ShapeSearchTree45Degree.cpp | - | 20411 | 45-degree search tree |
| ShapeSearchTree90Degree | ShapeSearchTree90Degree.h | ShapeSearchTree90Degree.cpp | - | 13387 | 90-degree search tree |
| BoardLoader | BoardLoader.h | BoardLoader.cpp | - | 54 | Board loader |
| BoardBuilder | BoardBuilder.h | BoardBuilder.cpp | - | N/A | Board builder |
| ItemSearchTreesInfo | ItemSearchTreesInfo.h | ItemSearchTreesInfo.cpp | - | 98 | Search tree info |
| SearchTreeObject | SearchTreeObject.h | - | - | 24 | Search tree interface (header-only) |
| ItemIdentificationNumberGenerator | ItemIdentificationNumberGenerator.h | ItemIdentificationNumberGenerator.cpp | ItemIdentificationNumberGenerator_test.cpp | 40 | ID generator with overflow warning (INT_MAX/2) |
| ItemSelectionFilter | ItemSelectionFilter.h | ItemSelectionFilter.cpp | ItemSelectionFilter_test.cpp | 106 | Faithful port (SelectableChoices ×10, values array); prior header diverged from Java and was rewritten. Item gained is_user_fixed/is_selected_by_filter (default true)/is_selected_by_fixed_filter |
| CalcFromSide | CalcFromSide.h | CalcFromSide.cpp | CalcFromSide_test.cpp | 159 | Shove-direction side calculation. Edge-number of the `TileShape` border where a polyline / line segment enters: `NOT_CALCULATED` sentinel; edge from `LineSegment::border_intersections` with nearest-intersection fallback when the first corner is inside the shape; edge via `nearest_border_point` + `contains_on_border_line_no`; front-side detection mapping the entry edge ±2 per shove direction. Also fixed a latent bug in `IntPoint::perpendicular_projection` (used `determinant(p_line.b)` of the projected point instead of the line-offset determinant `a.x*b.y - a.y*b.x`), which returned garbage projections for arbitrary border lines and broke `TileShape::nearest_border_point`. Verified by `CalcFromSide_test.cpp` (11 gtests) — **280/280 ctest passing** |

| CalcShapeAndFromSide | CalcShapeAndFromSide.h | CalcShapeAndFromSide.cpp | CalcShapeAndFromSide_test.cpp | 109 | Shove shape + fromside calculation. Orthogonal mode uses `TileShape::bounding_box()`; otherwise the segment shape is converted `to_Simplex()` and dog-ear cut lines at the start/end of the trace are applied via `Simplex::intersection` with a one-line cut plane (`Simplex::get_instance`), keyed on `p_index == line_count - 3` or a corner-distance < `get_compensated_half_width` (Java `Trace.get_compensated_half_width` ported = half_width + `clearance_compensation_value`). Cutline border index uses `is_equal_or_opposite` matching (Java `Line.equals` is direction-insensitive); if neither cut yields a border, `CalcFromSide(polyline, p_index, shape)` is used unless `p_in_shove_check` (matches Java's stack_level guard). Verified by `CalcShapeAndFromSide_test.cpp` (5 gtests, staircase trace; forced end-cut trims the octagon cap) — **285/285 ctest passing** |
| ComponentOutline | ComponentOutline.h | ComponentOutline.cpp | ComponentOutline_test.cpp | 224 | Component outline with placement (front/back, translation, rotation) |
| BoardObservers | BoardObservers.h | - | - | 14 | Observer interface extending `Observers<Item*>` with `notify_moved(Component*)` (header-only) |
| BoardObserverAdaptor | BoardObserverAdaptor.h | BoardObserverAdaptor.cpp | - | 61 | Empty adaptor implementing BoardObservers (active flag) |
| ShapeTraceEntries | ShapeTraceEntries.h | ShapeTraceEntries.cpp | - | 726 | Headless shove bookkeeping: `store_items`/`store_trace` (entrance_points + shove_via collection), `search_from_side`/`resort`/`calculate_stack_levels`/`next_substitute_trace_piece` (offset shape + border walk). Requires `TileShape::offset`/`entrance_points` (added this session); `cutout_trace` stubbed (needs `board.item_list`); `Pin::drill_allowed` not yet ported (treated conservatively) |
| ShoveTraceAlgo | ShoveTraceAlgo.h | ShoveTraceAlgo.cpp | - | 593 | Headless shove checks/insert: static `check(LineSegment)` + instance `check(TileShape)`/`insert` via `ShapeTraceEntries`; `MoveDrillItemAlgo` via-shove and `spring_over` stubbed (headless returns polyline copy, via shove conservatively fails); bounding-box `is_contained_in` stubbed; `get_ignore_items_at_tie_pins` uses `overlapping_objects`. **WP-10 Inc P**: `spring_over_obstacles` (and `spring_over`) take a nullable `const std::set<Pin*>*` because Java passes `null` to disable the own-net pin tie handling — an empty set is not equivalent |
| ForcedPadAlgo | ForcedPadAlgo.h | ForcedPadAlgo.cpp | - | 352 | Force-pad algorithm (WIP) |
| ForcedViaAlgo | ForcedViaAlgo.h | ForcedViaAlgo.cpp | ForcedViaAlgo_test.cpp | 260 | Force-via algorithm; Java `holeCheckShape()` parity (WP-10 Inc S) |
| MoveDrillItemAlgo | MoveDrillItemAlgo.h | MoveDrillItemAlgo.cpp | - | 248 | Drill item movement (WIP) |
| MoveComponent | MoveComponent.h | MoveComponent.cpp | - | 163 | Component placement (WIP) |
| OptViaAlgo | OptViaAlgo.h | OptViaAlgo.cpp | OptViaAlgo_test.cpp | 574 | Via optimization (WIP) |
| PullTightAlgo | PullTightAlgo.h | PullTightAlgo.cpp | PullTightAlgo_test.cpp | 470 | Trace tightening base (WIP) |
| PullTightAlgo45 | PullTightAlgo45.h | PullTightAlgo45.cpp | - | 622 | 45-degree tightening (WIP) |
| PullTightAlgo90 | PullTightAlgo90.h | PullTightAlgo90.cpp | - | 144 | 90-degree tightening (WIP) |
| PullTightAlgoAnyAngle | PullTightAlgoAnyAngle.h | PullTightAlgoAnyAngle.cpp | - | 953 | Any-angle tightening (WIP) |

### Board Facade Stubs Ported (2026-09-18)

| RoutingBoard method | Ported from (Java) | Test |
|---------------------|--------------------|------|
| `combine_traces()` | BasicBoard.java:684 `combineTraces` | RoutingBoard_stubs_test.cpp |
| `get_outline()` | BoardItemRepository.java:34 `getOutline` (first BoardOutline on the board) | RoutingBoard_stubs_test.cpp |
| `contains_trace_tails()` | RoutingBoard.java:1188 `containsTraceTails` | RoutingBoard_stubs_test.cpp |
| `get_trace_tail()` | BasicBoard.java:1307 `getTraceTail` (overlapping point shape → trace corner with empty start/end contacts) | RoutingBoard_stubs_test.cpp |
| `additional_update_after_change()` | RoutingBoard.java:96 — faithful no-op (Java returns when `autorouteEngine == null`; no engine wired into the C++ item-change path yet) | - |
| `opt_changed_area()` | RoutingBoard.java:151 `optChangedArea` | - |
| `check_forced_trace_polyline()` | RoutingBoard.java:412 `checkForcedTracePolyline` | RoutingBoardForcedTrace_test.cpp |
| `insert_forced_trace_polyline()` | RoutingBoard.java:456 `insertForcedTracePolyline` (spring over, trace combine, per-shape shove check/insert, short-sample retry, normalize + pull tight) | RoutingBoardForcedTrace_test.cpp |
| `insert_forced_trace_segment()` | RoutingBoard.java:361 `insertForcedTraceSegment` | RoutingBoardForcedTrace_test.cpp |
| `connect_to_trace()` | RoutingBoard.java:1128 `connectToTrace` | RoutingBoardForcedTrace_test.cpp |
| `clear_shove_failing_obstacle()` / `get_shove_failing_layer()` | no Java counterpart — C++-only shove diagnostics that `ForcedViaAlgo`/`ForcedPadAlgo` write | RoutingBoardForcedTrace_test.cpp |
| `insert_via()` trace splitting | BasicBoard.java:269 `insertVia` + 292 `splitTraces` | - |

### Phase 7 Board Model Stubs — COMPLETED (2026-09-18)

| Task | Status |
|------|--------|
| 7.2 `opt_changed_area()` | ✅ Delegates to `PullTightAlgo::opt_changed_area`, clears `changed_area_`, calls `join_graphics_update_box` with `ChangedArea::surrounding_box()` |
| 7.4 `insert_via()` trace splitting | ✅ Calls `split_traces(center, layer, net_no)` for each padstack layer `from_layer..to_layer-1` and each net |

Added `ChangedArea::surrounding_box()` returning `IntBox` bounding box of all marked areas.

`BoardOutline` was a stale, non-compiling draft (excluded from `src/board/CMakeLists.txt`, wrong `namespace board` forward-declarations shadowing the `geometry::planar` types, missing `Item` base ctor, `get_tile_shape()` on APIs that don't exist). Restored: corrected `geometry::planar` namespaces, `Item(std::vector<int>{}, cl, 0, 0, FixedState::SYSTEM_FIXED, nullptr)` base ctor, `get_tile_shape()` via the C++ `PolylineShape::split_to_convex()` + `clone()`, and `BoardOutline.cpp` added to the build.

### WP-1 Contact Graph (2026-09-18)

| Item/C++ method | Ported from (Java) | Notes |
|-----------------|--------------------|-------|
| `Item::first_common_layer()` | Item.java:320 `firstCommonLayer` | max(first)/min(last); -1 when disjoint. Was a hardcoded -1 stub. |
| `Item::get_connection_items()` | Item.java:741 `getConnectionItems` | Full port: unique-contact-point check, trace single-contact guard, via VIA/FANOUT_VIA stops, fork/stub detection via `normal_contact_point` + layer filtering |
| `Item::is_fanout_via()` | Item.java:1250 `isFanoutVia` | `kProtectFanoutLength=400` (Java `PROTECT_FANOUT_LENGTH`); SMD-pin (single-layer, ≤1 contact) + shove-fixed 2-corner PolylineTrace detection |
| `DrillItem::first_layer()/last_layer()` | DrillItem.java:162/175 | Overrides added. Layer range now synced from the padstack in `Via` ctor + `set_padstack` — Java derives `firstLayer`/`lastLayer` from the padstack (`isPlacedOnFront` always true). **Fix for a real bug**: vias always reported 0..0. |
| `Trace::normal_contact_point(Item*)` | DrillItem.java:339 | Added DrillItem branch (drill center == trace corner on shared layer) |
| `DrillItem::normal_contact_point(Item*)` | DrillItem.java:326-349 | New override; DrillItem+Trace cases |

**Test coverage** (`ItemContacts_test.cpp`, 8 new `ItemContactGraphTest` cases, 14 total):
`DrillItemExposesLayerRange`, `FirstCommonLayerComputedFromBothLayerRanges`, `NormalContactPointBetweenTraceAndVia`, `ConnectedSetRecursesThroughVia`, `ConnectionItemsSpanTraceAndVia`, `ConnectionItemsStopAtVia`, `TraceContactsIgnoreNetFlag`, `ViaIsFanoutViaForSmdPinExit`.

**Gotcha:** cannot take the address of a temporary `IntPoint` in `equals(&IntPoint(...))` — use a named local.
**Gotcha:** `Padstack` is incomplete in `Via.h`, so `set_padstack` (which touches padstack layers) must be declared in the header but defined in `Via.cpp`.

## Summary

- **Board stubs + BoardOutline restore** (this session): ported `combine_traces`/`get_outline`/`contains_trace_tails`/`get_trace_tail` from Java BasicBoard/RoutingBoard (see table above), kept `additional_update_after_change` as a faithful no-op (Java returns when no autoroute engine maintains the DB), restored `BoardOutline` (namespaces + `Item` base ctor + `split_to_convex` implementation + CMake registration). Verified by `RoutingBoard_stubs_test.cpp` (8 gtests) — **405/405 ctest passing**.
- **CalcShapeAndFromSide port** (this session): ported the shove shape + fromside calculation (see row above; orthogonal/int-box vs simplex dog-ear-cut paths, `in_shove_check` fallback guard) together with `Trace::get_compensated_half_width` (which required only a `ShapeSearchTree` forward reference) — `get_tree_shape`/`bounding_box`/`to_Simplex`/`intersection` were already on `Item`/`Simplex`. Verified by `CalcShapeAndFromSide_test.cpp` (5 gtests) — **285/285 ctest passing**. The cut-line border match uses `Line::is_equal_or_opposite` because Java `Line.equals` normalizes direction, whereas C++ `fast_equals` is direction-sensitive.
- **CalcFromSide port** (previous session step): ported the shove-direction side calculation (see row above) with 11 gtests. That step also uncovered and fixed a latent geometry bug: `IntPoint::perpendicular_projection` used `determinant(p_line.b)` (cross product of the projected point with the line's endpoint) instead of the correct line-offset determinant `a.x*b.y - a.y*b.x`, producing wrong projections for border lines not through the origin and silently breaking `TileShape::nearest_border_point`.
- **ObstacleArea subclasses** (previous session): ported `ConductionArea`, `ViaObstacleArea` and `ComponentObstacleArea` (see rows above) on top of the `ObstacleArea` base. This resolves the previously "blocked on `ViaObstacleArea`/`ComponentObstacleArea`/`ConductionArea`" branches — the board item hierarchy now covers all obstacle-area kinds. Verified by `ObstacleAreaSubclass_test.cpp` (30 gtests) — **227/227 ctest passing**. Divergences: `Connectable` not implemented (same as Trace); UI (`get_draw_colors`/`print_info`) not ported.
- **ObstacleArea port** (previous session): replaced the 30-line stub with a faithful port — unblocked by the widened `Area` interface (mirror/rotate/turn/translate + `split_to_convex` on `PolygonArea`/`PolylineArea`). Verified by `ObstacleArea_test.cpp` (16 gtests). Note: 7 standalone data tests in `tests/data` (`geometry_tile_test`, `geometry_polyline_area_test`, `geometry_regular_tile_shape_test`, `datastructures_shape_tree_test`, `board_shape_search_tree_test`, `geometry_line_segment_test`, `geometry_direction_test`) had source files deleted from the tree by an external process mid-session (untracked, not in git); their CMake blocks are guarded with `if(EXISTS ...)` so the build proceeds and the tests auto-restore when the files are put back.
- **Done**: 51 classes (100% of headless scope, 100% of 51) — the 9 PullTight/ForcedPad/Move*/OptVia entries are now compiled (WIP) rather than absent; **Phase 7 Board Model Stubs complete**: `opt_changed_area()` + `insert_via()` trace splitting
- **`TraceShover.springOver` port (WP-10 Inc N, 2026-10-02)**: `ShoveTraceAlgo::spring_over()`/`spring_over_obstacles()`/`get_ignore_items_at_tie_pins()` replaced their stubs with full Java `TraceShover` ports (the C++ class is named after an older Java revision; the current Java class is `TraceShover`). Java returns `null` / the input object / a new object; the C++ port uses `SpringOverResult{std::optional<Polyline> polyline; bool changed;}`, where `changed == false` is the Java identity case. Prereqs ported in the same step: `Item::get_all_contacts()`/`get_all_contacts(int)`, `DrillItem::get_tree_shape_on_layer()` (on the `DrillItem` of `Via.h`), `BasicBoard::insert_trace`/`check_polyline_trace`/`get_max_generated_id()` plus the min/max trace half-width bookkeeping. Divergences: the `BoardOutline` rejection branch is unreachable in C++ (the outline is not a `board::Item`), a null obstacle shape is treated as a failure instead of throwing, and the C++ `rules::AngleRestriction` spells the two restrictions `RIGHT`/`FORTY_FIVE`. Verified by the new `ShoveTraceAlgo_test.cpp` (7 gtests, including a real counter-clockwise wrap) — **673/673 ctest + run_tests green**.
- **Remaining**: headless blockers are incomplete *methods* (see Stub table), not whole classes: `PullTightAlgo*`/`ShoveTraceAlgo::spring_over` quality paths, `BoardOutline::tile_shape_count`/keepout generation, `Pin::drill_allowed`, `ShapeSearchTree` room creation
- **Blockers**: PullTightAlgo* needed for trace routing quality; ForcedViaAlgo needed for via placement. Headless DSN loading now uses parsed padstack extents for pin bounding boxes, but full padstack shape/layer ownership and component obstacle materialization remain pending.
- **Note**: `ShapeSearchTree` now subclasses the ported `datastructures::MinAreaTree`; `Item` implements the `ShapeTree::Storable`/`SearchTreeObject` interface with per-tree entry/shape caches (`ItemSearchTreesInfo`); `SearchTreeManager::remove` uses the stored entries. The Java query layer is ported: `overlapping_tree_entries`, `overlapping_objects`, `overlapping_tree_entries_with_clearance`, `overlapping_objects_with_clearance`, `overlapping_items_with_clearance` (with the `EntrySortedByClearance` clearance-aware candidate sort and `shapes_intersect`/`enlarge_tile` shape helpers), plus a real `validate_entries`. Board-backed queries use `ClearanceMatrix::get_max_value_on_layer` as a conservative bound since the C++ matrix is layer-flat. `BasicBoard` now owns a `SearchTreeManager` and bridges the tree queries to `Board`-level API: `BasicBoard::overlapping_objects`/`overlapping_items_with_clearance` (mirroring `BasicBoard.java:859`). Large legacy entries (BasicBoard, RoutingBoard, Pin, BoardOutline, etc.) may still have incomplete implementations; validate with tests.
- **Trace port**: `Trace` is now an abstract base (dropping the `Connectable` interface, which demanded many pure virtuals only the broken untracked DRC used) with pure-virtual `get_length()` and fully ported `get_normal_contacts(Point, bool)` (Manhattan tolerance `half_width+1`, `shares_layer`/`shares_net`/`shares_net_no` filtering, `get_start_contacts`/`get_end_contacts`). The remaining `Trace.java` base API is ported too: `is_obstacle(Item*)`, `normal_contact_point(Item*)` (trace-to-trace unique corner), `is_tail()`, `is_overlap()`, `is_shove_fixed()` (with net-class lookup via `BoardRules::get_nets`), `is_drillable(int)`, `get_ratsnest_corners()`, `nearest_end_point(Point)`, `is_cycle()`, and `validate()` — backed by new `Item` virtuals (`Item::is_obstacle(Item*)`, `normal_contact_point`, `is_tail`, `is_overlap`, `is_shove_fixed`, `is_drillable`, `get_ratsnest_corners`, `validate`, `is_cycle_recu`). `PolylineTrace` is the concrete implementation with a lazy corner cache (`ensure_corners`/`first_corner`/`last_corner`), `get_tile_shape(i)` = segment bounding octagon enlarged by half width (approximating Java's `to_simplex().simplify()`), `get_length()` (full corner-chain length), `tile_shape_count()`, and `change()`. `Connection::trace_length()` now uses the real `Trace::get_length()` via `dynamic_cast`. Verified by `test_trace_normal_contacts` + `test_trace_core_methods` in `board_shape_search_tree_test.cpp` (8/8 tests green). Still pending: `combine()`, `split()`, `pull_tight()` (blocked on `PullTightAlgo*`). The obstructing `ViaObstacleArea`/`ComponentObstacleArea`/`ConductionArea` branches of `is_obstacle`/`get_normal_contacts` are now ported (this session).

- **`ForcedViaInserter` hole-shape parity (WP-10 Inc S, 2026-10-06)**: `ForcedViaAlgo::check()`/`insert()` are now the full Java ports of the layer loops — `hole_check_shape()` builds a `Circle` of `ceil(drill_radius + board_rules.hole_clearance + 10)` around the via location, a via layer whose padstack has no shape on that layer is checked against the hole shape with the **null** clearance class instead of being skipped, and every layer gets an extra hole-clearance `ForcedPadAlgo::check_forced_pad()` call while the rule is active. Prerequisites: `rules::BoardRules::get_hole_clearance()`/`set_hole_clearance(int)` (negative clamped to zero, matching Java) + `BoardRules::clearance_class_none()`, and `Padstack::get_drill_radius()` (Java `getSmallestRadius` fallback, digit-only `strtod` parsing of the `<outer>:<drill>` pair in the padstack name, cached and invalidated on shape changes). **Parity fix**: the file-local `tile_shape_of()` helper used to translate only `Area`/`Circle` shapes and fell back to the *untranslated* bounding box for all other shape types, so a padstack whose layer shape is a `PolygonShape` searched an empty tile at negative coordinates and every via check failed; the C++ `Shape` base class has no virtual `translate_by` (only `Area` declares it), so the helper now builds the bounding tile first and translates the tile itself. **Test gotchas**: `ShapeTraceEntries::store_items` only rejects `is_shove_fixed()` items, so a `NOT_FIXED` foreign trace is shoved aside and never blocks a via check — negative tests need a `SHOVE_FIXED` trace; and the padstack drill name is `<outer>:<drill>` (Java takes the token before and the token after the first colon), not `1.0_0.6:0.6`. 19 gtests in `ForcedViaAlgo_test.cpp` — **745/745 ctest + run_tests green**.

### Pending (query consumers)
- `BasicBoard.overlapping_items(Area, int)` is now unblocked: `Area::split_to_convex` is on the `Area` base (this session) and `ObstacleArea` provides `tile_shape_count`/`get_tile_shape`.
- `Trace.combine()`, `Trace.split(IntOctagon)`, `Trace.split(Point)`, `Trace.pull_tight()` — blocked on `PullTightAlgo*` and trace-splitting geometry.

## WP-10 Increment O — `TraceShover.check`/`insert` + `ShapeTraceEntries` cutout (2026-10-02)

Ported with a `.h`, a `.cpp` and a `_test.cpp`, keeping the Java control flow statement by statement.

| Java | C++ |
|------|-----|
| `TraceShover.insert(TileShape, int, int, [], int, int, int, int)` | `ShoveTraceAlgo::insert(TileShape, CalcFromSide*, int, vector<int>, int, vector<const ConductionArea*>, int, int, int)` |
| `TraceShover.check(TileShape, int, int, [], int)` | `ShoveTraceAlgo::check(TileShape, int, vector<int>, int)` (static) |
| `TraceShover.check(LineSegment, int)` | `ShoveTraceAlgo::check(LineSegment, int)` (static) |
| `ShapeTraceEntries.nextSubstituteTracePiece()` | `ShapeTraceEntries::next_substitute_trace_piece()` |
| `ShapeTraceEntries.cutoutTrace(CutoutTrace...)` | `ShapeTraceEntries::cutout_trace()` (the two cut modes map to `cutout_trace()` / `fast_cutout_trace()`) |
| `Board.getShoveFailingObstacle()` | `RoutingBoard::get_shove_failing_obstacle()` |

### Porting notes

- **Cutting a trace removes it from the search tree as well.** `RoutingBoard::remove_item()` is list-only (the counterpart of Java's `addItem` family), so `cutout_trace()` erases the cut trace from the item list *and* from `SearchTreeManager` explicitly — the same two-step that `PolylineTrace::split()` already uses.
- **The substitute piece stays off the board.** Java only calls `board.addItem(piece)` after the per-segment recursion, so `next_substitute_trace_piece()` returns a `PolylineTrace` with `board == nullptr` semantics (built, not registered). Registering it earlier makes the piece an obstacle of its own recursion.
- **`border_line()` returns unit lines, on purpose.** `IntBox::border_line()` / `IntOctagon::border_line()` mirror the Java, which passes `(0,0)->(1,0)`-style border lines into `TileShape::corner()` (infinite lines) but also into `LineSegment`-based queries. Corner maths is correct; every `LineSegment` query on such a line is degenerate. The cut-out pieces therefore legitimately carry degenerate first/last lines, and the tests pin the exact geometry.
- **`LineSegment(const Polyline&, int)` needs its neighbours.** With fewer than 3 lines the C++ (and the Java) cannot build a middle point and the segment degenerates to `(0,0)->(1,0)`. A 2-line test polyline therefore produces an empty offset shape and a silently wrong static check — the test helper builds 3 lines instead.
- **A crossing foreign trace is shoved around the new shape (Java parity).** After the cut, the substitute piece is inserted segment by segment; each cut piece of the same foreign net is an own-net obstacle of the recursion, but its entrance-point chain stays at stack level 1, so `calculate_stack_levels()` succeeds and `insert()` joins the pieces around the shape. Verified against the Java baseline (`TraceShover.insert` returns `true` and one net 2 trace with the corners `4000,2000 / 4000,3923 / 7077,3923 / 7077,6077 / 4000,6077 / 4000,8000` remains), pinned by `InsertJoinsACrossingForeignTraceAroundTheShape`. This only works with the faithful `ShapeTraceEntries::resort()`: the entry projection uses `projection_approx(shape.border_line(from_side.no))`, which usually differs from the raw entry point, and a non-null border intersection must *not* skip the anchor search.
- **`shove_vias` gives up with `true`.** `MoveDrillItemAlgo::shove_vias()` returns `true` when its own `store_items` fails or when `max_via_recursion_depth <= 0`, so `insert()` must (and does) fail afterwards through the non-empty `shove_via_list` rather than through the via return value.
- **Only deliberate divergence:** Java's `SearchTreeManager::reuseEntriesAfterCutout` recycles the pre-cutout tree entries for the cut pieces; the C++ port calculates fresh entries (an allocation optimisation only).
- **`resort()` needs a nullable border intersection.** Java `ShapeEntrySide.borderIntersection` is a nullable `FloatPoint` and `resort()` branches on it, so `CalcFromSide::border_intersection` is a `std::optional<FloatPoint>` (`CalcFromSide::values()` mirrors `new ShapeEntrySide(no, null)`). Using `(0,0)` as a "null" sentinel broke the own-net entry removal: a sole own-net entry survived and made `calculate_stack_levels()` return `false`.
- **`PolylineTrace::combine()` iterates, `combine_at_start()` owns its corner.** Java copies the corner (`Point startCorner = firstCorner()`); the C++ `first_corner()` returns a reference into `corner_points_`, which `clear_derived_data()` empties, so the reference dangled into `join_changed_area()`. `PolylineTrace::own_corner()` returns an owned copy. Java also loops instead of recursing in `combine()` (a chain of combinable traces overflowed the stack); the C++ now matches.
- Still open on this class: `ShapeTraceEntries::store_trace()` uses a simplified headless tail test instead of the Java start/end-contact analysis.

## WP-10 Increment R — fanout pass: `RoutingBoard::fanout()` + `Pin` centres (2026-10-05)

`RoutingBoard::fanout(Pin*, settings::RouterSettings*, int, datastructures::Stoppable*,
datastructures::TimeLimit*)` is **declared** in `src/board/RoutingBoard.h` and **defined** in
`src/autoroute/RoutingBoardFanout.cpp`. The Java method (`RoutingBoard.java:990-1122`) needs
`AutorouteControl` + `AutorouteEngine` + `AutorouteAttemptResult`, which the board module may not
reference, so the definition lives in the autoroute module while the public API stays on the board
facade. The header forward-declares `autoroute::AutorouteAttemptResult`, the same convention
already used for `settings::RouterSettings`, `datastructures::Stoppable` and
`datastructures::TimeLimit`.

### Board-side prerequisites added

| Java | C++ | Notes |
|------|-----|-------|
| `Item.getNetNo()` / `Item.getNetNo(int)` | `Item::get_net_no(int)` | overload keeps the Java shape |
| `Item.getConnectedSet()` | `Item::get_connected_set(int)` | |
| `Item.getUnconnectedSet()` | `Item::get_unconnected_set(int)` | the connectable items minus the connected set, ordered like Java |
| `Item.netCount()` | `Item::net_count()` | |
| `Communication.getResolution(Unit)` | `Communication::get_resolution(Unit)` | reproduces Java's **inverted** `Unit.scale(resolution, Unit.UM, unit)` argument order so the fanout escape limits match Java |
| `Pin.relativeLocation()` | `Pin::relative_location()` | |
| `Pin.getCenter()` | `Pin::get_center()` | lazy + cached, see below |
| `Pin.name()` | `Pin::name()` | `std::optional<std::string>` because the C++ `Package::Pin` has only the pin number |
| `DrillItem.centerIsSet` | `DrillItem::center_is_set()` | plus the mutable cached centre |
| `RouterSettings.getTracePullTightAccuracy()` | `RouterSettings::get_trace_pull_tight_accuracy()` | accessor + setter, default 500 (Java's unset value) |

### Porting notes

- **`relative_location()` starts from the package pin.** The C++ `Package::Pin` stores `x`/`y`
  relative to the package origin (the DSN reader fills them from the `image_pin` x/y), so the
  location is `package_pin.x/y` transformed by the component mirror state and rotation. The Java
  order is *mirror on x* → *rotate by component rotation* → *mirror on y for flipped components*,
  and an arbitrary rotation rounds the result to an integer (`Math.round`), which the C++ port
  reproduces.
- **`get_center()` is lazy and caches.** `DrillItem` gained `center_is_set()` and a mutable cached
  centre; a `Pin` starts with `center_is_set_ = false`, and `get_center()` computes
  `component.location + relative_location()`, then takes the first shape of the pin's padstack
  (`current_padstack().first_shape()`) and applies the Java centre-of-gravity correction when the
  centre is inside that shape. Pins created by the DSN reader keep their explicit centre.
- **Divergence — untransformed padstack shape.** Java precalculates the pin shape in board
  coordinates; the C++ `Pin` does not, so the centre correction tests the *untransformed* padstack
  shape against an absolute centre. Documented in `Pin.cpp`.
- **Divergence — component lookup by index.** Java's `Pin.getComponent()` resolves the
  1-based component id, but the compiled C++ `Components::get()` in `src/board/Component.h` is
  **index-based** (the `board/Components.h` shared-pointer class is a separate, unused class). The
  port follows the compiled C++ behaviour and guards with `< 0`; the Java line numbers are kept in
  the comment so the divergence is traceable.
- **`Pin::name()` returns the pin number.** Java returns `Package.Pin.name`; the C++
  `Package::Pin` only stores `number`/`x`/`y`, so the port returns `std::to_string(number)` and
  `std::nullopt` when the package or the pin is missing.
- **`RoutingBoard::fanout()` control wiring.** `is_fanout`, `fanout_start_pin_name` (via `name()`),
  `fanout_start_pin_center` (via `get_center()`), `fanout_start_pin_layer` and
  `remove_unconnected_vias = false`; the guard clauses are the Java ones (`ALREADY_CONNECTED` for a
  multi-layer pin, a multi-net pin or a connected set that leaves the start layer;
  `NO_UNCONNECTED_NETS` for an empty unconnected set); targets are sorted by squared distance and
  routed closest-target-first up to four targets, whole-set above.
- **Divergence — no `fallbackToBoardVias`.** The Java fallback combines the fanout via rule with
  the *global* via-rule list; the C++ `RouterSettings` has no fanout settings and `BoardRules` has
  no global via-rule list, so the branch is omitted (documented in `RoutingBoardFanout.cpp`).

### Tests

`src/board/Pin_center_test.cpp` — 6 gtests (unset centre stays unset until requested, component +
relative location composition, arbitrary-rotation rounding, mirrored and flipped components,
`name()` of a package pin, missing package pin → `std::nullopt`);
`src/autoroute/RoutingBoardFanout_test.cpp` — 6 gtests →
**ctest 726/726** + run_tests PASSED.

## WP-10 Increment T — tie-pin trace shape reduction (2026-10-06)

Board half of the tie-pin reduction (the autoroute half, `MazeSearchAlgo::init`, is documented in
`MIGRATION_autoroute.md`).

### Ported surface

| Java | C++ | Notes |
|------|-----|-------|
| `ShapeSearchTree.changeItemShapeUnlocked(Item, int, TileShape)` | `ShapeSearchTree::change_item_shape(Item*, int, shared_ptr<TileShape>)` | take entries → remove only the old leaf from its shape slot → replace the `ItemSearchTreesInfo` precalculated shape at the same index → rebuild the entries → insert at `p_shape_index` → write the entries back. Out-of-range index: warning + the item is left untouched (Java would `ArrayIndexOutOfBoundsException`) |
| `ShapeSearchTree.reduceTraceShapeAtTiePin(Pin, PolylineTrace)` | `ShapeSearchTree::reduce_trace_shape_at_tie_pin(Pin*, PolylineTrace*)` | pin tree shape on the trace layer; first/last corner == pin center → shape index 0 (compare corner `corner_approx(1)`) or `corner_count() - 2` (compare corner `corner_approx(corner_count()-2)`); 2-D intersection guard; `TileShape::cutout` pieces; keep the first 2-D piece or the piece containing the compare corner; then `change_item_shape` |
| (internal) | `Item::get_precalculated_tree_shapes(const ShapeTree&)` / `set_precalculated_tree_shapes(vector<shared_ptr<TileShape>>, const ShapeTree&)` | new public accessors next to `take_search_tree_entries`/`set_search_tree_entries`, needed to replace the shape *inside* the per-tree `ItemSearchTreesInfo` cache |

### Porting notes

- **Index math.** C++ `PolylineTrace::corner_count()` is `arr.size() - 1` (Java parity) and
  `tile_shape_count()` is `arr.size() - 2`; `Polyline::from_corners(N points)` builds `N + 1`
  lines (start stub + segments + end stub), so a 2-corner trace has 1 tile shape and a 3-corner
  trace has 2.
- **Both shapes are `IntOctagon`.** The default `Item::calculate_tree_shapes` stores an octagon
  for `Pin` and for `PolylineTrace`, so `cutout` runs the octagon/octagon branch
  (`IntOctagon::cutout_from`) — the *correct* Java-equivalent dispatch (see the latent bug below).
- **Piece selection.** `cutout` pieces arrive in a deterministic order; the port keeps the first
  2-D piece and then replaces it with the piece containing the compare corner, matching Java's
  `foundPiece`/`contains(compareCorner)` loop.
- **Java NPE → early return.** A pin without a tree shape on the trace layer (layer out of the
  padstack range) returns without touching the trace; `DrillItem::get_tree_shape_on_layer` warns.

### Known latent bug discovered in this increment (NOT fixed)

`TileShape::cutout(const TileShape&)` (`src/geometry/planar/TileShape.cpp`) inverts the result for
the two dispatch branches where the **hole is a `Simplex`** and the **dividing shape is an
`IntOctagon` or `IntBox`**: they return hole-minus-divide instead of divide-minus-hole
(Java `A.cutout(B)` = pieces of A minus B). All other dispatch combinations are correct, and the
tie-pin path only uses octagon/octagon, so this increment is unaffected. Recorded in
`SOURCE_OF_TRUTH/03_MISSING.md` §2.1; a fix must add tests for the Simplex-hole branches.

### Tests

`src/board/ShapeSearchTree_tie_pin_test.cpp` — 7 gtests (change replaces the shape and keeps the
tree consistent incl. the out-of-range guard, first-corner reduction, last-corner reduction of a
3-corner trace with the first shape untouched, both no-op cases, null arguments) →
**ctest 753/753** + run_tests PASSED.

- **2026-10-08 (T418/T419)**: board library (`Padstacks`, `board::Package/Packages`, `BoardLibrary`,
  Java-faithful `Component/Components` with 1-based ids), per-layer drill item shapes (`DrillItem::get_shape`,
  `Pin::calculate_shapes`/`get_padstack_layer`, `Via::calculate_shapes`), Java tree shapes for drill items
  and a working `SearchTreeManager` (autoroute trees are filled with the board items). `ConvexTileShape`
  bridges the C++ split between `TileShape` and `Shape` for padstack shapes.
- **2026-10-08 (T121)**: Java insert facade on RoutingBoard (`insert_item`, `insert_pin`, `insert_obstacle`,
  `insert_via_obstacle`, `insert_component_obstacle`, `insert_component_outline`, `insert_conduction_area`,
  `insert_outline`), Java `BoardOutline` item and Java tree shapes for outlines and obstacle/conduction areas.

- **2026-10-10 (spec review, no code change)**: two parity gaps found while writing the per-task specs
  (`SOURCE_OF_TRUTH/plans/`): (1) **item order** — Java `Item.compareTo` returns `other.id - this.id` and the board item
  list is a `ConcurrentSkipListMap`, so `getItems()` and every `TreeSet<Item>` iterate newest-first; C++ iterates
  `items_` oldest-first and uses 118 pointer-ordered `std::set<Item*>` (not reproducible between runs) → T011a/b;
  (2) **search tree variants** — Java's autoroute tree is `ShapeSearchTree45Degree` / `ShapeSearchTree90Degree` for 45° /
  90° boards (`SearchTreeManager.getAutorouteTree`); the C++ subclasses are empty and never instantiated → T506a/b.
- **2026-10-10 (T011a/b)**: item ordering now matches Java. `board/ItemSet.h` (`ItemSet` = `std::set<Item*,
  ItemIdDescending>`) replaces every pointer-ordered item set; `RoutingBoard` keeps `items_` sorted by ascending id and
  exposes it newest-first (`get_items()`, `get_item(0)` = newest), like Java's item list. Equal ids collapse in an
  `ItemSet` exactly as in a Java `TreeSet<Item>` — test fixtures must give items distinct ids.

## T506a — ShapeSearchTree45Degree (2026-10-11)

- Java creates `ShapeSearchTree45Degree` as the autoroute tree on FORTYFIVE_DEGREE boards (almost all); the C++
  `SearchTreeManager::get_autoroute_tree` now does too (90 degree boards stay on the generic tree until T506b).
- Golden data: a throwaway Java program loads Issue026, takes `searchTreeManager.getAutorouteTree(1)` and calls
  `completeShape(new IncompleteFreeSpaceExpansionRoom(null, layer, IntBox), net 1, null, null)` for a 7x5 point grid
  plus 3 boxes on both layers; `tests/data/expected/Issue026-J2_reference.dsn.tree45.txt` holds the rooms.
  `FREEROUTING_DUMP_TREE45=<file>` makes `ShapeSearchTree45Degree_test` write the C++ side for a diff.
- Traps found on the way: (1) C++ `IntOctagon::is_empty()` is true for degenerate octagons, Java's only for `EMPTY`
  (a point-sized contained shape made every restraint fail); (2) Java's 45 degree drill tree shapes use
  `TileShape.offset` (a box stays a box), `enlarge` cuts corners; (3) the C++ engine keeps room shapes as `Simplex`,
  so "room is an IntOctagon" must be `is_IntOctagon()`; (4) the generic C++ `divide_large_room` divides the bounding
  box through Simplices and loses point-sized contained shapes — the 45 degree tree divides octagons like Java.
- The order of obstacles in `completeShape` is the tree's stack order, pruned by the shrinking bounding octagon; it
  only matches Java when every tree shape matches (compare them first when rooms differ).

## T611 shakedown, 2nd divergence — `Item.isRoutable()` and the padstack of a copied Pin (2026-10-13)

- **`Item::is_routable()` was inverted.** Java `Item.isRoutable()` returns **false** in the base class and only
  `Trace` and `Via` override it (`!isUserFixed() && netCount() > 0`). The C++ base returned `true`, `Via` had no
  override at all, and `Trace`'s used `fixed_state != USER_FIXED` instead of `isUserFixed()` (Java is
  `ordinal() >= USER_FIXED`, so SYSTEM_FIXED counts as user fixed). Every pin, keepout, conduction area and board
  outline therefore passed every `isRoutable()` gate: `SortedRoomNeighbours` / `Sorted45DegreeRoomNeighbours` /
  `SortedOrthogonalRoomNeighbours` built `ObstacleExpansionRoom`s for them (Java only ever does that for traces and
  vias, which is why `MazeSearchAlgo::room_shape_is_thick` warned 11701 times on Issue026 and never warns in Java),
  `MazeRipupResolver` and `ShoveTraceAlgo` treated pins as rippable/shovable, and `BatchAutorouter` queued
  non-routable items. Effect on Issue026: incomplete 26/27 -> 22/23, SES 6 -> 11 wires + 1 via, ripped 19 -> 0;
  Issue107: incomplete 146 -> 127.
- **`Pin::copy` lost the padstack.** Java `Pin.getPadstack()` resolves the padstack on every call
  (`board.library.padstacks.get(component.getPackage().getPin(pinIndex).padstackId)`), so Java's `Pin.copy()` has no
  padstack to pass on. The C++ `DrillItem` caches it in `padstack_` and only `RoutingBoard::insert_pin` used to fill
  it in, so every `RoutingBoard::deep_copy` produced pins with a null padstack: `DrillItem::calculate_tree_shapes`
  fell back to the Item base, the pins got **empty** tree shapes and were dropped from the search trees
  (59 `ShapeTree.insert: bounding shape of Storable is empty` per Issue026 load). The Pin constructor now runs the
  Java lookup through the new `Pin::lookup_padstack()`. Note C++ `ShapeTree::insert` skips an *empty* bounding shape
  where Java only skips a *null* one — another reason a degenerate shape must never reach the tree.
- Guarded by `src/board/ItemIsRoutable_test.cpp` (6 gtests): pin/obstacle-area not routable, trace and via routable
  unless user/system fixed or netless, a copied pin and a deep-copied board keep the padstack and non-empty tree shapes.

## T611 shakedown, 4th divergence — `PolylineTrace.change()` never updated the search tree (2026-10-13)

- Java `PolylineTrace.change(Polyline)` (PolylineTrace.java:937-1005) does six things: return early when the trace
  is not on the board, `board.additionalUpdateAfterChange(this)`, `itemList.saveForUndo(this)`, locate the first and
  the last differing line (returning when there is none), hand the new polyline plus
  `keepAtStartCount`/`keepAtEndCount` to `ShapeSearchTree.changeEntries` — **which rebuilds both the leaves and the
  precalculated tree shapes** — and finally `normalize(changedArea.getArea(layer))`.
  The C++ port only did `polyline_ = p_new_polyline; corner_points_.clear(); set_bounding_box(...)`.
- Consequence: every `pull_tight()` and every `ShoveTraceAlgo` substitute-trace change left the trace's leaves and
  its `precalculated_tree_shapes` describing the **previous** polyline. The search tree then reported obstacle
  shapes for segments that no longer existed, and `TreeEntry::shape_index_in_object` ran one past the end
  (measured on Issue107: `tree_shape_count` was always `tile_shape_count() + 1`), which is where the
  `LineSegment from Polyline: p_no out of range` flood came from — `PolylineTrace::split` builds
  `LineSegment(found_trace->polyline(), found_entry.shape_index_in_object + 1)` from it (Java PolylineTrace.java:518).
  Java never emits that warning on any of the three shakedown boards.
- Ported faithfully except for the leaf reuse: `change()` now uses the slow remove / reassign / reinsert path
  (`SearchTreeManager::remove` -> set polyline -> `clear_derived_data` -> `insert`), exactly like
  `combine_at_start()` / `combine_at_end()` already do instead of Java's `mergeEntriesInFront`/`AtEnd`. The result is
  identical: `keepAtStartCount = max(idxFirstDifferent - 2, 0)` keeps only leaves whose offset shape depends on
  unchanged lines, so a full recompute produces the same shapes — only the leaf identities differ. A port of
  `ShapeSearchTree.changeEntries` would be a pure performance optimization.
- One parity note: Java compares the old and new lines with **reference** equality
  (`newPolyline.lines[i] != lines.lines[i]`), because the tightener hands back the untouched `Line` objects. The C++
  `Polyline` owns its lines by value, so the comparison is `Line::equals`. It only matters for the two
  "both polylines are equal, no change necessary" early returns.
- Effect (`-mp 10`): Issue107 `LineSegment from Polyline: p_no out of range` **255 -> 0**,
  `FoundConnectionLocator: empty target shape` 10 -> 8; Issue034 the same warning **41 -> 0** and
  `ShapeTraceEntries.next_substitute_trace_piece: inconsistent edge numbers` 2 -> 0. The routed result moved the
  other way, though: Issue107 incomplete 91 -> 97 and 55 -> 50 wires, Issue034 139 -> 140 incomplete (3 wires
  either way), and Issue034 `CalcFromSide: this.no >= 0 expected` grew 9 -> 40. Those earlier numbers were produced
  with a corrupt search tree, so they are not a baseline worth keeping; `CalcFromSide: this.no >= 0 expected`
  (40x Issue034, 2x Issue107 — Java emits it 0 times) is now the loudest remaining divergence.
  Issue026 is unaffected (it never changed a trace polyline): incomplete 23, 11 wires + 1 via, log still clean.
- Guarded by `src/board/PolylineTraceChange_test.cpp` (2 gtests; the first one verified to fail with the old
  `change()` in place).

## Exact tile shapes (T612 — 2026-10-15)

- `Item::get_tile_shape(i)` now returns `const TileShape*` = the exact shape in the default search tree (Java
  `Item.getTileShape`); only `ObstacleArea` keeps Java's split-to-convex fallback without a board. Trace tree shapes
  come from `ShapeSearchTree::calculate_tree_shapes(const PolylineTrace&)` / `offset_shape` (90-degree override: T506b).
- `Pin::is_obstacle` / `Via::is_obstacle` ported; `RoutingBoard::change_plane_as_obstacle`, `get_smd_pins`, non-const
  `get_outline` added. `opt_changed_area` takes the trace costs and follows Java's changed-area lifecycle.


## Trace connection shape + ForcedPadAlgo check shape (T611a — 2026-10-18)

- `PolylineTrace::get_trace_connection_shape` ports Java `PolylineTraceGeometry.connectionShape`: the zero-width
  simplex of line segment `index + 1`, simplified. The base `Item` fallback (tree shape) is now only used by item
  types without a Java override. Divergence: when the end lines are diagonal Java simplifies to a degenerate
  `IntOctagon`, which Java keeps non-empty; the C++ IntOctagon calls it empty (01_MEMORY gotcha 15), so the C++
  keeps the identical Simplex in that case (T611e decides whether to change IntOctagon itself).
- `ForcedPadAlgo::calc_check_shape_for_from_side` had two port errors against Java
  `ForcedPadRouter.calcCheckShapeForFromSide`: the third line went through `center + dir` instead of
  `offsetProjection.round() + dir`, and it returned the orthogonal bounding octagon instead of the thin
  `offsetShape(1, 0)`. Identical for axis-parallel border lines, but for a diagonal one the box covers the whole
  square spanned by the check segment, so `calc_from_side` rejected free sides and often ended in `NOT_CALCULATED`
  (the source of `in_front_of_pad: p_from_side out of range`; Issue034 141 -> 78 of those). Guarded by
  `ForcedPadAlgoTest.CalcFromSideChecksTheThinSegmentOfADiagonalSide` (returns 4 instead of 1 without the fix).

## T506b — ShapeSearchTree90Degree
Ported in `src/board/ShapeSearchTree.cpp` (IntBox rooms, `restrain_shape_90`, box `calculate_tree_shapes`, `offset_shape(s)` via `Polyline::offset_box`). `SearchTreeManager::get_autoroute_tree` now picks it for `AngleRestriction::RIGHT`. Unlike the 45 tree, Java 90 has no divideLargeRoom and no equal-to-contained filter; kept.
## T611i: item type filters (2026-10-24)

- `Item::is_selected_by_filter` is a virtual that selected everything; Java's `Trace`, `Via`, `Pin` and `BoardOutline` each
  select only their own `SelectableChoices` (after `is_selected_by_fixed_filter`). The missing overrides made
  `OptViaAlgo::opt_via_location` (`pick_items(..., VIAS)`) pick a trace and stop its via recursion, so vias were optimised one
  step per call instead of to their optimum and the whole Issue034 route diverged from Java after the first changed-area
  optimisation. With the overrides Issue034 has 0 DRC violations (was 13 dangling vias). Guard:
  `OptViaAlgoTest.ViaIsSelectedOnlyByTheViasFilter`.
- Debugging recipe that found it: `-mp 1` TRACE logs of both ports, compare the `compare_trace_opt_changed_area_after ... delta=`
  sequence (first differing delta), then temporary traces in `TraceTightener.optChangedArea` / `ViaOptimizer.optViaLocation` on both sides.


## T502 Pin parity audit
All Java Pin methods now have C++ counterparts (GUI/serialisation excluded). Added `rotate_approx`,
`change_placement_side` (invalidate center + derived data), `get_swappable_pins` (sorted by item id, scans
`board->get_items()` like Java getPin), `swap`. Test: `Pin_swap_test.cpp`.

## T503 — DrillItemMover

All Java DrillItemMover methods already live in `MoveDrillItemAlgo` (check, insert, shove_vias, try_shove_via_points); audited, annotated, and covered by `MoveDrillItemAlgo_test.cpp`.

## T504 — ShapeEntrySide / ShapeAndEntrySide audit
`ShapeEntrySide` = `CalcFromSide`, `ShapeAndEntrySide` = `CalcShapeAndFromSide`; both fully ported and used by ShapeTraceEntries/ShoveTraceAlgo/ForcedPad/Via/MoveDrillItem. Fixed: the cut-line `borderLineIndex` lookup used `is_equal_or_opposite`, but Java `Line.equals` requires the same direction (positive projection), so the opposite parallel trace-side line could be matched.

## T505 — Board facade audit (Java `board/facade/*` → C++ `RoutingBoard`)
| Java | C++ |
|---|---|
| ConnectivityQueries.getConnectableItems | `RoutingBoard::get_connectable_items(int)` |
| .connectableItemCount / getComponentItems / getComponentPins / getPin / getConnectedSets | **added** `connectable_item_count`, `get_component_items`, `get_component_pins`, `get_pin`, `get_connected_sets` |
| ItemRepository.getOutline/getItem/getItems/getPins/getSmdPins/getVias/getTraces | `get_outline`, `get_item`, `get_items`, `get_pins`, `get_smd_pins`, `get_vias`, `get_traces` |
| .getConductionAreas / cumulativeTraceLength / deleteAllTracksAndVias | **added** `get_conduction_areas`, `cumulative_trace_length`, `delete_all_tracks_and_vias` (uses `remove_item`; Java only edits the item list) |
| .insertItem / removeItem / removeItems | `insert_item`/`add_item`, `remove_item`, `remove_items` |
| Operations.startMarkingChangedArea / joinChangedArea / optChangedArea / removeItemsAndPullTight | same-named snake_case methods |
| .markAllChangedArea | **added** `mark_all_changed_area` |
| SearchFacade.checkTraceSegment (2 overloads) | `check_trace_segment` |
| .checkMoveItem / checkChangeNet / pickNearestRoutingItem | **added** `check_move_item`, `check_change_net`, `pick_nearest_routing_item` (MoveComponent keeps its own simplified local copy) |
| UndoFacade.deepCopy | `deep_copy` (T420) |
| UndoFacade.undo / redo / applyUndoRedoSideEffects | NOT PORTED by design: C++ has no undoable item list on the board; Java uses them only via `BatchOptimizer` worker `undo(null)`, which C++ replaces with `BoardSnapshotManager` snapshots. |

## T611i: Java reference equality in PolylineTrace.change / pullTight (2026-11-01)
- Java `PolylineTrace.change` finds the first/last changed line with `newPolyline.lines[i] != lines.lines[i]`
  (reference equality). The keep counts it derives decide which `ShapeSearchTree` leaves are reused, and the leaf
  positions decide the visiting order of every later tree search (`completeShape` restrains its rooms in that
  order). The C++ compared by value, so e.g. after `correct_connection_to_pin(false, ...)` (the polyline is
  reversed = all new lines) it kept 5 of 6 leaves where Java rebuilds all; on Issue034 that gave room 813724 vs
  816309 for net 101 in pass 1. Both comparisons now use `Line::identity()`; `pull_tight` likewise (Java
  `newLines != lines`). Tests: `PolylineTraceChangeTest.ChangeToNewLinesOfTheSameGeometryRebuildsTheEntries`;
  `ChangeKeepsTheTreePositionsOfUnchangedSegments` now builds its polyline from the old Line objects like the Java
  callers do.
- `PullTightAlgo::reposition_line` built the line through the nearest corner from the raw `b - a` instead of Java
  `Line.getInstance(nearestPoint, translateLine.direction())` (normalized); Issue034 net 65 then had a corner 1
  unit off (295182 vs 295181). Test: `PullTightAlgoTest.ARepositionedLineIsDefinedByTheNormalizedDirection`.
- `MinAreaTree::remove_leaf` lacked Java's guard for a leaf that is no longer in the tree (it would have emptied
  the tree).
- Recipe that found both: temporary traces, keyed by an env var, in Java (patched copies of
  `ShapeSearchTree45Degree`, `MinAreaTree`, `PolylineTrace` compiled against the jar and put first on the class
  path) and C++: completeShape obstacles/rooms per step for one call, then every leaf insert/remove of one item
  (with a Java stack trace per remove), then every `PolylineTrace.change` of one net with old/new lines.

## T602: Item::to_string is Java's Item.toString (2026-11-02)
`Item::to_string()` returns the lower-case simple class name plus " of component #<n>" for component items (Java
`Item.toString`; `Pin` keeps its own override like Java). `Item::simple_class_name()` is Java `getClass().getSimpleName()`
(demangled dynamic type; the C++ item classes carry Java's names). The non-Java overrides of Trace, Via, ObstacleArea,
ComponentOutline and BoardOutline were removed (Java has none). Test: `ItemTest.ToStringMatchesJava`.

## T616: board trace widths, exact Simplex intersection (2026-11-09)
- Java keeps two minimum trace half widths: `BoardRules.minTraceHalfWidth` (from the net classes) and
  `BasicBoard.minTraceHalfWidth` (the smallest half width of the traces inserted on the board, 10000 on an empty
  board). `ForcedViaInserter` (check_layer / check / insert) uses the board's: `BasicBoard::get_min_trace_half_width()`.
  `RoutingBoard::deep_copy` keeps the board's min/max trace half width (`copy_trace_half_width_bounds`), Java
  serializes them. Tests: `ForcedViaAlgoCheckLayerTest.FromSideUsesTheBoardMinTraceHalfWidth`,
  `RoutingBoardFacadeTest.DeepCopyKeepsTheTraceHalfWidthBounds`.
- `ShapeSearchTree::shapes_intersect` (clearance and plain overlap searches) is `TileShape::intersects`, Java's exact
  test; it compared bounding octagons for a Simplex. Test: `ShapeSearchTreeClearanceTest.SimplexShapeIsIntersectedExactly`.
- `insert_forced_trace_polyline` writes Java's `compare_trace_insert_forced_sub` / `compare_trace_shove_shape` records
  (id counter per step) at TRACE level.

## T617: labelled shortcuts on the routing path (2026-11-09)
- `ShapeTraceEntries::store_items` pad check (via insertion): an own-net item blocks the pad unless it is a `Pin` with
  `drill_allowed()` (Java `!((item instanceof Pin pin) && pin.drillAllowed())`). Java's
  `!isPadCheck && item instanceof ViaObstacleArea || item instanceof ComponentObstacleArea` has no parentheses, so a
  component keepout is skipped in pad checks too. Tests: `ShapeTraceEntriesPadCheckTest.*`.
- `TileShape::contains(const TileShape&)` = Java `TileShape.contains(TileShape)` (every corner not outside); used by
  `ShapeSearchTree::shape_contains` (Java `ignoreShape.contains(intersection)`, statically that overload), which
  returned false for every Simplex. Test: `TileShapeContainsTest.ContainsATileShapeByItsExactCorners`.
- `intersect_tiles` (RoutingBoard.cpp): the unreachable bounding-box fallback is a Simplex intersection.

## T618b: the RoutingBoard owns its items (2026-12-15)
Java leaves board items to the garbage collector; `BasicBoard.removeItem` only unlinks them (and keeps them on the
undo stack). The C++ owner rule, by site:
- **Items on a board:** `RoutingBoard::items_` is `std::vector<std::unique_ptr<Item>>` (sorted by id, as before).
  `insert_item` / `add_item` take a `unique_ptr` and return the raw pointer; every other structure (search trees,
  ItemSets, ripup cost maps, rooms) keeps raw pointers. `~RoutingBoard` frees the items before the base class tears
  down the search trees; `deep_copy` boards own their copies the same way.
- **Removed items:** `remove_item` moves the owner into `removed_items_`, so the pointer stays valid for the caller.
  Callers keep using removed items (ripped item lists, `remove_if_cycle`, the optimizer's ripped item), and the
  obstacle rooms of a live `AutorouteEngine` point at them (gotcha 50). `release_removed_items()` frees them only where
  nothing can reach them: after the fanout stage and after each batch pass (`AutorouteBatchLoop::run`); it clears a
  removed shove-failing obstacle first. Elsewhere (optimizer boards) removed items live until the board dies.
- **Substitute trace pieces:** `ShapeTraceEntries::next_substitute_trace_piece` returns a `unique_ptr`; a piece that
  `ShoveTraceAlgo::check` / `ForcedPadAlgo::check_forced_pad` only inspects dies at the end of the loop iteration;
  `insert` hands it to the board. Item ids are drawn exactly as before (T611f/T616).
- **Padstack shapes:** `Padstack::add_shape` takes a `unique_ptr`; `shapes_` are views of `owned_shapes_`. Pins and
  vias do not own their padstack (the board library does); tests that build padstacks by hand need their own owner.
- Tests: `RoutingBoardOwnershipTest.*` (a counting trace subclass). LSan on Issue143/026/558: no leak left.
  BBD_Mars-64 max RSS 958 MB -> 58 MB, SES unchanged.

## T610a: routes identical to Java on the sweep boards (2026-12-16)
- Pull tight, shove, forced pad, via optimizer, trace split/combine/normalize compare exact corners (gotcha 41). The
  keep point of `PullTightAlgo` is an exact `Point`.
- `PullTightAlgoAnyAngle`: the end "bend" case copied one line too many; `skip_short_segment` and the non-IntPoint
  corner handling of `reduce_corners` are ported.
- `ObstacleArea::tile_shape_count` is the number of tree shapes (large areas are divided into sections). Before, a copper
  area had contacts only in its first section. Test: `AreaContactsTest` against Java 2.1 golden files in
  `tests/data/expected/area_contacts/`.
- `BasicBoard::check_trace_shape`: a foreign trace at a tie pin (a pin with several nets) is no obstacle where the
  overlap lies inside the pin shape. Tests: `ShapeSearchTreeTiePinTest.CheckTraceShape*` (Issue433-my-board).

## T610d: audit against Java (2026-12-17)
- `ShapeTraceEntries`: trace end corners and cutout pieces are tested exactly; the via/trace width difference is also
  calculated with clearance compensation. Test: `ShapeTraceEntriesPieceTest.TraceTailIsFoundWithTheExactEndCorner`.
- `PullTightAlgo45/AnyAngle::smoothen_{start,end}_corner_at_trace`: Java uses `corner.sideOf(line)`, the negation of
  `line.sideOf(corner)`. The C++ used the line form: the same geometry, but a helper line in the other direction, whose
  translation may round differently.
- `ShoveTraceAlgo`: a shape outside the board reports the `BoardOutline` as failing obstacle; spring over rejects it.
- `Item::nets_equal` ignores the net order like Java `netsEqual`.
## T610e: spring over with enlarge (2026-12-18)
- `ShoveTraceAlgo::spring_over` uses `enlarge`, not `offset`, for the obstacle shape (Java `enlarge`). For an `IntBox`,
  for example a rectangular pad or an obstacle area, `enlarge` is the offset of its bounding octagon, so the corners are cut.
  A `Simplex` is clipped to its enlarged bounding octagon. With `offset` the trace went around square corners
  (CNH_Functional_Tester_1, Issue555-CNH, Issue178). Test:
  `ShoveTraceAlgoSpringOverTest.BoxObstacleIsWrappedAlongItsEnlargedOctagon`. All 28 Java `.enlarge(` call sites were
  checked: no other headless port uses `offset`.

## T625a: ItemIdGenerator, BoardItemType (2026-12-20)

- `ItemIdGenerator` (was the 1.x `ItemIdentificationNumberGenerator`) follows Java 2.1: at `MAX_ID` (INT_MAX / 2)
  it counts a wrap (`wrap_around_count`) and starts again at 1 with Java's warning; 1.x only warned and went on.
  `BasicBoard` gets its item ids from an `ItemIdGenerator` (Java `communication.idGenerator`); the deep copy copies
  the generator (Java serializes Communication). No route changes: ids never come near MAX_ID.
- `Item::get_board_item_type()` = Java `getBoardItemType()` (instanceof order; `BoardItemType.h`).

## T625c: ItemInfoPrinter, PrintableShape (2026-12-20)

- `ItemInfoPrinter.h`: header-only port of `board/actions/ItemInfoPrinter.java` with the nested
  `Printable`. Header-only on purpose: the rules classes (Net, NetClass, ViaInfo, ...) implement
  `Printable` too (T625f) and sit below the board library. An extra `append(const char*)` keeps a
  string literal from binding to `append(double)` / the bool conversion.
- `PrintableShape` (Circle, Rectangle, Polygon). Java's `TextManager(getClass(), locale).getText(key)`
  returns the key in the 2.1 headless jar (no resource bundles in it); the C++ TextManager does the same.
  Java's Circle has no separator between the center and the radius text ("center =(1.5 , 2)radius = 0.1");
  kept.
- `FloatPoint::to_string()` is now Java `toString(Locale.ENGLISH)`: "(1,234.5679 , -0.5)". The old C++
  "(x,y)" with ostream's 6 significant digits matched no Java form. New `to_string(fraction_digits, padding)`.
  The helper is `datastructures::java_number_format(value, min, max)`: Java English `NumberFormat`
  (grouping, HALF_EVEN rounding of the exact binary value through printf, "-0", "NaN", "∞").
- TextManager.cpp moved out of `freerouting_management` into the new `freerouting_text` library (no link
  dependencies), which `freerouting_board` and `freerouting_management` link.
- Oracle: JDK 25 `NumberFormat.getInstance(Locale.ENGLISH)` and the 2.1 jar's `PrintableShape` / `FloatPoint`.

## T405/T406 BoardComparator (`--compare-boards=a,b`)

- The report's line order is part of parity: Java walks `HashMap<String, Component>` / `HashMap<String, Pin>`
  key sets. `JavaHashMap` in BoardComparator.cpp reproduces it: bucket `(h ^ h >>> 16) & (capacity - 1)` with
  Java's `String.hashCode` over UTF-16 units, insertion order inside a bucket (resize keeps it), capacity 16
  doubling past 0.75 load (and when a bucket reaches 9 entries below 64). Net classes, nets, padstacks and
  packages use `String.CASE_INSENSITIVE_ORDER` (first spelling kept).
- Polyline corners are compared through `corner_exact(i)->to_float()` (Java `corners()[i].toFloat()`), not the
  rounded `corner(i)`.
- `Net.getPins()` is the board's pins that contain the net number.
- ConductionArea has no `isFilled` in C++ (only `BasicBoard.unfillConductionAreas` clears it, not ported).

## T607 removed items and their search-tree shapes

- `SearchTreeManager::remove` now calls `Item::clear_search_tree_entries()` (Java `clearSearchTreeEntries`,
  `searchTreesInfo = null`). Removed items stay alive until `release_removed_items()` (T618b), so without it every
  removed trace piece kept its precalculated tree shapes: Issue070 peaked at 3.7 GB (one fanout pin removes ~68000
  pieces in pull-tight), now 192 MB. A removed item that is inserted again recalculates them.
- Profiling without perf/gdb (none installed; the LLVM lldb lacks libpanel): an LD_PRELOAD SIGPROF sampler
  (`backtrace()` into a file, /proc/self/maps copied by the constructor) symbolized with llvm-symbolizer worked.
  Never call system() from such a preload constructor: the child shell loads it again (fork chain).
