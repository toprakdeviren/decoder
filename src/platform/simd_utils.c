/**
 * SIMD Utility functions.
 *
 * Contains:
 *   - Bulk range lookup (O(N * log M))
 *   - Utility functions (predicate count, string width)
 *   - CPU feature detection
 *   - Bidi character type functions
 *   - ASCII check functions (uint32_t arrays)
 *   - Generalized threshold check (SIMD-accelerated)
 */

#include "simd_internal.h"

#if TARGET_ARM64 && defined(__ARM_NEON)
#include <arm_neon.h>
#endif

// =============================================================================
// Bulk Range Lookup — O(N * log M) via binary search
// =============================================================================

void simd_bulk_range_lookup(const uint32_t *input, uint32_t *output, size_t length,
                            const simd_range_t *ranges, size_t range_count,
                            uint32_t default_value) {
    if (!input || !output || !ranges || length == 0 || range_count == 0) {
        return;
    }

    // 4x unrolled loop for instruction-level parallelism.
    size_t i = 0;
    for (; i + 4 <= length; i += 4) {
        PREFETCH_R(input + i + 16);
        PREFETCH_W(output + i + 16);
        output[i] = binary_search_range(input[i], ranges, range_count, default_value);
        output[i + 1] = binary_search_range(input[i + 1], ranges, range_count, default_value);
        output[i + 2] = binary_search_range(input[i + 2], ranges, range_count, default_value);
        output[i + 3] = binary_search_range(input[i + 3], ranges, range_count, default_value);
    }
    for (; i < length; i++) {
        output[i] = binary_search_range(input[i], ranges, range_count, default_value);
    }
}

void simd_bulk_property_lookup(const uint32_t *input, bool *output, size_t length,
                               const simd_property_range_t *ranges, size_t range_count,
                               uint8_t property_mask) {
    if (!input || !output || !ranges || length == 0 || range_count == 0) {
        return;
    }

    size_t i = 0;
    for (; i + 4 <= length; i += 4) {
        PREFETCH_R(input + i + 16);
        uint8_t m0 = binary_search_property_range(input[i], ranges, range_count);
        uint8_t m1 = binary_search_property_range(input[i + 1], ranges, range_count);
        uint8_t m2 = binary_search_property_range(input[i + 2], ranges, range_count);
        uint8_t m3 = binary_search_property_range(input[i + 3], ranges, range_count);
        output[i] = (m0 & property_mask) != 0;
        output[i + 1] = (m1 & property_mask) != 0;
        output[i + 2] = (m2 & property_mask) != 0;
        output[i + 3] = (m3 & property_mask) != 0;
    }
    for (; i < length; i++) {
        uint8_t mask = binary_search_property_range(input[i], ranges, range_count);
        output[i] = (mask & property_mask) != 0;
    }
}

void simd_multi_property_lookup(const uint32_t *input, size_t length,
                                const simd_property_range_t *ranges, size_t range_count,
                                uint8_t *output) {
    if (!input || !output || !ranges || length == 0 || range_count == 0) {
        return;
    }

    for (size_t i = 0; i < length; i++) {
        output[i] = binary_search_property_range(input[i], ranges, range_count);
    }
}

void simd_multi_property_lookup_multi(const uint32_t *input, size_t length,
                                      const simd_property_range_t *ranges, size_t range_count,
                                      bool **outputs, uint8_t *masks, size_t output_count) {
    if (!input || !outputs || !masks || !ranges || length == 0 || range_count == 0 ||
        output_count == 0) {
        return;
    }

    for (size_t i = 0; i < length; i++) {
        uint8_t property_mask = binary_search_property_range(input[i], ranges, range_count);

        for (size_t k = 0; k < output_count; k++) {
            if (outputs[k]) {
                outputs[k][i] = (property_mask & masks[k]) != 0;
            }
        }
    }
}

// =============================================================================
// Utility Functions
// =============================================================================

size_t simd_count_with_predicate(const uint32_t *input, size_t length,
                                 bool (*predicate)(uint32_t)) {
    if (!input || !predicate || length == 0) {
        return 0;
    }

    size_t count = 0;
    for (size_t i = 0; i < length; i++) {
        if (predicate(input[i])) {
            count++;
        }
    }

    return count;
}

size_t simd_string_length_with_width(const uint32_t *input, size_t length,
                                     size_t (*width_func)(uint32_t)) {
    if (!input || !width_func || length == 0) {
        return 0;
    }

    size_t total_width = 0;
    for (size_t i = 0; i < length; i++) {
        total_width += width_func(input[i]);
    }

    return total_width;
}

simd_batch_config_t simd_get_optimal_batch_config(size_t data_size) {
    simd_batch_config_t config = {0};

    if (data_size < 1024) {
        config.batch_size = data_size;
        config.prefetch_distance = 0;
        config.enable_prefetch = false;
    } else if (data_size < 65536) {
        config.batch_size = 1024;
        config.prefetch_distance = 256;
        config.enable_prefetch = true;
    } else {
        config.batch_size = 4096;
        config.prefetch_distance = 1024;
        config.enable_prefetch = true;
    }

    return config;
}

// =============================================================================
// CPU Feature Detection
// =============================================================================

cpu_features_t simd_detect_cpu_features(void) {
    cpu_features_t features = {0};

#if TARGET_X86_64
#if defined(_MSC_VER)
    int regs[4] = {0};

    __cpuid(regs, 0);
    if ((unsigned int)regs[0] >= 1) {
        __cpuid(regs, 1);
        features.has_sse2 = (regs[3] & (1 << 26)) != 0;
        features.has_popcnt = (regs[2] & (1 << 23)) != 0;
        features.has_crc32 = (regs[2] & (1 << 20)) != 0;
    }

    __cpuid(regs, 0);
    if ((unsigned int)regs[0] >= 7) {
        __cpuidex(regs, 7, 0);
        features.has_avx2 = (regs[1] & (1 << 5)) != 0;
        features.has_bmi2 = (regs[1] & (1 << 8)) != 0;
        features.has_avx512 = (regs[1] & (1 << 16)) != 0;
    }

    __cpuid(regs, 0x80000000);
    if ((unsigned int)regs[0] >= 0x80000001) {
        __cpuid(regs, 0x80000001);
        features.has_lzcnt = (regs[2] & (1 << 5)) != 0;
    }
#else
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;

    // Leaf 1: SSE2, POPCNT
    if (__get_cpuid_max(0, NULL) >= 1) {
        __get_cpuid(1, &eax, &ebx, &ecx, &edx);
        features.has_sse2 = (edx & (1 << 26)) != 0;
        features.has_popcnt = (ecx & (1 << 23)) != 0;
    }

    // Leaf 7: AVX2, BMI2, AVX-512F
    if (__get_cpuid_max(0, NULL) >= 7) {
        __get_cpuid(7, &eax, &ebx, &ecx, &edx);
        features.has_avx2 = (ebx & (1 << 5)) != 0;
        features.has_bmi2 = (ebx & (1 << 8)) != 0;
        features.has_avx512 = (ebx & (1 << 16)) != 0;
    }

    // Extended leaf 0x80000001: LZCNT
    if (__get_cpuid_max(0x80000000, NULL) >= 0x80000001) {
        __get_cpuid(0x80000001, &eax, &ebx, &ecx, &edx);
        features.has_lzcnt = (ecx & (1 << 5)) != 0;
    }

    // CRC32 is part of SSE4.2
    if (__get_cpuid_max(0, NULL) >= 1) {
        __get_cpuid(1, &eax, &ebx, &ecx, &edx);
        features.has_crc32 = (ecx & (1 << 20)) != 0;
    }
#endif

#elif TARGET_ARM64
    features.has_neon = true;  // NEON is mandatory on AArch64
#endif

    return features;
}

void simd_init_dispatch(void) {
    simd_init();
}

// =============================================================================
// Bidi-specific Character Type Functions
// =============================================================================

/**
 * Get Bidi character type for a single codepoint.
 * Fast scalar implementation with ASCII fast-path.
 */
static inline uint8_t simd_get_char_type_scalar(uint32_t cp) {
    // ASCII range (0x0000-0x007F) — most common case
    if (LIKELY(cp <= 0x007F)) {
        if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z'))
            return 1;  // BIDI_L
        if (cp >= '0' && cp <= '9')
            return 2;  // BIDI_EN
        if (cp == ' ')
            return 10;  // BIDI_WS
        return 11;      // BIDI_ON
    }

    // Arabic range (0x0600-0x06FF)
    if (cp >= 0x0600 && cp <= 0x06FF)
        return 12;  // BIDI_AL

    // Hebrew range (0x0590-0x05FF)
    if (cp >= 0x0590 && cp <= 0x05FF)
        return 2;  // BIDI_R

    // Latin Extended ranges
    if (cp >= 0x0080 && cp <= 0x024F)
        return 1;  // BIDI_L

    // Greek and Cyrillic
    if (cp >= 0x0370 && cp <= 0x052F)
        return 1;  // BIDI_L

    // CJK ranges
    if (cp >= 0x4E00 && cp <= 0x9FFF)
        return 1;  // BIDI_L

    // Hangul
    if (cp >= 0xAC00 && cp <= 0xD7AF)
        return 1;  // BIDI_L

    return 11;  // BIDI_ON (default: Other Neutral)
}

uint8_t simd_get_char_type_avx2(uint32_t cp) {
    return simd_get_char_type_scalar(cp);
}

uint8_t simd_get_char_type_avx512(uint32_t cp) {
    return simd_get_char_type_scalar(cp);
}

uint8_t simd_get_char_type_neon(uint32_t cp) {
    return simd_get_char_type_scalar(cp);
}

// =============================================================================
// ASCII Check Functions (uint32_t arrays)
// =============================================================================

bool simd_is_ascii_avx2(const uint32_t *text, size_t len) {
#if TARGET_X86_64 && defined(__AVX2__)
    if (!text || len == 0)
        return true;

    size_t i = 0;
    const size_t vector_size = 8;

    for (; i + vector_size <= len; i += vector_size) {
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(text + i));
        __m256i high_bits = _mm256_and_si256(chunk, _mm256_set1_epi32((int32_t)~0x7F));
        __m256i is_ascii = _mm256_cmpeq_epi32(high_bits, _mm256_setzero_si256());
        if ((uint32_t)_mm256_movemask_epi8(is_ascii) != 0xFFFFFFFFu) {
            return false;
        }
    }

    for (; i < len; i++) {
        if (text[i] > 127) {
            return false;
        }
    }

    return true;
#else
    if (!text || len == 0)
        return true;
    for (size_t i = 0; i < len; i++) {
        if (text[i] > 127)
            return false;
    }
    return true;
#endif
}

bool simd_is_ascii_avx512(const uint32_t *text, size_t len) {
#if TARGET_X86_64 && defined(__AVX512F__)
    if (!text || len == 0)
        return true;

    size_t i = 0;
    const size_t vector_size = 16;

    for (; i + vector_size <= len; i += vector_size) {
        __m512i chunk = _mm512_loadu_si512((const __m512i *)(text + i));
        __m512i high_bits = _mm512_and_si512(chunk, _mm512_set1_epi32((int32_t)~0x7F));
        __mmask16 is_ascii = _mm512_cmpeq_epi32_mask(high_bits, _mm512_setzero_si512());
        if (is_ascii != 0xFFFF) {
            return false;
        }
    }

    for (; i < len; i++) {
        if (text[i] > 127) {
            return false;
        }
    }

    return true;
#else
    if (!text || len == 0)
        return true;
    for (size_t i = 0; i < len; i++) {
        if (text[i] > 127)
            return false;
    }
    return true;
#endif
}

bool simd_is_ascii_neon(const uint32_t *text, size_t len) {
#if TARGET_ARM64 && defined(__ARM_NEON)
    if (!text || len == 0)
        return true;

    size_t i = 0;
    const uint32x4_t threshold = vdupq_n_u32(127);

    for (; i + 4 <= len; i += 4) {
        uint32x4_t chunk = vld1q_u32(text + i);
        uint32x4_t cmp = vcgtq_u32(chunk, threshold);
        uint64_t lo = vgetq_lane_u64(vreinterpretq_u64_u32(cmp), 0);
        uint64_t hi = vgetq_lane_u64(vreinterpretq_u64_u32(cmp), 1);
        if ((lo | hi) != 0) {
            return false;
        }
    }

    for (; i < len; i++) {
        if (text[i] > 127)
            return false;
    }

    return true;
#else
    if (!text || len == 0)
        return true;
    for (size_t i = 0; i < len; i++) {
        if (text[i] > 127)
            return false;
    }
    return true;
#endif
}

// =============================================================================
// Generalized Threshold Check (SIMD-accelerated)
// =============================================================================

bool simd_all_below_threshold(const uint32_t *text, size_t len, uint32_t threshold) {
#if TARGET_ARM64 && defined(__ARM_NEON)
    if (!text || len == 0)
        return true;

    size_t i = 0;
    const uint32x4_t thresh_vec = vdupq_n_u32(threshold);

    for (; i + 4 <= len; i += 4) {
        uint32x4_t chunk = vld1q_u32(text + i);
        uint32x4_t cmp = vcgeq_u32(chunk, thresh_vec);
        uint64_t lo = vgetq_lane_u64(vreinterpretq_u64_u32(cmp), 0);
        uint64_t hi = vgetq_lane_u64(vreinterpretq_u64_u32(cmp), 1);
        if ((lo | hi) != 0) {
            return false;
        }
    }

    for (; i < len; i++) {
        if (text[i] >= threshold)
            return false;
    }

    return true;
#else
    if (!text || len == 0)
        return true;
    for (size_t i = 0; i < len; i++) {
        if (text[i] >= threshold)
            return false;
    }
    return true;
#endif
}

size_t simd_find_above_threshold(const uint32_t *text, size_t len, size_t start,
                                 uint32_t threshold) {
#if TARGET_ARM64 && defined(__ARM_NEON)
    if (!text || start >= len)
        return len;

    size_t i = start;
    const uint32x4_t thresh_vec = vdupq_n_u32(threshold);

    for (; i + 4 <= len; i += 4) {
        uint32x4_t chunk = vld1q_u32(text + i);
        uint32x4_t cmp = vcgeq_u32(chunk, thresh_vec);
        uint64_t lo = vgetq_lane_u64(vreinterpretq_u64_u32(cmp), 0);
        uint64_t hi = vgetq_lane_u64(vreinterpretq_u64_u32(cmp), 1);
        if ((lo | hi) != 0) {
            for (size_t j = 0; j < 4; j++) {
                if (text[i + j] >= threshold)
                    return i + j;
            }
        }
    }

    for (; i < len; i++) {
        if (text[i] >= threshold)
            return i;
    }

    return len;
#else
    if (!text || start >= len)
        return len;
    for (size_t i = start; i < len; i++) {
        if (text[i] >= threshold)
            return i;
    }
    return len;
#endif
}
