# M9 — KiCad autorouter plugin on the native C++ router (T900–T933)

Status: **plan only** (written 2026-10-23). Nothing in this file is implemented, and the tasks in §8 are **not** in
`TASKS.md` yet.

Marks used below:
- **[V]** checked during planning, in a file of this repo, the upstream repo, KiCad's source or official docs (the
  source is named next to the claim; the URLs are listed under "Sources" at the end).
- **[U]** not verified. The task named next to it has to confirm it before anything depends on it.

The product name is not decided yet (§9.2). `<router>` stands for the shipped executable and `<id>` for the PCM
package identifier.

---

## 0. Decision summary

1. **The exchange format stays DSN/SES on every KiCad version, and the router needs no JSON board reader.** KiCad 11
   adds DSN export (`RunBoardJobExportSpecctraDsn`) and SES import (`ImportSpecctraSession`) to the IPC API, both
   marked "Since: 11.0" [V board_jobs.proto, board_commands.proto on master]. Removing SWIG therefore doesn't push us to
   the JSON path.
2. **There are two plugin flavours from one code base under one PCM identifier.** The **SWIG flavour** covers KiCad
   9.0–10.x (8.0 is optional) and the **IPC flavour** covers KiCad 11+. The IPC API in 9 and 10 can't export DSN or
   import SES [V], so an IPC-only plugin on 9/10 would need the JSON path. SWIG still exists there, so we don't.
3. **The router gets a small plugin-contract layer that exists only in C++.** It covers the version handshake,
   progress lines, a graceful stop (stop file plus stdin EOF), `job_timeout` enforcement and top-level error
   capture. With none of the new flags given, the SES output stays byte-identical.
4. **We ship one binary per OS:** Linux x86_64 (glibc ≥ 2.28), Windows x64 (MSVC with static CRT) and a macOS
   universal binary. Each is about 5 MB (10 MB for macOS). That gives PCM zips of roughly 2–6 MB, against about 60 MB
   for upstream's Java package.
5. **The largest risk is distribution, not code.** A KiCad maintainer wrote "We most likely will not be approving
   executables in our repo" (forum, 2026-09-14) [V]. We ask the KiCad team first (T902) and set up our own PCM
   repository either way (T929).
6. **Public release waits for router quality (§3).** The public β needs T611i (Issue034), a bounded Issue508 runtime,
   KiCad-DRC-clean imports and identical SES output on all three operating systems. "Stable" additionally needs T611f
   (exact fanout parity), T601–T610 and a corpus of 15+ real KiCad boards at Java's level.

---

## 1. Findings

### 1.1 The C++ router (this repo)

**Claims from the brief, checked:**

| Claim | Result | Evidence |
|---|---|---|
| Binary is at `build/freerouting` | ✓ ELF x86-64 PIE, 6.3 MB (5.1 MB stripped). Links libstdc++, libgcc_s, libm and libc dynamically and **needs GLIBC_2.38**, so it won't start on Ubuntu 22.04 or Debian 12 | `file`, `ldd`, `objdump -T` [V] |
| CLI is compatible with Java's | ✓ Accepts `-de -do -dr -drc -mp -mt -oit -us -is -inc -l -dl -ll -da -host -di -dct -help`, `--user_data_path=` and `--section.prop=value`. Unknown arguments only produce a warning | `Freerouting::print_help`, `GlobalSettings.cpp:745,1033,1079`, T304 result [V] |
| `-mt N` | Sets only `optimizer.max_threads`. The autorouter is single-threaded, matching Java | T304 result [V] |
| Default settings | `autorouter.max_passes = 0` (unlimited, stops on stagnation), optimizer on with 100 passes, threads = cores − 1, `job_timeout = "12:00:00"` | `settings/sources/DefaultSettings.cpp:17–58` [V] |
| Runs on 2026-10-23 are in `build/gui_ses/` | ✓ Logs, SESes and Java 2.5 DRC JSONs are there. **Issue508:** routing reached `incomplete=0` in pass 10 (about 3 min 38 s after start). The optimizer then ran until the 300 s kill, so no SES was written | `build/gui_ses/Issue508-DAC2020_bm01.log:17–27` [V] |
| Fanout oracle matches Java on 4 of 5 boards | ✓ Issue143, 026, 558 and 034 are exact. Issue508 isn't (escaped 120/119, vias 44/43, traces 221/216). `BatchFanoutOracleTest` is still DISABLED | `TASKS.md` T611f, progress 2026-10-22 [V] |
| OS code is behind `_WIN32`/`__linux__` | ✓ AppPaths, GlobalSettings, SettingsSources, ProfileSettings, AutorouteRuntimeMetrics, Freerouting.cpp | grep [V] |
| `__builtin_*_overflow` in Timespan.cpp | ✓ `Timespan.cpp:68,73`, and these are the only GCC builtins in `src/` | grep [V] |
| GCC-only flags in `CMakeLists.txt:8–10` | ✓ `-Wall -Wextra -Wpedantic`, `-g -O0`, `-O3`. MSVC would also get **no optimisation**, because the overridden Release flags lack `/O2`. The Release flags also drop `-DNDEBUG`, which is harmless: `src/` has 0 `assert(` | CMakeLists.txt, grep [V] |
| `/tmp` and `/proc/meminfo` fallbacks | ✓ `AppPaths.cpp:41`, `Freerouting.cpp:94` and `:233`. `AutorouteRuntimeMetrics.cpp` also reads `/proc/self/status` (Linux-guarded, diagnostics only) | [V] |
| A Windows build was never tried | Consistent with the repo: there are no CI workflows (`.github/` holds only `modernize/java-upgrade`) | [V] |

**Other findings that affect the plugin:**

1. **The CMake `$<LINK_GROUP:RESCAN,…>` generator expression blocks MSVC and AppleClang.** It's used in
   `CMakeLists.txt` (the `freerouting` and `dsn_token_dump` targets) and in 17 places in
   `tests/CMakeLists.txt`/`tests/data/CMakeLists.txt`. CMake defines RESCAN only for Linux, BSD, SunOS, GNU and
   Windows-GNU [V CMake docs, and the platform modules in `/usr/share/cmake-4.2/Modules/Platform`]. Separately,
   `$<LINK_GROUP>` needs CMake ≥ 3.24, but `cmake_minimum_required` says 3.20.
2. **`M_PI` breaks MSVC.** It's used in `ComponentOutline.cpp:73,186`, `ObstacleArea.cpp:93,236` and
   `BoardStatistics.cpp:392`, and MSVC defines it only with `_USE_MATH_DEFINES`. `std::numbers::pi` is the same
   double as Java's `Math.PI`.
3. **A Clang trial build compiled everything except two DRC files** (clang 22 with libstdc++, Release, built in a
   scratch directory outside the repo):
   - 215 of the 217 source files that belong to a build target compiled. The other 4 `.cpp` files in `src/` aren't in
     any target.
   - The 2 errors are `namespace detail = freerouting::drc::detail;` redefining an existing namespace, in
     `src/drc/DrcReport.cpp:12` and `src/drc/DrcSummaryResponse.cpp:8`. GCC accepts this; Clang doesn't.
   - There are 247 warnings, 240 of them `-Winconsistent-missing-override`, mostly from `geometry/planar/Shape.h`,
     `board/Item.h` and `board/ObstacleArea.h`.
   - libc++ (macOS) and MSVC were not tried.
4. **Log output isn't flushed.** `FRLogger::log` writes with `printf` and never calls `fflush`
   (`FRLogger.cpp:88`), so output through a pipe arrives in buffer-sized bursts. It also passes
   `string_view::data()` to `%s`, which isn't guaranteed to be NUL-terminated, and it keeps every log entry in
   memory.
5. **Today's log can't drive a progress bar.** The optimizer's internal re-routes print the same
   `Pass #1 done: …` lines as the main router (40+ such lines in the optimizer stage of
   `Issue026-J2_reference.log`). The optimizer summary also contains a non-ASCII `→`, which is a decoding risk on
   Windows.
6. **There is no graceful stop, and a naive one would change results.** The CLI creates the pipeline without a
   stoppable (`RoutingPipeline::create_for_headless(routingJob)`). Killing the process loses everything, because the
   SES is written only at the end.
   - Java has a 3-state stop: `StopRequestState` NONE / AUTO_ROUTER_ONLY / ALL in `core/StoppableThread.java`. Max
     passes and stagnation call `requestStopAutoRouter()` (AutorouteBatchLoop.java:303, 322, 358, 365, 521). The
     optimizer is skipped only on a full stop (RoutingPipeline.java:122).
   - The C++ `AutorouteBatchLoop::request_stop()` maps "stop autorouter" onto the generic `Stoppable::request_stop()`.
     That only works because the CLI passes `nullptr`. Wire in a real stoppable and every normal max-pass run would
     skip the optimizer.
   - `Stoppable::stopped_` is a plain `bool`, which is a data race once a watcher thread sets it.
7. **`router.job_timeout` is parsed but never enforced.** Java enforces it in
   `RoutingJobSchedulerActionThread.java:44–92`: it requests a stop at the timeout, allows a 30 s grace period, sets
   TIMED_OUT, still writes the output and exits with 0.
8. **Nothing catches an exception during routing.** `pipeline->run()` in `InitializeCLI` isn't wrapped (there are 63
   `throw` sites in `src/`), so an exception aborts the process with no SES and no message the plugin could show.
9. **The exit code doesn't reflect unrouted connections.** It's 0 when the job is COMPLETED and the SES is written,
   otherwise 1 (Java's `computeCliExitCode`).
10. **`-inc` (ignore net classes) has no effect.** It's stored in the settings and never applied. Java 2.1 applied it
    only in the GUI (`GuiManager`), and Java 2.5 in `RouterSettings.applyNetClassExclusions`. The C++ port has no
    `Item::has_ignored_nets` and no check like Java 2.1's `BatchAutorouter.java:385`. KiCad's DSN calls the default
    class `kicad_default` [V `tests/data/Issue508-DAC2020_bm10.dsn`, KiCad 9.0.6].
11. **KiCad needs the SES cleaned before import.** The SES writer emits `(lock_type position)`
    (`SessionWriter.cpp:87`) and a `placement` section. KiCad's importer repositions footprints from `placement`
    [V specctra_import.cpp, 10.0]. Upstream's plugin strips both.
12. **The `-drc` mode is a stub** (T701). KiCad's own DRC is the reference for the plugin anyway.
13. **Stack sizes differ by OS.** [U whether any code path recurses deep enough] Routing runs on the main thread and
    on `std::thread` workers (the optimizer pool, T423). Default stacks are 8 MB on Linux, 1 MB on Windows, and 512 KB
    for macOS secondary threads. `tests/data` has `Issue015-StackOverflow.dsn` and `Issue199-StackOverflow/`, which
    make good CI cases.
14. **Non-ASCII paths will break on Windows.** `main(int, char**)` receives arguments in the ANSI code page, so a temp
    or user path with non-ASCII characters breaks. A UTF-8 `activeCodePage` manifest fixes it (Windows 10 1903+).
15. **Results can differ across platforms.** There are 12 `std::sort` sites in `src/`.
    - At least two can see ties: `BoardHistory.cpp:84` (equal scores) and `Simplex::get_instance` (parallel lines).
      Java's `Arrays.sort`/`Collections.sort` on objects is a stable sort, while libstdc++, libc++ and MSVC break ties
      differently.
    - A few transcendental calls (sin, cos, acos, atan2, hypot, pow, log) can differ in the last bit between C math
      libraries.
    - Clang contracts `a*b+c` into an FMA on arm64 by default, so we need `-ffp-contract=off`. MSVC 2022's default
      `/fp:precise` doesn't contract [V Microsoft docs].
16. **The tests are CI-friendly, but the preset files aren't.** There are 1359 ctest tests, including `AllTests`
    (`run_tests`, run with `WORKING_DIRECTORY=${CMAKE_SOURCE_DIR}`). No test needs Java, and data comes through
    `FREEROUTING_TEST_DATA_DIR`. The tracked `CMakePresets.json`/`CMakeUserPresets.json` are Conan output that contains
    an absolute path from another checkout (`/home/anwer/projects/EDA/...`).
17. **The repo has no LICENSE or NOTICE.** The Java 2.1.0 sources have no per-file headers either (0 of 374 files).
    Upstream licenses the project through its top-level GPLv3 `LICENSE`.
18. **The test data stops at KiCad 9.** `tests/data` has 114 entries with DSNs exported by KiCad 4.0 through 9.0.6.
    None come from KiCad 10.x or 11.
19. **`loop_migration.sh` can't run plugin or CI tasks as it stands.** It commits only `COMMIT_PATHS` (src tests tools
    docs SOURCE_OF_TRUTH CMakeLists.txt JavaToCppClassMap.csv AGENTS.md CLAUDE.md), and its rollback runs
    `git reset --hard HEAD` plus `git clean` (§8.0).
20. **The GitHub repo is public** (`api.github.com/repos/anwerammar9/freerouting_cpp` returns 200), so Actions minutes
    are free, including macOS.

### 1.2 The official plugin (`freerouting/integrations/KiCad/kicad-freerouting`, Freerouting 2.5)

The plugin has two entry points [V]:

- **SWIG ActionPlugin.** `plugins/__init__.py` loads `plugin.py` with `FreeroutingPlugin(pcbnew.ActionPlugin)`, which
  uses wx. `plugin.ini` selects `routing_mode = DSN | IPC | JSON`, and `gui = true` (the default) opens the Freerouting
  Java GUI.
- **IPC plugin.** `plugins/plugin.json` uses runtime `python`, defines the action `route_board` with entrypoint
  `ipc_entry.py`, and `requirements.txt` asks for `kicad-python>=0.8.0`. `ipc_entry.py` reads the board through kipy
  into Freerouting's JSON board format, starts the Java REST API server on `127.0.0.1:37864` with authentication off,
  uploads the board, polls for the result, and writes tracks and vias back through kipy in one commit. Its dialog uses
  Tk (`ipc_dialog.py`). This design exists because the KiCad 9/10 IPC API has no DSN or SES calls.

The DSN path in detail (`router_dsn.py`, `process_utils.py`, `router_ipc.py`):

- **Export:** calls `pcbnew.ExportSpecctraDSN(path)` and falls back to `(board, path)`. It then rewrites the first
  line of the DSN and strips `Ω µ Φ`.
- **Command:** `java -jar <jar> -de … -do … -host … --gui.enabled=… --api_server.enabled=false
  --mcp_server.enabled=false --logging.file.location=…`.
- **Process handling:** `ProcessThread` runs the command with `CREATE_NO_WINDOW` on Windows or `start_new_session` on
  POSIX. It reads stdout with `text=True`, i.e. in the locale code page. Cancel calls `terminate()` and then `kill()`
  after 3 s; on Windows `terminate()` is already a hard kill. Either way, cancel discards everything.
- **Import:** `sanitize_ses_file` (lives in `router_ipc.py`) removes `(lock_type position)`, empties `placement`, and
  turns square polygon via shapes into circles. Then `ImportSpecctraSES(path)`, falling back to `(board, path)`, and
  `pcbnew.Refresh()`.

Packaging and support code:

- `java_utils.py` and `config.py` find a Temurin JRE 25, or download one from api.adoptium.net into a cache directory.
- `metadata.json` uses identifier `app.freerouting.kicad-plugin`, license GPL-3.0, and `"runtime": "ipc"` together
  with `"kicad_version": "6.0"`. That combination is inconsistent, because IPC plugins need 9.0+.
- The published zips are 53–60 MB (2.5.0: 59.8 MB), because of the 64.6 MB jar inside.

Defects to fix while forking:

- `import_ses` uses `Path` without importing it (`router_dsn.py`).
- When the project path has no spaces, the DSN and SES are written into the project folder. On Windows, Controlled
  Folder Access can block an unknown program writing to Documents.
- Router output is decoded with the locale code page.

### 1.3 KiCad integration paths by version

| Path | 8.0 | 9.0 | 10.x | 11 (10.99 nightlies) |
|---|---|---|---|---|
| SWIG `ExportSpecctraDSN(path)` and `(board, path)` | ✓ | ✓ deprecated | ✓ deprecated | ✗ removed |
| SWIG `ImportSpecctraSES(path)` | ✓ | ✓ | ✓ | ✗ |
| SWIG `ImportSpecctraSES(board, path)` | ✓ | ✓ | ✓ | ✗ |
| IPC API present | ✗ | ✓ | ✓ | ✓ |
| IPC DSN export | – | ✗ | ✗ | ✓ `RunBoardJobExportSpecctraDsn` |
| IPC SES import | – | ✗ | ✗ | ✓ `ImportSpecctraSession` |
| `kicad-cli pcb export specctra` | ✗ | ✗ | ✗ | ✓ |
| SES import through `kicad-cli` | ✗ | ✗ | ✗ | ✗ |
| PCM keeps the executable bit | ✗ | ✗ | ✓ | ✓ |
| Python for plugins | bundled (Win/mac) | bundled | bundled | Windows: user installs it; PCM creates a venv per IPC plugin |
| kicad-python with Specctra calls | – | ✗ | ✗ (0.8.0 = API 10.0.6) | needs a release built from the 11.0 protos [U] |

Evidence and notes [V]:

- **SWIG helpers:** `pcbnew_scripting_helpers.h` on branches 6.0, 7.0, 8.0, 9.0 and 10.0. 6.0 and 7.0 have only the
  `(path)` import overload. The file returns 404 on master. The SWIG docs say: "The current plan is to remove the SWIG
  bindings in KiCad 11.0." In the forum, craftyjon wrote "The SWIG API is removed in the nightlies / V11" on
  2026-05-27.
- **KiCad 11 API:** `board_jobs.proto` and `board_commands.proto` on master mark both calls "Since: 11.0", and the 9.0
  and 10.0 branches don't contain them. In `api_handler_pcb.cpp`, the import runs inside the client's `BOARD_COMMIT`,
  so it's **one undo step**. It reverts on an IO error and returns a `report` plus a `skipped_count`. The DSN job uses
  `pcbContext()->GetCurrentFileName()`. Whether it exports unsaved edits is [U] (T923).
- **kicad-cli:** `kicad/cli/command_pcb_export_specctra.cpp` exists only on master (404 on 9.0 and 10.0).
  `kicad-cli pcb import` covers PADS, Altium, Eagle, CADSTAR, Fabmaster, P-CAD, SolidWorks, EasyPC and Target3001. It
  has no SES import.
- **SWIG import has no undo:** `PCB_EDIT_FRAME::ImportSpecctraSession` calls `ClearUndoRedoList()`
  [specctra_import.cpp, 10.0]. The same file accepts only **circle** via shapes, keeps locked tracks and vias, and
  moves footprints when the SES has `placement`.
- **PCM:** `pcm_task_manager.cpp` restores execute bits from the zip entry since 10.0; 8.0 and 9.0 don't. Files land
  in `<3rdparty>/plugins/<identifier with . → _>/`, and subdirectories are allowed. `pcm.cpp` filters versions by
  `kicad_version`, `kicad_version_max` and `platforms` (windows/macos/linux only, no CPU architecture), then sorts by
  version.
- **Python:** the IPC plugin docs say that on Windows and macOS the bundled interpreter is the default, while Linux
  uses the first Python on PATH. In a 10.99 nightly, the bundled `python.exe` is gone. On 2026-09-14 marekr wrote
  "KiCad is no longer bundling python for v11" and told users to install the official Python 3.12. He also wrote that
  the PCM "was updated to handle creating VENVs for all IPC plugins".
- **kicad-python:** 0.8.0 (2026-08-30) is generated from API 10.0.6. It has export jobs for gerber, drill and others,
  but no Specctra message (checked in the wheel).
- **Release dates:** 10.0.0 was released 2026-03-20, 10.0.6 on 2026-08-29, and 10.0.7 is at RC2 (October 2026). KiCad
  11 is expected "~Feb/March next year" (craftyjon, 2026-05-27); that date is a plan, not a commitment.

### 1.4 Recommendation: which KiCad versions to target

- **KiCad 9.0 and 10.x: the SWIG flavour** (an ActionPlugin inside KiCad). This is today's install base, and these
  versions have no IPC alternative for DSN/SES.
  - 8.0 would work technically: both overloads exist, but the PCM doesn't restore the executable bit (the plugin
    handles that). It costs one more test target. This is your decision (§9.2).
  - 6.0 and 7.0 aren't worth it: they're EOL, and 7.0 lacks `ImportSpecctraSES(board, path)`.
- **KiCad 11+: the IPC flavour.** It exports through `RunBoardJobExportSpecctraDsn`, runs the router, then imports
  with `ImportSpecctraSession`, which is undoable.
- **Both flavours share one identifier.** Each release adds entries such as
  `{kicad_version: "9.0", kicad_version_max: "10.99"}` and `{kicad_version: "11.0", runtime: "ipc"}`, each with its own
  `platforms`, and PCM installs the right one automatically [V pcm.cpp]. Whether the metadata repository's CI accepts
  duplicate version strings is [U] (T924; the fallback is separate identifiers).
- **When SWIG disappears**, the IPC flavour carries on using API calls only. If the DSN job misbehaves in 11, save the
  document and use `kicad-cli pcb export specctra` instead, with `ImportSpecctraSession` as before. We never need the
  JSON board path.

---

## 2. Architecture

### 2.1 Overview

```
 KiCad 9–10: SWIG flavour (runs inside KiCad)          KiCad 11+: IPC flavour (separate Python process, venv)
 ───────────────────────────────────────────           ──────────────────────────────────────────────────────
 ActionPlugin.Run()                                     ipc_entry.py (kicad-python)
   ExportSpecctraDSN(path) → <run>/board.dsn              RunBoardJobExportSpecctraDsn → <run>/board.dsn
   settings dialog (wx; net classes read from DSN)        settings dialog (Tk) or saved defaults
          │                                                       │
          └──────────► runner.py (no GUI toolkit) ◄───────────────┘
                         │  spawn: <router> -de … -do … --progress=v1 --stop-file=<run>/STOP --stop-on-stdin-eof
                         │  read stdout: PROGRESS / RESULT / ERROR lines; Stop = create STOP; Cancel = STOP + kill
                         ▼
                       <router> (native, one per OS/arch)  →  <run>/board.ses (written atomically)
          ┌──────────────┴───────────────────────────────────────┐
   ses_utils.sanitize(ses)                                 ses_utils.sanitize(ses)
   ImportSpecctraSES(path)  (KiCad clears undo → backup)   ImportSpecctraSession (one undo step) [+ RefillZones]
```

The router stays a separate process. Everything the two flavours share (`runner.py`, `binary.py`, `ses_utils.py`,
`settings.py`) has no wx or Tk import, so pytest can test it without KiCad.

### 2.2 Router CLI contract

The plugin always passes:

| Argument | Type | Purpose |
|---|---|---|
| `-de <run>/board.dsn` `-do <run>/board.ses` | Java | input and output |
| `-mp <n>` | Java | max router passes; default 0 = until stagnation |
| `-mt <n>` | Java | optimizer threads; default cores − 1 |
| `--router.optimizer.enabled=<true\|false>` | Java (generic setter) | |
| `--router.job_timeout=<HH:MM:SS>` | Java setting | enforced after T906 |
| `--router.autorouter.ignore_net_classes=<a,b>` | Java setting | effective after T907. The old `-inc` spelling logs a deprecation warning [V GlobalSettings.cpp:1051]. Whether the generic setter parses a list: [U] T907 |
| `-host "KiCad <version>"` | Java | |
| `--user_data_path=<run>/userdata` | Java | keeps `freerouting.json` out of the shared temp dir |
| `-ll INFO` | Java | |
| `--progress=v1` | **C++ only** (T904) | machine-readable progress, §2.3 |
| `--stop-file=<run>/STOP` | **C++ only** (T905) | graceful stop when the file appears |
| `--stop-on-stdin-eof` | **C++ only** (T905) | stops if the parent dies (pipe closes) |
| `--version` | **C++ only** (T903) | prints `<router> <semver> git=<sha> base=freerouting-2.1.0 protocol=1 os=<os> arch=<arch>` and exits 0 |

Rules for the C++-only options:

- They're parsed in `Freerouting::main` **before** `GlobalSettings`, the same way as `--dump-board-counts`, and
  removed from the argument list. The Java-parity CLI parser and its 68 table-driven tests stay untouched.
- They live in a new `src/cli/` folder (3 files per class) and are documented as C++ extensions with no Java
  counterpart.
- Gate: run without them, stdout and the SES are byte-identical to today's (checked by a gtest plus md5 of the 6
  smoke-board SESes).

### 2.3 Progress protocol v1

```
line   = kind " v=1" *( " " key "=" value ) LF          ; ASCII only, at most 1024 bytes, fflush after every line
kind   = "PROGRESS" / "RESULT" / "ERROR"
key    = 1*( "a"-"z" / "_" )
value  = 1*( any printable ASCII except space and '"' )
       / '"' *( printable ASCII except '"' and '\' / '\"' / '\\' / '\u' 4HEXDIG ) '"'
```

The lines go to stdout, mixed with the normal log lines. The plugin keeps only lines that start with `PROGRESS `,
`RESULT ` or `ERROR `, ignores unknown kinds and keys, and treats `v=` as a major version.

| Event | Keys |
|---|---|
| `PROGRESS stage=load` | `file` |
| `PROGRESS stage=loaded` | `layers nets connections` (connections = initial incomplete count) |
| `PROGRESS stage=fanout` | `pass escaped total elapsed_ms` (one per fanout pass) |
| `PROGRESS stage=route` | `pass routed failed ripped incomplete elapsed_ms` (main batch loop only; the optimizer's internal BatchAutorouter passes never emit this) |
| `PROGRESS stage=route_item` | `pass item items elapsed_ms` (heartbeat, at most 1 per second, so long passes still move: Issue508's passes take 13–37 s) |
| `PROGRESS stage=optimize` | `pass score improvement_pct elapsed_ms` |
| `PROGRESS stage=write` | |
| `RESULT` | `status=complete\|incomplete\|stopped\|timed_out incomplete wires vias elapsed_ms ses` |
| `ERROR` | `code=usage\|input_unreadable\|dsn_parse\|no_board\|write_failed\|internal message` |

Example (the numbers are illustrative):

```
PROGRESS v=1 stage=load file="board.dsn"
PROGRESS v=1 stage=loaded layers=2 nets=27 connections=53
PROGRESS v=1 stage=fanout pass=1 escaped=39 total=51 elapsed_ms=370
PROGRESS v=1 stage=route pass=1 routed=15 failed=0 ripped=1 incomplete=0 elapsed_ms=590
PROGRESS v=1 stage=optimize pass=1 score=618.40 improvement_pct=2.01 elapsed_ms=1400
PROGRESS v=1 stage=write
RESULT v=1 status=complete incomplete=0 wires=95 vias=14 elapsed_ms=1440 ses="/tmp/kicad-ar-x/board.ses"
```

The plugin estimates progress as `1 − incomplete / connections` during routing, and as pass / max passes during
optimisation.

### 2.4 Stop, cancel and time limit

**Router side** (T905, T906):

- A new `core::JobStopControl` implements `datastructures::Stoppable` with an atomic Java `StopRequestState`.
  `request_stop()` sets ALL. `request_stop_auto_router()` sets AUTO_ROUTER_ONLY, but only from NONE.
  `is_stop_auto_router_requested()` is true for anything but NONE.
- `AutorouteBatchLoop` calls `request_stop_auto_router()` where Java calls `requestStopAutoRouter()`, and its loop
  tests `is_stop_auto_router_requested()`. The pipeline and optimizer test `is_stop_requested()` (Java
  RoutingPipeline.java:122). A max-pass run therefore still optimizes.
- A watcher thread checks every 250 ms for `--stop-file` and, with `--stop-on-stdin-eof`, for stdin EOF. Either one
  calls `request_stop()`.
- The timeout monitor is a port of `RoutingJobSchedulerActionThread`: it checks once per second, caps the timeout at
  24 h, calls `request_stop()` at the timeout, waits up to 30 s of grace, and then reports `timed_out`.
- After a stop:
  - The batch loop restores the best board it has seen (Java lines 572–596, already ported). The SES is written to
    `board.ses.tmp` and renamed, so a kill during the write never leaves a half-written SES.
  - Then the router prints `RESULT status=stopped` (or `timed_out`) and exits with 0. For `timed_out` this matches
    Java (TIMED_OUT with output written is success). `stopped` is a C++ addition, because the Java CLI has no user
    stop.

**Plugin side** (T909):

| Action | What happens | Imported? |
|---|---|---|
| **Stop** (keep best) | create STOP and wait up to 30 s for `RESULT`; if none, kill and report | yes |
| **Cancel** | create STOP, `Popen.kill()` after 5 s | no |
| Closing the dialog | same as Cancel | no |
| KiCad or the plugin crashes | stdin pipe closes, the router stops within 250 ms and exits | – |

The plugin starts the router with `Popen(…, stdin=PIPE, stdout=PIPE, stderr=STDOUT, encoding="utf-8",
errors="replace")`. It adds `creationflags=CREATE_NO_WINDOW` on Windows and `start_new_session=True` on POSIX.

On Windows, `terminate()` **is** `TerminateProcess`, a hard kill, which is why graceful stop never depends on
signals. The router starts no child processes, so `kill()` is enough on every OS and no Job Object is needed.

### 2.5 Exit codes and error reporting

The exit codes stay Java-compatible; the detail goes into the `RESULT` and `ERROR` lines.

| Exit | Meaning | Plugin action |
|---|---|---|
| 0 | SES written (`RESULT status=…`) | sanitize, import, show a summary (warn if `incomplete > 0`) |
| 1 | no SES; the `ERROR` line says why | show the message, the last 30 log lines and "Open log folder" |
| other (POSIX: negative signal number; Windows: NTSTATUS such as `0xC0000005` access violation or `0xC00000FD` stack overflow) | crash | "Router crashed", show the log path, offer to save the DSN for a bug report |

T903 adds a top-level `try`/`catch` around `InitializeCLI` that emits `ERROR code=internal` and returns 1, so
exceptions stop being aborts.

The plugin reports KiCad-side failures separately:

- DSN export returns False: tell the user to check Edge.Cuts and run DRC [U which board defects cause it].
- SES import exception: show the text.
- KiCad 11 `ImportSpecctraSessionResponse.report` and `skipped_count`: show them.

### 2.6 Files, temp directories, logs

- **Run directory:** `tempfile.mkdtemp(prefix="<id>-")` contains `board.dsn` (as exported), `board.ses` (plus `.tmp`
  during the write), `router.log` (all router output captured by the plugin; the C++ logger has no file log), `STOP`
  and `userdata/`. The plugin **never writes into the project folder** because of Controlled Folder Access, cloud-sync
  folders and version-control noise.
- **After the run:** delete the directory on success, unless "Keep run files" is on. On failure, move it to
  `<cache>/runs/` and keep the last 5. Cache and log directories follow the pattern of upstream's
  `config.get_cache_dir()`/`get_log_dir()` under our own name.
- **Plugin log:** a rotating file in the platform log directory.
- **Paths with spaces** are fine, because arguments are passed as a list.
- **Non-ASCII paths** need the Windows UTF-8 manifest (T914).

### 2.7 SES import rules (KiCad 10.0 `specctra_import.cpp` [V]) and name round-trip

- KiCad accepts only circle via shapes. Unlocked tracks and vias are deleted and replaced, locked ones are kept, and
  `placement` moves footprints.
- The plugin keeps upstream's sanitizer in `ses_utils.py`: drop `(lock_type position)`, drop the `placement`
  components, and turn square-polygon via shapes into circles.
- **Name round-trip (T925):** the DSN lexer warns about illegal characters and skips them (`+BATT` becomes `BATT`;
  non-Latin letters are illegal, 01_MEMORY gotcha 37), so a net named that way can't be matched on import. Upstream
  strips `ΩµΦ`, which still breaks the match. The plugin should map unsafe net, component and pin names to ASCII
  aliases in the DSN and back in the SES before import.

### 2.8 Freerouting's JSON board format: not needed

The router doesn't need to read Freerouting's JSON board format, because DSN/SES is available on every KiCad version
we target.

If it ever were needed, this is the size of the job:
- **Java code:** Java 2.5 `io/kicad` holds `KiCadJsonReader` (1,033 lines, with `readBoard` as one method of about
  700 lines, plus `importSession`), `KiCadJsonWriter` (227) and `KiCadBoardJson` (142). That's about 1,400 Java lines,
  or 3–4 loop tasks. The 2.1.0 tree has only a 22-line stub, so this would be a forward port from 2.5 with no oracle in
  this repo.
- **Format:** it's lossier than DSN. Pads are limited to `rect`/`circle`/`oval`, and rules to net classes plus
  class-pair clearances [V `KiCadBoardJson.java`].
- **Plugin side:** we'd also have to keep upstream's 672-line IPC reader and 256-line IPC writer.

---

## 3. Router readiness gate

### 3.1 Gate levels

The reference for "Java" everywhere below is the 2.1.0 jar, run with the same flags and `-mt 1`.

| Level | Unlocks | Criteria |
|---|---|---|
| **α** | private testing (M9.1 exit) | the 6 smoke boards (Issue026, 034, 107, 143, 558, 508_bm01) and 3 KiCad demo boards route on Linux and import into KiCad 9 and 10 without errors; no new KiCad DRC errors; Stop and Cancel work |
| **β** | PCM `status: testing` | **B1** completion: unrouted ≤ Java's on every smoke board, including **Issue034 = 0 (T611i)**. **B2** DRC: after import, `kicad-cli pcb drc` shows no new `clearance`, `shorting_items`, `tracks_crossing`, `hole_clearance` or `copper_edge_clearance` errors compared with the unrouted board, and `via_dangling` + `track_dangling` ≤ Java's + 1. **B3** time: with default settings every smoke board finishes or stops gracefully within the plugin's default limit (proposed 10 min); the Issue508_bm01 routing stage is ≤ 300 s on the reference machine (today about 218 s; the optimizer is unbounded until T906). **B4** robustness: no crash or hang over the full `tests/data` load sweep (the load part of T610) and over the corpus with a 10-min cap; Stop always yields an SES ≤ 30 s after the request. **B5** platforms: ctest green on all 3 OS; smoke SES SHA-256 identical across OS, or every difference explained and accepted (T919) |
| **Stable** | PCM `status: stable` | **S1** corpus (§3.3, ≥ 15 boards): fully routed count ≥ Java's; per board unrouted ≤ Java's + 1 on at most 2 boards; median routing time ≤ Java's. **S2** parity: T611f done (oracle enabled, 5 of 5 boards) and T601–T610 done. **S3** 4 weeks of β with no open crash or data-loss bug |

KiCad's DRC is what users see, so it's the reference. The Java 2.5 DRC (`-de x.dsn x.ses -drc out.json`) stays
available as a second opinion. The Java baseline jar is
`/home/anwer/.cache/freerouting-gradle-build/libs/freerouting-2.1.0-executable.jar` (01_MEMORY gotcha 29).

### 3.2 Mapping to TASKS.md

| Gate item | Existing tasks | New tasks |
|---|---|---|
| B1 completion | **T611i** (Issue034: 13 dangling vias, 1 incomplete), T602–T604 | T927, T928 |
| B2 DRC | **T611i** | T927 |
| B3 time | T807 and T809 (profiling and speed-ups, only if B3 fails); T702 (its timeout part is replaced by T906) | **T906**, T928 |
| B4 robustness | T610 (sweep) | **T905, T906**, T915, T928 |
| B5 platforms | – | T913–T919 |
| S1 corpus | T801–T805 (reuse `tools/bench/` if it exists by then) | T926–T928 |
| S2 parity | **T611f**, T601–T610 (T611g, T611e only if a divergence points there) | – |

The plugin doesn't need T701 (C++ DRC), T405/T406, T703, T708, T709 or T710.

### 3.3 Benchmark corpus beyond `tests/data` (T926)

Selection criteria: source is a KiCad ≥ 8 `.kicad_pcb`; the license allows redistributing derived files (otherwise
commit a fetch script instead); 2–6 copper layers; 20–1500 nets; a mix of THT, SMD and BGA. Tracks are stripped
(zones and locked tracks kept), and the DSN is exported with KiCad 10.0.x and, once available, an 11 nightly.

| Source | Boards | Notes |
|---|---|---|
| KiCad 10.0 `demos/` [V directory listing] | `pic_programmer`, `video`, `ecc83`, `interf_u`, `sonde xilinx`, `kit-dev-coldfire-xilinx_5213`, `stickhub`, `cm5_minima`, `royalblue54L_feather`, `openair-max`, `vme-wren`, `tiny_tapeout`; `jetson-agx-thor-baseboard` as the stress board | skip `microwave` (RF), `simulation` and `python_scripts_examples`. Layer and net counts [U]. `pic_programmer` and `interf_u` exist in `tests/data` only as KiCad 5/6-era DSNs (Issue163, Issue093), so re-exporting them covers the new exporter |
| External open hardware [U license, layer count, KiCad version: T926 checks each] | HackRF One (Great Scott Gadgets), MNT Reform motherboard, one or two Antmicro open-hardware boards, a Corne or Sofle keyboard, an Olimex KiCad board | `tests/data` already has `Issue178-KeebMaker_Sofle_Choc.dsn` |
| `tests/data` (keep) | the 6 smoke boards; DAC2020 `bm02–bm11` as the contest tier | |

Tiers reuse the M8 format (`tiers.json`, T803): smoke ≤ 1 min, small, medium, stress.

### 3.4 Measurement harness (T927)

`tools/kicad_bench/run.py`, run on Linux with KiCad 10 installed [U package source: PPA or Flatpak]. It runs nightly
or by hand, not on every commit. For each board it:

1. strips the tracks with KiCad's own Python: `LoadBoard`, remove unlocked tracks and vias, `SaveBoard`;
2. calls `ExportSpecctraDSN(board, dsn)`;
3. routes with C++ and Java 2.1 using identical flags;
4. imports each SES into a copy with `ImportSpecctraSES(board, ses)` and `SaveBoard`;
5. runs `kicad-cli pcb drc --format json` on each copy;
6. writes `docs/kicad_plugin/QUALITY.md` with unrouted count, DRC errors by type, dangling items, wall time and peak
   RSS for both routers.

---

## 4. Cross-platform builds

### 4.1 Portability work, by file

| File | Problem | Change | Task |
|---|---|---|---|
| `CMakeLists.txt:8–10` | GCC flags; no `/O2` on MSVC | `cmake/FrCompilerOptions.cmake`: GCC/Clang get `-Wall -Wextra -Wpedantic -O3 -ffp-contract=off`; MSVC gets `/W4 /utf-8 /permissive- /Zc:__cplusplus /bigobj` [U whether bigobj is needed] with the CMake default `/O2`; `-march=native` only in the T808 perf preset | T913 |
| `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/data/CMakeLists.txt` (18 `LINK_GROUP` uses) | RESCAN unsupported by MSVC and AppleClang | helper `fr_link_modules(<target> …)` that uses RESCAN when `CMAKE_CXX_LINK_GROUP_USING_RESCAN_SUPPORTED` is set and a plain list otherwise (link.exe and ld64 resolve static-library cycles [U]); bump `cmake_minimum_required(3.24)` | T913 |
| `CMakePresets.json`, `CMakeUserPresets.json` | Conan output with an absolute path from another checkout | stop tracking them and add them to `.gitignore`; CI uses `conan install` and its generated presets | T913 |
| `Timespan.cpp:66–74` | GCC builtins | builtins under `__GNUC__`/`__clang__`, portable range checks otherwise (same results) | T914 |
| `ComponentOutline.cpp`, `ObstacleArea.cpp`, `BoardStatistics.cpp` | `M_PI` | `std::numbers::pi` (bitwise equal to Java's `Math.PI`) | T914 |
| `drc/DrcReport.cpp:12`, `drc/DrcSummaryResponse.cpp:8` | namespace alias redefinition (Clang error) | use `freerouting::drc::detail` directly, or a different alias | T914 |
| ~240 headers | missing `override` (Clang warnings) | add `override` (mechanical) | T914 |
| `PerformanceProfiler.{h,cpp}` | `long` nanoseconds (32-bit on Windows) | `int64_t` / `std::chrono` | T914 |
| `AutorouteRuntimeMetrics.cpp` | Linux only | `GetThreadTimes`/`GetProcessMemoryInfo` on Windows, `getrusage` on macOS (diagnostics only) | T914 |
| `Freerouting.cpp:91–94, 230–243`, `AppPaths.cpp:41` | `/tmp`, `/proc/meminfo` | `fs::temp_directory_path()`; RAM through `GlobalMemoryStatusEx` / `sysctl hw.memsize` (diagnostics only) | T914 |
| `main.cpp` (Windows) | ANSI code-page `argv` | embedded manifest with `<activeCodePage>UTF-8</activeCodePage>` | T914 |
| threads | 1 MB (Windows) and 512 KB (macOS secondary) stacks | start the pipeline and the T423 worker pool on threads with an explicit 64 MB stack (`pthread_attr_setstacksize` / `_beginthreadex`); MSVC `/STACK` for main | T915 |
| `FRLogger.cpp:88` | no flush; `%s` on a `string_view` | `fwrite(data, size)`; flush protocol lines | T904 |

### 4.2 Windows toolchain: MSVC (recommended), clang-cl as fallback, MinGW only for an early test binary

- **MSVC 2022 (v143) with the static CRT** (`CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`, Conan
  `compiler.runtime=static`) produces one `.exe` with no VC++ redistributable. Conan, CMake and the GitHub runners
  support it best. It gives PDBs and minidumps users can send, and it's the toolchain signing services and AV vendors
  see most. Its default `/fp:precise` doesn't fuse multiply-adds [V].
- **clang-cl** is a drop-in fallback (same ABI and CRT, Clang front end) if MSVC chokes on some template code.
- **MinGW-w64 (GCC)** already accepts today's GCC-isms (builtins; RESCAN is defined for Windows-GNU), so a
  cross-compile from WSL is the shortest path to a *test* binary. Use it only as an optional early smoke test in M9.2;
  ship MSVC builds.
- **Windows on ARM** runs the x64 binary under emulation. A native arm64 build can come later [U runner label].

### 4.3 macOS

- Build one **universal** binary (arm64 + x86_64) on an arm64 runner: `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0` [U KiCad 9/10's own minimum macOS].
- Boost is header-only and GTest is needed only by the tests. So configure the universal release binary with
  `-DBUILD_TESTS=OFF`, and do a second, native build for ctest.
- Run the smoke route for the x86_64 slice under Rosetta (`arch -x86_64`) [U Rosetta on GitHub arm64 images], or on
  `macos-15-intel`. One secondary source says that image is the last Intel runner, supported until August 2027, and
  that `macos-13` was retired in November 2025 [U].
- The binary is about 10 MB. Re-sign it ad hoc after `lipo` (`codesign -s - -f`).

### 4.4 Linux

- Build inside `quay.io/pypa/manylinux_2_28_x86_64` (AlmaLinux 8, glibc 2.28, gcc-toolset [U version]) with
  `-static-libstdc++ -static-libgcc`, then strip.
- CI asserts that the highest `GLIBC_` symbol in `objdump -T` is ≤ 2.28, and that `ldd` lists only
  libc/libm/libpthread/ld-linux.
- An aarch64 build on an arm64 runner is optional [U runner label].

### 4.5 Static vs dynamic linking

- **Linux:** static libstdc++ and libgcc (allowed by the GCC Runtime Library Exception), dynamic glibc. A fully static
  musl build isn't recommended: musl's allocator is slow under the multi-threaded optimizer [U], and static glibc has
  NSS caveats.
- **Windows:** `/MT`.
- **macOS:** libc++ and libSystem are always present, so they stay dynamic; the deployment target controls
  compatibility.

### 4.6 Code signing, Gatekeeper, SmartScreen

- **Windows:** SmartScreen's prompt applies to files carrying Mark-of-the-Web that are launched through the shell. The
  plugin starts the exe with `CreateProcess`, and KiCad's downloader probably adds no Mark-of-the-Web [U], so no
  SmartScreen dialog is expected. Defender or other AV reputation checks, and Smart App Control where enabled, can
  still block or delay a new unsigned binary [U]. Two options:
  - SignPath Foundation is free for OSI-licensed open-source projects and requires fully automated CI builds from the
    repo. The publisher shown is "SignPath Foundation" [V signpath.org terms].
  - Azure Artifact Signing costs about $9.99/month. **Individuals can use it only in the USA or Canada**
    [V Microsoft code-signing options page].
- **macOS:** arm64 code must carry a signature; the linker signs ad hoc, and you re-sign after `lipo`. Gatekeeper
  checks only quarantined files. Files written by KiCad's PCM (its own download plus wxZip extraction) are probably not
  quarantined [U: test on a Mac, T918/T921]. For "stable", use a Developer ID plus notarization through the Apple
  Developer Program [U price]. A bare binary can be notarized inside a zip, but the ticket can't be stapled to it,
  which means Gatekeeper does an online check [U].
- **Linux:** no signing. PCM verifies `download_sha256` [V pcm_task_manager.cpp].

### 4.7 GitHub Actions matrix (sketch; pin action versions when implementing)

```yaml
name: build
on: { push: { branches: [main, 'kicad/**'] }, pull_request: {}, workflow_dispatch: {} }
jobs:
  build:
    strategy:
      fail-fast: false
      matrix:
        include:
          - { id: linux-x86_64,    runs-on: ubuntu-24.04, container: quay.io/pypa/manylinux_2_28_x86_64 }
          - { id: windows-x86_64,  runs-on: windows-2022 }
          - { id: macos-universal, runs-on: macos-15 }
    runs-on: ${{ matrix.runs-on }}
    container: ${{ matrix.container }}
    steps:
      - uses: actions/checkout@v5
      - run: pip install "conan>=2,<3" "cmake>=3.24" && conan profile detect
      - run: conan install . -of build -s build_type=Release -s compiler.cppstd=20 --build=missing
             # Windows: -s compiler.runtime=static ; macOS release: universal configure, tests native
      - run: cmake --preset conan-release   # or explicit -DCMAKE_TOOLCHAIN_FILE=…
      - run: cmake --build --preset conan-release -j 4
      - run: ctest --preset conan-release --output-on-failure
      - run: python3 tools/ci/smoke_route.py --router <built binary> --boards smoke --out smoke/   # SES + sha256
      - if: matrix.id == 'linux-x86_64'
        run: python3 tools/ci/check_glibc.py <binary> --max 2.28
      - uses: actions/upload-artifact@v4
        with: { name: router-${{ matrix.id }}, path: [<binary>, smoke/] }
  determinism:      # T919: compare smoke SES sha256 across the three OS (and -mt 1 vs -mt 4)
    needs: build
  release:          # T920: on tag v*: package 6 zips, sha256/size/install_size, draft GitHub Release, metadata snippet
    if: startsWith(github.ref, 'refs/tags/v')
    needs: [build, determinism]
```

Windows jobs need the MSVC developer environment (a Visual Studio generator, or an msvc-dev-cmd step for Ninja). The
plugin's pytest suite runs in the Linux job.

### 4.8 Cross-platform determinism (T919)

1. Run the smoke set on every OS and compare SES SHA-256.
2. On a mismatch, use the existing trace-diff tooling between two C++ builds to find the first divergence.
3. Likely fixes, all of which are Java-parity fixes:
   - `std::stable_sort` where Java sorts stably (start with `BoardHistory`, then `Simplex::get_instance`);
   - pointer-keyed sets such as `std::set<Pin*>` and `std::set<const ItemSet*>` (`NetIncompletes.cpp:140`);
   - C math library calls;
   - FMA contraction.
4. Also check that `-mt 1` and `-mt 4` give the same SES on each OS (T423 claims they do).

---

## 5. Plugin work

### 5.1 Files of the official plugin: keep, change, delete

| Upstream file | Lines | Action | Notes |
|---|---|---|---|
| `metadata.json` | 33 | **Rewrite** | new identifier, name and author; no "official"; CI fills in the version entries |
| `plugins/__init__.py` | 1 | Keep | SWIG flavour only |
| `plugins/plugin.py` | 1241 | **Change** → `action_swig.py` (about 300) | keep the ActionPlugin skeleton, dialog flow and refresh; delete the JSON/IPC/API branches, Java checks and `_apply_result_to_kicad` |
| `plugins/router_dsn.py` | 294 | **Change** | keep the export/import fallbacks and the DSN sanitizer; native command instead of `java -jar`; always use a temp dir; fix the `Path` import; backup before import |
| `plugins/process_utils.py` | 649 | **Change** → `dialogs_wx.py` + `runner.py` | keep `ProcessDialog`/`StatusIndicator`; `ProcessThread` moves into the toolkit-free `runner.py` with stop file, kill, UTF-8 decoding and protocol parsing; drop `LogTailer` |
| `plugins/gui_helpers.py` | 115 | Keep | `wx_safe_invoke`, `wx_show_error`, `has_pcbnew_api` |
| `plugins/config.py` | 166 | **Change** (about 60) | keep the cache and log directory helpers under the new name; delete the API, JRE and JSON constants |
| `plugins/router_ipc.py` | 424 | **Delete** | move `sanitize_ses_file` to `ses_utils.py` |
| `plugins/ipc_entry.py` | 483 | **Rewrite** (about 250) | KiCad 11 flow (§5.6); keep the console hiding, logging setup and excepthook |
| `plugins/ipc_dialog.py` | 520 | **Change** → `dialogs_tk.py` | keep the Tk dialog; runner callbacks instead of `LogTailer`; separate Stop and Cancel buttons |
| `plugins/ipc_bridge/` (reader 672, writer 256, `standalone_runner` 137) | | **Delete** | the JSON board path is not used |
| `plugins/board_json_helpers.py` | 761 | **Delete** | |
| `plugins/router_json_api.py` | 441 | **Delete** | |
| `plugins/api_client.py` | 385 | **Delete** | |
| `plugins/java_utils.py` | 283 | **Delete** | the OS/arch detection idea moves to `binary.py` |
| `plugins/jar/freerouting-2.5.0.jar` | 64.6 MB | **Delete** | |
| `plugins/plugin.ini` | | **Delete** | replaced by `settings.json` |
| `plugins/plugin.json` | 19 | **Change** | IPC flavour only; actions "Autoroute" and "Stop autoroute" |
| `plugins/requirements.txt` | 1 | **Change** | IPC flavour only: `kicad-python>=<first release with the 11.0 protos>` [U] |
| `plugins/res/plugin.fbp` | | Delete | wxFormBuilder project; the dialogs are hand-written |
| `plugins/make_link.sh` | | Replace | development install script for both flavours |
| `plugins/icon_24x24.png`, `resources/icon.png` | | **Replace** | Freerouting branding (§7) |

New files: `runner.py`, `binary.py`, `ses_utils.py`, `settings.py`, `tests/`, `tools/package_pcm.py`.

### 5.2 Where the plugin lives

Recommended: in this repo as `integrations/kicad/`, with sources and tests there and CI assembling the zips. That
version-locks the plugin with the router protocol and gives one CI and one release. The alternative is a separate
repo (§9.2).

### 5.3 Picking the bundled binary

```python
def find_router(plugin_dir: Path) -> Path:
    system = {"Windows": "windows", "Darwin": "macos", "Linux": "linux"}[platform.system()]
    machine = platform.machine().lower()
    arch = {"amd64": "x86_64", "x86_64": "x86_64", "arm64": "aarch64", "aarch64": "aarch64"}.get(machine, machine)
    names = ["macos-universal"] if system == "macos" else [f"{system}-{arch}"]
    if system == "windows" and arch == "aarch64":
        names.append("windows-x86_64")               # x64 emulation on Windows 11 ARM
    exe = "<router>.exe" if system == "windows" else "<router>"
    for name in names:
        path = plugin_dir / "bin" / name / exe
        if path.is_file():
            if system != "windows":
                path.chmod(path.stat().st_mode | 0o111)   # KiCad 8/9 PCM drops the exec bit [V]
            return path
    raise RouterMissing(system, arch)
```

An environment variable (`<ID>_ROUTER`) overrides the path for development, for example to point at `build/freerouting`.

### 5.4 Settings UI

| Setting | Default | Maps to |
|---|---|---|
| Max router passes | 0 = until stagnation (router default) | `-mp` |
| Optimize after routing | on (router default) | `--router.optimizer.enabled` |
| Optimizer threads | cores − 1 (router default) | `-mt` |
| Time limit | 10 min (decision §9.2) | `--router.job_timeout` |
| Ignore net classes | none. The list comes from the exported DSN's `(class …)` entries, with `kicad_default` shown as "Default" | `--router.autorouter.ignore_net_classes` (T907) |
| Refill zones after import | on | plugin: `ZONE_FILLER` in SWIG [U API], `RefillZones` in IPC |
| Back up the board before import (SWIG only) | on | plugin, because KiCad clears undo |
| Keep run files | off | plugin |

The DSN is exported first (it's fast), so the settings dialog can list the board's real net classes. Settings persist
as JSON in the platform config directory, never inside the package directory, so PCM updates don't wipe them.

### 5.5 First-run checks (every run, cached per binary hash)

1. The binary exists for this OS and arch; on POSIX, set the executable bit.
2. On macOS, detect a `com.apple.quarantine` attribute; if the launch fails, show instructions rather than removing it
   silently.
3. `<router> --version` answers within 10 s with `protocol=1`. Map failures to a reason: `ENOEXEC` or Windows error
   193/216 means the wrong architecture; "GLIBC_2.xx not found" on stderr means the distribution is too old; access
   denied or a kill means AV or Gatekeeper.
4. The temp directory is writable and has more than 50 MB free.
5. KiCad side:
   - SWIG flavour: `hasattr(pcbnew, "ExportSpecctraDSN")`.
   - IPC flavour: kicad-python connects, KiCad is ≥ 11.0, a board is open, and the API server is enabled (PCM prompts
     for that at install time [V pcm.cpp]).
6. The board has unsaved changes (SWIG): explain that the import can't be undone and offer the backup.

### 5.6 Run flows

**SWIG flavour (KiCad 9 and 10):**
1. Create the run directory.
2. `ExportSpecctraDSN(path)`, falling back to `(board, path)`; apply the name mapping (T925).
3. Settings dialog.
4. Run the router from the runner with the wx progress dialog.
5. On `RESULT`, sanitize the SES and undo the name mapping.
6. Back up the board (optional).
7. `ImportSpecctraSES(path)`, falling back to `(board, path)`; `Refresh()`; refill zones (optional).
8. Summary dialog.

**IPC flavour (KiCad 11+):**
1. `KiCad()`, then `get_board()`.
2. `RunBoardJobExportSpecctraDsn(output_path=<run>/board.dsn)` and check that `RunJobResponse.status == JS_SUCCESS`.
3. Tk settings and progress dialog; if Tk is missing (Linux without python3-tk), run headless with defaults and offer
   the "Stop autoroute" action.
4. Run the router.
5. Sanitize the SES.
6. `ImportSpecctraSession(board, session_path=<absolute>)`. KiCad pushes it as one undo step labelled "Imported Specctra
   session via API" [V api_handler_pcb.cpp].
7. `RefillZones` (optional).
8. Show `report` and `skipped_count`.

The second action, "Stop autoroute", writes the STOP file of the active run. Its location is
`<tmp>/<id>/active/<hash of board path>.stop`, so the action works from a separate process.

---

## 6. Packaging and release

### 6.1 Package layout

Each release produces 6 zips: {swig, ipc} × {linux, windows, macos}. Every zip has this layout:

```
metadata.json                 # no download_* fields inside the archive [V addons docs]
plugins/
  __init__.py                 # swig zips only
  plugin.json requirements.txt ipc_entry.py dialogs_tk.py      # ipc zips only
  action_swig.py router_dsn.py dialogs_wx.py gui_helpers.py   # swig zips only
  runner.py binary.py ses_utils.py settings.py config.py icon_24x24.png
  bin/<os-arch>/<router>[.exe]   # linux zip: linux-x86_64 (+ linux-aarch64); macos: macos-universal; windows: windows-x86_64
  LICENSE NOTICE THIRD_PARTY_NOTICES SOURCE.txt
resources/icon.png            # 64x64
```

PCM installs this into `<3rdparty>/plugins/<id with . → _>/` [V], and the nested `bin/…` path is allowed. In the
archive, set the Unix mode of the binary to 0755: KiCad 10+ applies it, and the plugin covers 8 and 9.

### 6.2 `metadata.json` (submitted form, sketch)

```json
{
  "$schema": "https://go.kicad.org/pcm/schemas/v1",
  "name": "<Product name> autorouter",
  "description": "Native C++ autorouter based on Freerouting 2.1 (DSN/SES). No Java needed.",
  "description_full": "…Not affiliated with or endorsed by the Freerouting project…",
  "identifier": "<id, e.g. io.github.anwerammar9.<name>>",
  "type": "plugin",
  "author": { "name": "<you>", "contact": { "web": "https://github.com/anwerammar9/freerouting_cpp" } },
  "license": "GPL-3.0",
  "resources": { "Source": "https://github.com/anwerammar9/freerouting_cpp" },
  "versions": [
    { "version": "0.1.0", "status": "testing", "kicad_version": "9.0", "kicad_version_max": "10.99",
      "platforms": ["windows"], "download_url": "https://github.com/…/releases/download/v0.1.0/<id>-0.1.0-swig-windows.zip",
      "download_sha256": "…", "download_size": 0, "install_size": 0 },
    { "version": "0.1.0", "status": "testing", "kicad_version": "11.0", "runtime": "ipc",
      "platforms": ["windows"], "download_url": "…-ipc-windows.zip", "download_sha256": "…",
      "download_size": 0, "install_size": 0 }
  ]
}
```

That's two entries per OS (6 in total). The schema constraints are [V pcm.v1.schema.json]:
- identifier: `^[a-zA-Z][-a-zA-Z0-9.]{0,98}[a-zA-Z0-9]$`;
- version: `^\d{1,4}(\.\d{1,4}(\.\d{1,6})?)?$`;
- `platforms` ∈ {windows, macos, linux}; `runtime` ∈ {swig, ipc};
- `license` must be one of the listed SPDX-style strings (`GPL-3.0` is listed).

### 6.3 Versioning

- One numeric `MAJOR.MINOR.PATCH` for the package. The schema allows no `-beta`, so maturity goes in `status`
  (development → testing → stable).
- The router reports the same version from `--version`, along with the git SHA and `protocol`. The plugin refuses a
  router whose protocol differs from its own.
- Start at 0.1.0 (α/β) and go to 1.0.0 when the stable gate passes.
- If the metadata CI rejects duplicate version strings across flavour/OS entries [U, T924], use separate identifiers
  per flavour.

### 6.4 Size

The stripped Linux binary is 5.1 MB today; expect about 10 MB for the macOS universal binary. That means zips of about
2–5 MB and `install_size` of about 6–11 MB. The addons docs set no size limit, and upstream's 60 MB package is already
in the repository [V addons docs; upstream zips].

### 6.5 Distribution channels and submission

1. **GitHub Releases, always:** the zips, `SHA256SUMS`, and the source tarball for the tag.
2. **Our own PCM repository (recommended baseline, T929):** `repository.json` (required: `name` and `packages{url,
   update_timestamp}`, plus optional `sha256`, `resources` and `maintainer`) and `packages.json`, generated by the
   release job and served from GitHub Pages [V schema]. Users add the URL under PCM's repository management [U exact UI
   label].
3. **The official KiCad repository:** a merge request to `gitlab.com/kicad/addons/metadata` that adds
   `packages/<id>/metadata.json` (plus an optional icon). Requirements [V addons docs]: `download_url` points at public
   GitHub release assets, `download_sha256` is required, the source is hosted publicly, and the license is open source
   and GPL-compatible. Don't send merge requests to `addons/repository`; it's generated.
   - **Blocker:** a maintainer wrote "We most likely will not be approving executables in our repo"
     (marekr, 2026-09-14) [V forum].
   - So **ask first (T902)**, with plugins@kicad.org or a draft merge request explaining: GPLv3, built by CI from a
     public tag, signed, SHA-256-pinned.
   - If bundled binaries are refused, ask whether a package that downloads the pinned, SHA-256-checked binary from
     GitHub Releases on first run is acceptable [U].

### 6.6 Update flow

1. Tag `vX.Y.Z`. CI builds, tests and packages, signs when T930 is in place, and creates a **draft** release.
2. Smoke-test by hand on the 3 OS (MANUAL_TEST.md).
3. Publish the release. The job then updates `packages.json` in our repository and, if accepted, prepares the merge
   request to the KiCad metadata repo.

Settings live outside the package directory, so updates keep them; `keep_on_update` isn't needed. Old version entries
stay in the metadata for older KiCad releases.

---

## 7. Licensing

- **Freerouting** is GPLv3: upstream's top-level `LICENSE` is the GPLv3 text, and the Java 2.1.0 tree has no per-file
  headers [V]. Upstream doesn't say "or later" anywhere I found, so treat it as **GPL-3.0-only** unless upstream
  confirms otherwise. PCM `license: "GPL-3.0"`.
- **The C++ port** is a translation, which makes it a derivative work, so the whole program is GPLv3. Add:
  - `LICENSE` (verbatim GPLv3);
  - `NOTICE`: "derived from Freerouting 2.1.0 (https://github.com/freerouting/freerouting), © the Freerouting
    contributors; translated to C++ by <you>, 2026", plus a list of significant changes, including the C++-only CLI
    extensions;
  - SPDX headers or at least that top-level notice. GPLv3 §5(a) requires prominent notices that you modified the work,
    with a relevant date.
- **Binaries in PCM zips** fall under GPLv3 §6:
  - every zip carries `LICENSE`, `NOTICE` and `SOURCE.txt` (repo URL plus the exact tag and commit);
  - the tagged source stays downloadable for as long as the binary is offered (§6(d));
  - the Corresponding Source includes the build scripts: CMake files, `conanfile.txt` and the CI workflow.
- **Third-party code:**
  - Boost (BSL-1.0, header-only, compiled in): no notice is required for binaries, but list it in
    `THIRD_PARTY_NOTICES`;
  - static libstdc++: GCC Runtime Library Exception;
  - MSVC static CRT: redistributable under the Visual Studio license [U exact terms];
  - GoogleTest: not shipped;
  - kicad-python (MIT [V wheel metadata]): installed by KiCad into the venv, not shipped by us.
- **The plugin** is a fork of upstream's plugin (GPL-3.0 per its metadata), so it stays GPL-3.0. Keep upstream's
  attribution in `NOTICE`.
- **KiCad** is a separate program. Talking to it over IPC or a subprocess creates no licensing link, and a GPLv3 SWIG
  plugin running inside KiCad (GPL-3.0-or-later) is compatible.
- **Name and branding:**
  - don't use "Freerouting" as the product name, no Freerouting logo or icons, no `app.freerouting.*` identifier, and
    never the word "official";
  - the description can say factually "based on Freerouting 2.1 (GPLv3); not affiliated with or endorsed by the
    Freerouting project";
  - "SPECCTRA is a registered trademark of Cadence" (stated in the Cadence reference document in upstream's `docs/`
    [V]), so use "Specctra DSN/SES" only as format names;
  - say "for KiCad" rather than naming the product "KiCad …" [U KiCad trademark policy];
  - as a courtesy, tell upstream's maintainer before the public β (§9.2).

---

## 8. Phased task list

### 8.0 Running these next to the parity loop

- **Use a separate worktree, for example `git worktree add ../freerouting_cpp-kicad -b kicad/plugin`.**
  `loop_migration.sh` commits everything under `COMMIT_PATHS`, and its rollback runs `git reset --hard HEAD` and
  `git clean -fdq -- src tests tools docs`, which would destroy unrelated work in the same tree.
- **Keep the M9 tasks in their own queue file** (`SOURCE_OF_TRUTH/TASKS_M9.md`). T900 teaches the loop a
  `--tasks-file` option and a `- kind:` line, so router (`kind: router`) tasks keep the Java-port prompt, while
  `plugin`, `build`, `data` and `docs` tasks get a prompt without the Java rules, plus a pytest gate. `manual` tasks are
  never picked by the loop.
- **`parallel: yes`** means the task doesn't touch files that the T611\* parity work edits, so it can run in the
  other worktree at the same time. **`parallel: partly`** touches a few hook points in the routing pipeline: expect
  small merge conflicts. **`parallel: no`** changes routing or stop semantics: run it between parity sessions and
  re-run the oracle tests afterwards.

### 8.1 Milestones

| Milestone (your name) | Tasks | Exit criterion |
|---|---|---|
| **M9.0 prep** (start now) | T900–T902 | loop can run plugin tasks; name chosen; KiCad asked about binaries |
| **M9.1 = your M0**: Linux prototype, SWIG/DSN | T903–T912 | α gate items run on Linux with KiCad 9 and 10 (manual checklist) |
| **M9.2 = your M1**: Windows (and macOS) binaries + CI | T913–T921 | 3-OS CI green; Windows manual checklist passes; installable zips from a test tag |
| **M9.3 = your M2**: KiCad 11 IPC flavour | T922–T924 | IPC flavour routes and undoes on a 10.99 nightly; both flavours package under one identifier |
| **M9.4 = your M3**: readiness + PCM release | T925–T933 | β gate passed → `testing` release; stable gate → 1.0.0 |

### 8.2 Tasks (TASKS.md format)

```
## Phase 9 — KiCad plugin on the native router (spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md)

### M9.0 prep

- [ ] T900 | deps: - | Loop support for non-port tasks (tasks file option, kind line, commit paths, pytest gate)
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§8.0)
  - files: loop_migration.sh
  - what: add `--tasks-file` (default SOURCE_OF_TRUTH/TASKS.md); add `integrations .github cmake conanfile.txt
    .gitignore` to COMMIT_PATHS and to the rollback clean list; read an optional `- kind:` line: `router` keeps today's
    prompt, `plugin|build|data|docs` get a prompt without the Java-port rules and an extra gate
    `python3 -m pytest -q integrations/kicad/tests` when that directory exists, `manual` is never picked; resolve deps
    against both queue files (M9 tasks may depend on T611i/T611f in TASKS.md).
  - done when: `./loop_migration.sh --dry-run --tasks-file SOURCE_OF_TRUTH/TASKS_M9.md` shows T903's prompt with the
    router rules and T908's without them; a dry run on TASKS.md is unchanged.
  - kind: build · parallel: yes (edit while the loop is stopped) · model: S
- [ ] T901 | deps: - | Name, identifier, licence files and notices
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§7, §9.2)
  - files: LICENSE (GPLv3 verbatim), NOTICE, THIRD_PARTY_NOTICES, README section; integrations/kicad/{LICENSE,NOTICE}
  - what: needs your decisions on the product name, identifier and GPL-3.0-only vs -or-later; write the files; add the
    "not affiliated" sentence; commission or draw new 24x24 and 64x64 icons.
  - done when: files exist; `grep -ri freerouting` in the plugin's user-visible strings shows only the factual "based
    on Freerouting" phrase.
  - kind: docs · parallel: yes · model: S
- [ ] T902 | deps: - | Ask the KiCad team whether bundled native binaries are acceptable in the official PCM repo
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§6.5)
  - what: email plugins@kicad.org or open a draft MR on gitlab.com/kicad/addons/metadata describing the package (GPLv3,
    CI-built from a public tag, signed, sha256-pinned, ~2–6 MB per OS); ask about the first-run-download alternative too.
  - done when: the answer is recorded in §6.5 of the spec.
  - kind: manual · parallel: yes

### M9.1 — Linux prototype, SWIG/DSN path (your M0)

- [ ] T903 | deps: - | Router: `--version` handshake and top-level error capture
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§2.2, §2.5)
  - cpp: src/cli/BuildInfo.{h,cpp,_test.cpp} (new), src/Freerouting.cpp, CMakeLists.txt (git sha via configure_file)
  - what: `--version` prints `<router> <semver> git=<sha> base=freerouting-2.1.0 protocol=1 os=<os> arch=<arch>`, exits
    0, parsed before GlobalSettings like `--dump-board-counts`; wrap InitializeCLI/InitializeDRC in try/catch that logs
    the exception and returns 1 (today an exception from pipeline->run() aborts).
  - done when: gtest for the line format and for the exception path; `build/freerouting --version` exits 0; md5 of the
    SES of the 6 smoke boards unchanged; ctest and run_tests green.
  - kind: router · parallel: yes · model: S
- [ ] T904 | deps: T903 | Router: machine-readable progress protocol v1 (`--progress=v1`)
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§2.3)
  - cpp: src/cli/ProgressReporter.{h,cpp,_test.cpp} (new); hooks in src/autoroute/AutorouteBatchLoop.cpp (after each
    pass; fanout status callback), src/autoroute/AutoroutePassRunner.cpp (rate-limited item heartbeat),
    src/autoroute/BatchOptimizer.cpp (per optimizer pass), src/autoroute/RoutingPipeline.cpp (stages),
    src/Freerouting.cpp (load/write/RESULT/ERROR); src/logger/FRLogger.cpp (fwrite with explicit length)
  - what: PROGRESS/RESULT/ERROR lines exactly as in §2.3, ASCII only, flushed per line, only when the flag is given;
    BatchAutorouter instances created by the optimizer never emit `stage=route`. C++ extension, no Java counterpart.
  - done when: gtests for formatting/escaping and for the event sequence on Issue026 (fanout → route → optimize →
    RESULT status=complete incomplete=0); SES byte-identical with and without the flag; a pipe reader receives the
    first PROGRESS line before the process ends.
  - kind: router · parallel: partly (hook lines in AutorouteBatchLoop/BatchOptimizer) · model: S
- [ ] T905 | deps: T904 | Router: graceful stop with Java StoppableThread semantics, stop file, stdin EOF, atomic SES
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§2.4)
  - java: core/StoppableThread.java (StopRequestState NONE/AUTO_ROUTER_ONLY/ALL); autoroute/pipeline/
    AutorouteBatchLoop.java:303,322,358,365,521 (requestStopAutoRouter); autoroute/pipeline/RoutingPipeline.java:122
  - cpp: src/core/JobStopControl.{h,cpp,_test.cpp} (new, atomic, implements datastructures::Stoppable; reuse
    src/core/StopRequestState.h); src/autoroute/AutorouteBatchLoop.cpp (request_stop → request_stop_auto_router, loop
    condition → is_stop_auto_router_requested), BatchAutorouter/RoutingPipeline wiring, src/Freerouting.cpp (watcher
    thread for --stop-file / --stop-on-stdin-eof; write `<ses>.tmp` then rename; RESULT status=stopped)
  - what: a stop finishes the current item, restores the best board (existing final restore), writes the SES; a max-pass
    or stagnation end still runs the optimizer (AUTO_ROUTER_ONLY ≠ ALL), like Java.
  - done when: gtests for the 3-state semantics; CLI test: Issue508 with the stop file created after 20 s exits 0 within
    30 s and the SES reloads through SesReader; Issue026/Issue143/Issue558 SES byte-identical to before when no stop is
    requested; BatchFanoutOracleTest results unchanged.
  - kind: router · parallel: no (changes stop calls in the batch loop) · model: O
- [ ] T906 | deps: T905 | Router: enforce `router.job_timeout` like Java RoutingJobSchedulerActionThread
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§2.4)
  - java: management/jobs/RoutingJobSchedulerActionThread.java:44–92,149–155 (parse timespan, cap 24 h, 1 s monitor,
    requestStop at timeout, 30 s grace, TIMED_OUT, "completed with timeout:")
  - cpp: src/management/JobTimeoutMonitor.{h,cpp,_test.cpp} (new), src/Freerouting.cpp; reuse src/datastructures/Timespan.*
  - done when: `--router.job_timeout=00:00:20` on Issue508 exits 0 with an SES and `RESULT status=timed_out` within 50 s;
    gtest for Java's exit-code rule (TIMED_OUT with output = 0); default (12:00:00) runs unchanged.
  - kind: router · parallel: yes · model: S
- [ ] T907 | deps: - | Router: apply `autorouter.ignore_net_classes` (Java 2.5 forward port)
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§1.1 finding 10, §5.4)
  - java: 2.1 autoroute/pipeline/BatchAutorouter.java:385 and board/model/items/Item.java:1290 (hasIgnoredNets);
    2.5 settings/RouterSettings.java applyNetClassExclusions (upstream repo; 2.1's headless CLI never applied `-inc`)
  - cpp: src/board/Item.{h,cpp} (has_ignored_nets), src/autoroute/BatchAutorouter.cpp (item filter),
    src/management/HeadlessBoardManager.cpp (apply after load); check that the generic setter accepts a list
  - what: documented forward port (`// Java 2.5 parity; absent from the 2.1 headless path`); case-insensitive names.
  - done when: gtest: Issue026 with one class ignored leaves those nets unrouted; with an empty list the SES is unchanged.
  - kind: router · parallel: partly (BatchAutorouter.cpp) · model: S
- [ ] T908 | deps: T903 | Plugin fork: SWIG flavour skeleton calling the native router (Linux)
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§5.1, §5.2, §5.3, §5.6)
  - files: integrations/kicad/ (fork of upstream plugins/ per §5.1; new runner.py, binary.py, ses_utils.py, settings.py,
    action_swig.py; tests/)
  - what: export DSN into a temp run dir; run the router (`<ID>_ROUTER` env override for build/freerouting); sanitize the
    SES; import; refresh; log to the platform log dir; delete Java/API/JSON/IPC-bridge files and the jar.
  - done when: installed via the dev script into KiCad 10 on Linux, a KiCad demo board routes and imports; pytest for
    ses_utils, binary selection and command building passes.
  - kind: plugin · parallel: yes · model: S
- [ ] T909 | deps: T905,T908 | Plugin: progress dialog on protocol v1, Stop vs Cancel, error and crash reporting
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§2.3–§2.6)
  - what: protocol parser in runner.py (toolkit-free); wx dialog with stage, pass, incomplete, elapsed; Stop and Cancel
    per §2.4; Popen with utf-8, CREATE_NO_WINDOW / start_new_session, stdin pipe + --stop-on-stdin-eof; exit-code and
    crash classification per §2.5; failed runs moved to <cache>/runs.
  - done when: pytest with a fake router script (prints protocol lines, honours the stop file) covers stop, cancel,
    crash and malformed lines; manual: Cancel on Issue508 returns within 6 s, Stop imports a board.
  - kind: plugin · parallel: yes · model: S
- [ ] T910 | deps: T908 | Plugin: settings dialog, persistence, first-run checks
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§5.4, §5.5)
  - what: settings per §5.4 stored as JSON in the platform config dir; net-class list from the exported DSN;
    first-run checks per §5.5 with categorised messages.
  - done when: pytest for settings round trip, CLI mapping and handshake classification; manual check with a
    non-executable binary and a wrong-architecture binary.
  - kind: plugin · parallel: yes · model: S
- [ ] T911 | deps: T909 | Plugin: backup before import, zone refill, result summary
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§1.3 notes, §5.6)
  - what: SWIG import clears KiCad's undo list (specctra_import.cpp ClearUndoRedoList), so write
    `<board>-pre-autoroute.kicad_pcb` first (check that pcbnew.SaveBoard does not retarget the open board); refill zones
    after import (check the ZONE_FILLER API on 9 and 10); summary dialog (status, unrouted, time, log link).
  - kind: plugin · parallel: yes · model: S
- [ ] T912 | deps: T909,T910,T911 | M9.1 exit: manual end-to-end on Linux with KiCad 9.0.x and 10.0.x
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§3.1 α)
  - what: write docs/kicad_plugin/MANUAL_TEST.md (dev install and "install from file"; 4 boards; Stop/Cancel; path with
    spaces and non-ASCII characters; KiCad DRC before/after); run it on both KiCad versions; file tasks for problems.
  - kind: manual · parallel: yes

### M9.2 — Windows and macOS binaries, CI (your M1)

- [ ] T913 | deps: - | CMake portability: per-compiler options, LINK_GROUP helper, presets out of git
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§4.1)
  - files: CMakeLists.txt, tests/CMakeLists.txt, tests/data/CMakeLists.txt, src/*/CMakeLists.txt,
    cmake/FrCompilerOptions.cmake (new), .gitignore (CMakePresets.json, CMakeUserPresets.json)
  - done when: GCC build + ctest unchanged on Linux and smoke SES md5 identical; configure succeeds with clang++ on
    Linux; RESCAN used only where CMake supports it; cmake_minimum_required(3.24).
  - kind: build · parallel: yes (CMake files only; re-run the loop's configure afterwards) · model: S
- [ ] T914 | deps: T913 | Source portability for MSVC, Clang and libc++
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§4.1)
  - cpp: src/datastructures/Timespan.cpp; src/board/ComponentOutline.cpp, src/board/ObstacleArea.cpp,
    src/core/scoring/BoardStatistics.cpp (std::numbers::pi); src/drc/DrcReport.cpp, src/drc/DrcSummaryResponse.cpp;
    missing `override`s; src/autoroute/PerformanceProfiler.*; src/autoroute/AutorouteRuntimeMetrics.cpp;
    src/Freerouting.cpp; src/settings/AppPaths.cpp; Windows UTF-8 manifest
  - done when: clang++ build of all targets and ctest green on Linux; GCC smoke SES md5 unchanged; no `__builtin_`,
    `M_PI` or `/proc` outside guarded blocks.
  - kind: router · parallel: partly (many mechanical edits; do it in a quiet window between parity tasks) · model: S
- [ ] T915 | deps: T914 | Large explicit thread stacks for the pipeline and the optimizer pool
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§1.1 finding 13, §4.1)
  - cpp: small thread helper (src/datastructures or src/core), src/Freerouting.cpp, src/autoroute/BatchOptimizer.cpp
    (WorkerThreadPool); MSVC /STACK
  - done when: Issue015-StackOverflow.dsn, Issue199-StackOverflow, Issue187 and Issue190 load and route on Linux under
    `ulimit -s 1024` (simulates Windows) without a crash; results unchanged.
  - kind: router · parallel: no (BatchOptimizer thread pool) · model: O
- [ ] T916 | deps: T914 | GitHub Actions: Windows MSVC build and ctest
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§4.2, §4.7)
  - files: .github/workflows/build.yml, conan profile with static runtime; Windows-only test fixes
  - done when: windows-2022 job green (build + ctest incl. AllTests); the artifact runs Issue026 on your Windows 11
    machine and writes an SES.
  - kind: build · parallel: yes · model: S
- [ ] T917 | deps: T913 | GitHub Actions: Linux release build in manylinux_2_28
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§4.4, §4.5, §4.7)
  - done when: job green; CI asserts the highest GLIBC symbol ≤ 2.28; the binary routes the smoke set in an Ubuntu
    22.04 container.
  - kind: build · parallel: yes · model: S
- [ ] T918 | deps: T914 | GitHub Actions: macOS universal build and arm64 tests
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§4.3, §4.7)
  - done when: job green; `lipo -archs` = "x86_64 arm64"; ctest on arm64; smoke route in both slices (Rosetta or
    macos-15-intel).
  - kind: build · parallel: yes · model: S
- [ ] T919 | deps: T916,T917,T918 | Cross-platform determinism: identical SES on Linux, Windows and macOS
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§4.8)
  - what: CI job compares smoke SES sha256 across OS and -mt 1 vs -mt 4; on a mismatch find the first divergence with
    the trace diff and fix it the Java way (std::stable_sort where Java sorts are stable — BoardHistory and
    Simplex::get_instance first; pointer-keyed sets; libm; FMA).
  - done when: identical SES across OS for the smoke set, or each remaining difference explained in
    docs/kicad_plugin/PLATFORMS.md and accepted.
  - kind: router · parallel: no (fixes touch routing code) · model: O
- [ ] T920 | deps: T916,T917,T918,T908 | Packaging script and release workflow (unsigned)
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§6.1–§6.3, §6.6)
  - files: integrations/kicad/tools/package_pcm.py, .github/workflows/release.yml
  - what: on tag v*: build, test, assemble the 6 zips (binary mode 0755 in the archive), compute sha256 /
    download_size / install_size, write the versions JSON, attach everything plus source to a draft GitHub Release.
  - done when: a test tag produces 6 zips that install with PCM "Install from file" on Linux and Windows.
  - kind: build · parallel: yes · model: S
- [ ] T921 | deps: T920,T909 | M9.2 exit: manual test on Windows 11 (KiCad 9 and 10); macOS if hardware is available
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§2.4, §4.6)
  - what: MANUAL_TEST.md on Windows: no console window, Stop/Cancel/kill, paths with spaces and a non-ASCII user name,
    Defender behaviour, update and uninstall; on macOS: Gatekeeper/quarantine behaviour of a PCM install.
  - kind: manual · parallel: yes

### M9.3 — KiCad 11 IPC flavour (your M2)

- [ ] T922 | deps: T909,T910 | IPC flavour: plugin.json + ipc_entry.py on a KiCad 11 nightly
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§1.3, §5.6)
  - what: kicad-python connection; DSN through RunBoardJobExportSpecctraDsn (kipy wrapper if released, else a minimal
    raw protobuf call with vendored message definitions); runner + Tk dialog (dialogs_tk.py from upstream
    ipc_dialog.py); ImportSpecctraSession (+ optional RefillZones); second action "Stop autoroute"; headless fallback
    without Tk.
  - done when: on a 10.99 nightly a demo board routes, Ctrl+Z restores the unrouted board, and the Stop action works
    without Tk.
  - kind: plugin · parallel: yes · model: S
- [ ] T923 | deps: T922 | KiCad 11 behaviour checks
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§1.3)
  - what: verify and document: does the DSN job export unsaved edits (else SaveDocument first or warn); report and
    skipped_count handling; venv creation with python.org 3.12 on Windows; tkinter on common Linux distros; the API
    enable prompt; which kicad-python version carries the 11.0 protos.
  - kind: manual · parallel: yes
- [ ] T924 | deps: T920,T922 | Package both flavours under one identifier; validate metadata
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§1.4, §6.2, §6.3)
  - what: versions entries per §6.2; validate with jsonschema against pcm.v1 in CI; serve a local repository and check
    that KiCad 10 picks the SWIG zip and the 11 nightly the IPC zip; find out whether duplicate version strings pass the
    addons metadata CI, else switch to separate identifiers.
  - kind: build · parallel: yes · model: S

### M9.4 — readiness and PCM release (your M3)

- [ ] T925 | deps: T908 | Plugin: safe round trip of net/component/pin names through DSN and SES
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§2.7)
  - what: map names the DSN lexer would alter (01_MEMORY gotcha 37) to ASCII aliases in the DSN and back in the SES
    before import; replaces upstream's ΩµΦ stripping.
  - done when: pytest with Cyrillic, Ω, µ and `+` names; a board with such nets imports with every wire on its net.
  - kind: plugin · parallel: yes · model: S
- [ ] T926 | deps: - | Benchmark corpus of real KiCad boards
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§3.3)
  - what: ≥ 15 boards with license/URL/commit in tests/kicad_bench/boards.json; script strips unlocked tracks and vias
    and exports DSN with KiCad 10 (11 nightly later); commit derived DSNs only where the license allows, else fetch on
    demand.
  - done when: corpus manifest + DSNs (or the fetch script) exist; each DSN loads with equal counts in C++
    (`--dump-board-counts`) and Java 2.1 (tools/java_ref/BoardCounts.java).
  - kind: data · parallel: yes · model: S
- [ ] T927 | deps: T926,T905 | Quality harness: route, import into KiCad, KiCad DRC; C++ vs Java 2.1
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§3.4)
  - files: tools/kicad_bench/run.py (reuse tools/bench/ from T801 if it exists)
  - done when: docs/kicad_plugin/QUALITY.md lists, for both routers and every corpus board: unrouted, DRC errors by
    type, dangling items, wall time, peak RSS.
  - kind: build · parallel: yes · model: S
- [ ] T928 | deps: T927,T611i,T906,T919 | Readiness gate review (β; later stable)
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§3.1, §3.2)
  - what: evaluate the gate table; for every failing board file a parity task (first divergence via the trace diff).
  - done when: QUALITY.md records "β: pass".
  - kind: manual · parallel: n/a
- [ ] T929 | deps: T920 | Own PCM repository on GitHub Pages
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§6.5)
  - what: repository.json + packages.json (+ resources) generated by release.yml; document the repository URL.
  - done when: KiCad 10 and an 11 nightly list and install the package from the custom repository.
  - kind: build · parallel: yes · model: S
- [ ] T930 | deps: T920 | Code signing (depends on your decision)
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§4.6)
  - what: Windows: SignPath Foundation or Azure Artifact Signing in release.yml; macOS: Developer ID + notarytool.
  - kind: build · parallel: yes · model: S
- [ ] T931 | deps: T928,T929,T902,T901 | Public β: release with status "testing"; official MR if KiCad allows it
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§6.5, §6.6)
  - kind: manual · parallel: n/a
- [ ] T932 | deps: T931 | User documentation and troubleshooting
  - spec: SOURCE_OF_TRUTH/plans/M9_kicad_plugin.md (§2.6, §4.6, §5.5)
  - what: README for the plugin; troubleshooting for logs, Gatekeeper, AV, Python for KiCad 11, tkinter on Linux, Stop
    vs Cancel, undo behaviour on KiCad 9/10.
  - kind: docs · parallel: yes · model: S
- [ ] T933 | deps: T931,T932,T611f | Stable 1.0.0 once the stable gate (§3.1 S1–S3, incl. T601–T610) passes
  - kind: manual · parallel: n/a
```

### 8.3 Parallel view

| Safe alongside T611\* (once their own deps are done) | Coordinate (hook edits) | Between parity sessions only |
|---|---|---|
| T900–T903, T906, T908–T913, T916–T918, T920–T927, T929, T930, T932 | T904, T907, T914 | T905, T915, T919 |

The critical path to a public β is **T611i** plus **T903 → T904 → T905 → T906** (router contract) plus **T908 → T909**
(plugin) plus **T913 → T914 → T916/T917/T918 → T920** (builds) plus **T926 → T927 → T928** (quality). T902 should start
on day one, because its answer decides the distribution design.

---

## 9. Risks and open questions

### 9.1 Risks, ranked by impact

| # | Risk | Impact | Mitigation |
|---|---|---|---|
| 1 | The official PCM repository refuses bundled executables (marekr, 2026-09-14) | discoverability and trust | ask early (T902); own repository (T929); signing (T930); reproducible CI builds from public tags |
| 2 | Router quality below Java on real boards (Issue034, Issue508 runtime, unknown KiCad 10 boards) | bad first impression; bug reports that are really parity gaps | the gate (§3); `testing` status; time limit plus Stop always produce an SES; quality table published |
| 3 | KiCad 11 changes: the Specctra API is new on master, kicad-python lacks it, Windows Python isn't bundled, venv problems reported on nightlies | IPC flavour late or broken at the 11.0 release | the SWIG flavour remains the main product until 11.0; T923 checks; fallback to `kicad-cli pcb export specctra`; vendored protos |
| 4 | Results differ across platforms (sort ties, libm, FMA, stack sizes) | "works on Linux, fails on Windows" reports that can't be reproduced | T915, T919; CI on all 3 OS; stack-overflow boards in CI |
| 5 | AV false positives, Gatekeeper, Smart App Control | users can't run the router | signing; first-run diagnosis; documentation |
| 6 | SWIG import can't be undone (KiCad clears the undo list) | perceived data loss | backup by default, warning, KiCad 11 path undoable |
| 7 | Non-ASCII names or paths | wrong nets after import, or failure to start | T925 name mapping; UTF-8 manifest; temp dirs outside the project |
| 8 | Maintenance load: 2 flavours × 3 OS × 2 GUI toolkits | slow releases | toolkit-free shared core (`runner.py`, `ses_utils.py`), pytest with a fake router, one CI |
| 9 | Relationship with upstream and naming | conflict, confusion with the official plugin | neutral name, "not affiliated" wording, early contact |
| 10 | Interference with the parity loop (shared files, loop commits and rollbacks) | lost work, parity drift | separate worktree and queue file (§8.0); parity-sensitive tasks scheduled between sessions |

### 9.2 Decisions I need from you

1. **Product name, PCM identifier and icon.** Proposal: identifier `io.github.anwerammar9.<name>`; the name must not be
   "Freerouting".
2. **KiCad versions.** Recommended: 9.0 and 10.x (SWIG) plus 11+ (IPC). Do you also want 8.0?
3. **Where the plugin code lives.** Recommended: this repo under `integrations/kicad/`. The alternative is a separate
   repo forked from upstream.
4. **Distribution.** Our own PCM repository only, or also the official repository? If the official one refuses
   binaries, is a first-run download from GitHub Releases acceptable to you?
5. **Signing budget.** Windows: SignPath Foundation (free; "SignPath Foundation" shown as publisher), Azure Artifact
   Signing (about $9.99/month; individuals only in the US or Canada), or unsigned for β. macOS: Apple Developer
   Program for notarization, or ad hoc only for β.
6. **License line for the port:** GPL-3.0-only or GPL-3.0-or-later. This depends on what upstream grants, so you may
   need to ask upstream.
7. **Cancel UX.** Is "Stop (keep best result)" plus "Cancel (discard)" OK? And is 30 s the right grace period?
8. **Defaults:** a 10-minute time limit, and unlimited passes until stagnation (Java's default)?
9. **Additional architectures in v1:** Linux aarch64? Windows arm64 (x64 emulation works without it)?
10. **C++-only CLI extensions.** May `--version`, `--progress=v1`, `--stop-file` and `--stop-on-stdin-eof` be added
    outside Java parity, isolated in `src/cli/` and proven not to change any SES?
11. **Upstream contact.** Should we tell the Freerouting maintainer before the public β, and should we offer the
    progress protocol upstream as well?

---

## Sources

KiCad documentation and source:
- KiCad SWIG bindings status: https://dev-docs.kicad.org/en/apis-and-binding/pcbnew/
- IPC API for add-on developers: https://dev-docs.kicad.org/en/apis-and-binding/ipc-api/for-addon-developers/
- Add-on packaging and submission: https://dev-docs.kicad.org/en/addons/
- PCM schema: https://gitlab.com/kicad/code/kicad/-/raw/master/kicad/pcm/schemas/pcm.v1.schema.json
- IPC API protos (master): https://gitlab.com/kicad/code/kicad/-/raw/master/api/proto/board/board_commands.proto and
  https://gitlab.com/kicad/code/kicad/-/raw/master/api/proto/board/board_jobs.proto
- API handlers: https://gitlab.com/kicad/code/kicad/-/raw/master/pcbnew/api/api_handler_pcb.cpp
- SWIG helpers per branch: https://gitlab.com/kicad/code/kicad/-/raw/10.0/pcbnew/python/scripting/pcbnew_scripting_helpers.h
  (also 6.0, 7.0, 8.0, 9.0; 404 on master)
- SES import: https://gitlab.com/kicad/code/kicad/-/raw/10.0/pcbnew/specctra_import_export/specctra_import.cpp
- kicad-cli DSN export (master only): https://gitlab.com/kicad/code/kicad/-/raw/master/kicad/cli/command_pcb_export_specctra.cpp
- PCM code: https://gitlab.com/kicad/code/kicad/-/raw/10.0/kicad/pcm/pcm_task_manager.cpp and
  https://gitlab.com/kicad/code/kicad/-/raw/10.0/kicad/pcm/pcm.cpp

KiCad releases and forum:
- KiCad 10.0.0 release: https://www.kicad.org/blog/2026/03/Version-10.0.0-Released/
- Forum, KiCad 10.99 without bundled Python, statement on executables: https://forum.kicad.info/t/kicad-10-99-win-missing-python-exe/71638
- Forum, SWIG migration schedule: https://forum.kicad.info/t/migration-schedule-from-the-old-swig-api-to-the-ipc-api/69437
- kicad-python on PyPI (0.8.0, MIT): https://pypi.org/project/kicad-python/

Build and signing:
- CMake LINK_GROUP features: https://cmake.org/cmake/help/latest/variable/CMAKE_LINK_GROUP_USING_FEATURE.html
- MSVC `/fp` and contractions: https://learn.microsoft.com/en-us/cpp/build/reference/fp-specify-floating-point-behavior
- Windows code-signing options (Artifact Signing eligibility and price): https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/code-signing-options
- SignPath Foundation terms: https://signpath.org/terms
- macOS runner images (secondary sources):
  https://github.blog/changelog/2025-04-10-github-actions-macos-15-and-windows-2025-images-are-now-generally-available,
  https://core.trac.wordpress.org/changeset/61231/branches/5.8/.github/workflows/test-build-processes.yml
