/**
 * @file word.c
 * @brief UAX #29 word boundary detection.
 *
 * Word breaking is more context-sensitive than grapheme breaking: several
 * rules skip Extend / Format / ZWJ, inspect the previous and next significant
 * neighbors, and special-case Hebrew punctuation, numeric spans, Katakana,
 * ExtendNumLet chains, and Regional Indicator pairing.
 *
 * This file is split into three layers:
 *
 *   1. significant-character walkers
 *      Skip ignorable properties so the rule code sees the "real" neighbors.
 *
 *   2. lazy look-around helpers
 *      Fetch prev-prev / next-next properties only for rules that need them.
 *
 *   3. public predicates
 *      decoder_is_word_boundary()
 *      decoder_is_word_boundary_cached()
 *
 * The cached form is used by bulk counters and collectors after utils.h builds
 * a per-codepoint property array in the thread workspace scratch buffer.
 * Regional-indicator look-behind is intentionally capped to avoid adversarial
 * O(N^2) scans.
 */
#include "utils.h"

/**
 * @brief Walk backward to the previous non-ignorable word-break property.
 */
static ptrdiff_t find_prev_word_significant(const uint32_t *text, size_t pos) {
    size_t scanned = 0;
    while (pos > 0 && scanned < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
        pos--;
        scanned++;
        word_break_property_t prop = get_word_break_property(text[pos]);
        if (!is_word_ignorable_property(prop)) {
            return (ptrdiff_t)pos;
        }
    }

    return -1;
}

/**
 * @brief Walk forward to the next non-ignorable word-break property.
 */
static size_t find_next_word_significant(const uint32_t *text, size_t len, size_t pos) {
    size_t scanned = 0;
    while (pos < len && scanned < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
        word_break_property_t prop = get_word_break_property(text[pos]);
        scanned++;
        if (!is_word_ignorable_property(prop)) {
            return pos;
        }
        pos++;
    }

    return len;
}

static size_t count_preceding_word_regional_indicators(const uint32_t *text, size_t pos) {
    size_t count = 0;
    size_t cursor = pos;

    // Security fix: Limit to 64 to prevent DOS
    while (count < 64) {
        ptrdiff_t idx = find_prev_word_significant(text, cursor);
        if (idx < 0) {
            break;
        }

        if (get_word_break_property(text[idx]) != WB_PROP_REGIONAL_INDICATOR) {
            break;
        }

        count++;
        cursor = (size_t)idx;
    }

    return count;
}

static ptrdiff_t find_prev_word_significant_prop(const word_break_property_t *props, size_t pos) {
    size_t scanned = 0;
    while (pos > 0 && scanned < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
        pos--;
        scanned++;
        if (!is_word_ignorable_property(props[pos])) {
            return (ptrdiff_t)pos;
        }
    }
    return -1;
}

static size_t find_next_word_significant_prop(const word_break_property_t *props, size_t len,
                                              size_t pos) {
    size_t scanned = 0;
    while (pos < len && scanned < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
        scanned++;
        if (!is_word_ignorable_property(props[pos])) {
            return pos;
        }
        pos++;
    }
    return len;
}

static size_t count_preceding_word_ri_prop(const word_break_property_t *props, size_t pos) {
    size_t count = 0;
    size_t cursor = pos;
    // Security fix: Limit to 64 to prevent DOS
    while (count < 64) {
        ptrdiff_t idx = find_prev_word_significant_prop(props, cursor);
        if (idx < 0)
            break;
        if (props[idx] != WB_PROP_REGIONAL_INDICATOR)
            break;
        count++;
        cursor = (size_t)idx;
    }
    return count;
}

static inline word_break_property_t load_prev_prev_prop_cached(
    const word_break_property_t *props, ptrdiff_t prev_idx, bool *fetched, ptrdiff_t *cache_idx,
    word_break_property_t *cache_prop) {
    if (!*fetched) {
        *fetched = true;
        *cache_idx = find_prev_word_significant_prop(props, (size_t)prev_idx);
        *cache_prop = (*cache_idx >= 0) ? props[*cache_idx] : WB_PROP_OTHER;
    }
    return *cache_prop;
}

static inline word_break_property_t load_next_next_prop_cached(
    const word_break_property_t *props, size_t len, size_t curr_idx, bool *fetched,
    size_t *cache_idx, word_break_property_t *cache_prop) {
    if (!*fetched) {
        *fetched = true;
        *cache_idx = find_next_word_significant_prop(props, len, curr_idx + 1);
        *cache_prop = (*cache_idx < len) ? props[*cache_idx] : WB_PROP_OTHER;
    }
    return *cache_prop;
}

static inline word_break_property_t load_prev_prev_prop_text(
    const uint32_t *text, ptrdiff_t prev_idx, bool *fetched, ptrdiff_t *cache_idx,
    word_break_property_t *cache_prop) {
    if (!*fetched) {
        *fetched = true;
        *cache_idx = find_prev_word_significant(text, (size_t)prev_idx);
        *cache_prop =
            (*cache_idx >= 0) ? get_word_break_property(text[*cache_idx]) : WB_PROP_OTHER;
    }
    return *cache_prop;
}

static inline word_break_property_t load_next_next_prop_text(
    const uint32_t *text, size_t len, size_t curr_idx, bool *fetched, size_t *cache_idx,
    word_break_property_t *cache_prop) {
    if (!*fetched) {
        *fetched = true;
        *cache_idx = find_next_word_significant(text, len, curr_idx + 1);
        *cache_prop = (*cache_idx < len) ? get_word_break_property(text[*cache_idx]) : WB_PROP_OTHER;
    }
    return *cache_prop;
}

/**
 * @brief Cached word-boundary predicate used by bulk scans.
 *
 * Callers provide a precomputed property array so repeated boundary checks do
 * not pay per-codepoint lookup cost.
 */
bool decoder_is_word_boundary_cached(const word_break_property_t *props, size_t len, size_t pos) {
    if (UNLIKELY(!props || pos > len))
        return false;
    if (pos == 0 || pos == len)
        return true;

    word_break_property_t prev_prop = props[pos - 1];
    word_break_property_t curr_prop = props[pos];

    if (prev_prop == WB_PROP_CR && curr_prop == WB_PROP_LF)
        return false;
    if (is_word_newline_property(prev_prop) || is_word_newline_property(curr_prop))
        return true;
    if (prev_prop == WB_PROP_ZWJ && curr_prop == WB_PROP_EXTENDED_PICTOGRAPHIC)
        return false;
    if (prev_prop == WB_PROP_WSEG_SPACE && curr_prop == WB_PROP_WSEG_SPACE)
        return false;
    if (is_word_ignorable_property(curr_prop))
        return false;

    ptrdiff_t prev_idx = find_prev_word_significant_prop(props, pos);
    size_t curr_idx = find_next_word_significant_prop(props, len, pos);

    if (prev_idx < 0 || curr_idx >= len)
        return true;

    prev_prop = props[prev_idx];
    curr_prop = props[curr_idx];

    if (is_word_newline_property(prev_prop) || is_word_newline_property(curr_prop))
        return true;

    // WB3c: ZWJ × Extended_Pictographic (after skipping Extend)
    if (curr_prop == WB_PROP_EXTENDED_PICTOGRAPHIC) {
        ptrdiff_t z_idx = (ptrdiff_t)pos - 1;
        bool found_zwj = false;
        size_t lookbehind = 0;
        while (z_idx >= 0 && lookbehind < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
            word_break_property_t p = props[z_idx];
            if (p == WB_PROP_ZWJ) {
                found_zwj = true;
                break;
            }
            if (p != WB_PROP_EXTEND && p != WB_PROP_FORMAT)
                break;
            z_idx--;
            lookbehind++;
        }
        if (found_zwj)
            return false;
    }

    if (prev_prop == WB_PROP_WSEG_SPACE || curr_prop == WB_PROP_WSEG_SPACE)
        return true;

    // Lazily fetch surrounding significant properties only for the rules that
    // need extra look-behind or look-ahead.
    ptrdiff_t prev_prev_idx = -1;
    word_break_property_t prev_prev_prop_cache = WB_PROP_OTHER;
    bool prev_prev_fetched = false;

    size_t next_next_idx = len;
    word_break_property_t next_next_prop_cache = WB_PROP_OTHER;
    bool next_next_fetched = false;

    if (is_word_ah_letter(prev_prop) && is_word_ah_letter(curr_prop))
        return false;

    if (is_word_ah_letter(prev_prop) && is_word_mid_letter(curr_prop) &&
        is_word_ah_letter(load_next_next_prop_cached(props, len, curr_idx, &next_next_fetched,
                                                     &next_next_idx, &next_next_prop_cache)))
        return false;
    if (is_word_ah_letter(load_prev_prev_prop_cached(props, prev_idx, &prev_prev_fetched,
                                                     &prev_prev_idx, &prev_prev_prop_cache)) &&
        is_word_mid_letter(prev_prop) &&
        is_word_ah_letter(curr_prop))
        return false;

    if (prev_prop == WB_PROP_HEBREW_LETTER && curr_prop == WB_PROP_SINGLE_QUOTE)
        return false;
    if (prev_prop == WB_PROP_HEBREW_LETTER && curr_prop == WB_PROP_DOUBLE_QUOTE &&
        load_next_next_prop_cached(props, len, curr_idx, &next_next_fetched, &next_next_idx,
                                   &next_next_prop_cache) == WB_PROP_HEBREW_LETTER)
        return false;
    if (load_prev_prev_prop_cached(props, prev_idx, &prev_prev_fetched, &prev_prev_idx,
                                   &prev_prev_prop_cache) == WB_PROP_HEBREW_LETTER &&
        prev_prop == WB_PROP_DOUBLE_QUOTE &&
        curr_prop == WB_PROP_HEBREW_LETTER)
        return false;

    if (prev_prop == WB_PROP_NUMERIC && curr_prop == WB_PROP_NUMERIC)
        return false;
    if (is_word_ah_letter(prev_prop) && curr_prop == WB_PROP_NUMERIC)
        return false;
    if (prev_prop == WB_PROP_NUMERIC && is_word_ah_letter(curr_prop))
        return false;

    if (prev_prop == WB_PROP_NUMERIC && is_word_mid_num(curr_prop) &&
        load_next_next_prop_cached(props, len, curr_idx, &next_next_fetched, &next_next_idx,
                                   &next_next_prop_cache) == WB_PROP_NUMERIC)
        return false;
    if (load_prev_prev_prop_cached(props, prev_idx, &prev_prev_fetched, &prev_prev_idx,
                                   &prev_prev_prop_cache) == WB_PROP_NUMERIC &&
        is_word_mid_num(prev_prop) &&
        curr_prop == WB_PROP_NUMERIC)
        return false;

    if (prev_prop == WB_PROP_KATAKANA && curr_prop == WB_PROP_KATAKANA)
        return false;
    if (is_word_extend_num_let_left(prev_prop) && curr_prop == WB_PROP_EXTEND_NUM_LET)
        return false;
    if (prev_prop == WB_PROP_EXTEND_NUM_LET &&
        (is_word_ah_letter(curr_prop) || curr_prop == WB_PROP_NUMERIC ||
         curr_prop == WB_PROP_KATAKANA))
        return false;

    if (prev_prop == WB_PROP_REGIONAL_INDICATOR && curr_prop == WB_PROP_REGIONAL_INDICATOR &&
        (count_preceding_word_ri_prop(props, pos) % 2) == 1)
        return false;

    return true;
}

// =============================================================================
// Boundary Detection Functions
// =============================================================================

/**
 * @brief Check if position is a word boundary
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param pos Position to check
 * @return true if boundary, false otherwise
 */
/**
 * @brief Direct word-boundary predicate for one-off boundary tests.
 */
bool decoder_is_word_boundary(const uint32_t *text, size_t len, size_t pos) {
    if (UNLIKELY(!text || pos > len)) {
        return false;
    }

    if (pos == 0 || pos == len) {
        return true;
    }

    uint32_t prev_cp = text[pos - 1];
    uint32_t curr_cp = text[pos];

    word_break_property_t prev_prop = get_word_break_property(prev_cp);
    word_break_property_t curr_prop = get_word_break_property(curr_cp);

    // WB3: Do not break within CRLF
    if (prev_prop == WB_PROP_CR && curr_prop == WB_PROP_LF) {
        return false;
    }

    // WB3a/WB3b: Break before and after newlines
    if (is_word_newline_property(prev_prop) || is_word_newline_property(curr_prop)) {
        return true;
    }

    // WB3c: ZWJ × Extended_Pictographic
    if (prev_prop == WB_PROP_ZWJ && curr_prop == WB_PROP_EXTENDED_PICTOGRAPHIC) {
        return false;
    }

    // WB3d / WB4 on immediate neighbors
    if (prev_prop == WB_PROP_WSEG_SPACE && curr_prop == WB_PROP_WSEG_SPACE) {
        return false;
    }
    if (is_word_ignorable_property(curr_prop)) {
        return false;
    }

    ptrdiff_t prev_idx = find_prev_word_significant(text, pos);
    size_t curr_idx = find_next_word_significant(text, len, pos);

    if (prev_idx < 0 || curr_idx >= len) {
        return true;
    }

    prev_prop = get_word_break_property(text[prev_idx]);
    curr_prop = get_word_break_property(text[curr_idx]);

    if (is_word_newline_property(prev_prop) || is_word_newline_property(curr_prop)) {
        return true;
    }

    // WB3c: ZWJ × Extended_Pictographic (after skipping Extend)
    if (curr_prop == WB_PROP_EXTENDED_PICTOGRAPHIC) {
        ptrdiff_t z_idx = (ptrdiff_t)pos - 1;
        bool found_zwj = false;
        size_t lookbehind = 0;
        while (z_idx >= 0 && lookbehind < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
            word_break_property_t p = get_word_break_property(text[z_idx]);
            if (p == WB_PROP_ZWJ) {
                found_zwj = true;
                break;
            }
            if (p != WB_PROP_EXTEND && p != WB_PROP_FORMAT)
                break;
            z_idx--;
            lookbehind++;
        }
        if (found_zwj)
            return false;
    }

    if (prev_prop == WB_PROP_WSEG_SPACE || curr_prop == WB_PROP_WSEG_SPACE) {
        return true;
    }

    // Lazily fetch surrounding significant properties only for the rules that
    // need extra look-behind or look-ahead.
    ptrdiff_t prev_prev_idx = -1;
    word_break_property_t prev_prev_prop_cache = WB_PROP_OTHER;
    bool prev_prev_fetched = false;

    size_t next_next_idx = len;
    word_break_property_t next_next_prop_cache = WB_PROP_OTHER;
    bool next_next_fetched = false;

    // WB5: AHLetter × AHLetter
    if (is_word_ah_letter(prev_prop) && is_word_ah_letter(curr_prop)) {
        return false;
    }

    // WB6 / WB7
    if (is_word_ah_letter(prev_prop) && is_word_mid_letter(curr_prop) &&
        is_word_ah_letter(load_next_next_prop_text(text, len, curr_idx, &next_next_fetched,
                                                   &next_next_idx, &next_next_prop_cache))) {
        return false;
    }
    if (is_word_ah_letter(load_prev_prev_prop_text(text, prev_idx, &prev_prev_fetched,
                                                   &prev_prev_idx, &prev_prev_prop_cache)) &&
        is_word_mid_letter(prev_prop) &&
        is_word_ah_letter(curr_prop)) {
        return false;
    }

    // WB7a / WB7b / WB7c
    if (prev_prop == WB_PROP_HEBREW_LETTER && curr_prop == WB_PROP_SINGLE_QUOTE) {
        return false;
    }
    if (prev_prop == WB_PROP_HEBREW_LETTER && curr_prop == WB_PROP_DOUBLE_QUOTE &&
        load_next_next_prop_text(text, len, curr_idx, &next_next_fetched, &next_next_idx,
                                 &next_next_prop_cache) == WB_PROP_HEBREW_LETTER) {
        return false;
    }
    if (load_prev_prev_prop_text(text, prev_idx, &prev_prev_fetched, &prev_prev_idx,
                                 &prev_prev_prop_cache) == WB_PROP_HEBREW_LETTER &&
        prev_prop == WB_PROP_DOUBLE_QUOTE &&
        curr_prop == WB_PROP_HEBREW_LETTER) {
        return false;
    }

    // WB8 / WB9 / WB10
    if (prev_prop == WB_PROP_NUMERIC && curr_prop == WB_PROP_NUMERIC) {
        return false;
    }
    if (is_word_ah_letter(prev_prop) && curr_prop == WB_PROP_NUMERIC) {
        return false;
    }
    if (prev_prop == WB_PROP_NUMERIC && is_word_ah_letter(curr_prop)) {
        return false;
    }

    // WB11 / WB12
    if (prev_prop == WB_PROP_NUMERIC && is_word_mid_num(curr_prop) &&
        load_next_next_prop_text(text, len, curr_idx, &next_next_fetched, &next_next_idx,
                                 &next_next_prop_cache) == WB_PROP_NUMERIC) {
        return false;
    }
    if (load_prev_prev_prop_text(text, prev_idx, &prev_prev_fetched, &prev_prev_idx,
                                 &prev_prev_prop_cache) == WB_PROP_NUMERIC &&
        is_word_mid_num(prev_prop) &&
        curr_prop == WB_PROP_NUMERIC) {
        return false;
    }

    // WB13 / WB13a / WB13b
    if (prev_prop == WB_PROP_KATAKANA && curr_prop == WB_PROP_KATAKANA) {
        return false;
    }
    if (is_word_extend_num_let_left(prev_prop) && curr_prop == WB_PROP_EXTEND_NUM_LET) {
        return false;
    }
    if (prev_prop == WB_PROP_EXTEND_NUM_LET &&
        (is_word_ah_letter(curr_prop) || curr_prop == WB_PROP_NUMERIC ||
         curr_prop == WB_PROP_KATAKANA)) {
        return false;
    }

    // WB15 / WB16
    if (prev_prop == WB_PROP_REGIONAL_INDICATOR && curr_prop == WB_PROP_REGIONAL_INDICATOR &&
        (count_preceding_word_regional_indicators(text, pos) % 2) == 1) {
        return false;
    }

    return true;
}
