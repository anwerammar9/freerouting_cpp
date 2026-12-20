# Logger Module - Migration Status

**Module**: `src/logger/`
**CMake Target**: `freerouting_logger`
**Java Files**: 4 | **C++ Headers**: 4 | **C++ Impls**: 4 | **Tests**: 0

---

## Completed (Fully Migrated)

| Java Class | C++ Header | C++ Impl | Test | Java Lines | Notes |
|------------|-----------|----------|------|-----------|-------|
| FRLogger | FRLogger.h | FRLogger.cpp | - | 357 | Main logger |
| LogEntries | LogEntries.h | LogEntries.cpp | - | 98 | Log entries container |
| LogEntry | LogEntry.h | LogEntry.cpp | - | N/A | Single log entry |
| LogEntryType | LogEntryType.h | LogEntryType.cpp | - | N/A | Log entry type enum |

## Not Migrated

_(none)_

## Summary

- **Done**: 4/4 classes (100%)
- **Remaining**: 0
- **Notes**: This is the **only fully completed module**. All Java files have C++ counterparts. No tests exist yet but this is the most mature module in the migration.

## T618 (2026-11-21): timestamp data race
TSan on Issue558 (default optimizer threads): `FRLogger::get_timestamp` used `std::localtime`, whose result buffer
(and `tzset` state) is shared by all threads, while the optimizer workers log concurrently. Now `localtime_r`
(`localtime_s` on Windows); the same fix in `TextManager`, `RoutingJob` (`localtime`) and `DrcReport` (`gmtime`).
Test: `FRLoggerTest.ConcurrentLinesKeepTheirTimestamp` (8 threads; its build-tsan run reports the race with the old
code).

T610b: `FR_TRACE(...)` and `FRLogger::is_trace_enabled()` (two relaxed atomic loads). The macro evaluates its arguments
only when a trace line would be written; the router's trace calls use it (they built ~10^8 unused strings per board).
Test: `FRLoggerTest.FrTraceEvaluatesItsMessageOnlyWhenTraceIsOn`.

## T625a: TraceEvent, TraceEventListener (2026-12-20)

- Data class and listener interface. FRLogger's listener registry and publishing come with DebugControl (T625b):
  Java publishes only the events `DebugControl.check` selects.

## T625b: DebugControl and the trace event listeners (2026-12-20)

- New `src/debug/` (library `freerouting_debug`, links settings + logger): `DebugControl` ports
  `debug/DebugControl.java` (pause / resume / next, fast forward, the step-net history, the
  `trace_insertion_delay` sleep, `filter_by_net` and `operation_filters`). Java reads
  `Freerouting.globalSettings.debugSettings`; the C++ instance gets them from `set_settings()`, which
  `Freerouting::main` calls after `apply_command_line_arguments` (and clears in `ShutdownApplication`).
- The logger sits below the settings, so `FRLogger` calls DebugControl through `logger::TraceDebugHook`
  (`is_interested`, `check`), which `set_settings` installs.
- `FRLogger::trace(method, operation, message, items, points = {})` now returns `bool` and follows Java
  400-441: the granular line is written only when the items are empty or `is_interested`; then
  `check(operation, items)`; an interesting event goes to the `add_trace_event_listener` listeners
  (a copy of the list is taken under a mutex, like `CopyOnWriteArrayList`).
- `FR_TRACE` also runs while `debug_checks_active()` (single stepping or a delay is on): Java calls
  `check` whatever the log level, and `check` is a no-op otherwise, so the T610b fast path still holds
  in normal runs. The header had two `FR_TRACE` definitions (the second silently won); one is left.
- `log()` printed a `string_view` with `%s`; now `%.*s`.
- No `removeDebugStateListener` in Java, so none in C++; `InterruptedException` handling has no
  equivalent (a `condition_variable` wait).
- Tests: `DebugControl_test` (6), `FRLoggerTest.GranularTrace*` / `FrTraceRunsWhileDebugChecksAreActive` (3).
