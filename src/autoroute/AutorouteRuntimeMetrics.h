#pragma once

#include <cstdint>

namespace freerouting::autoroute {

/**
 * Optional runtime metrics for autoroute stage diagnostics.
 * Port of Java app.freerouting.autoroute.pipeline.AutorouteRuntimeMetrics.
 * All methods are static; the class is not instantiated.
 */
class AutorouteRuntimeMetrics {
public:
    AutorouteRuntimeMetrics() = delete;

    /** CPU seconds consumed by the calling thread. Returns -1 on error. */
    static float current_thread_cpu_seconds();

    /** Heap RSS (resident set size) in MiB for the whole process. Returns 0 on error. */
    static float current_heap_usage_mb();

    /** Converts nanoseconds to milliseconds. Java parity: AutorouteRuntimeMetrics.nanosToMillis. */
    static double nanos_to_millis(int64_t nanos) { return nanos / 1'000'000.0; }
};

} // namespace freerouting::autoroute
