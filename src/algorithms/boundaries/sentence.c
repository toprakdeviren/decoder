/**
 * @file sentence.c
 * @brief UAX #29 sentence boundary detection.
 *
 * Sentence breaking has the heaviest context rules in this directory.
 * Abbreviation handling, Close / Space tails, and "ATerm ... Lower" spans all
 * require bounded look-around over significant characters rather than a single
 * adjacent-property comparison.
 *
 * The file separates the problem into:
 *
 *   1. significant-character walkers
 *      Skip Extend / Format so the rule helpers inspect only meaningful
 *      sentence-break properties.
 *
 *   2. focused span matchers
 *      Encode SB8 / SB8a / SB11-style patterns such as terminal punctuation
 *      followed by Close and Space runs.
 *
 *   3. public predicates
 *      decoder_is_sentence_boundary()
 *      decoder_is_sentence_boundary_cached()
 *
 * The cached predicate is used by bulk scans after utils.h materializes a
 * sentence-break property array in the thread workspace. All look-around is
 * capped to keep adversarial whitespace / extender runs from turning repeated
 * checks into quadratic work.
 */
#include "utils.h"  // IWYU pragma: keep

static inline bool is_sentence_ignorable_property(sentence_break_property_t prop) {
    return prop == SENTENCE_BREAK_EXTEND || prop == SENTENCE_BREAK_FORMAT;
}

static inline bool is_sentence_term_property(sentence_break_property_t prop) {
    return prop == SENTENCE_BREAK_STERM || prop == SENTENCE_BREAK_ATERM;
}

static inline bool is_sentence_separator_property(sentence_break_property_t prop) {
    return prop == SENTENCE_BREAK_SEP || prop == SENTENCE_BREAK_CR || prop == SENTENCE_BREAK_LF;
}

/**
 * @brief Walk backward to the previous non-ignorable sentence-break property.
 */
static ptrdiff_t find_prev_sentence_significant(const uint32_t *text, size_t pos) {
    size_t scanned = 0;
    while (pos > 0 && scanned < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
        pos--;
        scanned++;
        if (!is_sentence_ignorable_property(get_sentence_break_property(text[pos]))) {
            return (ptrdiff_t)pos;
        }
    }

    return -1;
}

/**
 * @brief Walk forward to the next non-ignorable sentence-break property.
 */
static ptrdiff_t find_next_sentence_significant(const uint32_t *text, size_t len, size_t pos) {
    size_t scanned = 0;
    while (pos < len && scanned < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
        scanned++;
        if (!is_sentence_ignorable_property(get_sentence_break_property(text[pos]))) {
            return (ptrdiff_t)pos;
        }
        pos++;
    }

    return -1;
}

static inline sentence_break_property_t sentence_prop_at(const uint32_t *text, ptrdiff_t idx) {
    return get_sentence_break_property(text[idx]);
}

static ptrdiff_t find_prev_sentence_significant_prop(const sentence_break_property_t *props,
                                                     size_t pos) {
    size_t scanned = 0;
    while (pos > 0 && scanned < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
        pos--;
        scanned++;
        if (!is_sentence_ignorable_property(props[pos])) {
            return (ptrdiff_t)pos;
        }
    }

    return -1;
}

static ptrdiff_t find_next_sentence_significant_prop(const sentence_break_property_t *props,
                                                     size_t len, size_t pos) {
    size_t scanned = 0;
    while (pos < len && scanned < DECODER_BOUNDARY_IGNORABLE_SCAN_LIMIT) {
        scanned++;
        if (!is_sentence_ignorable_property(props[pos])) {
            return (ptrdiff_t)pos;
        }
        pos++;
    }

    return -1;
}

static bool matches_sentence_term_close(const uint32_t *text, size_t pos) {
    ptrdiff_t idx = find_prev_sentence_significant(text, pos);
    size_t steps = 0;

    while (idx >= 0 && sentence_prop_at(text, idx) == SENTENCE_BREAK_CLOSE &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant(text, (size_t)idx);
    }

    return idx >= 0 && is_sentence_term_property(sentence_prop_at(text, idx));
}

static bool matches_sentence_term_close_sp(const uint32_t *text, size_t pos) {
    ptrdiff_t idx = find_prev_sentence_significant(text, pos);
    size_t steps = 0;

    while (idx >= 0 && sentence_prop_at(text, idx) == SENTENCE_BREAK_SP &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant(text, (size_t)idx);
    }

    while (idx >= 0 && sentence_prop_at(text, idx) == SENTENCE_BREAK_CLOSE &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant(text, (size_t)idx);
    }

    return idx >= 0 && is_sentence_term_property(sentence_prop_at(text, idx));
}

static bool matches_sentence_term_close_sp_sep(const uint32_t *text, size_t pos) {
    ptrdiff_t idx = find_prev_sentence_significant(text, pos);
    size_t steps = 0;

    if (idx >= 0 && is_sentence_separator_property(sentence_prop_at(text, idx))) {
        steps++;
        idx = find_prev_sentence_significant(text, (size_t)idx);
    }

    while (idx >= 0 && sentence_prop_at(text, idx) == SENTENCE_BREAK_SP &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant(text, (size_t)idx);
    }

    while (idx >= 0 && sentence_prop_at(text, idx) == SENTENCE_BREAK_CLOSE &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant(text, (size_t)idx);
    }

    return idx >= 0 && is_sentence_term_property(sentence_prop_at(text, idx));
}

static bool matches_sentence_aterm_before_numeric(const uint32_t *text, size_t pos) {
    if (get_sentence_break_property(text[pos]) != SENTENCE_BREAK_NUMERIC) {
        return false;
    }

    ptrdiff_t idx = find_prev_sentence_significant(text, pos);
    return idx >= 0 && sentence_prop_at(text, idx) == SENTENCE_BREAK_ATERM;
}

static bool matches_sentence_aterm_before_upper(const uint32_t *text, size_t pos) {
    if (get_sentence_break_property(text[pos]) != SENTENCE_BREAK_UPPER) {
        return false;
    }

    ptrdiff_t idx = find_prev_sentence_significant(text, pos);
    if (idx < 0 || sentence_prop_at(text, idx) != SENTENCE_BREAK_ATERM) {
        return false;
    }

    idx = find_prev_sentence_significant(text, (size_t)idx);
    if (idx < 0) {
        return false;
    }

    sentence_break_property_t prop = sentence_prop_at(text, idx);
    return prop == SENTENCE_BREAK_UPPER || prop == SENTENCE_BREAK_LOWER;
}

static inline bool is_sentence_sb8_stop(sentence_break_property_t prop) {
    return prop == SENTENCE_BREAK_OLETTER || prop == SENTENCE_BREAK_UPPER ||
           prop == SENTENCE_BREAK_LOWER || is_sentence_separator_property(prop) ||
           is_sentence_term_property(prop);
}

/**
 * @brief Match the SB8 abbreviation span around an ATERM candidate.
 */
static bool matches_sentence_aterm_lower_span(const uint32_t *text, size_t len, size_t pos) {
    sentence_break_property_t curr = get_sentence_break_property(text[pos]);
    if (curr == SENTENCE_BREAK_UPPER || curr == SENTENCE_BREAK_OLETTER ||
        is_sentence_separator_property(curr) || is_sentence_term_property(curr)) {
        return false;
    }

    ptrdiff_t left_idx = find_prev_sentence_significant(text, pos);
    size_t left_steps = 0;
    while (left_idx >= 0 && left_steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        sentence_break_property_t prop = sentence_prop_at(text, left_idx);
        left_steps++;

        if (prop == SENTENCE_BREAK_ATERM) {
            break;
        }

        if (is_sentence_sb8_stop(prop)) {
            return false;
        }

        left_idx = find_prev_sentence_significant(text, (size_t)left_idx);
    }

    if (left_idx < 0 || sentence_prop_at(text, left_idx) != SENTENCE_BREAK_ATERM) {
        return false;
    }

    ptrdiff_t right_idx = (ptrdiff_t)pos;
    size_t right_steps = 0;
    while (right_idx >= 0 && right_steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        sentence_break_property_t prop = sentence_prop_at(text, right_idx);
        right_steps++;

        if (prop == SENTENCE_BREAK_LOWER) {
            return true;
        }

        if (is_sentence_sb8_stop(prop)) {
            return false;
        }

        right_idx = find_next_sentence_significant(text, len, (size_t)right_idx + 1);
    }

    return false;
}

static bool matches_sentence_term_close_prop(const sentence_break_property_t *props, size_t pos) {
    ptrdiff_t idx = find_prev_sentence_significant_prop(props, pos);
    size_t steps = 0;

    while (idx >= 0 && props[idx] == SENTENCE_BREAK_CLOSE &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant_prop(props, (size_t)idx);
    }

    return idx >= 0 && is_sentence_term_property(props[idx]);
}

static bool matches_sentence_term_close_sp_prop(const sentence_break_property_t *props, size_t pos) {
    ptrdiff_t idx = find_prev_sentence_significant_prop(props, pos);
    size_t steps = 0;

    while (idx >= 0 && props[idx] == SENTENCE_BREAK_SP &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant_prop(props, (size_t)idx);
    }

    while (idx >= 0 && props[idx] == SENTENCE_BREAK_CLOSE &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant_prop(props, (size_t)idx);
    }

    return idx >= 0 && is_sentence_term_property(props[idx]);
}

static bool matches_sentence_term_close_sp_sep_prop(const sentence_break_property_t *props,
                                                    size_t pos) {
    ptrdiff_t idx = find_prev_sentence_significant_prop(props, pos);
    size_t steps = 0;

    if (idx >= 0 && is_sentence_separator_property(props[idx])) {
        steps++;
        idx = find_prev_sentence_significant_prop(props, (size_t)idx);
    }

    while (idx >= 0 && props[idx] == SENTENCE_BREAK_SP &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant_prop(props, (size_t)idx);
    }

    while (idx >= 0 && props[idx] == SENTENCE_BREAK_CLOSE &&
           steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        steps++;
        idx = find_prev_sentence_significant_prop(props, (size_t)idx);
    }

    return idx >= 0 && is_sentence_term_property(props[idx]);
}

static bool matches_sentence_aterm_before_numeric_prop(const sentence_break_property_t *props,
                                                       size_t pos) {
    if (props[pos] != SENTENCE_BREAK_NUMERIC) {
        return false;
    }

    ptrdiff_t idx = find_prev_sentence_significant_prop(props, pos);
    return idx >= 0 && props[idx] == SENTENCE_BREAK_ATERM;
}

static bool matches_sentence_aterm_before_upper_prop(const sentence_break_property_t *props,
                                                     size_t pos) {
    if (props[pos] != SENTENCE_BREAK_UPPER) {
        return false;
    }

    ptrdiff_t idx = find_prev_sentence_significant_prop(props, pos);
    if (idx < 0 || props[idx] != SENTENCE_BREAK_ATERM) {
        return false;
    }

    idx = find_prev_sentence_significant_prop(props, (size_t)idx);
    if (idx < 0) {
        return false;
    }

    return props[idx] == SENTENCE_BREAK_UPPER || props[idx] == SENTENCE_BREAK_LOWER;
}

static bool matches_sentence_aterm_lower_span_prop(const sentence_break_property_t *props,
                                                   size_t len, size_t pos) {
    sentence_break_property_t curr = props[pos];
    if (curr == SENTENCE_BREAK_UPPER || curr == SENTENCE_BREAK_OLETTER ||
        is_sentence_separator_property(curr) || is_sentence_term_property(curr)) {
        return false;
    }

    ptrdiff_t left_idx = find_prev_sentence_significant_prop(props, pos);
    size_t left_steps = 0;
    while (left_idx >= 0 && left_steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        sentence_break_property_t prop = props[left_idx];
        left_steps++;

        if (prop == SENTENCE_BREAK_ATERM) {
            break;
        }

        if (is_sentence_sb8_stop(prop)) {
            return false;
        }

        left_idx = find_prev_sentence_significant_prop(props, (size_t)left_idx);
    }

    if (left_idx < 0 || props[left_idx] != SENTENCE_BREAK_ATERM) {
        return false;
    }

    ptrdiff_t right_idx = (ptrdiff_t)pos;
    size_t right_steps = 0;
    while (right_idx >= 0 && right_steps < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        sentence_break_property_t prop = props[right_idx];
        right_steps++;

        if (prop == SENTENCE_BREAK_LOWER) {
            return true;
        }

        if (is_sentence_sb8_stop(prop)) {
            return false;
        }

        right_idx = find_next_sentence_significant_prop(props, len, (size_t)right_idx + 1);
    }

    return false;
}

/**
 * @brief Direct sentence-boundary predicate for one-off boundary tests.
 */
bool decoder_is_sentence_boundary(const uint32_t *text, size_t len, size_t pos) {
    if (UNLIKELY(!text || pos > len)) {
        return false;
    }

    if (pos == 0 || pos == len) {
        return true;
    }

    sentence_break_property_t prev_raw = get_sentence_break_property(text[pos - 1]);
    sentence_break_property_t curr_raw = get_sentence_break_property(text[pos]);

    // SB3: CR × LF
    if (prev_raw == SENTENCE_BREAK_CR && curr_raw == SENTENCE_BREAK_LF) {
        return false;
    }

    // SB4: Break after Sep, CR, LF.
    if (is_sentence_separator_property(prev_raw)) {
        return true;
    }

    // SB5: Ignore Format and Extend on the right side of the boundary.
    if (is_sentence_ignorable_property(curr_raw)) {
        return false;
    }

    ptrdiff_t prev_sig_idx = find_prev_sentence_significant(text, pos);
    if (prev_sig_idx < 0) {
        return false;
    }

    // If a separator is followed by ignored code points, the break belongs
    // before the ignored run, not after it.
    if ((size_t)prev_sig_idx != pos - 1 &&
        is_sentence_separator_property(sentence_prop_at(text, prev_sig_idx))) {
        return false;
    }

    // SB6: ATerm × Numeric
    if (matches_sentence_aterm_before_numeric(text, pos)) {
        return false;
    }

    // SB7: (Upper | Lower) ATerm × Upper
    if (matches_sentence_aterm_before_upper(text, pos)) {
        return false;
    }

    // SB8: ATerm Close* Sp* ... × Lower
    if (matches_sentence_aterm_lower_span(text, len, pos)) {
        return false;
    }

    // SB8a: SATerm Close* Sp* × (SContinue | SATerm)
    if ((curr_raw == SENTENCE_BREAK_SCONTINUE || is_sentence_term_property(curr_raw)) &&
        matches_sentence_term_close_sp(text, pos)) {
        return false;
    }

    // SB9: SATerm Close* × (Close | Sp | Sep)
    if (curr_raw == SENTENCE_BREAK_CLOSE && matches_sentence_term_close(text, pos)) {
        return false;
    }

    // SB10: SATerm Close* Sp* × (Sp | Sep)
    if ((curr_raw == SENTENCE_BREAK_SP || is_sentence_separator_property(curr_raw)) &&
        matches_sentence_term_close_sp(text, pos)) {
        return false;
    }

    // SB11: SATerm Close* Sp* (Sep)? ÷
    if (matches_sentence_term_close_sp_sep(text, pos)) {
        return true;
    }

    // SB998: otherwise, do not break.
    return false;
}

/**
 * @brief Cached sentence-boundary predicate used by bulk scans.
 */
bool decoder_is_sentence_boundary_cached(const sentence_break_property_t *props, size_t len,
                                         size_t pos) {
    if (UNLIKELY(!props || pos > len)) {
        return false;
    }

    if (pos == 0 || pos == len) {
        return true;
    }

    sentence_break_property_t prev_raw = props[pos - 1];
    sentence_break_property_t curr_raw = props[pos];

    if (prev_raw == SENTENCE_BREAK_CR && curr_raw == SENTENCE_BREAK_LF) {
        return false;
    }

    if (is_sentence_separator_property(prev_raw)) {
        return true;
    }

    if (is_sentence_ignorable_property(curr_raw)) {
        return false;
    }

    ptrdiff_t prev_sig_idx = find_prev_sentence_significant_prop(props, pos);
    if (prev_sig_idx < 0) {
        return false;
    }

    if ((size_t)prev_sig_idx != pos - 1 &&
        is_sentence_separator_property(props[prev_sig_idx])) {
        return false;
    }

    if (matches_sentence_aterm_before_numeric_prop(props, pos)) {
        return false;
    }

    if (matches_sentence_aterm_before_upper_prop(props, pos)) {
        return false;
    }

    if (matches_sentence_aterm_lower_span_prop(props, len, pos)) {
        return false;
    }

    if ((curr_raw == SENTENCE_BREAK_SCONTINUE || is_sentence_term_property(curr_raw)) &&
        matches_sentence_term_close_sp_prop(props, pos)) {
        return false;
    }

    if (curr_raw == SENTENCE_BREAK_CLOSE && matches_sentence_term_close_prop(props, pos)) {
        return false;
    }

    if ((curr_raw == SENTENCE_BREAK_SP || is_sentence_separator_property(curr_raw)) &&
        matches_sentence_term_close_sp_prop(props, pos)) {
        return false;
    }

    if (matches_sentence_term_close_sp_sep_prop(props, pos)) {
        return true;
    }

    return false;
}
