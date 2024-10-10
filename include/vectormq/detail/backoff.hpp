#pragma once


#include "../config.hpp"

#include <cstdint>
#include <thread>

#if VECTORMQ_X86_64
#include <immintrin.h>
#endif

namespace vectormq::detail {

VECTORMQ_ALWAYS_INLINE void cpu_pause() noexcept {
#if VECTORMQ_X86_64
    _mm_pause();
#elif defined(__aarch64__)
    asm volatile("yield" ::: "memory");
#endif
}

class exponential_backoff {
public:
    static constexpr std::uint32_t initial_spins = 4;
    static constexpr std::uint32_t max_spins = 1024;
    static constexpr std::uint32_t yield_threshold = 16;

    exponential_backoff() noexcept : spins_(initial_spins) {}

    void operator()() noexcept {
        if (spins_ <= yield_threshold) {
            for (std::uint32_t i = 0; i < spins_; ++i) {
                cpu_pause();
            }
            spins_ = spins_ < max_spins ? spins_ * 2 : max_spins;
        } else if (spins_ <= max_spins) {
            std::this_thread::yield();
            spins_ *= 2;
        } else {
            std::this_thread::sleep_for(std::chrono::microseconds(1));
        }
    }

    void reset() noexcept { spins_ = initial_spins; }
    [[nodiscard]] std::uint32_t spins() const noexcept { return spins_; }

private:
    std::uint32_t spins_;
};

class spin_backoff {
public:
    static constexpr std::uint32_t spins_per_iteration = 16;

    void operator()() noexcept {
        for (std::uint32_t i = 0; i < spins_per_iteration; ++i) {
            cpu_pause();
        }
    }

    void reset() noexcept {}
};

class yield_backoff {
public:
    void operator()() noexcept { std::this_thread::yield(); }
    void reset() noexcept {}
};

class no_backoff {
public:
    void operator()() noexcept { cpu_pause(); }
    void reset() noexcept {}
};

} // namespace vectormq::detail

