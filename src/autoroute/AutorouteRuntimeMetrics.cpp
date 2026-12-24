// Port of Java app.freerouting.autoroute.pipeline.AutorouteRuntimeMetrics.
// Java uses JVM-specific ThreadMXBean / ManagementFactory.
// C++ equivalent uses POSIX clock_gettime + /proc/self/statm (Linux) with graceful fallback.

#include "autoroute/AutorouteRuntimeMetrics.h"

#include "core/RoutingJob.h"

#if defined(__linux__)
#include <sys/resource.h>
#include <time.h>
#include <fstream>
#include <string>
#endif

namespace freerouting::autoroute {

float AutorouteRuntimeMetrics::cpu_seconds_snapshot(const core::RoutingJob* p_job)
{
    return p_job == nullptr ? 0.0f : p_job->get_resource_usage().cpu_time_used;
}

float AutorouteRuntimeMetrics::allocated_memory_mb_snapshot(const core::RoutingJob* p_job)
{
    return p_job == nullptr ? 0.0f : p_job->get_resource_usage().max_memory_used;
}

float AutorouteRuntimeMetrics::peak_heap_mb_snapshot(const core::RoutingJob* p_job)
{
    return p_job == nullptr ? 0.0f : p_job->get_resource_usage().peak_memory_used;
}

float AutorouteRuntimeMetrics::current_thread_cpu_seconds()
{
#if defined(__linux__)
    struct timespec ts {};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0)
    {
        return static_cast<float>(ts.tv_sec) + static_cast<float>(ts.tv_nsec) / 1'000'000'000.0f;
    }
#endif
    return -1.0f;
}

float AutorouteRuntimeMetrics::current_heap_usage_mb()
{
#if defined(__linux__)
    // /proc/self/status: VmRSS is the resident set size in kB
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line))
    {
        if (line.rfind("VmRSS:", 0) == 0)
        {
            // "VmRSS:    12345 kB"
            long kb = 0;
            if (sscanf(line.c_str(), "VmRSS: %ld", &kb) == 1)
            {
                return static_cast<float>(kb) / 1024.0f;
            }
        }
    }
#endif
    return 0.0f;
}

} // namespace freerouting::autoroute
