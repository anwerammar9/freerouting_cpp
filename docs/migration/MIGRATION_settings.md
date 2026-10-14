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

