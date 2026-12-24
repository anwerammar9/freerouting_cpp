#pragma once

#include <cstdint>

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::autoroute {

/**
 * Optional runtime metrics for autoroute stage diagnostics.
 * Port of Java app.freerouting.autoroute.pipeline.AutorouteRuntimeMetrics.
 * All methods are static; the class is not instantiated.
 */
class AutorouteRuntimeMetrics {
public:
    AutorouteRuntimeMetrics() = delete;

    /** Java cpuSecondsSnapshot(job): job.resourceUsage.cpuTimeUsed, 0 without a job. */
    static float cpu_seconds_snapshot(const core::RoutingJob* p_job);
    /** Java allocatedMemoryMbSnapshot(job): job.resourceUsage.maxMemoryUsed, 0 without a job. */
    static float allocated_memory_mb_snapshot(const core::RoutingJob* p_job);
    /** Java peakHeapMbSnapshot(job): job.resourceUsage.peakMemoryUsed, 0 without a job. */
    static float peak_heap_mb_snapshot(const core::RoutingJob* p_job);
    /**
     * Java currentThreadAllocatedMb: the JVM's per-thread allocated bytes. C++ has no such counter: -1, Java's
     * "not available" value (the callers then leave the allocation figures out or fall back to the snapshot).
     */
    static float current_thread_allocated_mb() { return -1.0f; }

    /** CPU seconds consumed by the calling thread. Returns -1 on error. */
    static float current_thread_cpu_seconds();

    /** Heap RSS (resident set size) in MiB for the whole process. Returns 0 on error. */
    static float current_heap_usage_mb();

    /** Converts nanoseconds to milliseconds. Java parity: AutorouteRuntimeMetrics.nanosToMillis. */
    static double nanos_to_millis(int64_t nanos) { return nanos / 1'000'000.0; }
};

} // namespace freerouting::autoroute
