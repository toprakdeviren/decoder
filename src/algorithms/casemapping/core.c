/**
 * @file core.c
 * @brief Fast case-mapping lookup and lightweight classification helpers.
 *
 * This file is the table-facing core of the casemapping module. It owns:
 *
 *   lookup_case_mapping()  -- generated hash-table lookup for non-ASCII
 *   get_case_mapping_fast() -- unified ASCII + non-ASCII mapping fetch
 *   is_ascii_case_range()   -- cheap ASCII-range test for string fast paths
 *   classify()              -- category-to-property adapter for local helpers
 *
 * Higher layers such as `chars.c`, `strings.c`, and `folding.c` build on top
 * of these helpers instead of touching generated tables directly.
 */
#include "utils.h"

/**
 * @brief Look up one non-ASCII code point in the generated case hash table.
 */
const case_mapping_entry_t *lookup_case_mapping(uint32_t cp) {
    if (case_hash_size > 0) {
        uint32_t h = case_hash_seed;
        h = ((h ^ (cp & 0xFFFF)) * 0x01000193u) & 0xFFFFFFFFu;
        h = ((h ^ (cp >> 16)) * 0x01000193u) & 0xFFFFFFFFu;
        uint32_t slot = h % (uint32_t)case_hash_size;

        for (uint32_t probe = 0; probe <= case_hash_max_probe; probe++) {
            uint32_t idx = (slot + probe) % (uint32_t)case_hash_size;
            const case_mapping_entry_t *e = &case_hash_table[idx];
            if (e->codepoint == 0 && e->uppercase == 0) {
                return NULL;  // Empty slot → not found
            }
            if (e->codepoint == cp) {
                return e;
            }
        }
    }
    return NULL;  // No mapping found
}

/**
 * @brief Fetch the complete case-mapping record for one code point.
 */
case_mapping_t get_case_mapping_fast(uint32_t cp) {
    case_mapping_t mapping = {0};

    // ASCII fast path: direct table lookup
    if (cp < 128) {
        uint32_t u = ascii_to_upper[cp];
        uint32_t l = ascii_to_lower[cp];
        uint32_t t = ascii_to_title[cp];
        uint32_t f = ascii_to_fold[cp];

        mapping.uppercase = u ? u : cp;
        mapping.lowercase = l ? l : cp;
        mapping.titlecase = t ? t : cp;
        mapping.fold = f ? f : cp;
        mapping.has_mapping = (u || l || t || f) ? 1 : 0;
        return mapping;
    }

    // Non-ASCII: binary search
    const case_mapping_entry_t *entry = lookup_case_mapping(cp);
    if (entry) {
        mapping.uppercase = entry->uppercase;
        mapping.lowercase = entry->lowercase;
        mapping.titlecase = entry->titlecase;
        mapping.fold = entry->casefold;
        mapping.has_mapping = 1;
    } else {
        mapping.uppercase = cp;
        mapping.lowercase = cp;
        mapping.titlecase = cp;
        mapping.fold = cp;
        mapping.has_mapping = 0;
    }

    return mapping;
}

/**
 * @brief Check whether an entire UTF-32 slice is ASCII-only.
 */
bool is_ascii_case_range(const uint32_t *input, size_t len) {
    size_t i = 0;
    for (; i + 4 <= len; i += 4) {
        uint32_t v0 = input[i];
        uint32_t v1 = input[i + 1];
        uint32_t v2 = input[i + 2];
        uint32_t v3 = input[i + 3];
        if ((v0 | v1 | v2 | v3) > 127) {
            return false;
        }
    }
    for (; i < len; i++) {
        if (input[i] > 127) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Approximate format-character predicate used by case helpers.
 */
bool is_format_char(uint32_t cp) {
    return (cp >= 0x2000 && cp <= 0x206F) || (cp >= 0xFE00 && cp <= 0xFE0F) ||
           (cp >= 0xE0000 && cp <= 0xE007F);
}

/**
 * @brief Map general-category information into local property bit flags.
 */
uint32_t classify(uint32_t cp) {
    uint32_t cat = (uint32_t)get_general_category(cp);
    switch (cat) {
        case CATEGORY_LETTER_UPPERCASE:       return PROP_LETTER_UPPERCASE;
        case CATEGORY_LETTER_LOWERCASE:       return PROP_LETTER_LOWERCASE;
        case CATEGORY_LETTER_TITLECASE:       return PROP_LETTER_TITLECASE;
        case CATEGORY_LETTER_MODIFIER:        return PROP_LETTER_MODIFIER;
        case CATEGORY_LETTER_OTHER:           return PROP_LETTER_OTHER;
        case CATEGORY_SEPARATOR_SPACE:        return PROP_SEPARATOR_SPACE;
        case CATEGORY_SEPARATOR_LINE:         return PROP_SEPARATOR_LINE;
        case CATEGORY_SEPARATOR_PARAGRAPH:    return PROP_SEPARATOR_PARAGRAPH;
        case CATEGORY_PUNCTUATION_CONNECTOR:  return PROP_PUNCTUATION_CONN;
        case CATEGORY_PUNCTUATION_DASH:       return PROP_PUNCTUATION_DASH;
        case CATEGORY_PUNCTUATION_OPEN:       return PROP_PUNCTUATION_OPEN;
        case CATEGORY_PUNCTUATION_CLOSE:      return PROP_PUNCTUATION_CLOSE;
        case CATEGORY_PUNCTUATION_INITIAL:    return PROP_PUNCTUATION_INITIAL;
        case CATEGORY_PUNCTUATION_FINAL:      return PROP_PUNCTUATION_FINAL;
        case CATEGORY_PUNCTUATION_OTHER:      return PROP_PUNCTUATION_OTHER;
        default:                              return 0;
    }
}

bool is_letter_local(uint32_t cp) {
    uint32_t props = classify(cp);
    return (props & (PROP_LETTER_UPPERCASE | PROP_LETTER_LOWERCASE | PROP_LETTER_TITLECASE |
                     PROP_LETTER_MODIFIER | PROP_LETTER_OTHER)) != 0;
}

bool is_whitespace_local(uint32_t cp) {
    uint32_t props = classify(cp);
    return (props & (PROP_SEPARATOR_SPACE | PROP_SEPARATOR_LINE | PROP_SEPARATOR_PARAGRAPH)) != 0;
}

bool is_punctuation_local(uint32_t cp) {
    uint32_t props = classify(cp);
    return (props & (PROP_PUNCTUATION_CONN | PROP_PUNCTUATION_DASH | PROP_PUNCTUATION_OPEN |
                     PROP_PUNCTUATION_CLOSE | PROP_PUNCTUATION_INITIAL | PROP_PUNCTUATION_FINAL |
                     PROP_PUNCTUATION_OTHER)) != 0;
}

// UTF-8 utility functions
// utf8_decode is implemented in utf_encoding.c

// utf8_encode is implemented in utf_encoding.c

// =============================================================================
// String Case Conversion
// =============================================================================
