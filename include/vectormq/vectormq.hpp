#pragma once


#include "config.hpp"
#include "core/cache_line.hpp"
#include "memory/aligned_allocator.hpp"
#include "simd/simd_detect.hpp"
#include "simd/simd_copy.hpp"
#include "queues/spsc_queue.hpp"
#include "queues/mpmc_queue.hpp"
#include "detail/slot.hpp"
#include "detail/backoff.hpp"

namespace vectormq {

inline constexpr int version_major = 1;
inline constexpr int version_minor = 0;
inline constexpr int version_patch = 0;

inline const char* version() noexcept { return "1.0.0"; }

#if VECTORMQ_LINUX

template <typename T>
auto make_hugepage_spsc_queue(std::size_t capacity) {
    using slot_type = detail::spsc_slot<T>;
    using alloc_type = hugepage_allocator<slot_type>;
    return spsc_queue<T, alloc_type>(capacity, alloc_type());
}

template <typename T, typename Backoff = detail::exponential_backoff>
auto make_hugepage_mpmc_queue(std::size_t capacity) {
    using slot_type = detail::mpmc_slot<T>;
    using alloc_type = hugepage_allocator<slot_type>;
    return mpmc_queue<T, Backoff, alloc_type>(capacity, alloc_type());
}

#endif

} // namespace vectormq

