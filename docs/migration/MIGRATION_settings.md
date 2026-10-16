# Settings Module - Migration Status

**Module**: `src/settings/`
**CMake Target**: `freerouting_settings`
**Java Files**: 21 | **C++ Headers**: 20 | **C++ Impls**: 16 | **Tests**: 13

---

## Completed (Fully Migrated)

| Java Class | C++ Header | C++ Impl | Test | Java Lines | Notes |
|------------|-----------|----------|------|-----------|-------|
| RouterSettings | RouterSettings.h | RouterSettings.cpp | RouterSettings_test.cpp | 461 | Router settings |
| GlobalSettings | GlobalSettings.h | GlobalSettings.cpp | GlobalSettings_test.cpp | 467 | Aggregate settings + JSON load/save (T303b) |
| UserProfileSettings / DesignRulesCheckerSettings / FeatureFlagsSettings / StatisticsSettings / UsageAndDiagnosticDataSettings | ProfileSettings.h | ProfileSettings.cpp | - | - | Non-router settings structs (T303b) |
| LoggingSettings | LoggingSettings.h | LoggingSettings.cpp | - | 42 | Console/file logging (T303b) |
| DebugSettings | DebugSettings.h | DebugSettings.cpp | - | 56 | Routing debug knobs, transient (T303b) |
| AppPaths | AppPaths.h | AppPaths.cpp | - | 282 | User-data/config/log paths (T303b) |
| RuntimeEnvironment | RuntimeEnvironment.h | RuntimeEnvironment.cpp | - | 37 | Runtime info, transient |
| SettingsMerger | SettingsMerger.h | SettingsMerger.cpp | SettingsMerger_test.cpp | 199 | Config merge (T303a) |
| Json (helper, no Java class) | Json.h | Json.cpp | Json_test.cpp | - | Hand-rolled JSON value/parser/writer (T303a) |

## Partially Migrated

| Java Class | C++ Header | C++ Impl | Java Lines | What's Missing |
|------------|-----------|----------|-----------|----------------|
| SettingsSource | SettingsSource.h | - | N/A | Concrete sources land in T306 |

## Not Migrated

The non-router settings (`DesignRulesCheckerSettings`, `FeatureFlagsSettings`, `StatisticsSettings`,
`UsageAndDiagnosticDataSettings`, `UserProfileSettings`) now live in `ProfileSettings.{h,cpp}`, and the obsolete
`RouterOptimizerSettings`/`RouterScoringSettings` were replaced in T301 by `OptimizerSettings` /
`RoutingCostSettings`.

### Sources Submodule (Not Migrated)

| Java Class | Java Lines | Priority | Dependencies / Notes |
|------------|-----------|----------|---------------------|
| ApiSettings | N/A | LOW | API settings source |
| CliSettings | 115 | MED | CLI settings parsing |
| DefaultSettings | N/A | MED | Default settings values |
| DsnFileSettings | N/A | MED | DSN file settings |
| EnvironmentVariablesSource | 129 | MED | Env var source |
| GuiSettings | N/A | LOW | GUI settings |
| JsonFileSettings | 76 | MED | JSON file settings |
| RulesFileSettings | N/A | MED | Rules file settings |
| SesFileSettings | N/A | MED | SES file settings |

## Summary

- **Done**: `RouterSettings`, `GlobalSettings` (+ the `ProfileSettings` bundle: user profile / DRC / feature flags /
  statistics / usage+diagnostics), `LoggingSettings`, `DebugSettings`, `AppPaths`, `RuntimeEnvironment`,
  `SettingsMerger`, `Json` (helper).
- **Partial**: `SettingsSource` (interface only).
- **Remaining**: the concrete settings sources and the priority order (`CliSettings`, `DsnFileSettings`,
  `RulesFileSettings`, `JsonFileSettings`, `EnvironmentVariablesSource`, `LegacyRouterSettingsBridge`) — T306.

## T301 — Settings data model (2026-10-11)

- One struct per Java settings class (`AutorouterSettings`, `FanoutSettings`, `OptimizerSettings`,
  `RoutingCostSettings`, `RouterScoreSettings`, `OptimizerScoreSettings`, `LayerSettings`) with `std::optional`
  for every boxed Java field (null = "this source has no opinion"), snake_case of the Java field name, Java field
  order. Nested settings objects in `RouterSettings` are held by value (Java's constructor makes them non-null).
- `copy_fields(src, dst)` per struct = `ReflectionUtil.copyFields`. Java details kept: transient public fields
  (`layers`, per-layer trace cost arrays, optimizer strategies) ARE copied; enums are always counted; primitive /
  String arrays copy when the target is null or the source is non-empty; `LayerSettings[]` merges element-wise into
  a long-enough target, otherwise a fresh array is built. Divergence: Java counts boxed copies by reference
  inequality, C++ by value inequality (same resulting values; only the returned count can differ).
- `SettingsFieldTable.h`: `settings_fields<X>()` lists `{java_name, json_name (@SerializedName), alternates,
  is_transient, get, set}`; `set_field_value(obj, "optimizer.max_passes", "5")` reproduces
  `ReflectionUtil.setFieldValue` (path split at `.:-`, case-insensitive/camel/snake name matching, Java
  `convertValue` parsing, comma-separated values across object arrays). Reuse it for JSON (T303, skip
  `is_transient`), CLI (T304) and env vars (T306).
- `RouterSettings::clone()` is Java clone() and drops `result_json_path` (Java quirk); the C++ copy constructor
  copies everything. Accessors use Java's null fallbacks: `get_via_costs()`/`get_start_ripup_costs()` return 1 when
  unset, `get_automatic_neckdown()` false, `get_run_router()` true, `get_run_optimizer()` false. Code that needs real
  defaults must start from `sources::DefaultSettings::create_settings()` (ported early from
  settings/sources/DefaultSettings.java), exactly like Java's SettingsMerger.
- `BoardStatistics::calculateScore/getMaximumScore/getNormalizedScore` take `RoutingCostSettings` (as in Java) and
  unbox with `.value()` (throws where Java throws NPE).

## T303a — JSON + SettingsMerger (2026-10-14)

- `src/settings/Json.{h,cpp}`: a dependency-free JSON value (project rule "no JSON library"). `Json` is a tagged
  value (`Null/Boolean/Number/String/Array/Object`) with **ordered** object members (a `vector<pair<string,Json>>`,
  not a map) so freerouting.json is written in Java field order. Numbers keep their raw source **text** so an integer
  round-trips without becoming `1.0`; `dump()` is Gson-style two-space pretty output, `compact()` is single-line. The
  parser is recursive-descent with `\uXXXX` decoding incl. UTF-16 surrogate pairs. `JsonParseError` plays the role of
  Gson's `JsonSyntaxException`. `Json_test.cpp`: 10 cases (scalars/escapes/objects/arrays/malformed input/key order/
  number text/pretty/compact/round trip/control-char escaping).
- `SettingsFieldTable.h` now drives JSON (de)serialisation from the same field tables used for CLI/env:
  `JsonValueConverter<T>` (bool/int/long/float/double/String/`vector<T>`/enums-as-constant-names), the field
  factories gained `json_get`/`json_set` (`settings_leaf_field`, `settings_plain_leaf_field`,
  `settings_object_field`, `settings_object_array_field`), and `settings_to_json`/`settings_apply_json` skip
  Java-`transient` and unset/null fields (Gson `serializeNulls=false`) and ignore unknown keys (lenient), exactly like
  Gson. `SettingsFieldTable_test.cpp` gained 3 cases (8 total): a full `DefaultSettings` `RouterSettings` JSON round
  trip whose re-serialised text is byte-identical, transient/unset omission, and unknown+transient key ignore.
- `SettingsMerger` (`settings/SettingsMerger.{h,cpp}`) = Java `SettingsMerger.java`: `add_or_replace_source` replaces a
  source with the same concrete class only (the Java supertype rule is GUI-only and out of scope), `merge()` stable-sorts
  by ascending priority, clones the first non-null source as the base, applies each later source with
  `apply_new_values_from`, and `validate()`s the result. Empty/all-null sources return a bare `RouterSettings`
  (no validate) like Java. `SettingsMerger_test.cpp`: 7 cases.
- Remaining (now `T303b`): `GlobalSettings` JSON load/save. The nested classes in `ProfileSettings.h` still carry
  invented fields (`check_clearances`, `enable_batch_autorouter`, `allow_telemetry`, …) that have no Java counterpart,
  so they must be aligned to the Java `@SerializedName` names before the aggregate can round-trip.

## T303b — GlobalSettings JSON load/save (2026-10-14)

- The nested non-router settings in `ProfileSettings.h` were aligned to the Java classes and their `@SerializedName`
  names (invented fields dropped): `UserProfileSettings` (`id`/`email`/`allow_telemetry`/`allow_contact`),
  `DesignRulesCheckerSettings` (`enabled` transient, `include_warnings`, `include_errors`),
  `FeatureFlagsSettings` (`multi_threading`, `inspection_mode`, `other_menu` with the `otherMenu` alternate,
  `save_jobs`), `StatisticsSettings` (`start_time`/`end_time`/`sessions_total`/`jobs_started`/`jobs_completed`),
  `UsageAndDiagnosticDataSettings` (`disable_analytics`, `track_window_changed`, `track_button_clicked`; the
  `bigquery_service_account_key`/`logger_key` fields are Java-`transient`). `ProfileSettings.cpp` holds their field
  tables, `copy_fields` (Java `ReflectionUtil.copyFields` primitive-default suppression), the `StatisticsSettings`
  timestamp/increment helpers and `UsageAndDiagnosticDataSettings`' random `logger_key`.
- New `LoggingSettings.{h,cpp}` (console + file, JSON names `console`/`file`) and `DebugSettings.{h,cpp}`
  (`enable_detailed_logging`, `single_step_execution`, `trace_insertion_delay`, `filter_by_net`,
  `operation_filters`, plus `is_net_permitted`). `DebugSettings` is Java-`transient`, so it is never written but is
  still handled by `copy_fields`. `AppPaths.{h,cpp}` ports the user-data / data / log / cache path resolution and the
  legacy-temp-directory migration.
- `GlobalSettings` gained the Java field table (in declaration order: `profile`, `router`, `drc`,
  `usage_and_diagnostic_data`, `feature_flags`, `statistics`, `logging`, the transient `debug`, and `version`),
  `copy_fields`, `save_to_file`/`load_from_file`, `load()`, `save_as_json`, `set_default_value` and `set_value`.
  Written with Gson's two-space style, no trailing newline, empty containers as `{}`/`[]`. The GUI, API-server,
  MCP-server and network sections of the Java class are intentionally not modelled: they are ignored on load and not
  written. `load()` returns `nullptr` for a missing or corrupt file (Java throws for the first and returns null for
  the second) and re-saves with the release-safe version when the stored version differs. `save_as_json` stamps
  `get_release_safe_version()` and applies best-effort POSIX owner-only permissions, like Java.
- `SettingsFieldTable.h` gained a plain-`std::vector<T>` `copy_array_field` overload (used by
  `DebugSettings::operation_filters`, whose Java declaration has an initializer so the target is never null).
  `SettingsMerger_test.cpp` got a minor const-correctness cleanup (`clone()` returns a mutable merger).
- `GlobalSettings_test.cpp` (5 cases): (1) `save_to_file` → `load_from_file` round trip with the re-serialised JSON
  byte-identical; (2) a `freerouting.json` written by the Java 2.1.0 jar (with `router.autorouter.max_passes=7`,
  `router.optimizer.max_threads=4`, `router.strict_drc=true`, `router.job_timeout=01:30:00` set through Java's own
  `setDefaultValue`) loads with the same effective router settings, and ignores the unmodelled sections; (3) `load()`
  reads `<user_data_path>/freerouting.json`; (4) `load()` returns null when the file is missing; (5) transient and
  unmodelled fields are omitted from the written file. ctest 1149/1149; run_tests PASSED.
- The CLI call sites in `Freerouting.cpp` were updated to the new API (`user_id` is `std::optional<std::string>`,
  `get_version()` → `set_version()`, and `drc_report_file` now lives on `GlobalSettings`).

## T304 — CLI parity (2026-10-14)

`GlobalSettings::apply_command_line_arguments` is now a faithful port of Java
`GlobalSettings.applyCommandLineArguments` (541-919), including the branch order, which is part of the
contract (`-de` before `-di`/`-do`, `-drc` before `-dr`, `-dl`/`-da`/`-dct` after `-dr`).

- **`-de f1 [f2 ...]`**: `.dsn` input, `.json` input (session when a DSN was already seen), `.ses`
  session, `.rules` rules; a duplicate warns and the last one wins. An argument is only split on `+`
  when it is **not** an existing path and `is_multi_file_concatenation()` accepts it (ported from Java
  `isMultiFileConcatenation` 961-996, with `DE_VALID_EXTENSIONS`), so `board+rev1.dsn` stays one file.
  Java parity: `-de` does **not** switch the autorouter on — `get_run_router()` is true when
  `autorouter.enabled` is null, and a preceding `-drc` therefore keeps the router off.
- **`-do f1 [f2 ...]`**: the first file is `initial_output_file`, the rest go to
  `additional_output_files` (`DO_VALID_EXTENSIONS` for the `+` form).
- **`-dr file`**: rules file. **`-drc [report]`**: `autorouter.enabled = false`,
  `drc_settings.enabled = true`, optional report file.
- **`-mp N`**: `autorouter.max_passes` through a Java `Integer.decode` port (`0x`/`#` hex, leading-zero
  octal, sign), clamped 0..9999, 0 = no limit. A malformed value throws like `NumberFormatException`,
  so the argument index is not advanced and the value is re-read as an unknown argument (Java parity).
- **`-mt N`**: `optimizer.max_threads` **only**, clamped 0..1024.
- **`-oit F`**: `optimizer.optimization_improvement_threshold`, `0 < F < 1` is multiplied by 100; a
  malformed value is caught locally and the argument is consumed (Java parity).
- **`-us X`**: always `BoardUpdateStrategy::GLOBAL_OPTIMAL` (the value is ignored).
  **`-is X`**: `PRIORITIZED` when `X` starts with `prio`, else `SEQUENTIAL`.
- **`-inc a,b`**: `autorouter.ignore_net_classes` with Java `String.split(",")` semantics (inner empty
  entries kept, trailing ones dropped); the Java deprecation warning is logged.
- **`-l locale`**: exact `-l` only; the Java if/else chain is ported as a prefix table and stores the
  resolved `Locale.toString()` text in `current_locale` (`zh-TW` → `zh_TW`), leaving it unchanged for
  an unknown locale. **`-dl`**: `logging.file.enabled = false` (the **file** log only).
  **`-ll LEVEL`**: upper-cased console level. **`-da`**, **`-host`**: as in Java.
- **`-di`/`-dct`**: accepted and their value consumed; Java stores them on `guiSettings`, which the
  headless port does not model. **`-hr`** was removed: Java has no such flag, so it now warns.
- **`-help`/`--help`/`-h`**: case-insensitive exact match, plus Java's later `startsWith("-help")`
  branch (`-helper` triggers help). The old bug where any argument *containing* "help" printed the
  help text is gone.
- **`--calculate-benchmark-scores[.input=/.output=]`, `--input=`, `--output=`, `--compare-boards=a,b`**:
  stored in the new transient fields `calculate_benchmark_scores`, `benchmark_scores_input/output`,
  `compare_file1/2` (plain `--input=`/`--output=` do not switch the benchmark mode on, like Java).
- **`--<section>.<key>=<value>`**: `set_value()` through the field tables, split at the *first* `=` so
  a value may contain more of them; `--debug.*` is handled directly (`Boolean.parseBoolean`
  semantics — only "true" is true; `filter_by_net` *adds* trimmed, lower-cased, de-duplicated names).
  A `--` argument without `=` warns, except a bare `--user_data_path`.
- Per-argument `try`/`catch` logging "There was a problem parsing the '...' parameter".

CLI flow (`src/Freerouting.cpp`):

- The DRC path is chosen by a non-empty `drc_report_file`, not by `drc_settings.enabled` (Java
  `Freerouting.main` 1645-1652): `-drc` without a report file runs the normal CLI path with the
  autorouter off.
- `cli_exit_code` was added to `GlobalSettings` and is returned from `main`, mirroring Java
  `computeCliExitCode`: 0 only when the job completed **and** an output file was written, else 1.
- The logging pre-parse no longer silences the console for `-dl` (Java only disables the file log,
  which the C++ logger does not have) and now also honours `--logging.console.enabled=` and
  `--logging.console.level=`.
- `RoutingJob::set_input` checks that the input file is readable and throws like Java's
  `IOException`, so `InitializeCLI` aborts with Java's "Couldn't read the input file ..., aborting"
  message and exit code 1 instead of failing later in the board loader.
- Additional `-do` files are reported as unwritten: Java regenerates them through
  `MultiOutputGenerator` (`.scr`/`.frb`/`.kicad_pcb`/`.drc.json`), which is not ported (T708).
- The help text lists the flags the parser actually accepts (Java prints the `command_line_help`
  resource bundle, which is not part of the pruned Java tree).

`GlobalSettingsCli_test.cpp`: 68 cases — one per flag-table row plus `Integer.decode` hex/octal,
clamping, `-drc` before `-dr`, missing/dash-prefixed values, malformed numbers, the locale table,
`is_multi_file_concatenation` (including `board+rev1.dsn`, `board.v1+final.dsn`,
`mechkeys_MF68+10--unrouted.ses`), an existing path containing `+`, the benchmark/compare fields and
the `--debug.*` details. ctest 1217/1217; run_tests PASSED.

## T307 — applyBoardSpecificOptimizations (2026-10-14)

- `RouterSettings::apply_board_specific_optimizations` / `_if_needed` are a verbatim port of Java RouterSettings
  279-475. The settings library does not link `freerouting_board`, so the implementation takes the three board facts
  Java reads (bounding-box width/height and the per-layer `isSignal` flags); header templates accept any board with
  `get_bounding_box()` / `get_layer_structure()` (i.e. `board::RoutingBoard`).
- Java details kept: `Math.round` semantics (NaN -> 0 for an empty box, saturation at `Long.MAX_VALUE` for a zero
  height/width), the direction flip only on signal layers, non-signal layers always unroutable, explicit layer values
  (routable/direction/bend cost) preserved, the outer-layer surcharge `0.2 * signalLayers` for more than two signal
  layers, and the `boardSpecificTraceCostsApplied` gate — including the quirk that `setLayerCount` with an unchanged
  count resets the costs to 1.0 while leaving the flag set.
- Oracle: `tools/java_ref/RouterSettingsOracle.java` -> `tests/data/expected/router_settings/*.json` (8 boards);
  `RouterSettingsBoardOptimizations_test` matches every layer value bit-exactly, including a second call after a
  manual cost change (costs must not be re-initialised).
- CLI: applied after the board load in Java's order (interim in `Freerouting::InitializeCLI`, moves to
  HeadlessBoardManager with T124b).

