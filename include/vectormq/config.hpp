#pragma once


#include <cstddef>

#if defined(__linux__)
    #define VECTORMQ_LINUX 1
#else
    #define VECTORMQ_LINUX 0
#endif

#if defined(__x86_64__) || defined(_M_X64)
    #define VECTORMQ_X86_64 1
#else
    #define VECTORMQ_X86_64 0
#endif

#ifndef VECTORMQ_CACHE_LINE_SIZE
    #define VECTORMQ_CACHE_LINE_SIZE 64
#endif

#if defined(__GNUC__) || defined(__clang__)
    #define VECTORMQ_LIKELY(x)   __builtin_expect(!!(x), 1)
    #define VECTORMQ_UNLIKELY(x) __builtin_expect(!!(x), 0)
    #define VECTORMQ_ALWAYS_INLINE __attribute__((always_inline)) inline
    #define VECTORMQ_NOINLINE __attribute__((noinline))
    #define VECTORMQ_RESTRICT __restrict__
#else
    #define VECTORMQ_LIKELY(x)   (x)
    #define VECTORMQ_UNLIKELY(x) (x)
    #define VECTORMQ_ALWAYS_INLINE inline
    #define VECTORMQ_NOINLINE
    #define VECTORMQ_RESTRICT
#endif

#ifdef __AVX2__
    #define VECTORMQ_HAS_AVX2 1
#else
    #define VECTORMQ_HAS_AVX2 0
#endif

#ifdef __AVX512F__
    #define VECTORMQ_HAS_AVX512 1
#else
    #define VECTORMQ_HAS_AVX512 0
#endif

#if VECTORMQ_LINUX
    #define VECTORMQ_HAS_NUMA 1
#else
    #define VECTORMQ_HAS_NUMA 0
#endif

namespace vectormq {

inline constexpr std::size_t cache_line_size = VECTORMQ_CACHE_LINE_SIZE;

} // namespace vectormq

