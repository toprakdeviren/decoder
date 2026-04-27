/**
 * @file grapheme.c
 * @brief UAX #29 grapheme cluster boundary detection.
 *
 * This file owns the actual grapheme-boundary predicate and the forward
 * scanner used by iterators, counters, and bulk boundary collection.
 *
 * The implementation is organized around one core question:
 *   "Does the pair around position `pos` stay inside the same cluster?"
 *
 * Most rules are pair-local and can be answered from adjacent
 * Grapheme_Cluster_Break properties. The context-heavy cases are isolated into
 * a few helpers:
 *
 *   matches_indic_conjunct_rule()         -- GB9c
 *   matches_extended_pictographic_rule()  -- GB11
 *   count_preceding_regional_indicators() -- GB12 / GB13
 *
 * Entry points:
 *   find_next_grapheme_boundary()         -- scalar forward scanner
 *   find_next_grapheme_boundary_cached()  -- scanner over precomputed props
 *   decoder_is_grapheme_boundary()        -- one-off stateless predicate
 *   decoder_is_grapheme_boundary_cached() -- predicate for bulk callers
 *
 * Bulk callers use the cached form after utils.h materializes a per-codepoint
 * property array into the thread workspace scratch buffer. One-off queries
 * stay on the direct lookup path to avoid cache setup cost.
 */
#include "utils.h"

static size_t count_preceding_regional_indicators(const uint32_t *text, size_t pos) {
    size_t count = 0;

    // Cap the backward scan to keep adversarial RI runs from turning into a
    // quadratic walk.
    while (pos > 0 && count < 64) {
        grapheme_break_property_t prop = get_grapheme_break_property(text[pos - 1]);
        if (prop != GRAPHEME_BREAK_REGIONAL_INDICATOR) {
            break;
        }

        count++;
        pos--;
    }

    return count;
}

static size_t count_preceding_regional_indicators_prop(const grapheme_break_property_t *props,
                                                       size_t pos) {
    size_t count = 0;

    while (pos > 0 && count < 64) {
        if (props[pos - 1] != GRAPHEME_BREAK_REGIONAL_INDICATOR) {
            break;
        }

        count++;
        pos--;
    }

    return count;
}

/**
 * @brief Check GB9c: conjunct cluster rule for Indic Linker sequences.
 */
static bool matches_indic_conjunct_rule(const uint32_t *text, size_t pos) {
    if (pos == 0 || get_indic_conjunct_break_property(text[pos]) != INCB_CONSONANT) {
        return false;
    }

    size_t i = pos;
    bool seen_linker = false;
    size_t lookbehind = 0;

    while (i > 0 && lookbehind < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        indic_conjunct_break_property_t prop = get_indic_conjunct_break_property(text[i - 1]);

        if (prop == INCB_EXTEND || prop == INCB_LINKER) {
            if (prop == INCB_LINKER) {
                seen_linker = true;
            }
            i--;
            lookbehind++;
            continue;
        }

        return seen_linker && prop == INCB_CONSONANT;
    }

    return false;
}

/**
 * @brief Check GB11: Extended_Pictographic Extend* ZWJ x Extended_Pictographic.
 */
static bool matches_extended_pictographic_rule(const uint32_t *text, size_t pos) {
    if (pos < 2 || get_grapheme_break_property(text[pos]) != GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC ||
        get_grapheme_break_property(text[pos - 1]) != GRAPHEME_BREAK_ZWJ) {
        return false;
    }

    size_t i = pos - 1;
    size_t lookbehind = 0;
    while (i > 0 && lookbehind < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        grapheme_break_property_t prop = get_grapheme_break_property(text[i - 1]);

        if (prop == GRAPHEME_BREAK_EXTEND) {
            i--;
            lookbehind++;
            continue;
        }

        return prop == GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC;
    }

    return false;
}

static bool matches_extended_pictographic_rule_cached(const grapheme_break_property_t *props,
                                                      size_t pos) {
    if (pos < 2 || props[pos] != GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC ||
        props[pos - 1] != GRAPHEME_BREAK_ZWJ) {
        return false;
    }

    size_t i = pos - 1;
    size_t lookbehind = 0;
    while (i > 0 && lookbehind < DECODER_BOUNDARY_CONTEXT_SCAN_LIMIT) {
        grapheme_break_property_t prop = props[i - 1];

        if (prop == GRAPHEME_BREAK_EXTEND) {
            i--;
            lookbehind++;
            continue;
        }

        return prop == GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC;
    }

    return false;
}

static inline grapheme_break_property_t grapheme_prop_at(const uint32_t *text,
                                                         const grapheme_break_property_t *props,
                                                         size_t idx) {
    return props ? props[idx] : get_grapheme_break_property(text[idx]);
}

/**
 * @brief Decide whether the pair around `pos` belongs to the same cluster.
 *
 * The scanner path reduces grapheme segmentation to repeated pair decisions:
 * as long as position `i` is not a boundary, the current cluster continues.
 */
static inline bool grapheme_pair_is_cluster(const uint32_t *text,
                                            const grapheme_break_property_t *props, size_t pos) {
    grapheme_break_property_t prev_prop = grapheme_prop_at(text, props, pos - 1);
    grapheme_break_property_t curr_prop = grapheme_prop_at(text, props, pos);

    if (prev_prop == GRAPHEME_BREAK_CR && curr_prop == GRAPHEME_BREAK_LF) {
        return true;
    }

    if (is_grapheme_control_property(prev_prop) || is_grapheme_control_property(curr_prop)) {
        return false;
    }

    if (prev_prop == GRAPHEME_BREAK_L &&
        (curr_prop == GRAPHEME_BREAK_L || curr_prop == GRAPHEME_BREAK_V ||
         curr_prop == GRAPHEME_BREAK_LV || curr_prop == GRAPHEME_BREAK_LVT)) {
        return true;
    }

    if ((prev_prop == GRAPHEME_BREAK_LV || prev_prop == GRAPHEME_BREAK_V) &&
        (curr_prop == GRAPHEME_BREAK_V || curr_prop == GRAPHEME_BREAK_T)) {
        return true;
    }

    if ((prev_prop == GRAPHEME_BREAK_LVT || prev_prop == GRAPHEME_BREAK_T) &&
        curr_prop == GRAPHEME_BREAK_T) {
        return true;
    }

    if (curr_prop == GRAPHEME_BREAK_EXTEND || curr_prop == GRAPHEME_BREAK_ZWJ ||
        curr_prop == GRAPHEME_BREAK_SPACING_MARK || prev_prop == GRAPHEME_BREAK_PREPEND) {
        return true;
    }

    if (matches_indic_conjunct_rule(text, pos)) {
        return true;
    }

    if (props ? matches_extended_pictographic_rule_cached(props, pos)
              : matches_extended_pictographic_rule(text, pos)) {
        return true;
    }

    if (prev_prop == GRAPHEME_BREAK_REGIONAL_INDICATOR &&
        curr_prop == GRAPHEME_BREAK_REGIONAL_INDICATOR &&
        ((props ? count_preceding_regional_indicators_prop(props, pos)
                : count_preceding_regional_indicators(text, pos)) %
         2) == 1) {
        return true;
    }

    return false;
}

/**
 * @brief Scan forward until the next grapheme boundary.
 *
 * `props == NULL` keeps the scalar lookup path. A non-NULL property array
 * reuses the caller's precomputed Grapheme_Cluster_Break values.
 */
static size_t find_next_grapheme_boundary_impl(const uint32_t *text,
                                               const grapheme_break_property_t *props, size_t len,
                                               size_t start) {
    if (start >= len) {
        return len;
    }

    if (!props && LIKELY(can_use_ascii_grapheme_fast_path(text, len, start))) {
        if (text[start] == 0x000D && start + 1 < len && text[start + 1] == 0x000A) {
            return start + 2;
        }
        return start + 1;
    }

    size_t i = start + 1;
    while (i < len && grapheme_pair_is_cluster(text, props, i)) {
        i++;
    }

    return i;
}

/**
 * @brief Find the next grapheme boundary after start.
 */
size_t find_next_grapheme_boundary(const uint32_t *text, size_t len, size_t start) {
    return find_next_grapheme_boundary_impl(text, NULL, len, start);
}

size_t find_next_grapheme_boundary_cached(const uint32_t *text,
                                          const grapheme_break_property_t *props, size_t len,
                                          size_t start) {
    return find_next_grapheme_boundary_impl(text, props, len, start);
}

bool decoder_is_grapheme_boundary(const uint32_t *text, size_t len, size_t pos) {
    if (UNLIKELY(!text || pos > len)) {
        return false;
    }

    if (pos == 0 || pos == len) {
        return true;
    }

    uint32_t prev_cp = text[pos - 1];
    uint32_t curr_cp = text[pos];

    // Fast path for ASCII code points.
    if (LIKELY(prev_cp <= 0x7F && curr_cp <= 0x7F)) {
        // In ASCII every code point boundary is a grapheme break except CR x LF.
        return !(prev_cp == 0x000D && curr_cp == 0x000A);
    }

    grapheme_break_property_t prev_prop = get_grapheme_break_property(prev_cp);
    grapheme_break_property_t curr_prop = get_grapheme_break_property(curr_cp);

    // GB3: CR x LF
    if (prev_prop == GRAPHEME_BREAK_CR && curr_prop == GRAPHEME_BREAK_LF) {
        return false;
    }

    // GB4 / GB5
    if (is_grapheme_control_property(prev_prop) || is_grapheme_control_property(curr_prop)) {
        return true;
    }

    // GB6: L x (L | V | LV | LVT)
    if (prev_prop == GRAPHEME_BREAK_L &&
        (curr_prop == GRAPHEME_BREAK_L || curr_prop == GRAPHEME_BREAK_V ||
         curr_prop == GRAPHEME_BREAK_LV || curr_prop == GRAPHEME_BREAK_LVT)) {
        return false;
    }

    // GB7: (LV | V) x (V | T)
    if ((prev_prop == GRAPHEME_BREAK_LV || prev_prop == GRAPHEME_BREAK_V) &&
        (curr_prop == GRAPHEME_BREAK_V || curr_prop == GRAPHEME_BREAK_T)) {
        return false;
    }

    // GB8: (LVT | T) x T
    if ((prev_prop == GRAPHEME_BREAK_LVT || prev_prop == GRAPHEME_BREAK_T) &&
        curr_prop == GRAPHEME_BREAK_T) {
        return false;
    }

    // GB9 / GB9a / GB9b
    if (curr_prop == GRAPHEME_BREAK_EXTEND || curr_prop == GRAPHEME_BREAK_ZWJ ||
        curr_prop == GRAPHEME_BREAK_SPACING_MARK || prev_prop == GRAPHEME_BREAK_PREPEND) {
        return false;
    }

    // GB9c
    if (matches_indic_conjunct_rule(text, pos)) {
        return false;
    }

    // GB11
    if (matches_extended_pictographic_rule(text, pos)) {
        return false;
    }

    // GB12 / GB13
    if (prev_prop == GRAPHEME_BREAK_REGIONAL_INDICATOR &&
        curr_prop == GRAPHEME_BREAK_REGIONAL_INDICATOR &&
        (count_preceding_regional_indicators(text, pos) % 2) == 1) {
        return false;
    }

    // GB999: Break everywhere else
    return true;
}

bool decoder_is_grapheme_boundary_cached(const uint32_t *text,
                                         const grapheme_break_property_t *props, size_t len,
                                         size_t pos) {
    if (UNLIKELY(!text || !props || pos > len)) {
        return false;
    }

    if (pos == 0 || pos == len) {
        return true;
    }

    return !grapheme_pair_is_cluster(text, props, pos);
}
