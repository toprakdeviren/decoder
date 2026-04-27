/**
 * SIMD ARM64 NEON implementations.
 *
 * Contains all NEON-accelerated Unicode operations:
 *   - UTF-8 validation (LUT-based branchless, simdjson-inspired)
 *   - Codepoint counting
 *   - ASCII detection (branchless OR accumulator)
 *   - ASCII compression (vqtbl1q_u8 branchless)
 *   - Case conversion (branchless vbsl)
 */

#include "simd_internal.h"

#if TARGET_ARM64 && defined(__ARM_NEON)

/**
 * Find first non-ASCII byte using NEON.
 *
 * Strategy: Load 16 bytes, use vmaxvq_u8 to find the max byte value.
 * If max >= 0x80, at least one byte is non-ASCII. Then use narrowing
 * shift + ctz to find the exact position.
 */
bool simd_find_non_ascii_neon(const uint8_t *data, size_t len, size_t *idx) {
    size_t i = 0;
    const uint8x16_t threshold = vdupq_n_u8(0x80);

    for (; i + 16 <= len; i += 16) {
        PREFETCH_R(data + i + 64);
        uint8x16_t chunk = vld1q_u8(data + i);
        // Each lane: 0xFF if byte >= 0x80, else 0x00
        uint8x16_t high_bits = vcgeq_u8(chunk, threshold);
        // Reduce: if any lane is non-zero, we have a non-ASCII byte
        uint64_t lo = vgetq_lane_u64(vreinterpretq_u64_u8(high_bits), 0);
        uint64_t hi = vgetq_lane_u64(vreinterpretq_u64_u8(high_bits), 1);
        if (UNLIKELY(lo != 0)) {
            *idx = i + (__builtin_ctzll(lo) / 8);
            return true;
        }
        if (UNLIKELY(hi != 0)) {
            *idx = i + 8 + (__builtin_ctzll(hi) / 8);
            return true;
        }
    }

    // Handle remaining bytes
    for (; i < len; i++) {
        if (UNLIKELY(data[i] & 0x80)) {
            *idx = i;
            return true;
        }
    }
    return false;
}

/**
 * Count UTF-8 codepoints using NEON.
 *
 * Strategy: A codepoint starts at every byte that is NOT a continuation byte.
 * Continuation bytes: (byte & 0xC0) == 0x80, i.e. in range [0x80, 0xBF].
 * Count non-continuation bytes = total bytes - continuation bytes.
 *
 * We use: continuation = (byte >= 0x80) AND (byte < 0xC0)
 * Then count the continuation bytes per chunk and subtract.
 */
size_t simd_count_codepoints_utf8_neon(const uint8_t *data, size_t len) {
    size_t count = 0;
    size_t i = 0;

    const uint8x16_t mask_c0 = vdupq_n_u8(0xC0);
    const uint8x16_t val_80 = vdupq_n_u8(0x80);

    for (; i + 16 <= len; i += 16) {
        PREFETCH_R(data + i + 64);
        uint8x16_t chunk = vld1q_u8(data + i);
        // (byte & 0xC0) == 0x80 → continuation byte
        uint8x16_t masked = vandq_u8(chunk, mask_c0);
        uint8x16_t is_cont = vceqq_u8(masked, val_80);
        // is_cont lanes are 0xFF for continuation, 0x00 otherwise.
        // Right-shift by 7 to get 0x01 per continuation byte, then sum.
        uint8x16_t cont_ones = vshrq_n_u8(is_cont, 7);
        uint32_t n_cont = vaddvq_u8(cont_ones);
        count += 16 - n_cont;
    }

    // Handle remaining bytes with generic implementation
    count += simd_count_codepoints_utf8_generic(data + i, len - i);
    return count;
}

/**
 * Validate UTF-8 using NEON — LUT-based branchless validation (simdjson-inspired).
 *
 * Uses 3 nibble-indexed lookup tables via vqtbl1q_u8 to classify byte pairs
 * and detect all UTF-8 constraint violations in a single AND operation.
 * Errors are accumulated across the entire loop and checked once at the end.
 *
 * Part 1 — Byte-pair validation (3-LUT AND):
 *   For each position i, we examine the pair (data[i-1], data[i]):
 *     LUT1[prev_byte >> 4]    — what errors can the previous high nibble cause?
 *     LUT2[prev_byte & 0x0F]  — what errors can the previous low nibble cause?
 *     LUT3[cur_byte >> 4]     — what errors can the current high nibble indicate?
 *   Real error iff all three agree: (LUT1 & LUT2 & LUT3) != 0
 *
 * Part 2 — Multi-byte length check (saturating subtract):
 *   prev2 >= 0xE0 (3/4-byte lead 2 back)  → current must be continuation
 *   prev3 >= 0xF0 (4-byte lead 3 back)    → current must be continuation
 *   XOR with actual is_continuation to find mismatches.
 *
 * Error categories (bit flags):
 *   TOO_SHORT  (0x01) — lead byte not followed by enough continuations
 *   TOO_LONG   (0x02) — unexpected continuation byte
 *   OVERLONG_2 (0x04) — 0xC0-0xC1 (overlong 2-byte encoding)
 *   OVERLONG_3 (0x08) — 0xE0 followed by 0x80-0x9F
 *   OVERLONG_4 (0x10) — 0xF0 followed by 0x80-0x8F
 *   SURROGATE  (0x20) — 0xED followed by 0xA0-0xBF
 *   TOO_LARGE  (0x40) — 0xF4 followed by 0x90+, or 0xF5+
 *   TWO_CONTS  (0x80) — continuation after ASCII/continuation (not after lead)
 */
bool simd_utf8_validate_neon(const uint8_t *data, size_t len) {
// Error category bit flags
#define V_TOO_SHORT 0x01
#define V_TOO_LONG 0x02
#define V_OVERLONG_2 0x04
#define V_OVERLONG_3 0x08
#define V_OVERLONG_4 0x10
#define V_SURROGATE 0x20
#define V_TOO_LARGE 0x40
#define V_TWO_CONTS 0x80
#define V_CARRY (V_TOO_SHORT | V_TOO_LONG | V_TWO_CONTS)

    // -------------------------------------------------------------------------
    // LUT1: indexed by HIGH nibble of PREVIOUS byte
    // -------------------------------------------------------------------------
    static const uint8_t lut1_data[16] = {
        V_TOO_LONG,
        V_TOO_LONG,
        V_TOO_LONG,
        V_TOO_LONG,  // 0x0-0x3 (ASCII)
        V_TOO_LONG,
        V_TOO_LONG,
        V_TOO_LONG,
        V_TOO_LONG,                                // 0x4-0x7 (ASCII)
        V_TWO_CONTS | V_TOO_LONG,                  // 0x8 (cont)
        V_TWO_CONTS | V_TOO_LONG,                  // 0x9 (cont)
        V_TWO_CONTS | V_TOO_LONG,                  // 0xA (cont)
        V_TWO_CONTS | V_TOO_LONG,                  // 0xB (cont)
        V_TOO_SHORT | V_OVERLONG_2,                // 0xC (2-byte lead)
        V_TOO_SHORT,                               // 0xD (2-byte lead)
        V_TOO_SHORT | V_OVERLONG_3 | V_SURROGATE,  // 0xE (3-byte lead)
        V_TOO_SHORT | V_TOO_LARGE | V_OVERLONG_4,  // 0xF (4-byte lead)
    };

    // -------------------------------------------------------------------------
    // LUT2: indexed by LOW nibble of PREVIOUS byte
    // -------------------------------------------------------------------------
    static const uint8_t lut2_data[16] = {
        V_CARRY | V_OVERLONG_2 | V_OVERLONG_3 | V_OVERLONG_4,  // 0x0: C0,E0,F0
        V_CARRY | V_OVERLONG_2,                                // 0x1: C1
        V_CARRY,                                               // 0x2
        V_CARRY,                                               // 0x3
        V_CARRY | V_TOO_LARGE,                                 // 0x4: F4
        V_CARRY | V_TOO_LARGE,                                 // 0x5: F5+
        V_CARRY | V_TOO_LARGE,                                 // 0x6
        V_CARRY | V_TOO_LARGE,                                 // 0x7
        V_CARRY | V_TOO_LARGE,                                 // 0x8
        V_CARRY | V_TOO_LARGE,                                 // 0x9
        V_CARRY | V_TOO_LARGE,                                 // 0xA
        V_CARRY | V_TOO_LARGE,                                 // 0xB
        V_CARRY | V_TOO_LARGE,                                 // 0xC
        V_CARRY | V_TOO_LARGE | V_SURROGATE,                   // 0xD: ED
        V_CARRY | V_TOO_LARGE,                                 // 0xE
        V_CARRY | V_TOO_LARGE,                                 // 0xF
    };

    // -------------------------------------------------------------------------
    // LUT3: indexed by HIGH nibble of CURRENT byte
    // -------------------------------------------------------------------------
    static const uint8_t lut3_data[16] = {
        V_TOO_SHORT,
        V_TOO_SHORT,
        V_TOO_SHORT,
        V_TOO_SHORT,  // 0x0-0x3 (ASCII)
        V_TOO_SHORT,
        V_TOO_SHORT,
        V_TOO_SHORT,
        V_TOO_SHORT,                                                            // 0x4-0x7 (ASCII)
        V_TOO_LONG | V_TWO_CONTS | V_OVERLONG_2 | V_OVERLONG_3 | V_OVERLONG_4,  // 0x8
        V_TOO_LONG | V_TWO_CONTS | V_OVERLONG_2 | V_OVERLONG_3 | V_TOO_LARGE,   // 0x9
        V_TOO_LONG | V_TWO_CONTS | V_OVERLONG_2 | V_SURROGATE | V_TOO_LARGE,    // 0xA
        V_TOO_LONG | V_TWO_CONTS | V_OVERLONG_2 | V_SURROGATE | V_TOO_LARGE,    // 0xB
        V_TOO_SHORT | V_OVERLONG_2,
        V_TOO_SHORT,  // 0xC-0xD (2-byte lead)
        V_TOO_SHORT,
        V_TOO_SHORT,  // 0xE-0xF (3/4-byte lead)
    };

    // Load LUTs into NEON registers
    const uint8x16_t lut1 = vld1q_u8(lut1_data);
    const uint8x16_t lut2 = vld1q_u8(lut2_data);
    const uint8x16_t lut3 = vld1q_u8(lut3_data);
    const uint8x16_t nibble_mask = vdupq_n_u8(0x0F);

    // Error accumulator — branchless: OR all errors, check once at the end
    uint8x16_t errors = vdupq_n_u8(0);

    // Previous chunk's last byte (for cross-chunk prev1/prev2/prev3)
    uint8x16_t prev_input = vdupq_n_u8(0);

    // Track "incomplete" multi-byte sequence from previous chunk
    // (nonzero where a continuation byte is still expected)
    uint8x16_t prev_incomplete = vdupq_n_u8(0);

    size_t i = 0;
    for (; i + 19 <= len; i += 16) {
        PREFETCH_R(data + i + 64);
        uint8x16_t input = vld1q_u8(data + i);

        // Fast path: if entire chunk is ASCII, skip expensive checks
        if (LIKELY(vmaxvq_u8(input) < 0x80)) {
            // Any pending incomplete sequence from prev chunk is an error
            errors = vorrq_u8(errors, prev_incomplete);
            prev_input = input;
            prev_incomplete = vdupq_n_u8(0);
            continue;
        }

        // =====================================================================
        // Part 1: 3-LUT byte-pair validation
        // =====================================================================
        uint8x16_t prev1 = vextq_u8(prev_input, input, 15);

        uint8x16_t prev1_hi = vshrq_n_u8(prev1, 4);
        uint8x16_t prev1_lo = vandq_u8(prev1, nibble_mask);
        uint8x16_t cur_hi = vshrq_n_u8(input, 4);

        uint8x16_t e1 = vqtbl1q_u8(lut1, prev1_hi);
        uint8x16_t e2 = vqtbl1q_u8(lut2, prev1_lo);
        uint8x16_t e3 = vqtbl1q_u8(lut3, cur_hi);

        uint8x16_t pair_errors = vandq_u8(vandq_u8(e1, e2), e3);

        // =====================================================================
        // Part 2: Multi-byte length check (saturating subtract)
        // =====================================================================
        uint8x16_t prev2 = vextq_u8(prev_input, input, 14);
        uint8x16_t prev3 = vextq_u8(prev_input, input, 13);

        uint8x16_t is_third = vqsubq_u8(prev2, vdupq_n_u8(0xDF));
        uint8x16_t is_fourth = vqsubq_u8(prev3, vdupq_n_u8(0xEF));

        uint8x16_t must_be_cont = vorrq_u8(is_third, is_fourth);

        uint8x16_t masked_c0 = vandq_u8(input, vdupq_n_u8(0xC0));
        uint8x16_t is_cont = vceqq_u8(masked_c0, vdupq_n_u8(0x80));

        uint8x16_t must_mask = vcgtq_u8(must_be_cont, vdupq_n_u8(0));
        uint8x16_t length_errors = vbicq_u8(must_mask, is_cont);

        errors = vorrq_u8(errors, vorrq_u8(pair_errors, length_errors));

        // =====================================================================
        // Track incomplete sequences for next chunk
        // =====================================================================
        uint8x16_t is_incomplete_2 = vqsubq_u8(input, vdupq_n_u8(0xBF));  // >= 0xC0
        uint8x16_t is_incomplete_3 = vqsubq_u8(input, vdupq_n_u8(0xDF));  // >= 0xE0
        uint8x16_t is_incomplete_4 = vqsubq_u8(input, vdupq_n_u8(0xEF));  // >= 0xF0

        uint8x16_t zero = vdupq_n_u8(0);
        uint8x16_t inc_shift1 = vextq_u8(is_incomplete_2, zero, 15);
        uint8x16_t inc_shift2 = vextq_u8(is_incomplete_3, zero, 14);
        uint8x16_t inc_shift3 = vextq_u8(is_incomplete_4, zero, 13);

        prev_incomplete = vorrq_u8(vorrq_u8(inc_shift1, inc_shift2), inc_shift3);

        prev_input = input;
    }

    // Any remaining incomplete sequence is an error
    if (vmaxvq_u8(prev_incomplete) != 0 && i >= len) {
        return false;  // Incomplete sequence at end of input
    }

    // Check accumulated errors
    if (vmaxvq_u8(errors) != 0) {
        return false;
    }

    size_t tail_start = (i >= 3) ? (i - 3) : 0;
    return simd_utf8_validate_generic(data + tail_start, len - tail_start);

#undef V_TOO_SHORT
#undef V_TOO_LONG
#undef V_OVERLONG_2
#undef V_OVERLONG_3
#undef V_OVERLONG_4
#undef V_SURROGATE
#undef V_TOO_LARGE
#undef V_TWO_CONTS
#undef V_CARRY
}

/**
 * Classify UTF-8 bytes using NEON — parallel bitmask generation.
 */
size_t simd_classify_utf8_neon(const uint8_t *data, size_t len, uint64_t *lead_mask,
                               uint64_t *cont_mask) {
    *lead_mask = 0;
    *cont_mask = 0;

    size_t to_process = (len < 64) ? len : 64;
    const uint8x16_t mask_c0 = vdupq_n_u8(0xC0);
    const uint8x16_t val_80 = vdupq_n_u8(0x80);

    static const uint8_t bit_table[16] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80,
                                          0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
    const uint8x16_t bit_pos = vld1q_u8(bit_table);

    size_t i = 0;
    for (; i + 16 <= to_process; i += 16) {
        uint8x16_t chunk = vld1q_u8(data + i);

        uint8x16_t masked = vandq_u8(chunk, mask_c0);
        uint8x16_t is_cont = vceqq_u8(masked, val_80);

        uint8x16_t cont_bits_vec = vandq_u8(is_cont, bit_pos);

        uint8_t lo_byte = vaddv_u8(vget_low_u8(cont_bits_vec));
        uint8_t hi_byte = vaddv_u8(vget_high_u8(cont_bits_vec));
        uint16_t cont_16 = (uint16_t)lo_byte | ((uint16_t)hi_byte << 8);
        uint16_t lead_16 = (~cont_16) & 0xFFFF;

        *cont_mask |= ((uint64_t)cont_16 << i);
        *lead_mask |= ((uint64_t)lead_16 << i);
    }

    // Handle remaining bytes (< 16)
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
 * Helper: extract a 16-bit bitmask from a NEON comparison result.
 * Each bit corresponds to one byte lane: 1 if the lane is 0xFF, 0 if 0x00.
 * Uses the bit_table + vaddv reduction — no movemask on NEON.
 */
static inline uint16_t neon_movemask(uint8x16_t cmp) {
    static const uint8_t bit_table[16] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80,
                                          0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
    uint8x16_t bit_pos = vld1q_u8(bit_table);
    uint8x16_t bits = vandq_u8(cmp, bit_pos);
    uint8_t lo = vaddv_u8(vget_low_u8(bits));
    uint8_t hi = vaddv_u8(vget_high_u8(bits));
    return (uint16_t)lo | ((uint16_t)hi << 8);
}

/**
 * Helper: branchless compress one 16-byte chunk using NEON vqtbl1q_u8.
 * This is the NEON equivalent of the SSSE3 pshufb compress.
 *
 * Returns the number of ASCII bytes written.
 */
static inline size_t compress_chunk_neon_tbl(uint8x16_t chunk, uint16_t ascii_mask, uint8_t *out) {
    uint8_t mask_lo = ascii_mask & 0xFF;
    uint8_t mask_hi = (ascii_mask >> 8) & 0xFF;
    size_t written = 0;

    // Low half: bytes 0-7
    uint8x8_t shuf_lo_8 = vld1_u8(g_compress_shuffle_lut[mask_lo]);
    uint8x16_t shuf_lo = vcombine_u8(shuf_lo_8, vdup_n_u8(0x80));
    uint8x16_t compressed_lo = vqtbl1q_u8(chunk, shuf_lo);
    size_t count_lo = (size_t)__builtin_popcount(mask_lo);
    uint64_t packed_lo = vget_lane_u64(vreinterpret_u64_u8(vget_low_u8(compressed_lo)), 0);
    simd_store_partial_u64(out + written, packed_lo, count_lo);
    written += count_lo;

    // High half: bytes 8-15
    uint8x8_t shuf_hi_base = vld1_u8(g_compress_shuffle_lut[mask_hi]);
    uint8x16_t shuf_hi = vcombine_u8(vadd_u8(shuf_hi_base, vdup_n_u8(8)), vdup_n_u8(0x80));
    uint8x16_t compressed_hi = vqtbl1q_u8(chunk, shuf_hi);
    size_t count_hi = (size_t)__builtin_popcount(mask_hi);
    uint64_t packed_hi = vget_lane_u64(vreinterpret_u64_u8(vget_low_u8(compressed_hi)), 0);
    simd_store_partial_u64(out + written, packed_hi, count_hi);
    written += count_hi;

    return written;
}

/**
 * Compress ASCII using NEON — branchless mixed-data path via vqtbl1q_u8.
 */
size_t simd_compress_ascii_neon(const uint8_t *data, size_t len, uint8_t *out) {
    size_t out_pos = 0;
    size_t i = 0;

    for (; i + 16 <= len; i += 16) {
        PREFETCH_R(data + i + 64);
        uint8x16_t chunk = vld1q_u8(data + i);
        uint8_t max_byte = vmaxvq_u8(chunk);

        if (LIKELY(max_byte < 0x80)) {
            // All ASCII — bulk copy 16 bytes
            vst1q_u8(out + out_pos, chunk);
            out_pos += 16;
        } else {
            // Check if any ASCII at all
            uint8_t min_byte = vminvq_u8(chunk);
            if (UNLIKELY(min_byte >= 0x80)) {
                // All non-ASCII — skip entire chunk
                continue;
            }

            // Mixed: branchless tbl compression
            uint8x16_t is_ascii = vcltq_u8(chunk, vdupq_n_u8(0x80));
            uint16_t ascii_mask = neon_movemask(is_ascii);

            out_pos += compress_chunk_neon_tbl(chunk, ascii_mask, out + out_pos);
        }
    }

    // Scalar tail
    for (; i < len; i++) {
        if (data[i] < 0x80) {
            out[out_pos++] = data[i];
        }
    }

    return out_pos;
}

/**
 * Check if all bytes are ASCII using NEON — branchless OR accumulator.
 *
 * Instead of branching on every 16-byte chunk, we OR all chunks into a
 * single accumulator register. If any byte anywhere had bit 7 set, the
 * accumulator will have it too. One vmaxvq_u8 check at the very end
 * determines the result.
 *
 * Benefits:
 *   - Zero branches in the hot loop (eliminates misprediction entirely)
 *   - Better ILP: CPU can pipeline loads + ORs without data-dependent branches
 *   - 4x unrolled inner loop processes 64 bytes per iteration
 *
 * Trade-off: always scans the full input even if non-ASCII appears early.
 * For the common case (all-ASCII validation), this is strictly faster.
 * For rare non-ASCII cases, the extra work is negligible vs branch cost.
 */
bool simd_is_ascii_text_neon(const uint8_t *text, size_t length) {
    size_t i = 0;
    uint8x16_t acc = vdupq_n_u8(0);

    // 4x unrolled: 64 bytes per iteration, zero branches
    for (; i + 64 <= length; i += 64) {
        PREFETCH_R(text + i + 128);
        uint8x16_t a = vld1q_u8(text + i);
        uint8x16_t b = vld1q_u8(text + i + 16);
        uint8x16_t c = vld1q_u8(text + i + 32);
        uint8x16_t d = vld1q_u8(text + i + 48);
        acc = vorrq_u8(acc, vorrq_u8(vorrq_u8(a, b), vorrq_u8(c, d)));
    }

    // Remaining 16-byte chunks
    for (; i + 16 <= length; i += 16) {
        acc = vorrq_u8(acc, vld1q_u8(text + i));
    }

    // Check accumulator: any high bit set?
    if (vmaxvq_u8(acc) >= 0x80) {
        return false;
    }

    // Scalar tail
    for (; i < length; i++) {
        if (UNLIKELY(text[i] & 0x80)) {
            return false;
        }
    }
    return true;
}

/**
 * Convert ASCII to lowercase using NEON.
 * For each byte: if 'A' <= byte <= 'Z', add 0x20 to convert to lowercase.
 * Uses saturating comparisons and bitwise select.
 */
void simd_to_lowercase_ascii_neon(const uint8_t *input, size_t len, uint8_t *output) {
    size_t i = 0;
    const uint8x16_t offset = vdupq_n_u8(0x20);
    const uint8x16_t upper_a = vdupq_n_u8('A');
    const uint8x16_t upper_z = vdupq_n_u8('Z');

    for (; i + 16 <= len; i += 16) {
        PREFETCH_R(input + i + 64);
        PREFETCH_W(output + i + 64);
        uint8x16_t chunk = vld1q_u8(input + i);
        uint8x16_t ge_a = vcgeq_u8(chunk, upper_a);
        uint8x16_t le_z = vcleq_u8(chunk, upper_z);
        uint8x16_t is_upper = vandq_u8(ge_a, le_z);
        uint8x16_t lowered = vaddq_u8(chunk, offset);
        uint8x16_t result = vbslq_u8(is_upper, lowered, chunk);
        vst1q_u8(output + i, result);
    }

    // Scalar tail
    for (; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'A' && c <= 'Z') ? c + 0x20 : c;
    }
}

/**
 * Convert ASCII to uppercase using NEON.
 */
void simd_to_uppercase_ascii_neon(const uint8_t *input, size_t len, uint8_t *output) {
    size_t i = 0;
    const uint8x16_t offset = vdupq_n_u8(0x20);
    const uint8x16_t lower_a = vdupq_n_u8('a');
    const uint8x16_t lower_z = vdupq_n_u8('z');

    for (; i + 16 <= len; i += 16) {
        PREFETCH_R(input + i + 64);
        PREFETCH_W(output + i + 64);
        uint8x16_t chunk = vld1q_u8(input + i);
        uint8x16_t ge_a = vcgeq_u8(chunk, lower_a);
        uint8x16_t le_z = vcleq_u8(chunk, lower_z);
        uint8x16_t is_lower = vandq_u8(ge_a, le_z);
        uint8x16_t uppered = vsubq_u8(chunk, offset);
        uint8x16_t result = vbslq_u8(is_lower, uppered, chunk);
        vst1q_u8(output + i, result);
    }

    for (; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'a' && c <= 'z') ? c - 0x20 : c;
    }
}

#endif  // TARGET_ARM64 && __ARM_NEON
