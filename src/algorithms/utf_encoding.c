/**
 * @file utf_encoding.c
 * @brief UTF-8 / UTF-16 / UTF-32 conversion and validation helpers.
 *
 * This file implements the low-level encoding primitives used by the public
 * API wrappers. The goals here are:
 * - strict validation for malformed UTF-8, UTF-16, and UTF-32 inputs
 * - partial-output reporting on conversion failure or buffer exhaustion
 * - small fast paths for common ASCII-heavy workloads
 *
 * The code stays intentionally self-contained so higher layers can rely on it
 * without needing an intermediate normalization or segmentation step.
 */

#include "utf_encoding.h"
#include <stdlib.h>
#include <string.h>
#include "simd.h"

#define LIKELY(x) __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)

#if defined(__GNUC__) || defined(__clang__)
#define UTFENC_MAYBE_UNUSED __attribute__((unused))
#else
#define UTFENC_MAYBE_UNUSED
#endif

static const uint8_t utf8_sequence_length_table[256] = {
    // 0x00-0x7F: ASCII (1 byte)
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // 0x00-0x0F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // 0x10-0x1F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // 0x20-0x2F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // 0x30-0x3F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // 0x40-0x4F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // 0x50-0x5F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // 0x60-0x6F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // 0x70-0x7F

    // 0x80-0xBF: Continuation bytes (invalid as start byte)
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  // 0x80-0x8F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  // 0x90-0x9F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  // 0xA0-0xAF
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  // 0xB0-0xBF

    // 0xC0-0xDF: 2-byte sequence start
    // Note: 0xC0-0xC1 are invalid (overlong: encode U+0000-U+007F as 2 bytes)
    0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,  // 0xC0-0xCF
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,  // 0xD0-0xDF

    // 0xE0-0xEF: 3-byte sequence start
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,  // 0xE0-0xEF

    // 0xF0-0xF7: 4-byte sequence start
    4, 4, 4, 4, 4, 4, 4, 4,  // 0xF0-0xF7

    // 0xF8-0xFF: Invalid (5+ byte sequences not allowed in UTF-8)
    0, 0, 0, 0, 0, 0, 0, 0  // 0xF8-0xFF
};

/**
 * @brief Reports whether a UTF-32 value is a Unicode scalar value.
 *
 * @param cp Code point to validate.
 * @return `true` when `cp` is in range and not a surrogate.
 */
static inline bool is_valid_scalar(uint32_t cp) {
    return cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF);
}

/**
 * @brief Decodes one UTF-8 sequence from the front of a byte span.
 *
 * This helper validates continuation bytes, rejects overlong encodings, and
 * rejects surrogate or out-of-range scalar values.
 *
 * @param utf8 Pointer to the first input byte.
 * @param len Number of bytes available from `utf8`.
 * @param out_cp Output scalar value on success.
 * @return Number of bytes consumed, or `0` on invalid input.
 */
static inline size_t _decode_utf8_char(const char *utf8, size_t len, uint32_t *out_cp) {
    if (UNLIKELY(len == 0))
        return 0;

    unsigned char b0 = (unsigned char)utf8[0];

    // ASCII fast path
    if (LIKELY(b0 < 0x80)) {
        *out_cp = b0;
        return 1;
    }

    size_t seq_len = utf8_sequence_length_table[b0];
    if (UNLIKELY(seq_len == 0 || seq_len > len))
        return 0;

    // Validate all continuation bytes (10xxxxxx)
    for (size_t i = 1; i < seq_len; i++) {
        if (UNLIKELY(((unsigned char)utf8[i] & 0xC0) != 0x80))
            return 0;
    }

    uint32_t cp;
    if (seq_len == 2) {
        cp = ((b0 & 0x1F) << 6) | (utf8[1] & 0x3F);
        // Overlong: must encode >= U+0080 (0xC0-0xC1 already blocked by LUT)
        if (UNLIKELY(cp < 0x80))
            return 0;
    } else if (seq_len == 3) {
        cp = ((b0 & 0x0F) << 12) | ((utf8[1] & 0x3F) << 6) | (utf8[2] & 0x3F);
        // Overlong or surrogate
        if (UNLIKELY(cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)))
            return 0;
    } else { /* seq_len == 4 */
        cp = ((b0 & 0x07) << 18) | ((utf8[1] & 0x3F) << 12) | ((utf8[2] & 0x3F) << 6) |
             (utf8[3] & 0x3F);
        // Overlong or out of range
        if (UNLIKELY(cp < 0x10000 || cp > 0x10FFFF))
            return 0;
    }

    *out_cp = cp;
    return seq_len;
}

/**
 * @brief Converts a UTF-8 byte span to UTF-32 code points.
 *
 * On failure, `*utf32_len` still reports how many output code points were
 * written before the error was encountered.
 *
 * @param utf8 Source UTF-8 bytes.
 * @param utf8_len Number of bytes in `utf8`.
 * @param utf32 Destination UTF-32 buffer.
 * @param utf32_cap Capacity of `utf32` in code points.
 * @param utf32_len Output count of written code points.
 * @return Conversion status code.
 */
utf_result_t utf8_to_utf32(const char *utf8, size_t utf8_len, uint32_t *utf32, size_t utf32_cap,
                           size_t *utf32_len) {
    if (UNLIKELY(!utf8 || !utf32 || !utf32_len)) {
        return UTF_INVALID_INPUT;
    }

    if (UNLIKELY(utf32_cap == 0)) {
        return UTF_BUFFER_OVERFLOW;
    }

    size_t input_pos = 0;
    size_t output_pos = 0;

    while (input_pos < utf8_len && output_pos < utf32_cap) {
        uint32_t cp;
        size_t consumed = _decode_utf8_char(&utf8[input_pos], utf8_len - input_pos, &cp);
        if (UNLIKELY(consumed == 0)) {
            *utf32_len = output_pos;
            return UTF_INVALID_UTF8;
        }

        utf32[output_pos] = cp;
        input_pos += consumed;
        output_pos++;
    }

    *utf32_len = output_pos;

    // Check if we consumed all input
    if (input_pos < utf8_len) {
        return UTF_BUFFER_OVERFLOW;
    }

    return UTF_OK;
}

/**
 * @brief Converts UTF-8 to UTF-32, allocating only when the stack buffer is too small.
 *
 * ASCII inputs use a very fast path. Non-ASCII inputs first estimate the exact
 * code point count so the optional heap allocation is sized once.
 *
 * @param utf8 Source UTF-8 bytes.
 * @param utf8_len Number of bytes in `utf8`.
 * @param stack_buf Caller-provided stack or scratch buffer.
 * @param stack_cap Capacity of `stack_buf` in code points.
 * @param utf32_out Output pointer to the chosen UTF-32 buffer.
 * @param utf32_len Output count of written code points.
 * @param is_allocated Output flag indicating whether `*utf32_out` must be freed.
 * @return Conversion status code.
 */
utf_result_t utf8_to_utf32_auto(const char *utf8, size_t utf8_len, uint32_t *stack_buf,
                                size_t stack_cap, uint32_t **utf32_out, size_t *utf32_len, bool *is_allocated) {
    if (is_allocated) *is_allocated = false;
    if (UNLIKELY(!utf8 || !stack_buf || stack_cap == 0 || !utf32_out || !utf32_len)) {
        return UTF_INVALID_INPUT;
    }

    *utf32_out = stack_buf;
    *utf32_len = 0;

    if (UNLIKELY(utf8_len == 0)) {
        return UTF_OK;
    }

    uint32_t *buffer = stack_buf;
    size_t cap = stack_cap;
    bool using_heap = false;

    if (LIKELY(simd_is_ascii_text((const uint8_t *)utf8, utf8_len))) {
        if (utf8_len > cap) {
            buffer = (uint32_t *)malloc(utf8_len * sizeof(uint32_t));
            if (UNLIKELY(!buffer)) {
                return UTF_INVALID_INPUT;
            }
            cap = utf8_len;
            using_heap = true;
            if (is_allocated) *is_allocated = true;
        }

        for (size_t i = 0; i < utf8_len; i++) {
            buffer[i] = (uint8_t)utf8[i];
        }

        *utf32_out = buffer;
        *utf32_len = utf8_len;
        return UTF_OK;
    }

    size_t input_pos = 0;
    size_t output_pos = 0;

    // Use fast SIMD counter to find EXACT codepoint count upfront.
    size_t cp_count = simd_count_codepoints_utf8((const uint8_t *)utf8, utf8_len);
    if (UNLIKELY(cp_count == 0)) {
        return UTF_INVALID_UTF8; // Should be handled gracefully, but just in case
    }

    if (cp_count > cap) {
        buffer = (uint32_t *)malloc(cp_count * sizeof(uint32_t));
        if (UNLIKELY(!buffer)) {
            return UTF_INVALID_INPUT;
        }
        cap = cp_count;
        using_heap = true;
        if (is_allocated) *is_allocated = true;
    }

    while (input_pos < utf8_len) {
        uint32_t cp;
        size_t consumed = _decode_utf8_char(&utf8[input_pos], utf8_len - input_pos, &cp);
        if (UNLIKELY(consumed == 0)) {
            if (using_heap) {
                free(buffer);
                if (is_allocated) *is_allocated = false;
            }
            if (utf32_out) *utf32_out = NULL;
            return UTF_INVALID_UTF8;
        }

        buffer[output_pos++] = cp;
        input_pos += consumed;
    }

    *utf32_out = buffer;
    *utf32_len = output_pos;
    return UTF_OK;
}

/**
 * @brief Converts UTF-32 code points to UTF-8 bytes.
 *
 * The encoder stops on the first invalid scalar or when the destination buffer
 * runs out of space. In both cases, `*utf8_len` reports the valid prefix that
 * was already written.
 *
 * @param utf32 Source UTF-32 code points.
 * @param utf32_len Number of code points in `utf32`.
 * @param utf8 Destination UTF-8 buffer.
 * @param utf8_cap Capacity of `utf8` in bytes.
 * @param utf8_len Output count of written bytes.
 * @return Conversion status code.
 */
utf_result_t utf32_to_utf8(const uint32_t *utf32, size_t utf32_len, char *utf8, size_t utf8_cap,
                           size_t *utf8_len) {
    if (UNLIKELY(!utf32 || !utf8 || !utf8_len)) {
        return UTF_INVALID_INPUT;
    }

    if (UNLIKELY(utf8_cap == 0)) {
        return UTF_BUFFER_OVERFLOW;
    }

    size_t output_pos = 0;

    for (size_t i = 0; i < utf32_len; i++) {
        uint32_t cp = utf32[i];

        if (LIKELY(cp < 0x80)) {
            if (UNLIKELY(output_pos >= utf8_cap)) {
                *utf8_len = output_pos;
                return UTF_BUFFER_OVERFLOW;
            }
            utf8[output_pos++] = (char)cp;
            continue;
        }

        if (UNLIKELY(cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) {
            *utf8_len = output_pos;
            return UTF_INVALID_UTF32;
        }

        size_t bytes_needed;
        if (cp < 0x800)
            bytes_needed = 2;
        else if (cp < 0x10000)
            bytes_needed = 3;
        else
            bytes_needed = 4;

        if (UNLIKELY(output_pos + bytes_needed > utf8_cap)) {
            *utf8_len = output_pos;
            return UTF_BUFFER_OVERFLOW;
        }

        // Inline encoding
        if (bytes_needed == 2) {
            utf8[output_pos] = (char)(0xC0 | (cp >> 6));
            utf8[output_pos + 1] = (char)(0x80 | (cp & 0x3F));
        } else if (bytes_needed == 3) {
            utf8[output_pos] = (char)(0xE0 | (cp >> 12));
            utf8[output_pos + 1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            utf8[output_pos + 2] = (char)(0x80 | (cp & 0x3F));
        } else {
            utf8[output_pos] = (char)(0xF0 | (cp >> 18));
            utf8[output_pos + 1] = (char)(0x80 | ((cp >> 12) & 0x3F));
            utf8[output_pos + 2] = (char)(0x80 | ((cp >> 6) & 0x3F));
            utf8[output_pos + 3] = (char)(0x80 | (cp & 0x3F));
        }

        output_pos += bytes_needed;
    }

    *utf8_len = output_pos;
    return UTF_OK;
}

/**
 * @brief Converts UTF-8 directly to UTF-16 without an intermediate UTF-32 buffer.
 *
 * @param utf8 Source UTF-8 bytes.
 * @param utf8_len Number of bytes in `utf8`.
 * @param utf16 Destination UTF-16 buffer.
 * @param utf16_cap Capacity of `utf16` in code units.
 * @param utf16_len Output count of written UTF-16 code units.
 * @return Conversion status code.
 */
utf_result_t utf8_to_utf16(const char *utf8, size_t utf8_len, uint16_t *utf16, size_t utf16_cap,
                           size_t *utf16_len) {
    if (UNLIKELY(!utf8 || !utf16 || !utf16_len)) {
        return UTF_INVALID_INPUT;
    }

    if (UNLIKELY(utf16_cap == 0)) {
        return UTF_BUFFER_OVERFLOW;
    }

    // Direct single-pass conversion (no intermediate UTF-32 buffer)
    size_t in_pos = 0;
    size_t out_pos = 0;

    while (in_pos < utf8_len && out_pos < utf16_cap) {
        uint32_t cp;
        size_t consumed = _decode_utf8_char(&utf8[in_pos], utf8_len - in_pos, &cp);
        if (UNLIKELY(consumed == 0)) {
            *utf16_len = out_pos;
            return UTF_INVALID_UTF8;
        }

        // Encode to UTF-16
        if (cp < 0x10000) {
            utf16[out_pos++] = (uint16_t)cp;
        } else {
            if (UNLIKELY(out_pos + 2 > utf16_cap)) {
                *utf16_len = out_pos;
                return UTF_BUFFER_OVERFLOW;
            }
            uint32_t adj = cp - 0x10000;
            utf16[out_pos] = (uint16_t)(0xD800 + (adj >> 10));
            utf16[out_pos + 1] = (uint16_t)(0xDC00 + (adj & 0x3FF));
            out_pos += 2;
        }
        in_pos += consumed;
    }

    *utf16_len = out_pos;
    return (in_pos < utf8_len) ? UTF_BUFFER_OVERFLOW : UTF_OK;
}

/**
 * @brief Converts UTF-16 directly to UTF-8 while validating surrogate pairs.
 *
 * @param utf16 Source UTF-16 code units.
 * @param utf16_len Number of code units in `utf16`.
 * @param utf8 Destination UTF-8 buffer.
 * @param utf8_cap Capacity of `utf8` in bytes.
 * @param utf8_len Output count of written bytes.
 * @return Conversion status code.
 */
utf_result_t utf16_to_utf8(const uint16_t *utf16, size_t utf16_len, char *utf8, size_t utf8_cap,
                           size_t *utf8_len) {
    if (UNLIKELY(!utf16 || !utf8 || !utf8_len)) {
        return UTF_INVALID_INPUT;
    }

    if (UNLIKELY(utf8_cap == 0)) {
        return UTF_BUFFER_OVERFLOW;
    }

    // Direct single-pass conversion (no intermediate UTF-32 buffer)
    size_t in_pos = 0;
    size_t out_pos = 0;

    while (in_pos < utf16_len) {
        uint32_t cp;
        uint16_t unit = utf16[in_pos];

        if (LIKELY(unit < 0xD800 || unit > 0xDFFF)) {
            // BMP character
            cp = unit;
            in_pos++;
        } else if (unit <= 0xDBFF) {
            if (UNLIKELY(in_pos + 1 >= utf16_len)) {
                *utf8_len = out_pos;
                return UTF_INVALID_UTF16;
            }
            uint16_t low = utf16[in_pos + 1];
            if (UNLIKELY(low < 0xDC00 || low > 0xDFFF)) {
                *utf8_len = out_pos;
                return UTF_INVALID_UTF16;
            }
            cp = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
            in_pos += 2;
        } else {
            *utf8_len = out_pos;
            return UTF_INVALID_UTF16;
        }

        if (LIKELY(cp < 0x80)) {
            if (UNLIKELY(out_pos >= utf8_cap)) {
                *utf8_len = out_pos;
                return UTF_BUFFER_OVERFLOW;
            }
            utf8[out_pos++] = (char)cp;
        } else if (cp < 0x800) {
            if (UNLIKELY(out_pos + 2 > utf8_cap)) {
                *utf8_len = out_pos;
                return UTF_BUFFER_OVERFLOW;
            }
            utf8[out_pos] = (char)(0xC0 | (cp >> 6));
            utf8[out_pos + 1] = (char)(0x80 | (cp & 0x3F));
            out_pos += 2;
        } else if (cp < 0x10000) {
            if (UNLIKELY(out_pos + 3 > utf8_cap)) {
                *utf8_len = out_pos;
                return UTF_BUFFER_OVERFLOW;
            }
            utf8[out_pos] = (char)(0xE0 | (cp >> 12));
            utf8[out_pos + 1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            utf8[out_pos + 2] = (char)(0x80 | (cp & 0x3F));
            out_pos += 3;
        } else {
            if (UNLIKELY(out_pos + 4 > utf8_cap)) {
                *utf8_len = out_pos;
                return UTF_BUFFER_OVERFLOW;
            }
            utf8[out_pos] = (char)(0xF0 | (cp >> 18));
            utf8[out_pos + 1] = (char)(0x80 | ((cp >> 12) & 0x3F));
            utf8[out_pos + 2] = (char)(0x80 | ((cp >> 6) & 0x3F));
            utf8[out_pos + 3] = (char)(0x80 | (cp & 0x3F));
            out_pos += 4;
        }
    }

    *utf8_len = out_pos;
    return UTF_OK;
}

/**
 * @brief Converts UTF-16 code units to UTF-32 code points.
 *
 * @param utf16 Source UTF-16 code units.
 * @param utf16_len Number of code units in `utf16`.
 * @param utf32 Destination UTF-32 buffer.
 * @param utf32_cap Capacity of `utf32` in code points.
 * @param utf32_len Output count of written code points.
 * @return Conversion status code.
 */
utf_result_t utf16_to_utf32(const uint16_t *utf16, size_t utf16_len, uint32_t *utf32,
                            size_t utf32_cap, size_t *utf32_len) {
    if (UNLIKELY(!utf16 || !utf32 || !utf32_len)) {
        return UTF_INVALID_INPUT;
    }

    if (UNLIKELY(utf32_cap == 0)) {
        return UTF_BUFFER_OVERFLOW;
    }

    size_t input_pos = 0;
    size_t output_pos = 0;

    while (input_pos < utf16_len && output_pos < utf32_cap) {
        uint16_t unit = utf16[input_pos];

        if (unit >= 0xD800 && unit <= 0xDBFF) {
            if (UNLIKELY(input_pos + 1 >= utf16_len)) {
                *utf32_len = output_pos;
                return UTF_INVALID_UTF16;
            }

            uint16_t low_surrogate = utf16[input_pos + 1];
            if (UNLIKELY(low_surrogate < 0xDC00 || low_surrogate > 0xDFFF)) {
                *utf32_len = output_pos;
                return UTF_INVALID_UTF16;
            }

            uint32_t cp = 0x10000 + ((unit - 0xD800) << 10) + (low_surrogate - 0xDC00);
            utf32[output_pos] = cp;
            input_pos += 2;
        } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
            *utf32_len = output_pos;
            return UTF_INVALID_UTF16;
        } else {
            utf32[output_pos] = unit;
            input_pos++;
        }
        output_pos++;
    }

    *utf32_len = output_pos;

    // Check if we consumed all input
    if (input_pos < utf16_len) {
        return UTF_BUFFER_OVERFLOW;
    }

    return UTF_OK;
}

/**
 * @brief Converts UTF-32 code points to UTF-16 code units.
 *
 * @param utf32 Source UTF-32 code points.
 * @param utf32_len Number of code points in `utf32`.
 * @param utf16 Destination UTF-16 buffer.
 * @param utf16_cap Capacity of `utf16` in code units.
 * @param utf16_len Output count of written UTF-16 code units.
 * @return Conversion status code.
 */
utf_result_t utf32_to_utf16(const uint32_t *utf32, size_t utf32_len, uint16_t *utf16,
                            size_t utf16_cap, size_t *utf16_len) {
    if (UNLIKELY(!utf32 || !utf16 || !utf16_len)) {
        return UTF_INVALID_INPUT;
    }

    if (UNLIKELY(utf16_cap == 0)) {
        return UTF_BUFFER_OVERFLOW;
    }

    size_t output_pos = 0;

    for (size_t i = 0; i < utf32_len; i++) {
        uint32_t cp = utf32[i];

        if (UNLIKELY(!is_valid_scalar(cp))) {
            *utf16_len = output_pos;
            return UTF_INVALID_UTF32;
        }

        if (cp < 0x10000) {
            if (UNLIKELY(output_pos >= utf16_cap)) {
                *utf16_len = output_pos;
                return UTF_BUFFER_OVERFLOW;
            }
            utf16[output_pos] = (uint16_t)cp;
            output_pos++;
        } else {
            if (UNLIKELY(output_pos + 2 > utf16_cap)) {
                *utf16_len = output_pos;
                return UTF_BUFFER_OVERFLOW;
            }

            uint32_t adjusted = cp - 0x10000;
            uint16_t high_surrogate = 0xD800 + (adjusted >> 10);
            uint16_t low_surrogate = 0xDC00 + (adjusted & 0x3FF);

            utf16[output_pos] = high_surrogate;
            utf16[output_pos + 1] = low_surrogate;
            output_pos += 2;
        }
    }

    *utf16_len = output_pos;
    return UTF_OK;
}

static inline bool is_pure_ascii_utf8(const char *utf8, size_t len) {
    if (UNLIKELY(len == 0)) {
        return true;
    }

    // Use SIMD optimized version from simd.h
    return simd_is_ascii_text((const uint8_t *)utf8, len);
}

/**
 * @brief Validates an entire UTF-8 buffer.
 *
 * ASCII-only input uses a SIMD-friendly fast path before falling back to the
 * scalar decoder for multibyte sequences.
 *
 * @param utf8 Source UTF-8 bytes.
 * @param len Number of bytes in `utf8`.
 * @return `true` when the full buffer is valid UTF-8.
 */
bool is_valid_utf8(const char *utf8, size_t len) {
    if (UNLIKELY(!utf8)) {
        return false;
    }

    if (UNLIKELY(len == 0)) {
        return true;
    }

    // Performance optimization: Fast path for pure ASCII text
    // Most real-world UTF-8 text is ASCII, so this provides significant speedup
    if (LIKELY(is_pure_ascii_utf8(utf8, len))) {
        return true;
    }

    // Slow path: Validate multi-byte UTF-8 sequences using central decoder
    size_t pos = 0;
    while (pos < len) {
        uint32_t cp;
        size_t consumed = _decode_utf8_char(&utf8[pos], len - pos, &cp);
        if (UNLIKELY(consumed == 0))
            return false;
        pos += consumed;
    }

    return true;
}

/**
 * @brief Validates a UTF-16 buffer.
 *
 * @param utf16 Source UTF-16 code units.
 * @param len Number of code units in `utf16`.
 * @return `true` when the buffer contains only well-formed UTF-16.
 */
bool is_valid_utf16(const uint16_t *utf16, size_t len) {
    if (UNLIKELY(!utf16)) {
        return false;
    }

    if (UNLIKELY(len == 0)) {
        return true;
    }

    // Single-pass validation: check surrogate pairing as we go
    for (size_t i = 0; i < len; i++) {
        uint16_t unit = utf16[i];

        if (LIKELY(unit < 0xD800 || unit > 0xDFFF)) {
            continue;  // Valid BMP character
        }

        if (unit <= 0xDBFF) {
            // High surrogate — must be followed by low surrogate
            if (UNLIKELY(i + 1 >= len))
                return false;
            uint16_t low = utf16[i + 1];
            if (UNLIKELY(low < 0xDC00 || low > 0xDFFF))
                return false;
            i++;  // Skip the low surrogate
        } else {
            // Lone low surrogate (0xDC00-0xDFFF)
            return false;
        }
    }

    return true;
}

/**
 * @brief Validates a UTF-32 buffer.
 *
 * @param utf32 Source UTF-32 code points.
 * @param len Number of code points in `utf32`.
 * @return `true` when every element is a Unicode scalar value.
 */
bool is_valid_utf32(const uint32_t *utf32, size_t len) {
    if (UNLIKELY(!utf32)) {
        return false;
    }

    if (UNLIKELY(len == 0)) {
        return true;
    }

    // Performance optimization: Process 4 codepoints at a time for better cache utilization
    // This allows compiler to vectorize the loop more easily
    size_t i = 0;
    for (; i + 4 <= len; i += 4) {
        uint32_t cp0 = utf32[i];
        uint32_t cp1 = utf32[i + 1];
        uint32_t cp2 = utf32[i + 2];
        uint32_t cp3 = utf32[i + 3];

        // Use bitwise OR to check all conditions at once (SWAR optimization)
        // Valid range: cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF)
        // Simplified check: (cp > 0x10FFFF) || ((cp & 0xFFFFF800) == 0xD800)

        // Check upper bound
        uint32_t max_check = (cp0 | cp1 | cp2 | cp3);
        if (UNLIKELY(max_check > 0x10FFFF)) {
            // Fallback to precise check if any potentially out of range
            if (cp0 > 0x10FFFF || cp1 > 0x10FFFF || cp2 > 0x10FFFF || cp3 > 0x10FFFF)
                return false;
        }

        // Check surrogates
        // Surrogate range D800-DFFF.
        // We can check if any byte falls in this range efficiently?
        // Or just use scalar fallback if needed.
        // Let's stick to the simpler scalar check unrolled as it's easier for compiler to vectorize

        if (UNLIKELY((cp0 >= 0xD800 && cp0 <= 0xDFFF) || (cp1 >= 0xD800 && cp1 <= 0xDFFF) ||
                     (cp2 >= 0xD800 && cp2 <= 0xDFFF) || (cp3 >= 0xD800 && cp3 <= 0xDFFF))) {
            return false;
        }
    }

    // Process remaining codepoints
    for (; i < len; i++) {
        uint32_t cp = utf32[i];
        if (UNLIKELY(cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) {
            return false;
        }
    }

    return true;
}

/**
 * @brief Decodes exactly one UTF-8 code point.
 *
 * @param input Source UTF-8 bytes.
 * @param input_len Number of bytes available from `input`.
 * @param cp Output code point on success.
 * @return `UTF_OK` on success, otherwise an error status.
 */
utf_result_t utf8_decode(const char *input, size_t input_len, uint32_t *cp) {
    if (UNLIKELY(!input || !cp || input_len == 0)) {
        return UTF_INVALID_INPUT;
    }

    size_t consumed = _decode_utf8_char(input, input_len, cp);
    return LIKELY(consumed > 0) ? UTF_OK : UTF_INVALID_UTF8;
}

/**
 * @brief Encodes one Unicode scalar value as UTF-8.
 *
 * @param cp Code point to encode.
 * @param output Destination buffer.
 * @param output_cap Capacity of `output` in bytes.
 * @return Number of bytes written, or `0` on invalid input / small buffer.
 */
size_t utf8_encode(uint32_t cp, char *output, size_t output_cap) {
    if (UNLIKELY(!output || output_cap == 0)) {
        return 0;
    }

    if (LIKELY(cp < 0x80)) {
        if (LIKELY(output_cap >= 1)) {
            output[0] = (char)cp;
            return 1;
        }
    } else if (cp < 0x800) {
        if (LIKELY(output_cap >= 2)) {
            output[0] = (char)(0xC0 | (cp >> 6));
            output[1] = (char)(0x80 | (cp & 0x3F));
            return 2;
        }
    } else if (cp < 0x10000) {
        // Reject surrogates (U+D800..U+DFFF) per RFC 3629
        if (UNLIKELY(cp >= 0xD800 && cp <= 0xDFFF))
            return 0;
        if (LIKELY(output_cap >= 3)) {
            output[0] = (char)(0xE0 | (cp >> 12));
            output[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            output[2] = (char)(0x80 | (cp & 0x3F));
            return 3;
        }
    } else if (cp < 0x110000) {
        if (LIKELY(output_cap >= 4)) {
            output[0] = (char)(0xF0 | (cp >> 18));
            output[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
            output[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
            output[3] = (char)(0x80 | (cp & 0x3F));
            return 4;
        }
    }

    return 0;
}

/**
 * @brief Counts UTF-8 code points in a byte buffer.
 *
 * This helper assumes UTF-8 input and uses the SIMD-aware counting primitive
 * from the platform layer.
 *
 * @param str Source UTF-8 bytes.
 * @param byte_len Number of bytes in `str`.
 * @return Number of code points in the buffer.
 */
size_t decoder_utf8_char_count(const uint8_t *str, size_t byte_len) {
    if (UNLIKELY(!str || byte_len == 0)) {
        return 0;
    }
    return simd_count_codepoints_utf8(str, byte_len);
}
