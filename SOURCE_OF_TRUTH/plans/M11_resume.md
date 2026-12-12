# M11 — Resume plan: from today's state to a production C++ router

Written 2026-11-26. Builds on `M10_production.md` (gates R/Q/P/S/F/T, decisions D1–D4); where they differ, this
file is newer. `TASKS.md` stays the executable queue; this file is the order and the reasons.

---

## 1. Where things stand (2026-11-26, verified)

**Done (104 tasks):** DSN reader, SES writer, routing core, autoroute pipeline, settings/CLI for routing, parity
ctest (T619), sanitizer builds (T618), autoroute leaks (T618a).

| Area | State |
|------|-------|
| Byte-identical to Java 2.1 (`-mt 1`) | empty_board, Issue034, Issue143, Issue558, Issue026 (full route), Issue155 |
| Close, not equal | BBD_Mars-64: C++ 394 wires / 158 vias vs Java 393 / 154 (163 s vs 170 s) |
| Diverges | Issue107: C++ 307 wires / 0 unrouted vs Java 298 / 5 unrouted, from pass 1 (T603) |
| Unknown | Issue070, Issue103 (timed out at the 300 s cap; Java needs 318 s / 1806 s); ~105 other boards never routed (T610) |
| Tests | Release ctest 1410/1410; build-asan `ctest -LE parity` 1405/1405 |
| Class map | 205 ported, 32 header_only, 2 partial, **88 pending**, 48 out_of_scope |
| Queue | **34 open + 2 blocked** (T204b/c, on D3) |
| Speed | About Java single-thread speed (Issue034 24 s vs 23 s); never profiled |

**Pending classes by package:** settings 17 + settings.sources 7, io.specctra 16, autoroute.pipeline 8,
board.facade 6, core.scoring 5, management (+jobs) 6, the rest ≤ 3 each. Most map onto T306a, T204a–c, T701–T710.

### Environment problems found today (block everything else)

1. **The WSL working copy `/home/anwer/projects/freerouting_cpp` is gone.** The only copy is
   `/mnt/d/projects/03-EDA-PCB/freerouting_cpp`.
2. **62 commits are not pushed** (`migration/dsn-parser-foundations` ahead 62 of origin). They exist on one disk only.
3. **37 files of uncommitted T618b work** (RoutingBoard, Padstack, ShapeTraceEntries, ShoveTraceAlgo, 20+ tests).
4. **`java/` is untracked** since 70aa073 (pruned headless Freerouting 2.1.0, the source of truth) — one copy only.
5. **The toolchain is gone:** no `g++`, `cmake`, `conan`, `java` on PATH; JDK 25 at `/home/anwer/.local/jdk-25…` and the
   reference jar `/home/anwer/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar` are missing; no
   `build/`, `build-asan/`, `build-tsan/` directories.
6. Hard-coded paths to `/home/anwer/projects/freerouting_cpp` and the old jar/JDK paths in `NEXT_SESSION.md`,
   `ROADMAP.md` §7/§12, `M10_production.md`, `AGENTS.md`, possibly `loop_migration.sh`.

---

## 2. Decisions needed from the owner

Unchanged from M10 §3, still open. The plan uses the recommended default until you decide.

| # | Question | Default used here |
|---|----------|-------------------|
| D1 | Deliver as CLI, KiCad plugin (M9), or both; which OSes? | Linux CLI first, then M9 |
| D2 | Parity bar outside the parity set | Gate Q (quality), byte-identical only for the parity set |
| D3 | Which Java features are required? | `.rules` input (T204a, T306a), CLI DRC (T701), result JSON (T704); rest on demand |
| D4 | Speed target | No regression until T807 has data; then ≥ 2× Java single-thread on the medium tier |
| **D5 (new)** | Where does the working copy live? | Clone into WSL ext4 (`~/projects/freerouting_cpp`); keep D: as backup. Builds on `/mnt/d` are several times slower and build-asan alone is 19 GB |

---

## 3. Phases

Session counts are rough; one session = one task under `loop_migration.sh` unless noted.

### Phase 0 — Safeguard (today, before anything else; manual)

| Step | Action | Done when |
|------|--------|-----------|
| 0.1 | Commit the T618b work-in-progress to a branch (`wip/T618b`), without touching the migration branch's history | `git status` clean on the migration branch |
| 0.2 | Push `migration/dsn-parser-foundations` and `wip/T618b` (needs your GitHub credentials) | `git status -sb` shows no "ahead" |
| 0.3 | Back up `java/` (private repo, or a tarball outside the D: drive) | Second copy exists and restores |
| 0.4 | Delete `loop_migration.sh.tmp.*` leftovers | — |

### Phase 1 — Rebuild the environment (1 session, manual)

| Step | Action | Done when |
|------|--------|-----------|
| 1.1 | Decide D5; clone/copy the repo to the chosen place, restore `java/` | Repo + `java/` in place |
| 1.2 | Install toolchain: g++ (same major as before — check `CMakeUserPresets.json`/Conan profile), CMake, Conan 2, Python 3 | `conan install` + `cmake -B build` succeed |
| 1.3 | Install Temurin JDK 25; rebuild the 2.1.0 jar from `java/` (notes in `AGENTS.md` ~57–59; the old Gradle init script was in `/tmp` and is lost — recreate it and **commit it** under `tools/`) | Jar builds |
| 1.4 | **Prove the jar is the same**: `tools/parity_regen.sh` into a scratch dir and diff against `tests/data/expected/parity/*.java21.ses` | All 5 identical. If not, stop: every golden value depends on this jar |
| 1.5 | Release build + `ctest -j6` (7.8 GB RAM: keep `-j6`) | 1410/1410, `-L parity` 5/5 |
| 1.6 | Replace hard-coded paths with one env file (`tools/env.sh`: `FR_ROOT`, `FR_JDK`, `FR_JAR`) used by the scripts; update docs that quote paths | `grep -r /home/anwer/` finds only `env.sh` |
| 1.7 | Rebuild `build-asan` only when T618b needs it | — |

### Phase 2 — Finish safety (gate S) — 2–3 sessions

1. **T618b** board-item leaks — resume from `wip/T618b`. Owner model: `RoutingBoard` owns its items
   (`unique_ptr` store, raw pointers in trees); removed items go to a graveyard freed only after the
   AutorouteEngine's `clear()`; `Padstack::add_shape` takes ownership. Item ids must not change (T616).
2. **T621** faithful `PolygonShape::convex_hull` (DSN load path; DsnReaderJavaOracle 117/117 + parity).

### Phase 3 — Measure (gate R) — 1–2 sessions

3. **T610** sweep over all 117 DSNs as a *measurement*: crash / hang / gate Q / Java DRC on the C++ SES per board,
   record in `E2E_STATUS.md`, file one task per failure class (T610a, …). Use a longer cap for the known slow boards
   (Issue070 ≥ 400 s, Issue103 ≥ 2000 s) instead of reporting them as timeouts.

### Phase 4 — Board parity (gates Q and P) — open-ended, driven by T610

4. **T204a → T306a** `.rules` reader and run-time source first: Issue107 ships a `.rules` file, so check whether
   Java applies it on the CLI path *before* chasing T603.
5. Then worst first — crash > hang > gate Q > byte differences:
   T610a… (crashes/hangs), **T603** Issue107, **T608** BBD_Mars-64 (+1 wire / +4 vias), **T607** Issue070,
   **T605** Issue103, **T609** Issue029, **T604** Issue026 pass-1 (full route already equal; lowest priority),
   **T606** Issue006 (error parity, small).
6. Add every board that becomes byte-identical to the T619 parity set (cheap boards only; keep `ctest -L parity` < 2 min).

### Phase 5 — Features (gate F, per D3) — ~1 session each

7. **T701** CLI DRC mode, **T704** result manifest (needed by the benchmark), **T702 → T706** job scheduler + phase
   metrics, **T708** extra outputs, **T709 → T710** DSN+SES input, **T405/T406** `--compare-boards`, **T703** scoring
   stragglers. **T204b/c** only if D3 asks for rules/DSN writers.

### Phase 6 — Benchmark and speed (gate T) — 6–8 sessions

8. **T801–T805** harness, scorer, tiers, report, regression check — run Java-vs-Java first (ratio ≈ 1.0).
   T806 optional.
9. **T807** profile (valgrind/callgrind; `perf` is not installed), **T808** `release-perf` preset, **T809**
   optimisations, each under gate P, **T810** final benchmark write-up.
   - Ideas already proven result-neutral on the same algorithms by the Rust port in
     `03-EDA-PCB/fastroute/docs/PERFORMANCE.md` (≈ 4–5× Java): memoized normal contacts keyed by content epochs
     (CM5 22.7 → 13.7 s), per-layer masks in the min-area search tree, a hierarchical grid index for sorted overlap
     queries, O(n) shove-check shapes, mimalloc. Its `docs/PORTING.md` is also worth a read before Phase 4.
     Use it for ideas only, not as an oracle: it targets a different Java baseline (2.4.1 / commit aa909a3), not 2.1.

### Phase 7 — Delivery — 1 session + M9

10. **T620** CI: build, ctest, parity per push; nightly sanitizer job. This also fixes the "one disk" risk for good.
11. **M9** KiCad plugin tasks (T900–T933 in `plans/M9_kicad_plugin.md` §8) after D1.
12. **T705** docs sync: regenerate `02_PROGRESS`/`03_MISSING`/index from the CSV and `E2E_STATUS`; refresh the stale
    `SOURCE_OF_TRUTH/README.md` (still dated 2026-10-10) and `ROADMAP.md` §1.

---

## 4. Order at a glance

```
Phase 0 safeguard ─► Phase 1 environment ─► T618b ─► T621 ─► T610 (measure)
                                                              │
               ┌──────────────────────────────────────────────┤
               ▼                                              ▼
     T204a ─► T306a ─► T603 ─► T608/T607/T605/T609      T610a… (crash/hang first)
               │                         │
               ▼                         ▼
     Phase 5 features (T701, T704, …)   parity set grows
               │
               ▼
     T801–T805 ─► T807 ─► T808/T809 ─► T810 ─► T620 CI ─► M9 ─► T705
```

T801–T805 can run in parallel with Phase 4 (Java-only at first). T620 can be pulled forward right after Phase 1
if pushing to GitHub works; it is the cheapest insurance in this plan.

---

## 5. Risks

| Risk | Mitigation |
|------|------------|
| Rebuilt jar is not identical to the old one → every golden value suspect | Step 1.4 is a hard stop |
| Repo + `java/` on one disk | Phase 0, then T620 |
| T610 turns up many failure classes (core code only ever saw ~8 real boards) | Treat T610 as measurement; worst-first; split tasks ≤ 700 Java lines |
| T618b changes item lifetime → use-after-free or id drift | ASan route of the three boards + parity tests per change; ids checked by T616 logs |
| Slow boards (Issue103: 30 min in Java) clog the loop | Separate `slow` label and long-cap sweep; never in the default gate |
| 7.8 GB RAM | `-j6`, one ASan build at a time, Z80 boards alone |

---

## 6. Next session

Phase 0 and Phase 1 are manual (credentials, installs). After Phase 1's gate is green, the loop resumes with:

```bash
./loop_migration.sh --dry-run --allow-dirty   # expect T618b
```
