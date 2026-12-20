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
