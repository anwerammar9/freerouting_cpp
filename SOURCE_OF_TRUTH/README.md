# Freerouting C++ Migration — Single Source of Truth

**Project:** Freerouting Java → C++20 Migration
**Goal:** Headless routing parity (load DSN → route → write SES)
**Java source of truth:** `src/**/ClassName.md`, the Java file(s) next to the C++ they were ported into (map: `JAVA_SOURCE_MAP.tsv`; the `java/` tree was removed 2026-12-12) (Freerouting 2.1.0, pruned to a headless-only subset — GUI, API, analytics and KiCad I/O removed and stubbed; still builds and routes DSN→SES)
**Last updated:** 2026-10-10

---

## Work Queue

**`TASKS.md` is the work queue.** The remaining migration is split into ~70 small tasks
(≈ one Java class or ≤ 700 Java lines each), ordered by dependencies. They are run one per iteration by
`./loop_migration.sh` (opencode), which builds, runs ctest and commits each task itself.

```bash
./loop_migration.sh --dry-run        # show the next task and its prompt
./loop_migration.sh --max 5          # run 5 tasks
./loop_migration.sh --task T117      # force a specific task
touch STOP                           # stop gracefully after the current task
```

## Reviewing the Port by Hand

`tools/review_site.py` builds a static, offline site that puts each Java class next to the C++ that
replaced it, so the port can be read rather than inferred from status tables.

```bash
python3 tools/review_site.py                 # review/index.html and the module tree
python3 tools/review_site.py --format both   # also review/REVIEW.md (a prioritised worklist)
python3 tools/review_site.py --only geometry # one module at a time
python3 tools/review_site.py --open          # open the overview when it is done
python3 tools/test_review_site.py            # tests for the generator itself
```

Output is organised by module, mirroring the Java package tree:

```
review/index.html              module overview: per-module counts, flags and review progress
review/all.html                every pair in one sortable table, grouped by module
review/worklist.html           only the pairs worth a look, thinnest ports first
review/board/index.html        one module, grouped by sub-package
review/board/trace/PolylineTrace.html        Java left, C++ (.h / .cpp / test) right
review/REVIEW.md               the same material as Markdown
```

Module names follow the Java top-level package and the matching `docs/migration/MIGRATION_*.md`,
which each module page links to. The one rename is Java `io.specctra`, shown as `designforms`
because the port keeps it under `src/designforms/specctra`.

Each listing ranks pairs by signals that say *where to look*, never whether the port is correct:
code-line ratio, the share of Java method names that reappear in the C++ in snake_case, and the
`// Java parity` / `divergence` / `not ported` / `TODO` comments already in the source. Review marks
and notes are kept in the browser's localStorage keyed by the dotted class name, so regenerating the
site - or rearranging its layout - preserves them, and any page exports them as Markdown.

Pairing starts from `JavaToCppClassMap.csv` but re-checks every path on disk, skips the known dead
files (`board/Components.h`, `board/DrillItem.h`) and prefers a header whose directory matches the
Java package, because the CSV matches simple class names only - it currently mispairs four
`io.specctra.parser` classes with same-named classes in `board`/`rules` (listed under "Pairings
corrected against the class map" in `REVIEW.md`; T002 owns fixing the CSV). `review/` is gitignored.

## How to Use This Folder

| File | Contents |
|------|----------|
| `TASKS.md` | **The task queue — what to do next** |
| `ROADMAP.md` | Roadmap + execution playbook for smaller models: gates, milestones M0–M8, findings, benchmark summary, kickoff prompt |
| `plans/` | **Per-task specs** (one file per milestone; every open task has a `- spec:` pointer): Java methods + line ranges, C++ targets, reuse, steps, tests, acceptance |
| `01_MEMORY.md` | Architecture, conventions, patterns, dependency graph, gotchas |
| `CONVENTIONS.md` | C++20 patterns, naming, testing |
| `02_PROGRESS.md` | Historical, module-by-module status with per-increment logs (large) |
| `03_MISSING.md` | Historical gap analysis (large; superseded by TASKS.md) |
| `04_IMPLEMENTATION_PLAN.md` | Historical phased plan (Phases 1–7) |
| `05_WORK_PACKAGES.md` | Historical work packages WP-1 … WP-10 (Inc A–V) |
| `06_FILE_INDEX.md` | Listing of Java and C++ files |
| `SESSION_TEMPLATE.md` | Template for recording session progress |

## Quick Status (2026-10-10)

| Metric | Value |
|--------|-------|
| Build | green (conan + cmake Release) |
| Tests | ctest **1315/1315** (incl. `AllTests` = `build/tests/data/run_tests`), 2026-10-21 |
| Class Map | 375 rows: **ported 204, header_only 32, partial 2, pending 89, out_of_scope 48** (goal `pending = 0`) |
| Done | geometry, rules, datastructures, logger, board model, expansion rooms, maze search, connection locator/inserter, trace shove, fanout, `RoutingBoard::autoroute` (WP-1 … WP-10 Inc V) |
| Critical path | DSN → Route → SES |

### Remaining, by size (Java lines vs C++ today)

| Area | Java | C++ | Tasks |
|------|------|-----|-------|
| DSN reader (`io/specctra/parser`) | ~11.4k | ~2.2k | T101–T118 |
| Autoroute pipeline (batch loop, pass runner, optimizer, fanout, history) | ~6k | 352 | T401–T416 |
| Settings + CLI | ~3.9k | ~450 | T301–T305 |
| SES writer | 552 + write paths | 88 | T201–T204 |
| Board gaps (drill holes, Pin, facades) | — | — | T501–T505 |
| End-to-end parity per board | — | — | T601–T609 |

`JavaToCppClassMap.csv` currently over-reports "missing" classes (renamed ports); T002 fixes it.
