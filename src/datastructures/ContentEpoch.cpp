#include "datastructures/ContentEpoch.h"

#include <atomic>
#include <cstdlib>
#include <string_view>

namespace freerouting::datastructures {

namespace {

constexpr std::uint64_t kBlockSize = std::uint64_t{1} << 16;

// Block 0 is never handed out, so 0 can serve as "no epoch".
std::atomic<std::uint64_t> next_block{1};

} // namespace

std::uint64_t next_content_epoch() noexcept
{
    thread_local std::uint64_t next = 0;
    thread_local std::uint64_t end = 0;
    if (next == end)
    {
        const std::uint64_t base = next_block.fetch_add(1, std::memory_order_relaxed) * kBlockSize;
        next = base;
        end = base + kBlockSize;
    }
    return next++;
}

bool verify_caches_enabled()
{
    static const bool value = [] {
        const char* env = std::getenv("FREEROUTING_VERIFY_CACHES");
        return env != nullptr && *env != '\0' && std::string_view(env) != "0";
    }();
    return value;
}

} // namespace freerouting::datastructures
