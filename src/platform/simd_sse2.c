/**
 * SIMD x86_64 SSE2 and SSSE3 implementations.
 *
 * Contains all SSE2-accelerated Unicode operations:
 *   - UTF-8 validation (full parallel SIMD)
 *   - Codepoint counting
 *   - ASCII detection
 *   - ASCII compression (SSE2 basic + SSSE3 pshufb branchless)
 *   - Case conversion (branchless)
 */

#include "simd_internal.h"

#if TARGET_X86_64 && defined(__SSE2__)

/**
 * Find first non-ASCII byte using SSE2.
 *
 * Strategy: _mm_movemask_epi8 extracts the MSB (high bit) of each byte.
 * For ASCII bytes (< 0x80), MSB = 0. For non-ASCII (>= 0x80), MSB = 1.
 * So movemask result != 0 means we found a non-ASCII byte.
 */
bool simd_find_non_ascii_sse2(const uint8_t *data, size_t len, size_t *idx) {
    size_t i = 0;
    for (; i + 16 <= len; i += 16) {
        __m128i chunk = _mm_loadu_si128((const __m128i *)(data + i));
        uint32_t mask = (uint32_t)_mm_movemask_epi8(chunk);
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
 * Count UTF-8 codepoints using SSE2.
 *
 * Strategy: Count bytes where (byte & 0xC0) != 0x80, i.e. non-continuation bytes.
 */
size_t simd_count_codepoints_utf8_sse2(const uint8_t *data, size_t len) {
    size_t count = 0;
    size_t i = 0;

    const __m128i mask_c0 = _mm_set1_epi8((char)0xC0);
    const __m128i val_80 = _mm_set1_epi8((char)0x80);

    for (; i + 16 <= len; i += 16) {
        __m128i chunk = _mm_loadu_si128((const __m128i *)(data + i));
        __m128i masked = _mm_and_si128(chunk, mask_c0);
        __m128i is_cont = _mm_cmpeq_epi8(masked, val_80);
        uint32_t cont_bits = (uint32_t)_mm_movemask_epi8(is_cont);
        count += 16 - (size_t)__builtin_popcount(cont_bits);
    }

    // Handle remaining bytes
    count += simd_count_codepoints_utf8_generic(data + i, len - i);
    return count;
}

/**
 * Validate UTF-8 using SSE2 — Full parallel SIMD validation.
 *
 * Fully vectorized approach similar to the NEON implementation.
 * Validates all UTF-8 constraints (continuation counts, overlong,
 * surrogate, too-large) entirely in SIMD registers.
 * Falls back to scalar only for the final <16 byte tail.
 */
bool simd_utf8_validate_sse2(const uint8_t *data, size_t len) {
    size_t i = 0;

    // Track continuation bytes expected from previous chunk
    __m128i prev_cont_expected = _mm_setzero_si128();

    const __m128i mask_c0 = _mm_set1_epi8((char)0xC0);
    const __m128i val_80 = _mm_set1_epi8((char)0x80);

    for (; i + 17 <= len; i += 16) {
        __m128i input = _mm_loadu_si128((const __m128i *)(data + i));

        // Fast path: all ASCII
        uint32_t hi_bits = (uint32_t)_mm_movemask_epi8(input);
        if (hi_bits == 0) {
            if (_mm_movemask_epi8(prev_cont_expected) != 0) {
                return false;
            }
            prev_cont_expected = _mm_setzero_si128();
            continue;
        }

        // --- Byte classification ---
        __m128i masked = _mm_and_si128(input, mask_c0);
        __m128i is_cont = _mm_cmpeq_epi8(masked, val_80);

        __m128i hi_nibble = _mm_and_si128(_mm_srli_epi16(input, 4), _mm_set1_epi8(0x0F));

        __m128i is_lead2 = _mm_or_si128(_mm_cmpeq_epi8(hi_nibble, _mm_set1_epi8(0x0C)),
                                        _mm_cmpeq_epi8(hi_nibble, _mm_set1_epi8(0x0D)));
        __m128i is_lead3 = _mm_cmpeq_epi8(hi_nibble, _mm_set1_epi8(0x0E));
        __m128i is_lead4 = _mm_cmpeq_epi8(hi_nibble, _mm_set1_epi8(0x0F));

        // --- Check: every byte is ASCII, a lead, or continuation ---
        __m128i is_ascii = _mm_cmpeq_epi8(_mm_and_si128(input, val_80), _mm_setzero_si128());
        __m128i is_any_lead = _mm_or_si128(_mm_or_si128(is_lead2, is_lead3), is_lead4);
        __m128i is_valid_type = _mm_or_si128(_mm_or_si128(is_ascii, is_any_lead), is_cont);
        if ((uint32_t)_mm_movemask_epi8(is_valid_type) != 0xFFFF) {
            return false;
        }

        // --- Build continuation-expected mask ---
        __m128i l2_shift1 = _mm_slli_si128(is_lead2, 1);
        __m128i expect1 = _mm_or_si128(l2_shift1, prev_cont_expected);

        __m128i l3_shift1 = _mm_slli_si128(is_lead3, 1);
        __m128i l3_shift2 = _mm_slli_si128(is_lead3, 2);

        __m128i l4_shift1 = _mm_slli_si128(is_lead4, 1);
        __m128i l4_shift2 = _mm_slli_si128(is_lead4, 2);
        __m128i l4_shift3 = _mm_slli_si128(is_lead4, 3);

        __m128i cont_expected =
            _mm_or_si128(_mm_or_si128(expect1, _mm_or_si128(l3_shift1, l3_shift2)),
                         _mm_or_si128(_mm_or_si128(l4_shift1, l4_shift2), l4_shift3));

        // Check: continuation bytes must appear exactly where expected
        __m128i mismatch = _mm_xor_si128(is_cont, cont_expected);
        if (_mm_movemask_epi8(mismatch) != 0) {
            return false;
        }

        // --- Overlong checks ---
        // 2-byte overlong: 0xC0 and 0xC1
        __m128i ge_c0 = _mm_cmpeq_epi8(_mm_max_epu8(input, _mm_set1_epi8((char)0xC0)), input);
        __m128i le_c1 = _mm_cmpeq_epi8(_mm_min_epu8(input, _mm_set1_epi8((char)0xC1)), input);
        __m128i is_c0_c1 = _mm_and_si128(ge_c0, le_c1);
        if (_mm_movemask_epi8(is_c0_c1) != 0)
            return false;

        // One-byte lookahead is guaranteed by the loop bound.
        __m128i next = _mm_loadu_si128((const __m128i *)(data + i + 1));

        // 3-byte overlong: 0xE0 followed by < 0xA0
        __m128i is_e0 = _mm_cmpeq_epi8(input, _mm_set1_epi8((char)0xE0));
        if (_mm_movemask_epi8(is_e0) != 0) {
            __m128i next_lt_a0 =
                _mm_cmpeq_epi8(_mm_min_epu8(next, _mm_set1_epi8((char)0x9F)), next);
            __m128i bad3 = _mm_and_si128(is_e0, next_lt_a0);
            if (_mm_movemask_epi8(bad3) != 0)
                return false;
        }

        // Surrogate check: 0xED followed by >= 0xA0
        __m128i is_ed = _mm_cmpeq_epi8(input, _mm_set1_epi8((char)0xED));
        if (_mm_movemask_epi8(is_ed) != 0) {
            __m128i next_ge_a0 =
                _mm_cmpeq_epi8(_mm_max_epu8(next, _mm_set1_epi8((char)0xA0)), next);
            __m128i bad_surr = _mm_and_si128(is_ed, next_ge_a0);
            if (_mm_movemask_epi8(bad_surr) != 0)
                return false;
        }

        // 4-byte overlong: 0xF0 followed by < 0x90
        __m128i is_f0 = _mm_cmpeq_epi8(input, _mm_set1_epi8((char)0xF0));
        if (_mm_movemask_epi8(is_f0) != 0) {
            __m128i next_lt_90 =
                _mm_cmpeq_epi8(_mm_min_epu8(next, _mm_set1_epi8((char)0x8F)), next);
            __m128i bad4 = _mm_and_si128(is_f0, next_lt_90);
            if (_mm_movemask_epi8(bad4) != 0)
                return false;
        }

        // Too large: byte > 0xF4
        __m128i too_large = _mm_cmpeq_epi8(_mm_max_epu8(input, _mm_set1_epi8((char)0xF5)), input);
        __m128i is_f5_plus =
            _mm_andnot_si128(_mm_cmpeq_epi8(input, _mm_set1_epi8((char)0xF4)), too_large);
        __m128i is_f5_lead =
            _mm_and_si128(is_f5_plus, _mm_andnot_si128(is_cont, _mm_set1_epi8((char)0xFF)));
        if (_mm_movemask_epi8(is_f5_lead) != 0)
            return false;

        // 0xF4 followed by > 0x8F
        __m128i is_f4 = _mm_cmpeq_epi8(input, _mm_set1_epi8((char)0xF4));
        if (_mm_movemask_epi8(is_f4) != 0) {
            __m128i next_gt_8f =
                _mm_cmpeq_epi8(_mm_max_epu8(next, _mm_set1_epi8((char)0x90)), next);
            __m128i bad_f4 = _mm_and_si128(is_f4, next_gt_8f);
            if (_mm_movemask_epi8(bad_f4) != 0)
                return false;
        }

        // --- Prepare carry for next chunk ---
        prev_cont_expected = _mm_setzero_si128();
        uint32_t lead2_mask = (uint32_t)_mm_movemask_epi8(is_lead2);
        uint32_t lead3_mask = (uint32_t)_mm_movemask_epi8(is_lead3);
        uint32_t lead4_mask = (uint32_t)_mm_movemask_epi8(is_lead4);

        uint8_t carry[16] = {0};
        if (lead2_mask & 0x8000)
            carry[0] = 0xFF;
        if (lead3_mask & 0x8000) {
            carry[0] = 0xFF;
            carry[1] = 0xFF;
        }
        if (lead4_mask & 0x8000) {
            carry[0] = 0xFF;
            carry[1] = 0xFF;
            carry[2] = 0xFF;
        }
        if (lead3_mask & 0x4000)
            carry[0] = 0xFF;
        if (lead4_mask & 0x4000) {
            carry[0] = 0xFF;
            carry[1] = 0xFF;
        }
        if (lead4_mask & 0x2000)
            carry[0] = 0xFF;

        prev_cont_expected = _mm_loadu_si128((const __m128i *)carry);
    }

    // Re-validate a 3-byte overlap so scalar tail handling preserves chunk context.
    size_t tail_start = (i >= 3) ? (i - 3) : 0;
    return simd_utf8_validate_generic(data + tail_start, len - tail_start);
}

/**
 * Classify UTF-8 bytes using SSE2.
 * Uses movemask to directly generate lead/continuation bitmasks.
 */
size_t simd_classify_utf8_sse2(const uint8_t *data, size_t len, uint64_t *lead_mask,
                               uint64_t *cont_mask) {
    *lead_mask = 0;
    *cont_mask = 0;

    size_t to_process = (len < 64) ? len : 64;
    const __m128i mask_c0 = _mm_set1_epi8((char)0xC0);
    const __m128i val_80 = _mm_set1_epi8((char)0x80);

    size_t i = 0;
    for (; i + 16 <= to_process; i += 16) {
        __m128i chunk = _mm_loadu_si128((const __m128i *)(data + i));
        __m128i masked = _mm_and_si128(chunk, mask_c0);
        __m128i is_cont = _mm_cmpeq_epi8(masked, val_80);
        uint32_t cont_bits = (uint32_t)_mm_movemask_epi8(is_cont);
        uint32_t lead_bits = (~cont_bits) & 0xFFFF;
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
 * Compress ASCII using SSE2.
 * Bulk-copies 16-byte chunks that are all ASCII.
 */
size_t simd_compress_ascii_sse2(const uint8_t *data, size_t len, uint8_t *out) {
    size_t out_pos = 0;
    size_t i = 0;
    for (; i + 16 <= len; i += 16) {
        __m128i chunk = _mm_loadu_si128((const __m128i *)(data + i));
        uint32_t mask = (uint32_t)_mm_movemask_epi8(chunk);
        if (LIKELY(mask == 0)) {
            _mm_storeu_si128((__m128i *)(out + out_pos), chunk);
            out_pos += 16;
        } else if (UNLIKELY(mask == 0xFFFF)) {
            continue;
        } else {
            for (size_t j = 0; j < 16; j++) {
                if ((data[i + j] & 0x80) == 0)
                    out[out_pos++] = data[i + j];
            }
        }
    }
    for (; i < len; i++) {
        if ((data[i] & 0x80) == 0)
            out[out_pos++] = data[i];
    }
    return out_pos;
}

// =============================================================================
// SSSE3: pshufb-based branchless ASCII compression
// =============================================================================

#if defined(__SSSE3__) || defined(__AVX2__)

static inline size_t compress_chunk_pshufb(__m128i chunk, uint32_t non_ascii_mask, uint8_t *out) {
    uint32_t ascii_mask = ~non_ascii_mask & 0xFFFF;
    uint8_t mask_lo = ascii_mask & 0xFF;
    uint8_t mask_hi = (ascii_mask >> 8) & 0xFF;
    size_t written = 0;

    // Low half: bytes 0-7
    __m128i shuf_lo = _mm_loadl_epi64((const __m128i *)g_compress_shuffle_lut[mask_lo]);
    __m128i compressed_lo = _mm_shuffle_epi8(chunk, shuf_lo);
    size_t count_lo = (size_t)__builtin_popcount(mask_lo);
    uint64_t packed_lo = (uint64_t)_mm_cvtsi128_si64(compressed_lo);
    simd_store_partial_u64(out + written, packed_lo, count_lo);
    written += count_lo;

    // High half: bytes 8-15
    __m128i shuf_hi_base = _mm_loadl_epi64((const __m128i *)g_compress_shuffle_lut[mask_hi]);
    __m128i shuf_hi = _mm_add_epi8(shuf_hi_base, _mm_set1_epi8(8));
    __m128i compressed_hi = _mm_shuffle_epi8(chunk, shuf_hi);
    size_t count_hi = (size_t)__builtin_popcount(mask_hi);
    uint64_t packed_hi = (uint64_t)_mm_cvtsi128_si64(compressed_hi);
    simd_store_partial_u64(out + written, packed_hi, count_hi);
    written += count_hi;

    return written;
}

/**
 * Compress ASCII bytes using SSSE3 pshufb — fully branchless mixed-data path.
 */
size_t simd_compress_ascii_ssse3(const uint8_t *data, size_t len, uint8_t *out) {
    size_t out_pos = 0;
    size_t i = 0;

    for (; i + 16 <= len; i += 16) {
        PREFETCH_R(data + i + 64);
        __m128i chunk = _mm_loadu_si128((const __m128i *)(data + i));
        uint32_t mask = (uint32_t)_mm_movemask_epi8(chunk);

        if (LIKELY(mask == 0)) {
            _mm_storeu_si128((__m128i *)(out + out_pos), chunk);
            out_pos += 16;
        } else if (UNLIKELY(mask == 0xFFFF)) {
            continue;
        } else {
            out_pos += compress_chunk_pshufb(chunk, mask, out + out_pos);
        }
    }

    // Scalar tail
    for (; i < len; i++) {
        if (data[i] < 0x80)
            out[out_pos++] = data[i];
    }
    return out_pos;
}
#endif  // defined(__SSSE3__) || defined(__AVX2__)

/**
 * Check if all bytes are ASCII using SSE2.
 * Uses movemask for fast "any byte >= 0x80" check.
 */
bool simd_is_ascii_text_sse2(const uint8_t *text, size_t length) {
    size_t i = 0;
    for (; i + 16 <= length; i += 16) {
        __m128i chunk = _mm_loadu_si128((const __m128i *)(text + i));
        if (_mm_movemask_epi8(chunk) != 0) {
            return false;
        }
    }
    for (; i < length; i++) {
        if (text[i] & 0x80)
            return false;
    }
    return true;
}

/**
 * Convert ASCII to lowercase using SSE2.
 * Branchless: for each byte in [A-Z], OR with 0x20.
 */
void simd_to_lowercase_ascii_sse2(const uint8_t *input, size_t len, uint8_t *output) {
    size_t i = 0;
    const __m128i offset = _mm_set1_epi8(0x20);
    const __m128i upper_a = _mm_set1_epi8('A');

    for (; i + 16 <= len; i += 16) {
        __m128i chunk = _mm_loadu_si128((const __m128i *)(input + i));
        __m128i sub_a = _mm_sub_epi8(chunk, upper_a);
        __m128i in_range = _mm_cmplt_epi8(sub_a, _mm_set1_epi8(26));
        __m128i non_neg = _mm_cmpgt_epi8(sub_a, _mm_set1_epi8(-1));
        __m128i is_upper = _mm_and_si128(in_range, non_neg);
        __m128i to_add = _mm_and_si128(is_upper, offset);
        __m128i result = _mm_or_si128(chunk, to_add);
        _mm_storeu_si128((__m128i *)(output + i), result);
    }
    for (; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'A' && c <= 'Z') ? c + 0x20 : c;
    }
}

/**
 * Convert ASCII to uppercase using SSE2.
 * Branchless: for each byte in [a-z], AND with ~0x20.
 */
void simd_to_uppercase_ascii_sse2(const uint8_t *input, size_t len, uint8_t *output) {
    size_t i = 0;
    const __m128i offset = _mm_set1_epi8(0x20);
    const __m128i lower_a = _mm_set1_epi8('a');

    for (; i + 16 <= len; i += 16) {
        __m128i chunk = _mm_loadu_si128((const __m128i *)(input + i));
        __m128i sub_a = _mm_sub_epi8(chunk, lower_a);
        __m128i in_range = _mm_cmplt_epi8(sub_a, _mm_set1_epi8(26));
        __m128i non_neg = _mm_cmpgt_epi8(sub_a, _mm_set1_epi8(-1));
        __m128i is_lower = _mm_and_si128(in_range, non_neg);
        __m128i to_sub = _mm_and_si128(is_lower, offset);
        __m128i result = _mm_andnot_si128(to_sub, chunk);
        _mm_storeu_si128((__m128i *)(output + i), result);
    }
    for (; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'a' && c <= 'z') ? c - 0x20 : c;
    }
}

#endif  // TARGET_X86_64 && __SSE2__
