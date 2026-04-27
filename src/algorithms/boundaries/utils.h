#ifndef DECODER_BOUNDARIES_UTILS_H
#define DECODER_BOUNDARIES_UTILS_H

/**
 * @file utils.h
 * @brief Shared helpers for the internal boundary implementation.
 *
 * This header centralizes property lookup helpers, ASCII fast paths, and
 * scratch-buffer helpers shared across the grapheme, word, sentence, iterator,
 * and segmenter implementations.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "boundaries.h"
#include "character_database.h"
#include "lut_boundaries.h"
#include "simd.h"
#include "types.h"
#include "workspace.h"  // IWYU pragma: keep

#if defined(__GNUC__) || defined(__clang__)
#define BOUNDARIES_MAYBE_UNUSED __attribute__((unused))
#else
#define BOUNDARIES_MAYBE_UNUSED
#endif

// Return codes
#define DECODER_OK DECODER_SUCCESS
#define DECODER_INVALID_INPUT DECODER_ERROR_INVALID_INPUT
#define DECODER_BUFFER_TOO_SMALL DECODER_ERROR_BUFFER_TOO_SMALL

// Security fail-safes for rules that need bounded lookaround. These limits are
// intentionally generous enough for real text while preventing adversarial
// runs of separators / extenders from turning repeated boundary checks into
// quadratic CPU burn.
#define DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT 1024
#define DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT 1024

// =============================================================================
// Forward Declarations
// =============================================================================

// Forward declarations for batch processing functions
static BOUNDARIES_MAYBE_UNUSED void process_grapheme_properties_simd(const uint32_t *text,
                                                                     size_t len,
                                                                     uint32_t *properties) {
    simd_bulk_range_lookup(text, properties, len, grapheme_break_ranges,
                           grapheme_break_ranges_count, GRAPHEME_BREAK_OTHER);

    for (size_t i = 0; i < len; i++) {
        uint32_t cp = text[i];
        if (cp < 128) {
            properties[i] = ascii_grapheme_table[cp];
        } else if (cp == 0x2701) {
            properties[i] = GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC;
        } else if (cp >= 0xAC00 && cp <= 0xD7A3) {
            uint32_t syllable_index = cp - 0xAC00;
            properties[i] = (syllable_index % 28 == 0) ? GRAPHEME_BREAK_LV : GRAPHEME_BREAK_LVT;
        }
    }
}

// =============================================================================
// Helper Functions
// =============================================================================

// decoder_is_letter, decoder_is_uppercase, etc. are in decoder_properties.c
// boundaries.c uses the internal is_letter(), is_number() etc. from character_database.h

// SIMD support is managed centrally via simd.h — no local platform detection needed
// LIKELY/UNLIKELY macros are provided by simd.h

// =============================================================================
// Optimized Lookup Tables
// =============================================================================

/**
 * @brief Binary search function for range lookup using simd_range_t
 * @param cp Unicode codepoint to search for
 * @param ranges Array of ranges to search in
 * @param count Number of ranges in the array
 * @return Property value if found, 0 otherwise
 */
static inline uint8_t binary_search_property(uint32_t cp, const simd_range_t *ranges,
                                             size_t count) {
    if (UNLIKELY(count == 0)) {
        return 0;
    }

    size_t lo = 0;
    size_t hi = count;

    while (LIKELY(lo < hi)) {
        size_t mid = lo + (hi - lo) / 2;

        if (cp < ranges[mid].start) {
            hi = mid;
        } else if (cp > ranges[mid].end) {
            lo = mid + 1;
        } else {
            return (uint8_t)ranges[mid].value;
        }
    }

    return 0;  // Default value
}

// =============================================================================
// Character Property Detection Functions
// =============================================================================

/**
 * @brief Get grapheme break property for a Unicode codepoint
 * @param cp Unicode codepoint
 * @return Grapheme break property value
 */
static inline grapheme_break_property_t get_grapheme_break_property(uint32_t cp) {
    // Fast path for ASCII (0-127) - most common case
    if (LIKELY(cp < 128)) {
        return (grapheme_break_property_t)ascii_grapheme_table[cp];
    }

    // Bundled Unicode 15.1 LUT omits U+2701 from Extended_Pictographic.
    if (cp == 0x2701) {
        return GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC;
    }

    // Hangul syllables: distinguish LV from LVT by trailing T jamo presence.
    if (cp >= 0xAC00 && cp <= 0xD7A3) {
        uint32_t syllable_index = cp - 0xAC00;
        return (syllable_index % 28 == 0) ? GRAPHEME_BREAK_LV : GRAPHEME_BREAK_LVT;
    }

    // Use LUT for remaining cases
    uint8_t result = binary_search_property(cp, grapheme_break_ranges, grapheme_break_ranges_count);
    if (result != 0) {
        return (grapheme_break_property_t)result;
    }

    return GRAPHEME_BREAK_OTHER;
}

/**
 * @brief Get word break property for a Unicode codepoint
 * @param cp Unicode codepoint
 * @return Word break property value
 */
static inline word_break_property_t get_word_break_property(uint32_t cp) {
    // Fast path for ASCII (0-127) - most common case
    if (LIKELY(cp < 128)) {
        return (word_break_property_t)ascii_word_table[cp];
    }

    // Keep word-break emoji handling aligned with grapheme GB11 data.
    if (cp == 0x2701) {
        return WB_PROP_EXTENDED_PICTOGRAPHIC;
    }

    // Use binary search on consolidated table
    uint8_t prop_val = binary_search_property(cp, word_break_ranges, word_break_ranges_count);
    if (prop_val != 0) {
        return (word_break_property_t)prop_val;
    }

    // Fallback for non-listed characters (rare case)
    // Use is_letter for letters, otherwise OTHER
    if (LIKELY(is_letter(cp))) {
        return WB_PROP_ALETTER;
    }

    return WB_PROP_OTHER;
}

/**
 * @brief Get Indic Conjunct Break property for a Unicode codepoint
 * @param cp Unicode codepoint
 * @return Indic Conjunct Break property value
 */
static inline indic_conjunct_break_property_t get_indic_conjunct_break_property(uint32_t cp) {
    // Fast path for ASCII (0-127) - all NONE
    if (LIKELY(cp < 128)) {
        return INCB_NONE;
    }

    uint8_t result =
        binary_search_property(cp, indic_conjunct_break_ranges, indic_conjunct_break_ranges_count);
    return (indic_conjunct_break_property_t)result;
}

/**
 * @brief Get sentence break property for a Unicode codepoint
 * @param cp Unicode codepoint
 * @return Sentence break property value
 */
static inline sentence_break_property_t get_sentence_break_property(uint32_t cp) {
    // Fast path for ASCII (0-127)
    if (cp < 128) {
        return (sentence_break_property_t)ascii_sentence_table[cp];
    }

    uint8_t result = binary_search_property(cp, sentence_break_ranges, sentence_break_ranges_count);
    if (result != 0) {
        return (sentence_break_property_t)result;
    }

    // Fallback for non-BMP characters (rare case)
    // Use internal property functions for letters, otherwise OTHER
    if (is_letter(cp)) {
        if (get_general_category(cp) == CATEGORY_LETTER_UPPERCASE) {
            return SENTENCE_BREAK_UPPER;
        }
        if (get_general_category(cp) == CATEGORY_LETTER_LOWERCASE) {
            return SENTENCE_BREAK_LOWER;
        }
        return SENTENCE_BREAK_OLETTER;
    }

    if (is_number(cp)) {
        return SENTENCE_BREAK_NUMERIC;
    }
    if (is_format(cp)) {
        return SENTENCE_BREAK_FORMAT;
    }
    if (is_punctuation(cp)) {
        return SENTENCE_BREAK_CLOSE;
    }

    return SENTENCE_BREAK_OTHER;
}

// =============================================================================
// Special Case Optimizations
// =============================================================================

/**
 * @brief Fast path for pure ASCII text detection (uint32_t codepoint array)
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @return true if all characters are ASCII, false otherwise
 */
static inline bool is_pure_ascii_text(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text || len == 0))
        return true;
    return simd_all_below_threshold(text, len, 0x80);
}

static inline bool can_use_ascii_grapheme_bulk_path(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text || len <= 16)) {
        return false;
    }

    size_t sample_len = (len < 256) ? len : 256;
    return simd_all_below_threshold(text, sample_len, 0x80) && is_pure_ascii_text(text, len);
}

static inline bool can_use_ascii_grapheme_fast_path(const uint32_t *text, size_t len,
                                                    size_t start) {
    if (text[start] >= 0x80) {
        return false;
    }

    grapheme_break_property_t prop =
        (grapheme_break_property_t)ascii_grapheme_table[text[start] & 0x7F];

    if (prop == GRAPHEME_BREAK_CR || prop == GRAPHEME_BREAK_LF || prop == GRAPHEME_BREAK_CONTROL) {
        return true;
    }

    return (start + 1 >= len) || (text[start + 1] < 0x80);
}

/**
 * @brief Test whether a grapheme property is a control boundary class.
 */
static inline bool is_grapheme_control_property(grapheme_break_property_t prop) {
    return prop == GRAPHEME_BREAK_CR || prop == GRAPHEME_BREAK_LF || prop == GRAPHEME_BREAK_CONTROL;
}

/**
 * @brief Count contiguous Regional Indicator code points immediately before pos.
 */
static inline bool is_word_newline_property(word_break_property_t prop) {
    return prop == WB_PROP_NEWLINE || prop == WB_PROP_CR || prop == WB_PROP_LF;
}

static inline bool is_word_ignorable_property(word_break_property_t prop) {
    return prop == WB_PROP_EXTEND || prop == WB_PROP_FORMAT || prop == WB_PROP_ZWJ;
}

static inline bool is_word_ah_letter(word_break_property_t prop) {
    return prop == WB_PROP_ALETTER || prop == WB_PROP_HEBREW_LETTER;
}

static inline bool is_word_mid_letter(word_break_property_t prop) {
    return prop == WB_PROP_MID_LETTER || prop == WB_PROP_MID_NUM_LET ||
           prop == WB_PROP_SINGLE_QUOTE;
}

static inline bool is_word_mid_num(word_break_property_t prop) {
    return prop == WB_PROP_MID_NUM || prop == WB_PROP_MID_NUM_LET || prop == WB_PROP_SINGLE_QUOTE;
}

static inline bool is_word_extend_num_let_left(word_break_property_t prop) {
    return is_word_ah_letter(prop) || prop == WB_PROP_NUMERIC || prop == WB_PROP_KATAKANA ||
           prop == WB_PROP_EXTEND_NUM_LET;
}

static inline size_t boundary_cache_sample_len(size_t len) {
    return (len < 256) ? len : 256;
}

static inline bool should_prepare_grapheme_break_property_cache(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text || len < 128)) {
        return false;
    }

    size_t sample_len = boundary_cache_sample_len(len);
    size_t non_ascii = 0;

    for (size_t i = 0; i < sample_len; i++) {
        uint32_t cp = text[i];
        if (cp < 0x80) {
            continue;
        }

        non_ascii++;
        grapheme_break_property_t prop = get_grapheme_break_property(cp);
        if (prop == GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC || prop == GRAPHEME_BREAK_ZWJ ||
            prop == GRAPHEME_BREAK_REGIONAL_INDICATOR || prop == GRAPHEME_BREAK_L ||
            prop == GRAPHEME_BREAK_V || prop == GRAPHEME_BREAK_T || prop == GRAPHEME_BREAK_LV ||
            prop == GRAPHEME_BREAK_LVT || prop == GRAPHEME_BREAK_PREPEND) {
            return true;
        }
    }

    return non_ascii * 2 >= sample_len;
}

static inline bool should_prepare_sentence_break_property_cache(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text || len < 128)) {
        return false;
    }

    size_t sample_len = boundary_cache_sample_len(len);
    size_t non_ascii = 0;

    for (size_t i = 0; i < sample_len; i++) {
        if (text[i] >= 0x80) {
            non_ascii++;
        }
    }

    return non_ascii * 4 >= sample_len;
}

static inline grapheme_break_property_t *prepare_grapheme_break_property_cache(const uint32_t *text,
                                                                               size_t len) {
    decoder_workspace_t *ws = decoder_thread_workspace();
    if (UNLIKELY(!text || len == 0 || !should_prepare_grapheme_break_property_cache(text, len) ||
                 !ws || !decoder_workspace_ensure_scratch(ws, len))) {
        return NULL;
    }

    uint32_t *scratch = ws->scratch_buf;
    process_grapheme_properties_simd(text, len, scratch);
    return (grapheme_break_property_t *)scratch;
}

static inline word_break_property_t *prepare_word_break_property_cache(const uint32_t *text,
                                                                       size_t len) {
    decoder_workspace_t *ws = decoder_thread_workspace();
    if (UNLIKELY(!text || len == 0 || !ws ||
                 !decoder_workspace_ensure_scratch(ws, len))) {
        return NULL;
    }

    word_break_property_t *props = (word_break_property_t *)ws->scratch_buf;
    for (size_t i = 0; i < len; i++) {
        props[i] = get_word_break_property(text[i]);
    }

    return props;
}

static inline sentence_break_property_t *prepare_sentence_break_property_cache(const uint32_t *text,
                                                                               size_t len) {
    decoder_workspace_t *ws = decoder_thread_workspace();
    if (UNLIKELY(!text || len == 0 || !should_prepare_sentence_break_property_cache(text, len) ||
                 !ws || !decoder_workspace_ensure_scratch(ws, len))) {
        return NULL;
    }

    sentence_break_property_t *props = (sentence_break_property_t *)ws->scratch_buf;
    for (size_t i = 0; i < len; i++) {
        props[i] = get_sentence_break_property(text[i]);
    }

    return props;
}

bool decoder_is_word_boundary_cached(const word_break_property_t *props, size_t len, size_t pos);
bool decoder_is_grapheme_boundary_cached(const uint32_t *text,
                                         const grapheme_break_property_t *props, size_t len,
                                         size_t pos);
bool decoder_is_sentence_boundary_cached(const sentence_break_property_t *props, size_t len,
                                         size_t pos);

size_t find_next_grapheme_boundary(const uint32_t *text, size_t len, size_t start);
size_t find_next_grapheme_boundary_cached(const uint32_t *text,
                                          const grapheme_break_property_t *props, size_t len,
                                          size_t start);

#endif  // DECODER_BOUNDARIES_UTILS_H
