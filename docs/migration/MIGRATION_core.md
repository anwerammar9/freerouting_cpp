# Core Module - Migration Status

**Module**: `src/core/`
**CMake Target**: `freerouting_core`
**Java Files**: 36 | **C++ Headers**: 7 | **C++ Impls**: 6 | **Tests**: 3

---

## Completed (Fully Migrated)

| Java Class | C++ Header | C++ Impl | Test | Java Lines | Notes |
|------------|-----------|----------|------|-----------|-------|
| FileFormat | FileFormat.h | FileFormat.cpp | FileFormat_test.cpp | 4 | Simple enum with 7 values |
| RoutingJob | RoutingJob.h | RoutingJob.cpp | RoutingJob_test.cpp | 512 | Core routing job |
| RoutingStage | RoutingStage.h | RoutingStage.cpp | RoutingStage_test.cpp | 8 | Simple enum with 3 values |
| StopRequestState | StopRequestState.h | StopRequestState.cpp | StopRequestState_test.cpp | 20 | Simple enum with 3 values |
| Package | Package.h | Package.cpp | - | 390 | Core package class |
| Session | Session.h | Session.cpp | - | 1249 | Session management |
| BoardFileDetails | BoardFileDetails.h | BoardFileDetails.cpp | BoardFileDetails_test.cpp | 224 | File metadata + CRC32 + format detection + JSON; lives in `freerouting_scoring` lib (layering) |

## Partially Migrated

| Java Class | C++ Header | C++ Impl | Java Lines | What's Missing |
|------------|-----------|----------|-----------|----------------|
| LogicalPart | LogicalPart.h | - | 110 | Implementation file needed |

## Not Migrated

| Java Class | Java Lines | Priority | Dependencies / Notes |
|------------|-----------|----------|---------------------|
| BoardLibrary | 4980 | HIGH | Board library management (very large) |
| Packages | 77 | MED | Collection wrapper for Package |
| Padstack | 4761 | HIGH | Padstack definitions |
| Padstacks | 95 | MED | Collection wrapper for Padstack |
| RouterCounters | 1326 | MED | Performance counters |
| RouterJobResourceUsage | 744 | MED | Resource usage tracking |
| StoppableThread | 1330 | MED | Thread abstraction (use std::thread) |

### Events Submodule (Not Migrated)

| Java Class | Java Lines | Priority | Dependencies / Notes |
|------------|-----------|----------|---------------------|
| BoardSnapshotEvent | N/A | LOW | Event system (GUI-dependent) |
| BoardUpdatedEvent | N/A | LOW | Event system (GUI-dependent) |
| TaskStateChangedEvent | N/A | LOW | Event system (GUI-dependent) |
| BoardSnapshotEventListener | N/A | LOW | Event listener interface |
| BoardUpdatedEventListener | N/A | LOW | Event listener interface |
| TaskStateChangedEventListener | N/A | LOW | Event listener interface |

### Scoring Submodule (Fully Migrated: BoardStatistics.java)

| Java Class | Java Lines | Priority | Dependencies / Notes |
|------------|-----------|----------|---------------------|
| BoardStatistics | 425 | MED | **MIGRATED (2026-09-18; T421 2026-10-11)** → `src/core/scoring/BoardStatistics.{h,cpp}`, lib `freerouting_scoring`. All 12 nested substructs + `BoardStatisticsDifficulty` + `BoardStatisticsFanout` in header. `init_from_board()` (host fallback `"Freerouting,"+VERSION`, MM-default units, areaCm2, difficulty C/D, totalLengthMm, fanout), Java-exact `calculateScore`/`getMaximumScore`/`getNormalizedScore`, DSN/SES file ctor (hostCad/hostVersion + token counting). T421 adds: `get_router_score(RouterSettings)` (V2_CONTINUOUS via `get_v2_router_score`), `get_optimizer_score(RouterSettings)` (V2_LOWER_BOUND via `get_v2_optimizer_score`), `ensure_difficulty()`, `totalViolationUm` in `BoardStatisticsClearanceViolations`, `bounds_` member, `BoardStatisticsBoundsCalculator` (MST per net + union-find via count). 16 gtest cases. |
| BoardStatisticsBounds | 17 | LOW | **MIGRATED (T421 2026-10-11)** → `src/core/scoring/BoardStatisticsBounds.h` (simple struct with 3 optionals). |
| BoardStatisticsBoundsCalculator | 268 | MED | **MIGRATED (T421 2026-10-11)** → `src/core/scoring/BoardStatisticsBoundsCalculator.{h,cpp}`. Prim's MST per net, LayerGroups union-find for min via count, board-unit-to-mm conversion via Communication. No caching (Java WeakHashMap skipped). |
| BoardStatisticsWithNetInfo | N/A | MED | Per-net statistics |
| DetailedBoardStatistics | N/A | MED | Detailed stats |
| EstimatedRouteResult | N/A | LOW | Estimated results |
| OptimizedRouteResult | N/A | LOW | Optimized results |
| RoutedNetStatistics | N/A | MED | Per-net routing stats |
| RoutedPathSubSection | N/A | LOW | Path subsection |
| RoutedPathSubSections | N/A | LOW | Path subsections container |
| RoutedPathWithLine | N/A | LOW | Path with line segment |
| RoutedPathWithTeardrop | N/A | LOW | Path with teardrop |
| RoutedPathWithVia | N/A | LOW | Path with via |
| UnroutedNetStatistics | N/A | MED | Unrouted net stats |

## Summary

- **Done**: 8 classes (22% of Java files)
- **Partial**: 1 class (3%)
- **Remaining**: 27 classes (75%), including critical Padstack and BoardLibrary
- **Blockers**: Padstack/BoardLibrary are very large and critical for board construction; scoring/events done (BoardFileDetails ported 2026-09-18 into `freerouting_scoring` lib because it needs scoring+board — `freerouting_core` stays a leaf lib)

## T625a: ProgressThrottler (2026-12-20)

- `core::ProgressThrottler` (Java class; C++ adds a clock argument for tests). `BatchFanout` uses it like Java,
  including the short-circuit `passCompleted || shouldUpdate()`: the throttler is not asked (its time not reset)
  after a completed pass, which the inlined C++ version did.

## T703 scoring stragglers (BenchmarkScoreCalculator, BoardScoreBreakdown, ScoringWeightComparison)

- `BoardStatistics::from_json` maps the Gson `@SerializedName` keys (Java null → the 0 default; `bounds` stays
  `std::optional`). The board bounding box/size (Rectangle2D) are not read; the router score does not use them.
- GsonProvider writes Float/Double through `TwoDecimal*Adapter`: `"%.2f"` text (non-finite → null). The benchmark
  scores JSON therefore has `0.00`, not Gson's default `0.0`; `settings::Json(float)` must not be used for it.
- Java's streaming reader throws on a non-object run (`Expected a com.google.gson.JsonObject but was
  com.google.gson.JsonNull; at path $.runs[8]`) and the whole run fails with exit 1; the C++ throws the same text.
- `java_format_fixed(v, n)` is Java `%.nf` (HALF_UP on the shortest repr, a float is widened first); `java_pad`
  is `%-Ns`/`%Ns` counting code points (the report uses `×` and box characters).
- Oracle: `tools/java_ref/scoring_oracle.sh` → `tests/data/expected/scoring/`.

## T704 RoutingResultManifest (`--router.result_json=<path>`)

- Gson leaves null fields out (GsonProvider does not serializeNulls), so every Java `Float`/`Integer`/`String`
  field is a `std::optional` and is written only when set; an empty `PhaseDetail` is `{}`.
- `BoardStatistics.board.bounding_box` is `Rectangle2D.Float(ur.x, ur.y, ll.x, ll.y)`: Java's "width"/"height"
  hold the lower-left corner. The C++ keeps it in `boundingBoxLl` (scaled with the unit like Java).
- `RoutingJob::result_phase_metrics` is a forward-declared `shared_ptr` (core stays free of the scoring types);
  null means Java's `new PhaseMetrics()`.
- `generated_at` is Java `Instant.toString()` (fraction in 3/6/9 digits, none when zero); `fixture.sha256` uses a
  local SHA-256 (no crypto library in the build); `git_sha` reads only `FREEROUTING_GIT_SHA` (no Java system
  properties).

- BoardStatistics `traces.totalLength`: Java `(float) traces.stream().mapToDouble(Trace::getLength).sum()` is a
  Kahan-compensated double sum (`Collectors.sumWithCompensation`, final `sum - compensation`) cast to float once;
  a float running sum differs in the last digits (Mars-64 + SES: 18356.34 vs 18356.35).

## T709 job file details (JobFile = Java BoardFileDetails on RoutingJob)

- `core::JobFile` carries filename, directory, format, data, size and crc32; `set_data` is Java `setData`.
  Keep assigning data through `set_data`, not `->data =`, or size/CRC/statistics_format go stale.
- Java's per-file `statistics` is `scoring::file_statistics(file)` (declared in core/BoardFileDetails.h), computed
  when asked instead of in setData; it uses `statistics_format`, the format at setData time, as Java does.
- Data is `std::optional` but starts as an empty string, Java's `new byte[0]` (T606): every Java
  `getData() != null` check is true, so do not treat "no data" as null. Only code that resets it gets std::nullopt.
