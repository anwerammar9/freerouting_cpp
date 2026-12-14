#pragma once

#include <cstdint>

namespace freerouting::datastructures {

/**
 * Content epochs for result caches (C++ only, performance; results are unchanged).
 *
 * An epoch is a process-wide unique number that a data structure draws whenever its content
 * changes. A number is never handed out twice, so equal epochs always denote the same content of
 * the same object, and a cache keyed by epochs never needs explicit invalidation: a change makes
 * the old entries unreachable. Taken from fastroute (board/epoch.rs).
 *
 * Thread safe and cheap: each thread reserves a block of numbers with one atomic add.
 */
std::uint64_t next_content_epoch() noexcept;

/**
 * True if FREEROUTING_VERIFY_CACHES is set to anything but 0 (read once): the C++-only caches and
 * pruned searches recompute or check their results and abort on a difference.
 */
bool verify_caches_enabled();

} // namespace freerouting::datastructures
