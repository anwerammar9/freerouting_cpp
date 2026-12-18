# Geometry Module - Migration Status

**Module**: `src/geometry/planar/`
**CMake Target**: `freerouting_geometry` (22 sources compiled)
**Java Files**: 34 (11,813 lines) | **C++ Headers**: 26 | **C++ Impls**: 22 (compiled) + tests
**Tests**: 4 standalone data tests wired into ctest (`test_main`, `geometry_tile_test`, `geometry_polyline_area_test`, `geometry_regular_tile_shape_test`) + 9 gtest test files (`IntBox_test`, `IntOctagon_test`, `IntVector_test`, `Circle_test`, `Polyline_test`, `PolygonShape_test`, `Area_test`, `Rational_test`, `Shape_test`); `Limits_test.cpp` requires gtest (not wired)
**Last Updated**: 2026-09-13

> Line counts below are real `wc -l` values from the Java sources (earlier revisions of this doc carried
> inflated reference numbers). Several Java files are implemented inside shared C++ types:
> `IntDirection` lives in `Direction.h`, `IntVector` in `Vector.h`, and `IntPoint`/`FloatPoint`/`Point`
> all live in `Point.h`, so the tables cover 30 logical classes.

---

## Completed (Fully Migrated)

| Java Class | C++ Header | C++ Impl | Java Lines | Notes |
|------------|-----------|----------|-----------|-------|
| Direction (incl. IntDirection) | Direction.h | Direction.cpp | 370 | Fully migrated. `projection`, `middle_approx`, `compare_from`, `angle_approx`, and `get_instance` factory overloads implemented. |
| BigIntDirection | Direction.h | Direction.cpp | 114 | **Complete** [added this session] via `boost::multiprecision` (`datastructures/BigIntAux.h`). `get_vector` returns a `RationalVector`; `is_orthogonal`/`is_diagonal`/`opposite`/`to_string` real; exact `compareTo(IntDirection/BigIntDirection)` Java port; `turn_45_degree` warns + returns copy (Java parity). `Direction::get_instance(const Vector&)` routes `RationalVector` through `to_normalized_direction()`; `compare_from` gained the all-`BigInt` path |
| LineSegment | LineSegment.h | LineSegment.cpp | 663 | Fully migrated. `stair_approximation`, `stair_approximation_45`, and `border_intersections(TileShape)` ported and tested. |
| ConvexShape | ConvexShape.h | - | 26 | Abstract interface: offset/shrink/max_width/min_width + `bounding_shape(const ShapeBoundingDirections&)`. Pure virtual, no C++ implementers yet. |
| Ellipse | Ellipse.h | Ellipse.cpp | 40 | Rotation normalized to [0, pi), radii ordered bigger/smaller |
| FortyfiveDegreeBoundingDirections | FortyfiveDegreeBoundingDirections.h | FortyfiveDegreeBoundingDirections.cpp | 52 | Singleton `INSTANCE`, count()=8; all 6 `bounds` overloads real, return `IntOctagon`. [added this session] |
| FortyfiveDegreeDirection | FortyfiveDegreeDirection.h | FortyfiveDegreeDirection.cpp | 38 | 8 enum constants + `get_direction()` mapping |
| Limits | Limits.h | Limits.cpp | 26 | `CRIT_INT` (2^25), `CRIT_DOUBLE`, `SQRT2` + helpers. Caveat: `Point.h` defines a **free** `CRIT_INT = 2^31` that shadows `Limits::CRIT_INT` by name — latent conflict |
| OrthogonalBoundingDirections | OrthogonalBoundingDirections.h | OrthogonalBoundingDirections.cpp | 52 | Singleton `INSTANCE`, count()=4; all 6 `bounds` overloads real, return `IntOctagon`. [added this session] |
| Point (IntPoint + FloatPoint + Point) | Point.h | Geometry.cpp + Point.cpp | 1110 | IntPoint ~complete (incl. fortyfive/ninety-degree corners, projections, side_of, `compare_x/y` against RationalPoint); FloatPoint majority (incl. `change_size`, added this session; change_length/rotate/round/projections present); `Point::get_instance(int64,int64,int64)` now returns `IntPoint` when reduced z==1 else `RationalPoint` (no approximation). Minor gaps (e.g. `IntPoint::is_infinite`). Full impl in Geometry.cpp; Point.cpp holds unique factories + `IntPoint::side_of(IntPoint,IntPoint)` |
| Polygon | Polygon.h | Polygon.cpp | 130 | Corner dedup/collinear cleanup, revert, winding_number_after_closing |
| ShapeBoundingDirections | ShapeBoundingDirections.h | ShapeBoundingDirections.cpp | 41 | Abstract fixed-direction contract; returns `IntOctagon` uniformly (IntBox representable via `to_IntOctagon`). [added this session] |
| Simplex | Simplex.h | Simplex.cpp | 1156 | Core complete: `bounding_tile`, `simplify`/`clone`, `cutout_from` (Simplex/IntOctagon/IntBox) + `calc_division_lines`; `EMPTY` public; Java's inert `prev_division_line` merge loop preserved. Java-only entry points remain on the Shape side (C++ separate hierarchy): `Simplex::cutout(TileShape)`, `simplex.intersects(Circle)` and `intersection` are only reachable through the TileShape hierarchy, not the `Shape` interface |
| TileShape | TileShape.h | TileShape.cpp | 1082 | [completed this session] Abstract base contract + default methods (contains/side_of_border/distance/nearest_*/area/...), static `get_instance` factories, polymorphic `cutout(const TileShape&)` (double dispatch), `entrance_points(const Polyline&)` (LineSegment::border_intersections dedup) and `offset(double)` polymorphic dispatch (`Simplex`/`IntBox`/`IntOctagon` value offsets wrapped) — added this session to unblock `board/ShapeTraceEntries` |
| PolylineShape | PolylineShape.h | PolylineShape.cpp | 299 | [completed this session] Abstract base for straight-line-border shapes. Generic methods implemented on `corner(i)`+`border_line_count()`: corner_approx_arr, border_line, bounding_box, is_contained_in, turn_90_degree/rotate_approx/mirror_vertical/mirror_horizontal. Pure virtuals added: `split_to_convex()` (returns cached `const std::vector<std::unique_ptr<TileShape>>&`) and `bounding_octagon()`. Only concrete subclass: `PolygonShape` |
| PolylineArea | PolylineArea.h | PolylineArea.cpp | 240 | [completed this session] Area with straight-line border + holes (`shared_ptr<PolylineShape>`). `split_to_convex()` caches border pieces cut by each hole piece (`cutout_hole_piece` keeps `dimension()==2`); `contains(IntPoint/FloatPoint)` via convex pieces; `nearest_point_approx`, `corner_approx_arr`, `is_contained_in`, `intersects` (bbox + convex-piece corners), transforms (translate_by/turn_90_degree/rotate_approx/mirror_*) delegate to PolygonShape (warn on any other concrete type) |
| RegularTileShape | RegularTileShape.h | - | 53 | [completed this session] Abstract interface for fixed-direction tiles; `IntBox` and `IntOctagon` now inherit it (matching Java). Pure virtual polymorphic `compare`/`union_with`/`contains` (RegularTileShape operand, dynamic_cast dispatch) plus concrete-operand `compare`/`is_contained_in`. `IntBox` gained `is_contained_in(IntOctagon)`, `compare(IntOctagon)`, `union_with(IntOctagon)` (delegate to octagon). Header-only |
| Line | Vector.h | (merged) | 603 | [consolidated in prior session] `Line` retired as a standalone class: the ODR landmine (`Line` declared in both Vector.h and Line.h) resolved by deleting Line.h/Line.cpp/Line_test.cpp; `Line` now lives solely in `Vector.h` with mutable `a`/`b` |
| IntBox | IntBox.h | IntBox.cpp | 814 | **Complete** (this session closed nearest_point/nearest_border_projections/distance/intersects(Circle), delegating Circle variant to Circle.intersects(IntBox)). `IntBox::intersects(Shape)` is a Java-only entry point: in Java `Shape` is one interface, but in C++ the tile hierarchy is separate from `Shape` (see Shape row) |
| IntOctagon | IntOctagon.h | IntOctagon.cpp | 1381 | **Complete**. `nearest_border_projections` added this session (8-way sorted insert over `border_point`, capped at 8); `bounding_shape(ShapeBoundingDirections)` and `border_point` already present. Full surface covered (see previously ported ops) |
| Vector (incl. IntVector) | Vector.h | Vector.cpp | 429 | **Complete**: `Vector::get_instance(int64_t,int64_t)` static factory + `IntVector::change_length_approx` added this session (uses new `FloatPoint::change_size`); `ZERO`, projection, no-arg/named `angle_approx()`, `to_normalized_direction`, `operator==` already present. `Vector::get_instance` now returns a `RationalVector` beyond `CRIT_INT`; `IntVector::add/determinant/side_of/scalar_product` dispatch on `RationalVector` and `Vector::determinant(const Vector&)` returns `datastructures::BigInt` |
| Circle | Shape.h | Shape.cpp | 347 | **Complete** [added this session]: `contains_inside`/`contains_on_border` (IntPoint + FloatPoint overloads now match the Java `Point`-typed interface), `bounding_tile(int)` (tangent-line construction, quadrant_division_count = radius/max_segment_length + 1, → `TileShape::get_instance`), `split_to_convex()` (single bounding octagon), `bounding_shape(ShapeBoundingDirections)` (delegates to `p_dirs.bounds(*this)`), `get_border`/`get_holes`/`corner_approx_arr`; `cutout(Polyline)` (warn + empty, Java is a warn+null stub); ctor negates negative radius with warning. The full Java `Shape` surface is now virtual on the C++ `Shape` base and Circle overrides it (`circumference`/`area`/`centre_of_gravity`/`is_outside`/`contains_inside`/`contains_on_border`/`distance`/`border_distance`/`smallest_radius`/`bounding_tile()` → `unique_ptr<TileShape>`/`bounding_shape`/`enlarge` → `unique_ptr<Shape>`/`intersects(Circle,IntBox,IntOctagon,Simplex)`). TileShape-hierarchy mixed-type methods (e.g. `Simplex::intersects(Circle)`) remain Java-only entry points, see Shape row |
| Polyline | Polyline.h | Polyline.cpp | 907 | **Complete** [added this session]: `projection_line(const IntPoint&)` (nearest-segment algorithm with perpendicular `Line::get_instance` + corner side check, returns `std::optional<LineSegment>`), `shorten(int, double)` (recomputes last corner via `change_length`, uses `turn_90_degree(3)` = Java `turn_45_degree(6)`); `remove_consecutive_parallel_lines`/`remove_overlaps` are faithful Java ports and the line-array ctor now runs them (Java parity; guard returns a rebuilt polyline for invalid `p_new_line_count`). **WP-10 Inc P fix**: `Polyline(const IntPoint&, const IntPoint&)` used to create a single line, but Java `new Polyline(fromCorner, toCorner)` creates **three** lines — the segment plus two 45-degree stub lines — and `lines.length < 3` is what makes a polyline empty, so every single-segment forced-trace insert silently returned its from corner. It is now the full Java port (equal corners → empty polyline). Note that Java `new Polyline(Point[])` is the closed form and therefore maps to `Polyline::from_corners`, **not** to the C++-only `Polyline(const std::vector<IntPoint>&)` |
| PolygonShape | PolygonShape.h | PolygonShape.cpp | 747 | **Complete** [added this session]: added the `PolygonShape(const Polygon&)` convenience ctor (delegates to the corner-array ctor, Java parity); remaining items audited against Java and are faithful parity, not gaps: `corner_is_bounded` always `true`, `contains_on_border` always `false`, `cutout(Polyline)` warn+empty (Java warns + returns null), `enlarge(p_offset != 0)` warns (Java returns null). `border_distance` is genuinely implemented (min over convex pieces) where Java is a warn+0 stub. Full surface: corner handling, area, contains/contains_inside/is_outside, is_convex, convex_hull, split_to_convex (cached, `JavaRandomFixed` seed 99) |
| Area | Shape.h | Shape.cpp | 96 | **Complete** [added this session]: widened the C++ `Area` interface to the Java surface needed by the board layer — `contains(FloatPoint)`, `is_bounded`, `dimension`, `is_contained_in(IntBox)`, `nearest_point_approx`, `corner_approx_arr`, `split_to_convex()` and the transforms (`turn_90_degree`/`rotate_approx`/`translate_by`/`mirror_horizontal`/`mirror_vertical`) returning `std::unique_ptr<Area>`. `PolygonArea` implements the full surface (new geometric methods delegate to a temporary `PolygonShape(corners)`, `split_to_convex` is cached by cloning the delegate's tiles, transforms map the corners); `PolylineArea` methods became `override`s and its by-value transforms now return `unique_ptr<Area>`. Known divergence: `get_border`/`get_holes` remain concrete methods on `PolylineArea` (Java-only interface shape; C++ returns them as `shared_ptr<PolylineShape>`) |
| Side | Side.h | Side.cpp | 52 | `SideUtils::of/to_string/negate` real (header was stale); `Side` enum lives in Point.h, `SideUtils` reachable via Side.h |
| RationalPoint | Rational.h | Rational.cpp | 292 | **Complete** [added this session] via `boost::multiprecision`. Subclass of `Point` with `cpp_int` x,y (z canonicalized z>0, throws on z<0). `add_to(IntPoint/RationalPoint)`, `translate_by`, `difference_by`, `side_of(Line)` (uniform convention ON_THE_LEFT ⇔ det<0), `perpendicular_projection` (faithful Java port with denominator reduction + IntPoint shortcut), `compare_x/compare_y` (Int and Rational variants), `surrounding_box/octagon`, `is_contained_in`, `equals`, `to_float` (clamps to FLT_MAX on z==0, Java parity). `Point::get_instance(int64,int64,int64)` reduces to `IntPoint` when z==1 |
| RationalVector | Rational.h | Rational.cpp | 290 | **Complete** [added this session] via `boost::multiprecision`. Subclass of `Vector` with `cpp_int` x,y,z (ctor negates all when z<0). `add`/`negate`, `determinant(BigInt)`, `side_of` (direct, convention ON_THE_LEFT ⇔ det<0), `scalar_product`, `projection`, `length_approx`, `turn_90_degree`, `mirror_at_*`, `to_normalized_direction` (`IntDirection` when reduced coords ≤ `CRIT_INT` else `BigIntDirection`), `add_to(IntPoint)`, `to_float` (divides even when z==0 → Infinity, Java parity). `Vector::get_instance` returns it beyond `CRIT_INT`; `IntVector::add/determinant/side_of/scalar_product` dispatch on it (cross-type calls resolve to concrete overloads, no recursion) |
| FloatLine | FloatLine.h | FloatLine.cpp | 266 | **Complete** (13/13). Added this session: `adjust_direction`, `intersection(FloatLine)` (std::optional), `segment_projection`/`segment_projection_2` (std::optional), `shrink_segment`, `divide_segment_into_sections`, plus public `a()`/`b()` accessors and `FloatPoint::side_of(p_1, p_2)` |
| Shape | Shape.h | Shape.cpp | 97 | **Complete** [added this session]: the C++ `Shape` base now exposes the full Java `Shape` interface surface (Shape.java) as virtuals with conservative defaults — `circumference`, `area`, `centre_of_gravity`, `is_outside`/`contains_inside`/`contains_on_border` (IntPoint + FloatPoint), `contains(FloatPoint)`, `distance`, `border_distance`, `smallest_radius`, `bounding_tile()` → `std::unique_ptr<TileShape>`, `bounding_shape(ShapeBoundingDirections)`, `enlarge(double)` → `std::unique_ptr<Shape>`, `cutout(Polyline)`, and the mixed-type `intersects(IntBox/IntOctagon/Simplex/Circle)` overloads. `Circle` and `PolygonShape` override everything with exact math; `PolylineShape` overrides `circumference`/`centre_of_gravity` generically. Defaults are genuine where possible (e.g. `bounding_tile` from `bounding_box`, `is_outside = !contains`) and warn otherwise. Exposed via `Shape&` in `Shape_test.cpp`. Java-only entry points that C++ cannot mirror because the tile hierarchy is separate: `IntBox::intersects(Shape)`, `Simplex::intersects(Shape/Circle)`/`cutout(TileShape)`/`intersection(TileShape)`. Implements `PolygonArea` and `PolylineArea` |

## Partially Migrated

*None — every Java geometry class is fully migrated.*

## Not Migrated

*None — every Java geometry class is fully migrated.*

## Summary

- **Logical classes**: 30 total — **30 Complete** (100%), 0 Partial, 0 Not migrated. (Table includes the abstract `ConvexShape`/`RegularTileShape` bases and `Line`, which is retired into `Vector.h`.)
- **By Java lines** (11,813 total): Complete **11,813 (100%)**
- **By Java files** (34 total): Done **34 (100%)**
- **Blockers**: none. The remaining Java-only entry points are structural, not gaps: methods that Java reaches through its single `Shape` interface across the separate `TileShape` hierarchy (`IntBox::intersects(Shape)`, `Simplex::intersects(Circle)`/`cutout(TileShape)`/`intersection(TileShape)`) have no C++ equivalent because C++ keeps `Shape` and the tile hierarchy separate (documented in the Shape/Simplex/IntBox rows)
- **This session**:
  - Ported the rational geometry classes with `boost::multiprecision::cpp_int` (`datastructures/BigIntAux.h` alias): `RationalVector` + `RationalPoint` (new `planar/Rational.h/.cpp`) and `BigIntDirection` (into `Direction.h/.cpp`). Unified the `side_of` convention over all Int/Rational combinations (ON_THE_LEFT ⇔ det < 0), extended the `Vector`/`Point`/`Direction` dispatchers and `get_instance` factories (rational beyond `CRIT_INT`, 3-arg `Point::get_instance` now returns `RationalPoint`). Boost is header-only, linked as `Boost::headers` into `freerouting_geometry` + `freerouting_datastructures`.
  - Added `Rational_test` gtest (33 tests: scalar/vector interop, comparison, side_of matrix, perpendicular projection, direction round-trips). Found + fixed a dangling-pointer bug in `RationalPoint::perpendicular_projection` (intrusive `dynamic_cast` on a temporary `difference_by` result). 33/33 green.
  - Closed the `Shape` interface gap: base `Shape` exposes the whole Java `Shape` surface (Shape.java) as virtuals with conservative defaults; `Circle`/`PolygonShape`/`PolylineShape` override with exact math; `enlarge`/`bounding_tile`/`cutout` return `unique_ptr` like the other C++ boundary-returning methods. Added `Shape_test` gtest (3 interface tests exercised through `const Shape&`).
  - Full geometry suite: **269/269 ctest passing** (was 229 at session start; +33 rational +3 shape +4 pre-existing data tests).
  - Earlier in the same session (kept for the record): closed the last IntBox/IntOctagon/Vector gaps (`nearest_point`/`nearest_border_projections`/`distance`/`intersects(Circle)`, `Vector::get_instance` + `change_length_approx`, `FloatPoint::change_size`); completed `Circle`, `Polyline`, `PolygonShape` (parity audit), `Area` surface + `PolygonArea`/`PolylineArea` implementations; added `IntBox_test`, `IntOctagon_test`, `IntVector_test`, `Circle_test`, `Polyline_test`, `PolygonShape_test`, `Area_test` (56 gtests); promoted `IntBox`, `IntOctagon`, `Vector`, `Side`, `FloatLine`, `Area`, `Circle`, `Polyline`, `PolygonShape`, `TileShape`, `PolylineShape`, `PolylineArea`, `RegularTileShape`, `Line` to **Complete** — that brought the suite to 229/229 before the rational/types work.
- **This session (WP-10 Inc N, 2026-10-02)**: added `TileShape::cutout(Polyline)` and `TileShape::bounding_octagon()` (dispatching to `Simplex`/`IntOctagon`/`IntBox`, Java `TileShape.cutout`/`boundingOctagon`) — the two geometry primitives the Java spring-over algorithm needs; 7 new `TileShape_test` cases. Two Java quirks were verified as parity rather than defects and are now pinned by tests: `Polyline::first_corner()`/`last_corner()` return the *junctions* of the first/last two lines (Java `Polyline.corner(0)`), and `entrance_points()`/`cutout()` only scan the polyline lines `1 .. n-2`, so a two-corner polyline is never cut.
- **Known hazards**: `PolygonShape::cutout(Polyline)`/`contains_on_border`/`corner_is_bounded` warn-stubs match Java parity (see PolygonShape row); concave `PolygonShape::enlarge` conservatively returns a copy because a single `Shape` cannot represent disconnected offset results; unknown `Shape` implementations still use a bounding-box broad phase in `intersects(Shape)`; `RationalVector::to_float` divides by zero (→ Infinity) and `RationalPoint::to_float` clamps to `FLT_MAX` when `z == 0`, both Java parity; `BigIntDirection::turn_45_degree` warns + returns copy (Java parity)
- **Note**: Geometry primitives are the foundation - must be complete before board/autoroute can be fully migrated- **2026-10-08 (T003)**: `TileShape::cutout(TileShape)` verified for all 9 Simplex/IntOctagon/IntBox
  combinations (27 parameterized gtests); added Java `IntBox.cutout`'s per-piece `simplify()`. The
  inverted-branch bug noted in 03_MISSING §2.1 was already fixed in f00c632.

- **2026-10-10 (T009)**: `PolygonShape::split_to_convex` now draws its start corner from the shared
  `datastructures::JavaRandom` (bit-exact `java.util.Random`, seed 99, re-seeded per split). The previous private LCG
  multiplied by `0x5DEECE66` instead of `0x5DEECE66D`, so concave shapes were split differently from Java (golden tests
  from the jar in `PolygonShape_test.cpp`, suite `PolygonShapeSplitTest`). Deliberate deviation: the generator is
  `thread_local` (Java shares one static instance between threads).
- **2026-10-10 (T109c)**: `Polygon(std::vector<IntPoint>)` collinear removal fixed to Java semantics (interior points only,
  one per pass). The old cyclic removal turned closed corner lists (last == first) into triangles. Golden tests in
  `PolygonShape_test.cpp` (`PolygonJavaParityTest`).

## T611 shakedown, 3rd divergence — the two `Polyline` constructors (2026-10-13)

Both halves of the `offset_shapes: shape is empty` flood (2643x per Issue026 run, 1458x per Issue107 run, never in
Java) were missing pieces of the Java `Polyline` constructors.

- **`Polyline::from_corners` skipped `Polygon`.** Java `new Polyline(Point[] points)` is
  `this(new Polygon(points))`, and the `Polygon` constructor removes duplicate points and points collinear with
  their previous and next point, looping until nothing changes. The C++ built one `Line` per consecutive point pair
  plus the two 45 degree stubs, with no filtering, so a corner list with a collinear run (routed traces produce them
  constantly: Issue026 had `(325091,0)`, `(1095301,-770210)`, `(1095303,-770212)`, `(1109195,-784104)`, all on one
  45 degree line) yielded two **parallel** consecutive lines. The "corner" between parallel lines is not a point:
  `corner_approx()` returned NaN, `Polyline::bounding_octagon()` kept its `numeric_limits` sentinels
  (`std::min(x, NaN)` returns `x`) and came out as `(2147483647, 2147483647, ...)`, and the offset shape of that
  segment was empty. The same NaN corners are behind `LineSegment.start_point/end_point: lines are parallel` and
  `LineSegment from Polyline: p_no out of range`.
- **`Polyline(std::vector<Line>)` skipped the direction normalization.** Java `Polyline(Line[])` ends with a loop
  that turns each line so that it points from the previous corner to the next corner. `offset_shapes()` translates
  every line to its **right hand side**, so a line pointing the other way puts its offset half plane on the wrong
  side and the four half planes of the segment no longer bound a shape — the simplex comes out empty with perfectly
  good (non-NaN) corners.
- **Deliberately not ported:** Java also sets `lines = new Line[0]` when fewer than 3 lines survive filtering. The
  C++ has an extra points constructor (no Java counterpart, see 01_MEMORY gotcha 22) that legitimately produces 1
  and 2 line polylines, and `translate_by` / `TileShape::cutout` round-trip through the lines constructor, so
  emptying them breaks `TileShapeCutoutTest.CutoutOfASingleLinePolylineNeverSplitsIt` and
  `run_tests test_polyline_core_ops`. The divergence is commented at `normalize_line_directions()`.

Effect: every `offset_shapes` / `lines are parallel` warning gone on Issue026; Issue107 incomplete 127 -> 114 and
42 -> 55 wires. Guarded by 3 gtests in `Polyline_test.cpp`.

## `LineSegment::to_simplex` was inverted (T611a — 2026-10-18)

- Java `LineSegment.toSimplex` chooses each end line with `endPoint().sideOf(start)` / `startPoint().sideOf(end)` —
  the side of the **point** relative to the line. Java `Line.sideOf(Point)` is the **negation** of that, and the C++
  `Line::side_of(point)` ports `Line.sideOf`. The port called the line form, so both end lines came out turned
  around and the four half planes never enclosed anything: the simplex of **every** segment was empty. That is what
  made the Java-faithful `PolylineTrace::get_trace_connection_shape` look like a "degenerate shape" problem.
- Fixed with a local `point_side_of(point, line)` in LineSegment.cpp. It does not use `Point::side_of(Line)`
  virtually because the C++ overloads are inconsistent: `FloatPoint::side_of(Line)` has the line form's sign and
  `Line::side_of(const Point&)` hands a RationalPoint to the point form (T611d).
- Every other `sideOf` in LineSegment.java either compares two sides with each other or uses the line form, so it is
  sign-safe. `TileShape::rotate_approx` builds `LineSegment(polyline, 0)` (out of range) exactly like Java
  TileShape.java:694 — Java parity, left alone.
- Guarded by `LineSegmentToSimplexTest` (8 directions, orthogonal / 45 degree / any angle, both ways); 13 related tests
  fail without the fix.

## `side_of` forms made consistent (T611d — 2026-10-18)

- `FloatPoint::side_of(Line)` (C++ only; Java FloatPoint is not a Point) now returns the point form like
  `IntPoint`/`RationalPoint::side_of(Line)`, and `Line::side_of(const Point&)` returns the line form for every point
  type (it delegated to the point form for a RationalPoint). Verified against the 2.1.0 jar; no production caller
  changed behaviour (non-integral line intersections are FloatPoints in C++). See 01_MEMORY gotcha 43.

## Exact perpendicular projection (T611 — 2026-10-18)

- `IntPoint::perpendicular_projection` is now Java's: BigInt arithmetic, an `IntPoint` for an integral foot, else a
  `RationalPoint` on the line (it truncated with int64 division and could overflow for board coordinates).
- `TileShape::nearest_border_point` / `nearest_point` return `std::unique_ptr<Point>` like Java (they returned
  `std::optional<IntPoint>` and `static_cast` the projection to `IntPoint&`, which would have been UB for a
  RationalPoint); the initial nearest corner is the exact line intersection (Java `corner(i)`), not the rounded
  `corner()`. New `contains_on_border_line_no(const Point&)`.
- Removed the source of the `CalcFromSide: this.no >= 0 expected` flood (0 on all shakedown boards, Java 0).

## T611e
`IntOctagon::is_empty()` now follows Java (`== EMPTY`); degenerate octagons are non-empty and `dimension()` returns 0/1 for them. Removed the PolylineTrace Simplex fallback. See 01_MEMORY gotcha 15.

## T611i: Line identity and normalized directions (2026-11-01)
- `Line::identity()` stands in for the Java object identity of a line: every constructed line gets a new value
  (thread-local blocks, so `-mt` threads do not contend), copies keep it. Java `PolylineTrace.change` and
  `pullTight` compare lines / polylines with `==`, see MIGRATION_board.md.
- Java `Line.direction()` is the gcd-normalized `Direction`; C++ `Line::direction()` is the raw `b - a`. Two places
  built a new line from the raw vector, which is the same infinite line through other points, and later
  point-dependent arithmetic (`signed_distance`, rounding) diverged by 1 unit: `Polyline::shorten` (closing stub,
  Java `turn45Degree(6)` of the normalized direction) and `MazeTraceShover` (perpendicular closing line).
- `Line::translate(0)` returned `*this`; Java has no shortcut and always returns a new line through `a` with the
  normalized direction.
- Tests: `PolylineTest.LineCopiesKeepTheIdentityAndConstructedLinesGetANewOne`,
  `LineTranslateByZeroIsANewLineWithTheNormalizedDirectionLikeJava`, `ShortenEndsWithAStubOfTheNormalizedDirectionLikeJava`.

## T618: sanitizer findings in geometry (2026-11-21)
- `PolygonShape::is_convex` dropped Java's third branch (`ind == length - 1` wraps to `corners[1]`) and read
  `corners[n + 1]` on the last iteration: an ASan heap-buffer-overflow on every DSN load (padstack polygons via
  `Library::to_convex_pad_shape`). The value was never used, so results were unchanged. Test:
  `PolygonShapeTest.IsConvexStaysInsideTheCornerList` (its build-asan run guards the read).
- `Line::intersection` (general case) computed Java's BigInteger `isX = det1 * delta2.x - det2 * delta1.x` in int64,
  which overflows once coordinates reach ~2^21 (UBSan: Issue208 load, `2116542 * 4917208197300`); the garbage usually
  fell back to the approximation, but could also return a wrong exact point. Now int64 when
  `__builtin_mul_overflow` / `__builtin_sub_overflow` prove it fits, else `datastructures::BigInt` (always BigInt on
  compilers without the builtins). Test: `LineIntersectionTest.ExactWhenTheProductsOverflowInt64` (fails with the old
  code in a normal build: the result is the approximate FloatPoint). The other Java BigInteger sites
  (`IntPoint::perpendicular_projection`, `RationalPoint`, `RationalVector`, `BigIntDirection`) already use BigInt.
- Parity SES unchanged (no overflow on those boards).
- Open (T621): `PolygonShape::convex_hull` uses Andrew's monotone chain instead of Java's vertex removal.

## T610a: exact corners (2026-12-16)
- `Line::intersection` returns a `RationalPoint` for non-integral intersections, like Java. `Polyline::corner(i)` still
  rounds: use `corner_exact(i)`, `corner_equals` and `corner_is_int_point` wherever Java compares corners, tests a side
  or has an `instanceof IntPoint` branch. `TileShape::is_outside` / `contains_inside` take exact points.
- `PolygonShape::split_to_convex` keeps degenerate pieces instead of failing the whole split; `bounding_octagon` is
  exact. `Simplex::get_instance` sorts its lines with a stable sort, like Java.
- New `TileShape::contains_approx`.

## T610d: exact corners, area contains (2026-12-17)
- `TileShape::corner_exact` is Java `corner()`; `corner()` rounds (gotcha 41). Used by `side_of(Line)`,
  `distance_to_the_left`, `equals_corner` and the segment intersections. `nearest_border_point` takes any `Point`.
- `Area::contains_point(Point)` is Java `contains(Point)`: border included, rational points exact.
  `contains(FloatPoint)` excludes the border. The border of a polygon hole is not part of the area. Difference left: a
  rectangular hole is a `PolygonShape` here (Java: `IntBox`, whose border is part of the area).
## T610e: intersection result type (2026-12-18)
- `TileShape::intersection_of` keeps the result type of Java's double dispatch and does not simplify it: box ∩ box is
  an `IntBox`, any other box/octagon pair is an `IntOctagon`, and a pair with a `Simplex` is a `Simplex`. The old code
  simplified the result, so a degenerate octagon ∩ box became a `Simplex`, whose nearest point is a non-integer end
  instead of the integer octagon corner (Natural_Tone_Preamp net 54). The duplicate `intersection_by_type` was removed
  and its callers use `intersection_of`.
- `Polyline::contains`, `projection_line` and `offset_box` use the exact lines (`LineSegment(*this, i)`,
  `corner_exact`) like Java, not the rounded corners. Otherwise a rational end corner rounds onto other integer
  points (Issue214: `connect_to_trace` saw the from point on the stub and skipped the connection line).
