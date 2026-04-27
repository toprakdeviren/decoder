/**
 * SIMD WebAssembly 128-bit implementations.
 *
 * Contains all wasm-simd128-accelerated Unicode operations:
 *   - UTF-8 validation (full parallel SIMD)
 *   - Codepoint counting
 *   - ASCII detection
 *   - ASCII compression
 *   - Case conversion (branchless)
 *
 * wasm_simd128 intrinsics map almost 1:1 to SSE2 (same 128-bit width).
 * This file is only compiled when targeting WASM with -msimd128.
 */

#include "simd_internal.h"

#if defined(__wasm_simd128__)
#include <wasm_simd128.h>

// ─── Helper: popcount for uint32 ─────────────────────────────────────────────
static inline size_t wasm_popcount32(uint32_t x) {
    x = x - ((x >> 1) & 0x55555555);
    x = (x & 0x33333333) + ((x >> 2) & 0x33333333);
    return (size_t)(((x + (x >> 4)) & 0x0F0F0F0F) * 0x01010101 >> 24);
}

// ─── Helper: count trailing zeros ────────────────────────────────────────────
static inline size_t wasm_ctz32(uint32_t x) {
    if (x == 0)
        return 32;
    size_t n = 0;
    while ((x & 1) == 0) {
        x >>= 1;
        n++;
    }
    return n;
}

// ─── Helper: extract bitmask of high bits (like SSE2 movemask) ───────────────
// wasm_i8x16_bitmask does exactly what _mm_movemask_epi8 does
static inline uint32_t wasm_movemask(v128_t v) {
    return (uint32_t)wasm_i8x16_bitmask(v);
}

/**
 * Find first non-ASCII byte using WASM SIMD128.
 * Same strategy as SSE2: bitmask extracts MSB of each byte.
 */
bool simd_find_non_ascii_wasm(const uint8_t *data, size_t len, size_t *idx) {
    size_t i = 0;
    for (; i + 16 <= len; i += 16) {
        v128_t chunk = wasm_v128_load(data + i);
        uint32_t mask = wasm_movemask(chunk);
        if (mask != 0) {
            *idx = i + wasm_ctz32(mask);
            return true;
        }
    }
    for (; i < len; i++) {
        if (data[i] & 0x80) {
            *idx = i;
            return true;
        }
    }
    return false;
}

/**
 * Count UTF-8 codepoints using WASM SIMD128.
 * Count bytes where (byte & 0xC0) != 0x80, i.e. non-continuation bytes.
 */
size_t simd_count_codepoints_utf8_wasm(const uint8_t *data, size_t len) {
    size_t count = 0;
    size_t i = 0;

    const v128_t mask_c0 = wasm_i8x16_splat((int8_t)0xC0);
    const v128_t val_80 = wasm_i8x16_splat((int8_t)0x80);

    for (; i + 16 <= len; i += 16) {
        v128_t chunk = wasm_v128_load(data + i);
        v128_t masked = wasm_v128_and(chunk, mask_c0);
        v128_t is_cont = wasm_i8x16_eq(masked, val_80);
        uint32_t cont_bits = wasm_movemask(is_cont);
        count += 16 - wasm_popcount32(cont_bits);
    }

    count += simd_count_codepoints_utf8_generic(data + i, len - i);
    return count;
}

/**
 * Validate UTF-8 using WASM SIMD128 — Full parallel SIMD validation.
 * Direct translation from SSE2 implementation.
 */
bool simd_utf8_validate_wasm(const uint8_t *data, size_t len) {
    size_t i = 0;
    v128_t prev_cont_expected = wasm_i8x16_splat(0);

    const v128_t mask_c0 = wasm_i8x16_splat((int8_t)0xC0);
    const v128_t val_80 = wasm_i8x16_splat((int8_t)0x80);
    const v128_t zero = wasm_i8x16_splat(0);

    for (; i + 17 <= len; i += 16) {
        v128_t input = wasm_v128_load(data + i);

        // Fast path: all ASCII
        uint32_t hi_bits = wasm_movemask(input);
        if (hi_bits == 0) {
            if (wasm_movemask(prev_cont_expected) != 0)
                return false;
            prev_cont_expected = zero;
            continue;
        }

        // Byte classification
        v128_t masked = wasm_v128_and(input, mask_c0);
        v128_t is_cont = wasm_i8x16_eq(masked, val_80);

        v128_t hi_nibble = wasm_v128_and(wasm_u16x8_shr(input, 4), wasm_i8x16_splat(0x0F));

        v128_t is_lead2 = wasm_v128_or(wasm_i8x16_eq(hi_nibble, wasm_i8x16_splat(0x0C)),
                                       wasm_i8x16_eq(hi_nibble, wasm_i8x16_splat(0x0D)));
        v128_t is_lead3 = wasm_i8x16_eq(hi_nibble, wasm_i8x16_splat(0x0E));
        v128_t is_lead4 = wasm_i8x16_eq(hi_nibble, wasm_i8x16_splat(0x0F));

        // Every byte must be ASCII, lead, or continuation
        v128_t is_ascii = wasm_i8x16_eq(wasm_v128_and(input, val_80), zero);
        v128_t is_any_lead = wasm_v128_or(wasm_v128_or(is_lead2, is_lead3), is_lead4);
        v128_t is_valid_type = wasm_v128_or(wasm_v128_or(is_ascii, is_any_lead), is_cont);
        if (wasm_movemask(is_valid_type) != 0xFFFF)
            return false;

        // Build continuation-expected mask
        // wasm_i8x16_shuffle acts like _mm_slli_si128 (byte shift left)
        // Shift left by N means: new[N..15] = old[0..15-N], new[0..N-1] = 0
        v128_t l2_shift1 = wasm_i8x16_shuffle(zero, is_lead2, 15, 16, 17, 18, 19, 20, 21, 22, 23,
                                              24, 25, 26, 27, 28, 29, 30);
        v128_t expect1 = wasm_v128_or(l2_shift1, prev_cont_expected);

        v128_t l3_shift1 = wasm_i8x16_shuffle(zero, is_lead3, 15, 16, 17, 18, 19, 20, 21, 22, 23,
                                              24, 25, 26, 27, 28, 29, 30);
        v128_t l3_shift2 = wasm_i8x16_shuffle(zero, is_lead3, 14, 15, 16, 17, 18, 19, 20, 21, 22,
                                              23, 24, 25, 26, 27, 28, 29);

        v128_t l4_shift1 = wasm_i8x16_shuffle(zero, is_lead4, 15, 16, 17, 18, 19, 20, 21, 22, 23,
                                              24, 25, 26, 27, 28, 29, 30);
        v128_t l4_shift2 = wasm_i8x16_shuffle(zero, is_lead4, 14, 15, 16, 17, 18, 19, 20, 21, 22,
                                              23, 24, 25, 26, 27, 28, 29);
        v128_t l4_shift3 = wasm_i8x16_shuffle(zero, is_lead4, 13, 14, 15, 16, 17, 18, 19, 20, 21,
                                              22, 23, 24, 25, 26, 27, 28);

        v128_t cont_expected =
            wasm_v128_or(wasm_v128_or(expect1, wasm_v128_or(l3_shift1, l3_shift2)),
                         wasm_v128_or(wasm_v128_or(l4_shift1, l4_shift2), l4_shift3));

        // Continuation bytes must appear exactly where expected
        v128_t mismatch = wasm_v128_xor(is_cont, cont_expected);
        if (wasm_movemask(mismatch) != 0)
            return false;

        // --- Overlong checks ---
        // 2-byte overlong: 0xC0 and 0xC1
        v128_t ge_c0 = wasm_i8x16_eq(wasm_u8x16_max(input, wasm_i8x16_splat((int8_t)0xC0)), input);
        v128_t le_c1 = wasm_i8x16_eq(wasm_u8x16_min(input, wasm_i8x16_splat((int8_t)0xC1)), input);
        if (wasm_movemask(wasm_v128_and(ge_c0, le_c1)) != 0)
            return false;

        // One-byte lookahead is guaranteed by the loop bound.
        v128_t next = wasm_v128_load(data + i + 1);

        // 3-byte overlong: 0xE0 followed by < 0xA0
        v128_t is_e0 = wasm_i8x16_eq(input, wasm_i8x16_splat((int8_t)0xE0));
        if (wasm_movemask(is_e0) != 0) {
            v128_t next_lt_a0 =
                wasm_i8x16_eq(wasm_u8x16_min(next, wasm_i8x16_splat((int8_t)0x9F)), next);
            if (wasm_movemask(wasm_v128_and(is_e0, next_lt_a0)) != 0)
                return false;
        }

        // Surrogate: 0xED followed by >= 0xA0
        v128_t is_ed = wasm_i8x16_eq(input, wasm_i8x16_splat((int8_t)0xED));
        if (wasm_movemask(is_ed) != 0) {
            v128_t next_ge_a0 =
                wasm_i8x16_eq(wasm_u8x16_max(next, wasm_i8x16_splat((int8_t)0xA0)), next);
            if (wasm_movemask(wasm_v128_and(is_ed, next_ge_a0)) != 0)
                return false;
        }

        // 4-byte overlong: 0xF0 followed by < 0x90
        v128_t is_f0 = wasm_i8x16_eq(input, wasm_i8x16_splat((int8_t)0xF0));
        if (wasm_movemask(is_f0) != 0) {
            v128_t next_lt_90 =
                wasm_i8x16_eq(wasm_u8x16_min(next, wasm_i8x16_splat((int8_t)0x8F)), next);
            if (wasm_movemask(wasm_v128_and(is_f0, next_lt_90)) != 0)
                return false;
        }

        // Too large: byte > 0xF4
        v128_t too_large =
            wasm_i8x16_eq(wasm_u8x16_max(input, wasm_i8x16_splat((int8_t)0xF5)), input);
        v128_t is_f5_plus =
            wasm_v128_andnot(too_large, wasm_i8x16_eq(input, wasm_i8x16_splat((int8_t)0xF4)));
        v128_t all_ff = wasm_i8x16_splat((int8_t)0xFF);
        v128_t is_f5_lead = wasm_v128_and(is_f5_plus, wasm_v128_andnot(all_ff, is_cont));
        if (wasm_movemask(is_f5_lead) != 0)
            return false;

        // 0xF4 followed by > 0x8F
        v128_t is_f4 = wasm_i8x16_eq(input, wasm_i8x16_splat((int8_t)0xF4));
        if (wasm_movemask(is_f4) != 0) {
            v128_t next_gt_8f =
                wasm_i8x16_eq(wasm_u8x16_max(next, wasm_i8x16_splat((int8_t)0x90)), next);
            if (wasm_movemask(wasm_v128_and(is_f4, next_gt_8f)) != 0)
                return false;
        }

        // Prepare carry for next chunk
        prev_cont_expected = zero;
        uint32_t lead2_mask = wasm_movemask(is_lead2);
        uint32_t lead3_mask = wasm_movemask(is_lead3);
        uint32_t lead4_mask = wasm_movemask(is_lead4);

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

        prev_cont_expected = wasm_v128_load(carry);
    }

    size_t tail_start = (i >= 3) ? (i - 3) : 0;
    return simd_utf8_validate_generic(data + tail_start, len - tail_start);
}

/**
 * Classify UTF-8 bytes using WASM SIMD128.
 */
size_t simd_classify_utf8_wasm(const uint8_t *data, size_t len, uint64_t *lead_mask,
                               uint64_t *cont_mask) {
    *lead_mask = 0;
    *cont_mask = 0;

    size_t to_process = (len < 64) ? len : 64;
    const v128_t mask_c0 = wasm_i8x16_splat((int8_t)0xC0);
    const v128_t val_80 = wasm_i8x16_splat((int8_t)0x80);

    size_t i = 0;
    for (; i + 16 <= to_process; i += 16) {
        v128_t chunk = wasm_v128_load(data + i);
        v128_t masked = wasm_v128_and(chunk, mask_c0);
        v128_t is_cont = wasm_i8x16_eq(masked, val_80);
        uint32_t cont_bits = wasm_movemask(is_cont);
        uint32_t lead_bits = (~cont_bits) & 0xFFFF;
        *cont_mask |= ((uint64_t)cont_bits << i);
        *lead_mask |= ((uint64_t)lead_bits << i);
    }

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
 * Compress ASCII using WASM SIMD128.
 */
size_t simd_compress_ascii_wasm(const uint8_t *data, size_t len, uint8_t *out) {
    size_t out_pos = 0;
    size_t i = 0;
    for (; i + 16 <= len; i += 16) {
        v128_t chunk = wasm_v128_load(data + i);
        uint32_t mask = wasm_movemask(chunk);
        if (mask == 0) {
            wasm_v128_store(out + out_pos, chunk);
            out_pos += 16;
        } else if (mask == 0xFFFF) {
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

/**
 * Check if all bytes are ASCII using WASM SIMD128.
 */
bool simd_is_ascii_text_wasm(const uint8_t *text, size_t length) {
    size_t i = 0;
    for (; i + 16 <= length; i += 16) {
        v128_t chunk = wasm_v128_load(text + i);
        if (wasm_movemask(chunk) != 0)
            return false;
    }
    for (; i < length; i++) {
        if (text[i] & 0x80)
            return false;
    }
    return true;
}

/**
 * Convert ASCII to lowercase using WASM SIMD128.
 * Branchless: for each byte in [A-Z], OR with 0x20.
 */
void simd_to_lowercase_ascii_wasm(const uint8_t *input, size_t len, uint8_t *output) {
    size_t i = 0;
    const v128_t offset = wasm_i8x16_splat(0x20);
    const v128_t upper_a = wasm_i8x16_splat('A');

    for (; i + 16 <= len; i += 16) {
        v128_t chunk = wasm_v128_load(input + i);
        v128_t sub_a = wasm_i8x16_sub(chunk, upper_a);
        v128_t in_range = wasm_i8x16_lt(sub_a, wasm_i8x16_splat(26));
        v128_t non_neg = wasm_i8x16_gt(sub_a, wasm_i8x16_splat(-1));
        v128_t is_upper = wasm_v128_and(in_range, non_neg);
        v128_t to_add = wasm_v128_and(is_upper, offset);
        v128_t result = wasm_v128_or(chunk, to_add);
        wasm_v128_store(output + i, result);
    }
    for (; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'A' && c <= 'Z') ? c + 0x20 : c;
    }
}

/**
 * Convert ASCII to uppercase using WASM SIMD128.
 * Branchless: for each byte in [a-z], AND with ~0x20.
 */
void simd_to_uppercase_ascii_wasm(const uint8_t *input, size_t len, uint8_t *output) {
    size_t i = 0;
    const v128_t offset = wasm_i8x16_splat(0x20);
    const v128_t lower_a = wasm_i8x16_splat('a');

    for (; i + 16 <= len; i += 16) {
        v128_t chunk = wasm_v128_load(input + i);
        v128_t sub_a = wasm_i8x16_sub(chunk, lower_a);
        v128_t in_range = wasm_i8x16_lt(sub_a, wasm_i8x16_splat(26));
        v128_t non_neg = wasm_i8x16_gt(sub_a, wasm_i8x16_splat(-1));
        v128_t is_lower = wasm_v128_and(in_range, non_neg);
        v128_t to_sub = wasm_v128_and(is_lower, offset);
        v128_t result = wasm_v128_andnot(chunk, to_sub);
        wasm_v128_store(output + i, result);
    }
    for (; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'a' && c <= 'z') ? c - 0x20 : c;
    }
}

#endif /* __wasm_simd128__ */
