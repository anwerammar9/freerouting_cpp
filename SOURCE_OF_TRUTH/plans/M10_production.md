# M10 — From parity on a few boards to a production-ready router (T618–T620, reorders T610)

Written 2026-11-09. The tasks named here are in `TASKS.md`; this file is the *how* and the order. Decisions D1–D4
(§3) are open and owned by the project owner; tasks that depend on one say so.

---

## 1. Where we are (2026-11-09)

- **Exact parity:** with `-mt 1` and default settings the full-route SES is byte-identical to Java 2.1 on
  Issue034, Issue143, Issue558, Issue026 and Issue155 (and empty_board). On Issue034 every forced-insert and
  route record of the TRACE log, including the item id counters, equals Java over the whole run (T616).
- **Close, not equal:** BBD_Mars-64 finishes in 163 s (Java 170 s) with 394 wires / 158 vias against 393 / 154.
- **Known divergences:** Issue107 differs from pass 1 (C++ 307 wires, Java 297–298) — T603; Issue026 differs in
  pass 1 but converges to the identical full route — T604.
- **Unknown:** Issue070 and Issue103 did not finish inside the 300 s cap (Java: 318 s and 1806 s). The other ~105
  test boards have not been routed by the C++ at all (T610 never ran).
- **Never checked:** AddressSanitizer / UndefinedBehaviorSanitizer / ThreadSanitizer. The optimizer is
  multi-threaded by default (gotcha 48) and T613 fixed two data races in it.
- **Not ported (users may need them):** `.rules` input/output and DSN output (T204a–c, T306a), CLI DRC mode
  (T701), result JSON (T704/T706), extra outputs (T708), DSN+SES input (T710), job scheduler (T702).
- **Speed:** about Java's single-thread speed (Issue034: 24 s vs 23 s). No profiling yet (T807–T809).
- **Not a gap:** Java 2.1 routes the passes single-threaded too (`runMultiThread` has no callers, TASKS.md T403).
- ctest 1398/1398.

## 2. Production gates

| Gate | Pass when |
|------|-----------|
| **R — robustness** | No crash and no hang on any of the 117 `tests/data` boards: every run exits 0, or stops at its job timeout with a valid SES. |
| **Q — quality (G4)** | On every board Java finishes: C++ unrouted ≤ Java unrouted, 0 clearance violations from the Java 2.1 `-drc` scorer, wires and vias within ±10 %. |
| **P — parity** | The parity set (T619) is byte-identical to Java 2.1 and guarded by ctest. |
| **S — safety** | ASan + UBSan clean on ctest and the parity set; TSan clean on multi-threaded optimizer runs. |
| **F — features** | The inputs, outputs and CLI options chosen in D3 are ported with Java parity. |
| **T — speed** | The target chosen in D4 is met on the benchmark tiers, with gate P still green. |

## 3. Decisions (owner: project owner)

| # | Question | Recommended default | Affects |
|---|----------|---------------------|---------|
| D1 | Delivery target: standalone CLI, KiCad plugin (M9), or both; which OSes? | CLI on Linux first, then M9 (Linux, Windows, macOS) | Phase E, M9 tasks T900–T933 |
| D2 | Parity bar outside the parity set: byte-identical, or gate Q? | Gate Q; byte-identical only for the parity set and boards we debug | How deep Phase B digs |
| D3 | Which Java features are required? | `.rules` input (T204a, T306a), CLI DRC (T701), result JSON (T704); the rest on demand | Phase C |
| D4 | Speed target | No regression vs Java until T807 has data; then e.g. ≥ 2× Java single-thread on the medium tier | Phase D |

Until a decision is made, tasks use the recommended default.

## 4. Phases and order

The loop picks the first ready task in file order (TASKS.md "Format"). The new tasks sit in "Phase 9 —
Production readiness", placed before Phase 1, so they run first. The intended order is:

1. **T619** parity regression test in ctest (protects every later change).
2. **T618** sanitizer builds and a first run.
3. **T610** 117-board sweep — now a measurement step, deps changed to T619 (was T609).
4. **T204a → T306a** `.rules` reader and run-time source. Issue107 ships a `.rules` file; check whether Java applies
   it on the CLI path before chasing T603's pass-1 divergence.
5. **T603, T604**, then T605/T607/T608/T609 and the tasks T610 files, worst first: crash > hang > gate Q > byte
   differences.
6. **Phase C** (D3): T701, T704 + T706, T708, T710; T204b/c and T702 only if D3 asks for them. T204b/c are
   `[!]` in TASKS.md (blocked on D3) so the loop does not pick them before T603.
7. **Phase D**: T801–T805 (benchmark), T807–T809 (profile, `release-perf`, optimisations under gate P), T810.
8. **Phase E**: T620 (CI), M9 tasks after D1 (file them from `plans/M9_kicad_plugin.md` §8), T705 docs sync.

Queue fix made with this plan: T114b's status line started with a space, so the loop never saw it as done and
T204a stayed blocked; the line is fixed.

Rough size: Phase A 3 sessions; Phase B open-ended (driven by T610); Phase C 1 session per task; Phase D 6–8
sessions; Phase E 1 session plus M9.

---

## T619 — Parity regression test (ctest)  (S)

**Goal.** Turn the manual "C++ SES == Java SES" check into ctest tests, so a change that alters routing on the
parity set fails the gate.

**Java.** None to port. Reference outputs come from the Java 2.1 jar
(`/home/anwer/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar`, JDK 25).

**C++ target.**
- `tests/data/expected/parity/<board>.java21.ses` for Issue143-rpi_splitter, Issue558-dev-board,
  Issue026-J2_reference, Issue155-CH376_MCP795_Module, Issue034-Green14SegLED.
- `tests/parity/compare_ses.cmake` (a `cmake -P` script: run `freerouting -de <dsn> -do <tmp> -mt 1`, then
  `file(SHA256 …)` or `compare_files` against the expected SES, print the first differing line on failure).
- One `add_test(NAME Parity.<board> …)` per board in `tests/CMakeLists.txt`, label `parity`; Issue034 also
  labelled `slow`. All with `RUN_SERIAL TRUE` and a timeout (120 s; 300 s for Issue034).

**Reuse.** The SES comparisons of T613/T614/T602 (`cmp` of `-mt 1` runs); `tools/e2e_compare.sh` for the CLI call.

**Steps.**
1. Generate the expected SES with Java: `java -jar <jar> -de tests/data/<board>.dsn -do <out> -mt 1 -dl
   --user_data_path=<fresh dir>`; run it twice and check both are identical (Java's result is deterministic on
   these boards, T614).
2. Check the C++ output equals each file today (it does as of 2026-11-09).
3. Add the script and the tests; `ctest -L parity` runs them.

**Tests.** The parity tests themselves. Show they fail: temporarily revert one T616 fix (e.g. the
`shapes_intersect` change) — Issue034's routing differs — and restore it.

**Done when.** `ctest --test-dir build -L parity` is green, takes < 60 s without the `slow` label, and fails on a
deliberate routing change.

**Watch out.**
- TraceTightener has a 1000 ms time limit per call (TASKS.md pitfalls): under `ctest -j` CPU contention can change
  results. `RUN_SERIAL` is required.
- `-mt 1` does not cap the optimizer threads (gotcha 48); the result no longer depends on the thread count
  (T613/T614), so this is fine, but do not add `--router.optimizer.max_threads` to the expected-output command
  without adding it to the C++ command too.

## T618 — Sanitizer builds  (O)

**Goal.** Know whether the router has memory errors, undefined behaviour or data races, and fix or file each.

**C++ target.**
- A CMake option `FREEROUTING_SANITIZE` (`address,undefined` or `thread`) that adds `-fsanitize=…
  -fno-omit-frame-pointer -g` to compile and link flags; build type RelWithDebInfo.
- The configure commands in CLAUDE.md "Build Commands" (separate build dirs `build-asan`, `build-tsan`).
  `CMakePresets.json` is generated by Conan (its `binaryDir` points elsewhere): do not edit it.
- `tools/sanitizers/tsan.supp` if uninstrumented Conan libraries (Boost, GoogleTest) report false positives.

**Steps.**
1. Add the option; build `build-asan` (address,undefined) and `build-tsan` (thread).
2. ASan/UBSan: `ctest` in `build-asan`; route Issue143, Issue558 and Issue026 (`-mt 1`) with the ASan binary.
3. TSan: route Issue558 and Issue155 with default threads (the optimizer runs its candidates concurrently) and
   with `--router.optimizer.max_threads=4`.
4. Fix each finding faithfully to Java (a gtest per fix, as always), or file it as `T618a`, `T618b`, … with the
   report excerpt.

**Done when.** No ASan/UBSan report on ctest and the three boards; no TSan report on the two boards; the findings
are fixed or filed.

**Watch out.**
- Sanitized runs are 2–15× slower, so the TraceTightener time limits fire earlier and the routes differ from
  Java. That is expected: only the sanitizer reports matter here, not the SES.
- Data races found in the optimizer usually mean state that a `RoutingBoard::deep_copy` still shares with its
  source (components, library, communication — gotcha 48).

## T610 (changed) — 117-board sweep, run as measurement  (O)

The spec in `M5_e2e.md` (section T610) stays valid. Changes from M10:
- **deps:** T619 (was T609). The sweep measures; the per-board tasks T603–T609 follow it.
- **Per board record:** load parity, exit status, seconds, timeout hit, C++ unrouted, Java unrouted, wires/vias
  delta, Java 2.1 `-drc` violations and unconnected items on the C++ SES, gate Q pass/fail. Boards whose Java
  baseline needs > 60 s get a C++ run with the same cap and are marked "not compared".
- **Output:** the sweep table in `docs/migration/E2E_STATUS.md` (a new section, kept apart from the
  `tools/e2e_all.sh` table) and one task per failure class (crash, hang, gate Q), named `T610a`, `T610b`, ….
- Java's `-drc` report orders the items of an unconnected pair differently from run to run (T602): compare counts
  and scores, not bytes.

## T620 — Continuous integration  (S, after D1)

**Goal.** Every push builds, runs ctest and the parity tests; a nightly job runs the sanitizer build.

**C++ target.** `.github/workflows/ci.yml`: Conan install, CMake configure (as CLAUDE.md), build, `ctest -LE slow`,
then `ctest -L parity`; a scheduled job with `FREEROUTING_SANITIZE=address,undefined`. Cache the Conan packages.

**Done when.** The workflow runs green on the pushed branch (needs push credentials and Actions enabled — owner),
and a deliberately failing test turns it red.

**Watch out.** No Java is needed in CI: the parity tests use the stored SES files (T619). GitHub runners are
slower than the dev machine; keep the `slow` label out of the per-push job if it times out.
