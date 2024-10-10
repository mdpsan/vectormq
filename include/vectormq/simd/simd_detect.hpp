#pragma once


#include "../config.hpp"

#if VECTORMQ_X86_64
#include <cpuid.h>
#endif

namespace vectormq::simd {

struct cpu_features {
    bool sse{false};
    bool sse2{false};
    bool sse3{false};
    bool ssse3{false};
    bool sse4_1{false};
    bool sse4_2{false};
    bool avx{false};
    bool avx2{false};
    bool avx512f{false};
    bool avx512bw{false};
    bool avx512vl{false};
};

inline cpu_features detect_cpu_features() noexcept {
    cpu_features features;

#if VECTORMQ_X86_64
    unsigned int eax, ebx, ecx, edx;

    if (!__get_cpuid(0, &eax, &ebx, &ecx, &edx)) {
        return features;
    }

    unsigned int max_level = eax;

    if (max_level >= 1) {
        __get_cpuid(1, &eax, &ebx, &ecx, &edx);
        features.sse = (edx >> 25) & 1;
        features.sse2 = (edx >> 26) & 1;
        features.sse3 = (ecx >> 0) & 1;
        features.ssse3 = (ecx >> 9) & 1;
        features.sse4_1 = (ecx >> 19) & 1;
        features.sse4_2 = (ecx >> 20) & 1;
        features.avx = (ecx >> 28) & 1;
    }

    if (max_level >= 7) {
        __get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx);
        features.avx2 = (ebx >> 5) & 1;
        features.avx512f = (ebx >> 16) & 1;
        features.avx512bw = (ebx >> 30) & 1;
        features.avx512vl = (ecx >> 31) & 1;
    }
#endif

    return features;
}

inline const cpu_features& get_cpu_features() noexcept {
    static const cpu_features features = detect_cpu_features();
    return features;
}

inline bool has_avx2() noexcept { return get_cpu_features().avx2; }
inline bool has_avx512f() noexcept { return get_cpu_features().avx512f; }
inline bool has_avx512bw() noexcept { return get_cpu_features().avx512bw; }
inline bool has_avx512vl() noexcept { return get_cpu_features().avx512vl; }

inline bool has_avx512() noexcept {
    const auto& f = get_cpu_features();
    return f.avx512f && f.avx512bw && f.avx512vl;
}

} // namespace vectormq::simd

