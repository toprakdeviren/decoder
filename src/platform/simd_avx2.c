/**
 * SIMD x86_64 AVX2 implementations.
 *
 * Contains all AVX2-accelerated Unicode operations (32 bytes/iter):
 *   - UTF-8 validation (256-bit parallel)
 *   - Codepoint counting
 *   - ASCII detection
 *   - ASCII compression (pshufb per-lane branchless)
 *   - Case conversion (branchless)
 */

#include "simd_internal.h"

#if TARGET_X86_64 && defined(__AVX2__)

// Forward declaration for SSE2 validator used by AVX2 tail
bool simd_utf8_validate_sse2(const uint8_t *data, size_t len);

// Forward declaration for SSSE3 compress chunk helper used by AVX2
#if defined(__SSSE3__) || defined(__AVX2__)
static inline size_t compress_chunk_pshufb_avx2(__m128i chunk, uint32_t non_ascii_mask,
                                                uint8_t *out) {
    uint32_t ascii_mask = ~non_ascii_mask & 0xFFFF;
    uint8_t mask_lo = ascii_mask & 0xFF;
    uint8_t mask_hi = (ascii_mask >> 8) & 0xFF;
    size_t written = 0;

    __m128i shuf_lo = _mm_loadl_epi64((const __m128i *)g_compress_shuffle_lut[mask_lo]);
    __m128i compressed_lo = _mm_shuffle_epi8(chunk, shuf_lo);
    size_t count_lo = (size_t)__builtin_popcount(mask_lo);
    uint64_t packed_lo = (uint64_t)_mm_cvtsi128_si64(compressed_lo);
    simd_store_partial_u64(out + written, packed_lo, count_lo);
    written += count_lo;

    __m128i shuf_hi_base = _mm_loadl_epi64((const __m128i *)g_compress_shuffle_lut[mask_hi]);
    __m128i shuf_hi = _mm_add_epi8(shuf_hi_base, _mm_set1_epi8(8));
    __m128i compressed_hi = _mm_shuffle_epi8(chunk, shuf_hi);
    size_t count_hi = (size_t)__builtin_popcount(mask_hi);
    uint64_t packed_hi = (uint64_t)_mm_cvtsi128_si64(compressed_hi);
    simd_store_partial_u64(out + written, packed_hi, count_hi);
    written += count_hi;

    return written;
}
#endif

/**
 * Find first non-ASCII byte using AVX2 (32 bytes at a time).
 * Same strategy as SSE2 but with 256-bit registers.
 */
bool simd_find_non_ascii_avx2(const uint8_t *data, size_t len, size_t *idx) {
    size_t i = 0;
    for (; i + 32 <= len; i += 32) {
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(data + i));
        uint32_t mask = (uint32_t)_mm256_movemask_epi8(chunk);
        if (mask != 0) {
            *idx = i + (size_t)__builtin_ctz(mask);
            return true;
        }
    }

    // Handle remaining bytes
    for (; i < len; i++) {
        if (data[i] & 0x80) {
            *idx = i;
            return true;
        }
    }
    return false;
}

/**
 * Count UTF-8 codepoints using AVX2 (32 bytes at a time).
 */
size_t simd_count_codepoints_utf8_avx2(const uint8_t *data, size_t len) {
    size_t count = 0;
    size_t i = 0;

    const __m256i mask_c0 = _mm256_set1_epi8((char)0xC0);
    const __m256i val_80 = _mm256_set1_epi8((char)0x80);

    for (; i + 32 <= len; i += 32) {
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(data + i));
        __m256i masked = _mm256_and_si256(chunk, mask_c0);
        __m256i is_cont = _mm256_cmpeq_epi8(masked, val_80);
        uint32_t cont_bits = (uint32_t)_mm256_movemask_epi8(is_cont);
        count += 32 - (size_t)__builtin_popcount(cont_bits);
    }

    // Handle remaining bytes
    count += simd_count_codepoints_utf8_generic(data + i, len - i);
    return count;
}

/**
 * Validate UTF-8 using AVX2 — Full parallel SIMD validation (32 bytes/iter).
 * Same strategy as SSE2 full validator but with 256-bit registers.
 */
bool simd_utf8_validate_avx2(const uint8_t *data, size_t len) {
    size_t i = 0;
    __m256i prev_cont_expected = _mm256_setzero_si256();

    const __m256i mask_c0 = _mm256_set1_epi8((char)0xC0);
    const __m256i val_80 = _mm256_set1_epi8((char)0x80);

    for (; i + 33 <= len; i += 32) {
        __m256i input = _mm256_loadu_si256((const __m256i *)(data + i));

        // Fast path: all ASCII
        uint32_t hi_bits = (uint32_t)_mm256_movemask_epi8(input);
        if (hi_bits == 0) {
            if (_mm256_movemask_epi8(prev_cont_expected) != 0)
                return false;
            prev_cont_expected = _mm256_setzero_si256();
            continue;
        }

        // Byte classification
        __m256i masked = _mm256_and_si256(input, mask_c0);
        __m256i is_cont = _mm256_cmpeq_epi8(masked, val_80);

        __m256i hi_nibble = _mm256_and_si256(_mm256_srli_epi16(input, 4), _mm256_set1_epi8(0x0F));

        __m256i is_lead2 = _mm256_or_si256(_mm256_cmpeq_epi8(hi_nibble, _mm256_set1_epi8(0x0C)),
                                           _mm256_cmpeq_epi8(hi_nibble, _mm256_set1_epi8(0x0D)));
        __m256i is_lead3 = _mm256_cmpeq_epi8(hi_nibble, _mm256_set1_epi8(0x0E));
        __m256i is_lead4 = _mm256_cmpeq_epi8(hi_nibble, _mm256_set1_epi8(0x0F));

        // Validity check
        __m256i is_ascii =
            _mm256_cmpeq_epi8(_mm256_and_si256(input, val_80), _mm256_setzero_si256());
        __m256i is_any_lead = _mm256_or_si256(_mm256_or_si256(is_lead2, is_lead3), is_lead4);
        __m256i is_valid = _mm256_or_si256(_mm256_or_si256(is_ascii, is_any_lead), is_cont);
        if ((uint32_t)_mm256_movemask_epi8(is_valid) != 0xFFFFFFFF)
            return false;

        // Overlong: 0xC0, 0xC1
        __m256i ge_c0 =
            _mm256_cmpeq_epi8(_mm256_max_epu8(input, _mm256_set1_epi8((char)0xC0)), input);
        __m256i le_c1 =
            _mm256_cmpeq_epi8(_mm256_min_epu8(input, _mm256_set1_epi8((char)0xC1)), input);
        if (_mm256_movemask_epi8(_mm256_and_si256(ge_c0, le_c1)) != 0)
            return false;

        // Too large: byte > 0xF4
        __m256i is_ge_f5 =
            _mm256_cmpeq_epi8(_mm256_max_epu8(input, _mm256_set1_epi8((char)0xF5)), input);
        __m256i not_f4 =
            _mm256_andnot_si256(_mm256_cmpeq_epi8(input, _mm256_set1_epi8((char)0xF4)), is_ge_f5);
        __m256i f5_lead =
            _mm256_and_si256(not_f4, _mm256_andnot_si256(is_cont, _mm256_set1_epi8((char)0xFF)));
        if (_mm256_movemask_epi8(f5_lead) != 0)
            return false;

        // Delegate cross-byte overlong/surrogate checks (split into two 16-byte halves)
        __m128i lo_input = _mm256_castsi256_si128(input);
        __m128i hi_input = _mm256_extracti128_si256(input, 1);

        {
            __m128i next_lo = _mm_loadu_si128((const __m128i *)(data + i + 1));
            __m128i next_hi = _mm_loadu_si128((const __m128i *)(data + i + 17));

            // E0 check (3-byte overlong)
            __m128i is_e0_lo = _mm_cmpeq_epi8(lo_input, _mm_set1_epi8((char)0xE0));
            __m128i is_e0_hi = _mm_cmpeq_epi8(hi_input, _mm_set1_epi8((char)0xE0));
            if (_mm_movemask_epi8(is_e0_lo) != 0) {
                __m128i bad = _mm_and_si128(
                    is_e0_lo,
                    _mm_cmpeq_epi8(_mm_min_epu8(next_lo, _mm_set1_epi8((char)0x9F)), next_lo));
                if (_mm_movemask_epi8(bad) != 0)
                    return false;
            }
            if (_mm_movemask_epi8(is_e0_hi) != 0) {
                __m128i bad = _mm_and_si128(
                    is_e0_hi,
                    _mm_cmpeq_epi8(_mm_min_epu8(next_hi, _mm_set1_epi8((char)0x9F)), next_hi));
                if (_mm_movemask_epi8(bad) != 0)
                    return false;
            }

            // ED check (surrogate)
            __m128i is_ed_lo = _mm_cmpeq_epi8(lo_input, _mm_set1_epi8((char)0xED));
            __m128i is_ed_hi = _mm_cmpeq_epi8(hi_input, _mm_set1_epi8((char)0xED));
            if (_mm_movemask_epi8(is_ed_lo) != 0) {
                __m128i bad = _mm_and_si128(
                    is_ed_lo,
                    _mm_cmpeq_epi8(_mm_max_epu8(next_lo, _mm_set1_epi8((char)0xA0)), next_lo));
                if (_mm_movemask_epi8(bad) != 0)
                    return false;
            }
            if (_mm_movemask_epi8(is_ed_hi) != 0) {
                __m128i bad = _mm_and_si128(
                    is_ed_hi,
                    _mm_cmpeq_epi8(_mm_max_epu8(next_hi, _mm_set1_epi8((char)0xA0)), next_hi));
                if (_mm_movemask_epi8(bad) != 0)
                    return false;
            }

            // F0 check (4-byte overlong)
            __m128i is_f0_lo = _mm_cmpeq_epi8(lo_input, _mm_set1_epi8((char)0xF0));
            __m128i is_f0_hi = _mm_cmpeq_epi8(hi_input, _mm_set1_epi8((char)0xF0));
            if (_mm_movemask_epi8(is_f0_lo) != 0) {
                __m128i bad = _mm_and_si128(
                    is_f0_lo,
                    _mm_cmpeq_epi8(_mm_min_epu8(next_lo, _mm_set1_epi8((char)0x8F)), next_lo));
                if (_mm_movemask_epi8(bad) != 0)
                    return false;
            }
            if (_mm_movemask_epi8(is_f0_hi) != 0) {
                __m128i bad = _mm_and_si128(
                    is_f0_hi,
                    _mm_cmpeq_epi8(_mm_min_epu8(next_hi, _mm_set1_epi8((char)0x8F)), next_hi));
                if (_mm_movemask_epi8(bad) != 0)
                    return false;
            }

            // F4 check (too large codepoint)
            __m128i is_f4_lo = _mm_cmpeq_epi8(lo_input, _mm_set1_epi8((char)0xF4));
            __m128i is_f4_hi = _mm_cmpeq_epi8(hi_input, _mm_set1_epi8((char)0xF4));
            if (_mm_movemask_epi8(is_f4_lo) != 0) {
                __m128i bad = _mm_and_si128(
                    is_f4_lo,
                    _mm_cmpeq_epi8(_mm_max_epu8(next_lo, _mm_set1_epi8((char)0x90)), next_lo));
                if (_mm_movemask_epi8(bad) != 0)
                    return false;
            }
            if (_mm_movemask_epi8(is_f4_hi) != 0) {
                __m128i bad = _mm_and_si128(
                    is_f4_hi,
                    _mm_cmpeq_epi8(_mm_max_epu8(next_hi, _mm_set1_epi8((char)0x90)), next_hi));
                if (_mm_movemask_epi8(bad) != 0)
                    return false;
            }
        }

        // Build carry for next chunk (only care about bytes 29-31)
        uint32_t l2m = (uint32_t)_mm256_movemask_epi8(is_lead2);
        uint32_t l3m = (uint32_t)_mm256_movemask_epi8(is_lead3);
        uint32_t l4m = (uint32_t)_mm256_movemask_epi8(is_lead4);

        uint8_t carry[32] __attribute__((aligned(32))) = {0};
        if (l2m & 0x80000000u)
            carry[0] = 0xFF;
        if (l3m & 0x80000000u) {
            carry[0] = 0xFF;
            carry[1] = 0xFF;
        }
        if (l4m & 0x80000000u) {
            carry[0] = 0xFF;
            carry[1] = 0xFF;
            carry[2] = 0xFF;
        }
        if (l3m & 0x40000000u)
            carry[0] = 0xFF;
        if (l4m & 0x40000000u) {
            carry[0] = 0xFF;
            carry[1] = 0xFF;
        }
        if (l4m & 0x20000000u)
            carry[0] = 0xFF;

        prev_cont_expected = _mm256_load_si256((const __m256i *)carry);
    }

    size_t tail_start = (i >= 3) ? (i - 3) : 0;
    return simd_utf8_validate_generic(data + tail_start, len - tail_start);
}

/**
 * Classify UTF-8 bytes using AVX2 (32 bytes at a time).
 */
size_t simd_classify_utf8_avx2(const uint8_t *data, size_t len, uint64_t *lead_mask,
                               uint64_t *cont_mask) {
    *lead_mask = 0;
    *cont_mask = 0;

    size_t to_process = (len < 64) ? len : 64;
    const __m256i mask_c0 = _mm256_set1_epi8((char)0xC0);
    const __m256i val_80 = _mm256_set1_epi8((char)0x80);

    size_t i = 0;
    for (; i + 32 <= to_process; i += 32) {
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(data + i));
        __m256i masked = _mm256_and_si256(chunk, mask_c0);
        __m256i is_cont = _mm256_cmpeq_epi8(masked, val_80);
        uint32_t cont_bits = (uint32_t)_mm256_movemask_epi8(is_cont);
        uint32_t lead_bits = ~cont_bits;
        *cont_mask |= ((uint64_t)cont_bits << i);
        *lead_mask |= ((uint64_t)lead_bits << i);
    }

    // Handle remaining bytes
    for (; i < to_process; i++) {
        if ((data[i] & 0xC0) == 0x80) {
            *cont_mask |= (1ULL << i);
        } else {
            *lead_mask |= (1ULL << i);
        }
    }
    return to_process;
}

/**
 * Compress ASCII bytes using AVX2 with pshufb-based branchless compression.
 *
 * Processes 32 bytes at a time. For mixed chunks, extracts each 128-bit lane
 * and applies the same pshufb LUT technique as the SSSE3 version.
 */
size_t simd_compress_ascii_avx2(const uint8_t *data, size_t len, uint8_t *out) {
    size_t out_pos = 0;
    size_t i = 0;

    for (; i + 32 <= len; i += 32) {
        PREFETCH_R(data + i + 128);
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(data + i));
        uint32_t mask = (uint32_t)_mm256_movemask_epi8(chunk);

        if (LIKELY(mask == 0)) {
            // All ASCII — bulk 32-byte copy
            _mm256_storeu_si256((__m256i *)(out + out_pos), chunk);
            out_pos += 32;
        } else if (UNLIKELY(mask == 0xFFFFFFFF)) {
            // All non-ASCII — skip
            continue;
        } else {
            // Mixed: process each 128-bit lane with pshufb
            uint16_t mask_lo_lane = mask & 0xFFFF;
            if (mask_lo_lane == 0) {
                _mm_storeu_si128((__m128i *)(out + out_pos), _mm256_castsi256_si128(chunk));
                out_pos += 16;
            } else if (mask_lo_lane != 0xFFFF) {
                __m128i lo = _mm256_castsi256_si128(chunk);
                out_pos += compress_chunk_pshufb_avx2(lo, mask_lo_lane, out + out_pos);
            }
            uint16_t mask_hi_lane = (mask >> 16) & 0xFFFF;
            if (mask_hi_lane == 0) {
                _mm_storeu_si128((__m128i *)(out + out_pos), _mm256_extracti128_si256(chunk, 1));
                out_pos += 16;
            } else if (mask_hi_lane != 0xFFFF) {
                __m128i hi = _mm256_extracti128_si256(chunk, 1);
                out_pos += compress_chunk_pshufb_avx2(hi, mask_hi_lane, out + out_pos);
            }
        }
    }

    // Scalar tail
    for (; i < len; i++) {
        if (data[i] < 0x80)
            out[out_pos++] = data[i];
    }
    return out_pos;
}

/**
 * Check if all bytes are ASCII using AVX2 (32 bytes at a time).
 */
bool simd_is_ascii_text_avx2(const uint8_t *text, size_t length) {
    size_t i = 0;
    for (; i + 32 <= length; i += 32) {
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(text + i));
        if (_mm256_movemask_epi8(chunk) != 0)
            return false;
    }
    for (; i < length; i++) {
        if (text[i] & 0x80)
            return false;
    }
    return true;
}

/**
 * Convert ASCII to lowercase using AVX2 (32 bytes at a time).
 */
void simd_to_lowercase_ascii_avx2(const uint8_t *input, size_t len, uint8_t *output) {
    size_t i = 0;
    const __m256i offset = _mm256_set1_epi8(0x20);
    const __m256i upper_a = _mm256_set1_epi8('A');

    for (; i + 32 <= len; i += 32) {
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(input + i));
        __m256i sub_a = _mm256_sub_epi8(chunk, upper_a);
        __m256i in_range = _mm256_cmpgt_epi8(_mm256_set1_epi8(26), sub_a);
        __m256i non_neg = _mm256_cmpgt_epi8(sub_a, _mm256_set1_epi8(-1));
        __m256i is_upper = _mm256_and_si256(in_range, non_neg);
        __m256i to_add = _mm256_and_si256(is_upper, offset);
        __m256i result = _mm256_or_si256(chunk, to_add);
        _mm256_storeu_si256((__m256i *)(output + i), result);
    }
    for (; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'A' && c <= 'Z') ? c + 0x20 : c;
    }
}

/**
 * Convert ASCII to uppercase using AVX2 (32 bytes at a time).
 */
void simd_to_uppercase_ascii_avx2(const uint8_t *input, size_t len, uint8_t *output) {
    size_t i = 0;
    const __m256i offset = _mm256_set1_epi8(0x20);
    const __m256i lower_a = _mm256_set1_epi8('a');

    for (; i + 32 <= len; i += 32) {
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(input + i));
        __m256i sub_a = _mm256_sub_epi8(chunk, lower_a);
        __m256i in_range = _mm256_cmpgt_epi8(_mm256_set1_epi8(26), sub_a);
        __m256i non_neg = _mm256_cmpgt_epi8(sub_a, _mm256_set1_epi8(-1));
        __m256i is_lower = _mm256_and_si256(in_range, non_neg);
        __m256i to_sub = _mm256_and_si256(is_lower, offset);
        __m256i result = _mm256_andnot_si256(to_sub, chunk);
        _mm256_storeu_si256((__m256i *)(output + i), result);
    }
    for (; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'a' && c <= 'z') ? c - 0x20 : c;
    }
}

#endif  // TARGET_X86_64 && __AVX2__
