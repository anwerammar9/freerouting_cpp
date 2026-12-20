#pragma once

#include <cstdint>
#include <functional>

namespace freerouting::core {

/**
 * Port of app.freerouting.core.ProgressThrottler: lets a progress update through at most once per
 * interval (the first call always passes).
 */
class ProgressThrottler
{
public:
    /** Milliseconds since the epoch, Java System.currentTimeMillis(). */
    using Clock = std::function<std::int64_t()>;

    explicit ProgressThrottler(std::int64_t p_interval_ms);

    /** C++ only: a throttler that reads p_clock instead of the system clock (tests). */
    ProgressThrottler(std::int64_t p_interval_ms, Clock p_clock);

    /** Java shouldUpdate(): true on the first call and once the interval has passed since the last true. */
    bool should_update();

    /** Java reset(): the next should_update() passes again. */
    void reset() { last_update_ms_ = 0; }

private:
    std::int64_t interval_ms_;
    std::int64_t last_update_ms_ = 0;
    Clock clock_;
};

} // namespace freerouting::core
