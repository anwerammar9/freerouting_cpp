#include "core/ProgressThrottler.h"

#include <chrono>
#include <utility>

namespace freerouting::core {

namespace {

std::int64_t system_millis()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

ProgressThrottler::ProgressThrottler(std::int64_t p_interval_ms) : ProgressThrottler(p_interval_ms, system_millis) {}

ProgressThrottler::ProgressThrottler(std::int64_t p_interval_ms, Clock p_clock)
    : interval_ms_(p_interval_ms), clock_(std::move(p_clock))
{
}

bool ProgressThrottler::should_update()
{
    const std::int64_t now = clock_();
    if (last_update_ms_ == 0)
    {
        last_update_ms_ = now;
        return true;
    }
    if (now - last_update_ms_ >= interval_ms_)
    {
        last_update_ms_ = now;
        return true;
    }
    return false;
}

} // namespace freerouting::core
