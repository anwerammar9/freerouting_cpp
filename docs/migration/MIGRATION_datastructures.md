# DataStructures Module - Migration Status

**Module**: `src/datastructures/`
**CMake Target**: `freerouting_datastructures`
**Java Files**: 14 | **C++ Headers**: 14 | **C++ Impls**: 11 | **Tests**: 9

---

## Completed (Fully Migrated)

| Java Class | C++ Header | C++ Impl | Test | Java Lines | Notes |
|------------|-----------|----------|------|-----------|-------|
| Signum | Signum.h | Signum.cpp | - | 69 | Sign function utility |
| UndoableObjects | UndoableObjects.h | UndoableObjects.cpp | UndoableObjects_test | 338 | Undo system; full port with restore lists in this session |
| Stoppable | Stoppable.h | Stoppable.cpp | Stoppable_test | 17 | Stop request flag |
| TimeLimit | TimeLimit.h | TimeLimit.cpp | TimeLimit_test | 40 | Time based stop limit |
| ShapeTree | ShapeTree.h | ShapeTree.cpp | datastructures_shape_tree_test | 254 | Abstract shape search tree; ported in this session |
| MinAreaTree | MinAreaTree.h | MinAreaTree.cpp | datastructures_shape_tree_test | 180 | Min area binary search tree; ported in this session |
| BigIntAux | BigIntAux.h | Header-only | BigIntAux_test | 113 | Determinant, rational coordinate addition, and unsigned binary GCD |
| IdentifierType | IdentifierType.h | IdentifierType.cpp | IdentifierType_test | 91 | Identifier quoting and reserved-character handling |
| IndentFileWriter | IndentFileWriter.h | IndentFileWriter.cpp | IndentFileWriter_test | 70 | Indented parenthesized-scope output |
| FileFilter | FileFilter.h | FileFilter.cpp | FileFilter_test | N/A | Case-insensitive filename extension filter |
| Observers | Observers.h | Header-only | Observers_test | N/A | Generic observer notification interface |
| PlanarDelaunayTriangulation | PlanarDelaunayTriangulation.h | PlanarDelaunayTriangulation.cpp | PlanarDelaunayTriangulation_test | 975 | Deterministic Bowyer-Watson triangulation |

| ArrayStack | ArrayStack.h | Header-only | ArrayStack_test | 57 | Header-only template with tested dynamic growth |
| IdentificationNumberGenerator | IdentificationNumberGenerator.h | IdentificationNumberGenerator.cpp | IdentificationNumberGenerator_test | 17 | Interface with compiled atomic-counter implementation |

## Not Migrated

| Java Class | Java Lines | Priority | Dependencies / Notes |
|------------|-----------|----------|---------------------|

## Summary

- **Done**: 14 classes (100% of Java files)
- **Partial**: 0 classes (0%)
- **Remaining**: 0 classes (0%)
- **Blockers**: ShapeTree/MinAreaTree were the datastructures prerequisite for board spatial indexing; board::ShapeSearchTree (extends MinAreaTree) and SearchTreeObject (implements ShapeTree.Storable) are the next consumers.

## This Session Notes

- Ported `ShapeTree` (abstract) and `MinAreaTree` implementing the contract for board's `ShapeSearchTree`.
- Java's `ArrayStack<TreeNode> node_stack` (capacity 10000) is replaced by a plain `std::vector<TreeNode*>` in `MinAreaTree` because the existing `ArrayStack` port had an unchecked first-push (see Partially Migrated). The overlap walk itself is identical.
- Ownership model: the tree transfers ownership of its `Leaf` objects to the `Storable` via `set_search_tree_entries(std::vector<std::unique_ptr<Leaf>>, ...)` (mirroring Java, where the storable stores the `Leaf[]` array), while `ShapeTree` owns its `InnerNode`s in a registry (`all_nodes_`) and frees them on `remove_leaf`. Removed leaves are unlinked from the tree but stay alive under the storable (Java parity).
- Geometry gap filled to make the tree work: added polymorphic `intersects(const RegularTileShape&)` to `RegularTileShape`/`IntBox`/`IntOctagon`, and `TileShape::bounding_shape(const ShapeBoundingDirections&)` implemented on `IntBox`/`IntOctagon`/`Simplex` via `ShapeBoundingDirections::bounds`. (`ConvexShape::bounding_shape` already existed but the C++ tile hierarchy does not inherit `ConvexShape`.)
- C++ module cycle note: the Java packages datastructures and geometry reference each other (geometry uses `datastructures/Signum`; datastructures' trees use geometry tiles). Because includes are global and static-library symbols are resolved at the final executable link (where both libraries are linked explicitly), no declared CMake dependency edge exists between the two targets.
- **2026-10-10 (T010a/b)**: `PlanarDelaunayTriangulation` re-ported from Java (was a 191-line different algorithm
  without the seeded shuffle). Now: input corners shuffled with `JavaRandom(99)`, bounding triangle at `CRIT_INT`,
  search DAG with `first_parent` traversal, edge flips with Java's `insideCircle` (`< r² - 1`), border splits,
  degenerate edges for equal corners of different objects (listed first), result edges ordered by edge id like Java's
  `TreeSet<Edge>`. Java quirk kept: `splitAtInnerPoint` creates 3 unused edges that consume ids (ids order the result).
  Golden tests from the jar; NetIncompletes airlines therefore follow Java's edge order.

- **2026-10-11 (T122)**: `JavaFormat` (`java_double_to_string`, `java_float_to_string`) reimplements Java
  `Double.toString`/`Float.toString` — shortest round-tripping decimal via `std::to_chars`, plain notation for
  magnitudes in `[1e-3, 1e7)` and `E`-scientific outside, always a fraction part for integral values, plus
  NaN/Inf/`-0.0` handling. This is required for DSN/SES output to be token-equal to the Java writers (which use
  `String.valueOf(double)`); `std::to_chars` alone differs. Tests in `JavaFormat_test.cpp` verify golden strings from
  Java (JDK 25).

T610b: `ShapeTree::TreeNode::is_leaf` (set by the `Leaf` constructor) replaces `dynamic_cast<Leaf*>` in
`MinAreaTree::overlaps`, which also tests octagon nodes against an octagon query directly (`typeid`, same result as
`RegularTileShape::intersects`). New `MinAreaTree_test.cpp`: overlaps vs a brute-force scan, octagon and box queries,
result in Leaf.compareTo order.

## T625a: IdGenerator (2026-12-20)

- `IdGenerator` (interface `new_id` / `max_generated_id`) replaces the 1.x `IdentificationNumberGenerator`; the
  unused C++-only atomic implementation was dropped.
