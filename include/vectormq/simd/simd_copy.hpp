#pragma once


#include "../config.hpp"
#include "simd_detect.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

#if VECTORMQ_X86_64
#include <immintrin.h>
#endif

namespace vectormq::simd {

#if VECTORMQ_HAS_AVX2
VECTORMQ_ALWAYS_INLINE
void copy_avx2_aligned(void* VECTORMQ_RESTRICT dst,
                       const void* VECTORMQ_RESTRICT src,
                       std::size_t bytes) noexcept {
    auto* d = static_cast<__m256i*>(dst);
    const auto* s = static_cast<const __m256i*>(src);
    const std::size_t count = bytes / 32;

    for (std::size_t i = 0; i < count; ++i) {
        _mm256_store_si256(d + i, _mm256_load_si256(s + i));
    }
}

VECTORMQ_ALWAYS_INLINE
void copy_avx2_unaligned(void* VECTORMQ_RESTRICT dst,
                         const void* VECTORMQ_RESTRICT src,
                         std::size_t bytes) noexcept {
    auto* d = static_cast<__m256i*>(dst);
    const auto* s = static_cast<const __m256i*>(src);
    const std::size_t count = bytes / 32;

    for (std::size_t i = 0; i < count; ++i) {
        _mm256_storeu_si256(d + i, _mm256_loadu_si256(s + i));
    }

    const std::size_t remainder = bytes % 32;
    if (remainder > 0) {
        std::memcpy(reinterpret_cast<char*>(dst) + count * 32,
                    reinterpret_cast<const char*>(src) + count * 32,
                    remainder);
    }
}

VECTORMQ_ALWAYS_INLINE
void copy_avx2_streaming(void* VECTORMQ_RESTRICT dst,
                         const void* VECTORMQ_RESTRICT src,
                         std::size_t bytes) noexcept {
    auto* d = static_cast<__m256i*>(dst);
    const auto* s = static_cast<const __m256i*>(src);
    const std::size_t count = bytes / 32;

    for (std::size_t i = 0; i < count; ++i) {
        _mm256_stream_si256(d + i, _mm256_load_si256(s + i));
    }
    _mm_sfence();
}
#endif

#if VECTORMQ_HAS_AVX512
VECTORMQ_ALWAYS_INLINE
void copy_avx512_aligned(void* VECTORMQ_RESTRICT dst,
                         const void* VECTORMQ_RESTRICT src,
                         std::size_t bytes) noexcept {
    auto* d = static_cast<__m512i*>(dst);
    const auto* s = static_cast<const __m512i*>(src);
    const std::size_t count = bytes / 64;

    for (std::size_t i = 0; i < count; ++i) {
        _mm512_store_si512(d + i, _mm512_load_si512(s + i));
    }
}

VECTORMQ_ALWAYS_INLINE
void copy_avx512_unaligned(void* VECTORMQ_RESTRICT dst,
                           const void* VECTORMQ_RESTRICT src,
                           std::size_t bytes) noexcept {
    auto* d = static_cast<__m512i*>(dst);
    const auto* s = static_cast<const __m512i*>(src);
    const std::size_t count = bytes / 64;

    for (std::size_t i = 0; i < count; ++i) {
        _mm512_storeu_si512(d + i, _mm512_loadu_si512(s + i));
    }

    const std::size_t remainder = bytes % 64;
    if (remainder > 0) {
        std::memcpy(reinterpret_cast<char*>(dst) + count * 64,
                    reinterpret_cast<const char*>(src) + count * 64,
                    remainder);
    }
}

VECTORMQ_ALWAYS_INLINE
void copy_avx512_streaming(void* VECTORMQ_RESTRICT dst,
                           const void* VECTORMQ_RESTRICT src,
                           std::size_t bytes) noexcept {
    auto* d = static_cast<__m512i*>(dst);
    const auto* s = static_cast<const __m512i*>(src);
    const std::size_t count = bytes / 64;

    for (std::size_t i = 0; i < count; ++i) {
        _mm512_stream_si512(d + i, _mm512_load_si512(s + i));
    }
    _mm_sfence();
}
#endif

inline void simd_copy(void* VECTORMQ_RESTRICT dst,
                      const void* VECTORMQ_RESTRICT src,
                      std::size_t bytes) noexcept {
    if (bytes == 0) return;

#if VECTORMQ_X86_64
#if VECTORMQ_HAS_AVX512
    if (has_avx512f() && bytes >= 64) {
        const bool aligned = (reinterpret_cast<std::uintptr_t>(dst) % 64 == 0) &&
                             (reinterpret_cast<std::uintptr_t>(src) % 64 == 0);
        if (aligned) {
            const std::size_t aligned_bytes = (bytes / 64) * 64;
            copy_avx512_aligned(dst, src, aligned_bytes);
            if (bytes > aligned_bytes) {
                std::memcpy(static_cast<char*>(dst) + aligned_bytes,
                            static_cast<const char*>(src) + aligned_bytes,
                            bytes - aligned_bytes);
            }
            return;
        } else {
            copy_avx512_unaligned(dst, src, bytes);
            return;
        }
    }
#endif

#if VECTORMQ_HAS_AVX2
    if (has_avx2() && bytes >= 32) {
        const bool aligned32 = (reinterpret_cast<std::uintptr_t>(dst) % 32 == 0) &&
                               (reinterpret_cast<std::uintptr_t>(src) % 32 == 0);
        if (aligned32) {
            const std::size_t aligned_bytes = (bytes / 32) * 32;
            copy_avx2_aligned(dst, src, aligned_bytes);
            if (bytes > aligned_bytes) {
                std::memcpy(static_cast<char*>(dst) + aligned_bytes,
                            static_cast<const char*>(src) + aligned_bytes,
                            bytes - aligned_bytes);
            }
            return;
        } else {
            copy_avx2_unaligned(dst, src, bytes);
            return;
        }
    }
#endif
#endif

    std::memcpy(dst, src, bytes);
}

inline void simd_copy_streaming(void* VECTORMQ_RESTRICT dst,
                                const void* VECTORMQ_RESTRICT src,
                                std::size_t bytes) noexcept {
    if (bytes == 0) return;

#if VECTORMQ_X86_64
#if VECTORMQ_HAS_AVX512
    if (has_avx512f() && bytes >= 64) {
        const std::size_t aligned_bytes = (bytes / 64) * 64;
        copy_avx512_streaming(dst, src, aligned_bytes);
        if (bytes > aligned_bytes) {
            std::memcpy(static_cast<char*>(dst) + aligned_bytes,
                        static_cast<const char*>(src) + aligned_bytes,
                        bytes - aligned_bytes);
        }
        return;
    }
#endif

#if VECTORMQ_HAS_AVX2
    if (has_avx2() && bytes >= 32) {
        const std::size_t aligned_bytes = (bytes / 32) * 32;
        copy_avx2_streaming(dst, src, aligned_bytes);
        if (bytes > aligned_bytes) {
            std::memcpy(static_cast<char*>(dst) + aligned_bytes,
                        static_cast<const char*>(src) + aligned_bytes,
                        bytes - aligned_bytes);
        }
        return;
    }
#endif
#endif

    std::memcpy(dst, src, bytes);
}

inline void prefetch_read(const void* ptr) noexcept {
#if VECTORMQ_X86_64
    _mm_prefetch(static_cast<const char*>(ptr), _MM_HINT_T0);
#else
    (void)ptr;
#endif
}

inline void prefetch_write(void* ptr) noexcept {
#if VECTORMQ_X86_64
    _mm_prefetch(static_cast<const char*>(ptr), _MM_HINT_T0);
#else
    (void)ptr;
#endif
}

} // namespace vectormq::simd

