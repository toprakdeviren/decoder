/**
 * SIMD Generic (fallback) implementations + shared compress LUT.
 *
 * These are scalar implementations that work on all platforms.
 * Used when no SIMD extensions are available, or as fallbacks
 * for tail-byte processing in SIMD implementations.
 *
 * Also contains the shared branchless compression LUT used by both
 * NEON vqtbl1q_u8 and SSSE3 pshufb paths.
 */

#include <string.h>
#include "simd_internal.h"

// =============================================================================
// Internal: Binary search for sorted range tables — O(log M)
// =============================================================================

/**
 * Binary search through sorted range table.
 * Ranges must be sorted by 'start' field and non-overlapping.
 * Returns the 'value' field of the matching range, or default_value if no match.
 */
uint32_t binary_search_range(uint32_t cp, const simd_range_t *ranges, size_t count,
                             uint32_t default_value) {
    size_t lo = 0;
    size_t hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (cp < ranges[mid].start) {
            hi = mid;
        } else if (cp > ranges[mid].end) {
            lo = mid + 1;
        } else {
            return ranges[mid].value;
        }
    }
    return default_value;
}

/**
 * Binary search through sorted property range table.
 * Returns the property_mask of the matching range, or 0 if no match.
 */
uint8_t binary_search_property_range(uint32_t cp, const simd_property_range_t *ranges,
                                     size_t count) {
    size_t lo = 0;
    size_t hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (cp < ranges[mid].start) {
            hi = mid;
        } else if (cp > ranges[mid].end) {
            lo = mid + 1;
        } else {
            return ranges[mid].property_mask;
        }
    }
    return 0;
}

// =============================================================================
// Generic (fallback) implementations
// =============================================================================

bool simd_find_non_ascii_generic(const uint8_t *data, size_t len, size_t *idx) {
    size_t i = 0;
    // SWAR: scan 8 bytes at a time
    for (; i + 8 <= len; i += 8) {
        uint64_t word;
        memcpy(&word, data + i, 8);
        if (word & 0x8080808080808080ULL) {
            // At least one non-ASCII byte in this word — find it
            for (size_t j = 0; j < 8; j++) {
                if (data[i + j] & 0x80) {
                    *idx = i + j;
                    return true;
                }
            }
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
 * Count UTF-8 codepoints by counting bytes that are NOT continuation bytes.
 * A continuation byte has the pattern 0b10xxxxxx, i.e. (byte & 0xC0) == 0x80.
 * Every other byte (ASCII or lead byte) starts a new codepoint.
 */
size_t simd_count_codepoints_utf8_generic(const uint8_t *data, size_t len) {
    size_t count = 0;
    size_t i = 0;
    // SWAR: count non-continuation bytes 8 at a time.
    // A continuation byte has bit pattern 10xxxxxx, so (byte & 0xC0) == 0x80.
    // Equivalently: high bit set AND second-highest bit clear.
    // non_cont = ~(has_high & ~has_second) per byte.
    // We count continuation bytes and subtract from total.
    for (; i + 8 <= len; i += 8) {
        uint64_t word;
        memcpy(&word, data + i, 8);
        // Isolate high bits: bytes with bit 7 set
        uint64_t high = word & 0x8080808080808080ULL;
        // Isolate second-highest bits: bytes with bit 6 set
        uint64_t second = word & 0x4040404040404040ULL;
        // Continuation byte: high bit set AND second bit clear
        // high != 0 but second == 0 per byte → shift second left by 1 to align with high
        uint64_t cont = high & ~(second << 1);
        // cont has 0x80 in each continuation byte lane, 0x00 otherwise
        // Count set bytes: shift down to get one bit per byte, then popcount
        uint64_t cont_bits = cont >> 7;  // 0x01 per continuation byte
        size_t n_cont = (size_t)__builtin_popcountll(cont_bits);
        count += 8 - n_cont;
    }
    for (; i < len; i++) {
        if ((data[i] & 0xC0) != 0x80)
            count++;
    }
    return count;
}

bool simd_utf8_validate_generic(const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len;) {
        uint8_t byte = data[i];
        if ((byte & 0x80) == 0) {
            // ASCII
            i++;
        } else if ((byte & 0xE0) == 0xC0) {
            // 2-byte sequence: must have 1 continuation, and value must be >= 0x80 (overlong check)
            if (i + 1 >= len || (data[i + 1] & 0xC0) != 0x80)
                return false;
            // Overlong: 2-byte sequence encoding < 0x80
            if ((byte & 0x1E) == 0)
                return false;
            i += 2;
        } else if ((byte & 0xF0) == 0xE0) {
            // 3-byte sequence
            if (i + 2 >= len || (data[i + 1] & 0xC0) != 0x80 || (data[i + 2] & 0xC0) != 0x80)
                return false;
            // Overlong: 3-byte encoding < 0x800
            if (byte == 0xE0 && (data[i + 1] & 0x20) == 0)
                return false;
            // Surrogate range: U+D800..U+DFFF
            if (byte == 0xED && (data[i + 1] & 0x20) != 0)
                return false;
            i += 3;
        } else if ((byte & 0xF8) == 0xF0) {
            // 4-byte sequence
            if (i + 3 >= len || (data[i + 1] & 0xC0) != 0x80 || (data[i + 2] & 0xC0) != 0x80 ||
                (data[i + 3] & 0xC0) != 0x80)
                return false;
            // Overlong: 4-byte encoding < 0x10000
            if (byte == 0xF0 && (data[i + 1] & 0x30) == 0)
                return false;
            // Above U+10FFFF
            if (byte > 0xF4 || (byte == 0xF4 && data[i + 1] > 0x8F))
                return false;
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

size_t simd_classify_utf8_generic(const uint8_t *data, size_t len, uint64_t *lead_mask,
                                  uint64_t *cont_mask) {
    *lead_mask = 0;
    *cont_mask = 0;

    size_t processed = 0;
    for (size_t i = 0; i < len && i < 64; i++) {
        uint8_t byte = data[i];
        if ((byte & 0xC0) == 0x80) {
            // Continuation byte
            *cont_mask |= (1ULL << i);
        } else {
            // ASCII or lead byte
            *lead_mask |= (1ULL << i);
        }
        processed++;
    }
    return processed;
}

size_t simd_compress_ascii_generic(const uint8_t *data, size_t len, uint8_t *out) {
    size_t out_pos = 0;
    size_t i = 0;
    // SWAR: if an 8-byte word is all ASCII, bulk-copy it
    for (; i + 8 <= len; i += 8) {
        uint64_t word;
        memcpy(&word, data + i, 8);
        if ((word & 0x8080808080808080ULL) == 0) {
            // All ASCII — bulk copy
            memcpy(out + out_pos, data + i, 8);
            out_pos += 8;
        } else {
            // Mixed: byte-by-byte
            for (size_t j = 0; j < 8; j++) {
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

bool simd_is_ascii_text_generic(const uint8_t *text, size_t length) {
    // Process 8 bytes at a time using uint64_t for scalar acceleration
    size_t i = 0;
    for (; i + 8 <= length; i += 8) {
        uint64_t word;
        memcpy(&word, text + i, 8);
        if (word & 0x8080808080808080ULL) {
            return false;
        }
    }
    for (; i < length; i++) {
        if (text[i] & 0x80) {
            return false;
        }
    }
    return true;
}

void simd_to_lowercase_ascii_generic(const uint8_t *input, size_t len, uint8_t *output) {
    for (size_t i = 0; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'A' && c <= 'Z') ? c + 0x20 : c;
    }
}

void simd_to_uppercase_ascii_generic(const uint8_t *input, size_t len, uint8_t *output) {
    for (size_t i = 0; i < len; i++) {
        uint8_t c = input[i];
        output[i] = (c >= 'a' && c <= 'z') ? c - 0x20 : c;
    }
}

// =============================================================================
// Shared: Branchless compression LUT (used by both NEON tbl and SSSE3 pshufb)
// =============================================================================

/**
 * Lookup table for branchless byte compression via pshufb / vqtbl1q_u8.
 * Indexed by an 8-bit mask of bytes to KEEP.
 * Each entry contains 8 shuffle indices: positions of selected bytes
 * packed left, padded with 0x80 (produces 0 for out-of-range indices).
 *
 * Total size: 256 × 8 = 2 KB — fits comfortably in L1 cache.
 * Initialized once by init_compress_shuffle_lut() during library startup.
 */
uint8_t g_compress_shuffle_lut[256][8];

void init_compress_shuffle_lut(void) {
    for (int mask = 0; mask < 256; mask++) {
        int pos = 0;
        for (int bit = 0; bit < 8; bit++) {
            if (mask & (1 << bit)) {
                g_compress_shuffle_lut[mask][pos++] = (uint8_t)bit;
            }
        }
        while (pos < 8) {
            g_compress_shuffle_lut[mask][pos++] = 0x80;
        }
    }
}
