/**
 * @file chars.c
 * @brief Single-codepoint case conversion and full-mapping extraction.
 *
 * This file is the lowest handwritten layer above the generated case-mapping
 * tables. It answers questions like:
 *
 *   - "What is the simple uppercase of this code point?"
 *   - "Does this code point expand to multiple code points when lowercased?"
 *   - "What is the locale-aware Turkic override for this one code point?"
 *
 * The public single-codepoint APIs intentionally return only the first code
 * point of a multi-codepoint mapping. Callers that care about expansions use
 * the `get_*_mapping()` helpers or the string-level APIs in `strings.c`.
 */
#include "utils.h"

#define MULTICHAR_FLAG 0x80000000

/**
 * @brief Return the simple uppercase result for one code point.
 */
uint32_t to_upper(uint32_t cp) {
    case_mapping_t mapping = get_case_mapping_fast(cp);
    if (mapping.uppercase & MULTICHAR_FLAG) {
        return case_mapping_pool[mapping.uppercase & 0xFFFFFF];
    }
    return mapping.uppercase;
}

/**
 * @brief Return the simple lowercase result for one code point.
 */
uint32_t to_lower(uint32_t cp) {
    case_mapping_t mapping = get_case_mapping_fast(cp);
    if (mapping.lowercase & MULTICHAR_FLAG) {
        return case_mapping_pool[mapping.lowercase & 0xFFFFFF];
    }
    return mapping.lowercase;
}

/**
 * @brief Return the simple titlecase result for one code point.
 */
uint32_t to_title(uint32_t cp) {
    case_mapping_t mapping = get_case_mapping_fast(cp);
    if (mapping.titlecase & MULTICHAR_FLAG) {
        return case_mapping_pool[mapping.titlecase & 0xFFFFFF];
    }
    return mapping.titlecase;
}

/**
 * @brief Apply simple case conversion to a UTF-32 batch.
 */
void convert_case_batch(const uint32_t *input, size_t len, uint32_t *output, int case_type) {
    size_t i = 0;
    for (; i + 4 <= len; i += 4) {
        uint32_t c0 = input[i], c1 = input[i + 1], c2 = input[i + 2], c3 = input[i + 3];
        switch (case_type) {
            case CASE_LOWERCASE:
                output[i] = to_lower(c0);
                output[i + 1] = to_lower(c1);
                output[i + 2] = to_lower(c2);
                output[i + 3] = to_lower(c3);
                break;
            case CASE_UPPERCASE:
                output[i] = to_upper(c0);
                output[i + 1] = to_upper(c1);
                output[i + 2] = to_upper(c2);
                output[i + 3] = to_upper(c3);
                break;
            case CASE_TITLECASE:
                output[i] = to_title(c0);
                output[i + 1] = to_title(c1);
                output[i + 2] = to_title(c2);
                output[i + 3] = to_title(c3);
                break;
            default:
                output[i] = c0;
                output[i + 1] = c1;
                output[i + 2] = c2;
                output[i + 3] = c3;
                break;
        }
    }
    for (; i < len; i++) {
        switch (case_type) {
            case CASE_LOWERCASE:
                output[i] = to_lower(input[i]);
                break;
            case CASE_UPPERCASE:
                output[i] = to_upper(input[i]);
                break;
            case CASE_TITLECASE:
                output[i] = to_title(input[i]);
                break;
            default:
                output[i] = input[i];
                break;
        }
    }
}

/**
 * @brief Fast ASCII-only upper/lower transform used by string APIs.
 */
void convert_ascii_case_fast(const uint32_t *input, size_t len, uint32_t *output,
                                    bool to_uppercase) {
    for (size_t i = 0; i < len; i++) {
        uint32_t cp = input[i];

        if (to_uppercase) {
            if (cp >= 'a' && cp <= 'z') {
                cp -= ('a' - 'A');
            }
        } else if (cp >= 'A' && cp <= 'Z') {
            cp += ('a' - 'A');
        }

        output[i] = cp;
    }
}

/**
 * @brief Locale-aware single-codepoint uppercase with Turkic overrides.
 */
uint32_t to_upper_locale(uint32_t cp, case_locale_t locale) {
    if (locale == CASE_LOCALE_TURKISH || locale == CASE_LOCALE_AZERBAIJANI) {
        if (cp == 0x0069)
            return 0x0130;  // i -> İ
        if (cp == 0x0131)
            return 0x0049;  // ı -> I
    }
    return to_upper(cp);
}

/**
 * @brief Locale-aware single-codepoint lowercase with Turkic overrides.
 */
uint32_t to_lower_locale(uint32_t cp, case_locale_t locale) {
    if (locale == CASE_LOCALE_TURKISH || locale == CASE_LOCALE_AZERBAIJANI) {
        if (cp == 0x0049)
            return 0x0131;  // I -> ı
        if (cp == 0x0130)
            return 0x0069;  // İ -> i
    }
    return to_lower(cp);
}

/**
 * @brief Locale-aware single-codepoint titlecase.
 */
uint32_t to_title_locale(uint32_t cp, case_locale_t locale) {
    return to_upper_locale(cp, locale);
}

/**
 * @brief Return the simple case-folded form for one code point.
 */
uint32_t case_fold_char(uint32_t cp) {
    if ((cp >= 0x13A0 && cp <= 0x13EF) || (cp >= 0x13F0 && cp <= 0x13F5)) {
        return cp;
    }

    case_mapping_t mapping = get_case_mapping_fast(cp);
    if (mapping.fold & MULTICHAR_FLAG) {
        return case_mapping_pool[mapping.fold & 0xFFFFFF];
    }
    return mapping.fold;
}

/**
 * @brief Derived case-property checks built on top of the mapping tables.
 */
bool is_uppercase(uint32_t cp) {
    case_mapping_t m = get_case_mapping_fast(cp);
    // Uppercase if it has a lowercase mapping different from itself
    return m.has_mapping && m.lowercase != cp;
}

bool is_lowercase(uint32_t cp) {
    case_mapping_t m = get_case_mapping_fast(cp);
    // Lowercase if it has an uppercase mapping different from itself
    return m.has_mapping && m.uppercase != cp;
}

bool is_titlecase(uint32_t cp) {
    case_mapping_t m = get_case_mapping_fast(cp);
    // Titlecase if titlecase differs from both upper and lower
    return m.has_mapping && m.titlecase != m.uppercase && m.titlecase != m.lowercase;
}

bool is_case_ignorable(uint32_t cp) {
    // Combining marks and format characters are case-ignorable
    return (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) ||
           (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) ||
           (cp >= 0xFE20 && cp <= 0xFE2F) || is_format_char(cp);
}

/**
 * @brief Materialize the full uppercase mapping for one code point.
 */
int get_upper_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len) {
    if (!mapping || !len) return INVALID_INPUT;

    case_mapping_t m = get_case_mapping_fast(cp);
    uint32_t val = m.uppercase;

    if (val & MULTICHAR_FLAG) {
        size_t count = (val >> 24) & 0x7F;
        size_t offset = val & 0xFFFFFF;
        if (cap < count) return BUFFER_OVERFLOW;
        for (size_t i = 0; i < count; i++) {
            mapping[i] = case_mapping_pool[offset + i];
        }
        *len = count;
        return OK;
    } else {
        if (cap > 0) {
            mapping[0] = val;
            *len = 1;
            return OK;
        }
        return BUFFER_OVERFLOW;
    }
}

/**
 * @brief Materialize the full lowercase mapping for one code point.
 */
int get_lower_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len) {
    if (!mapping || !len) return INVALID_INPUT;

    case_mapping_t m = get_case_mapping_fast(cp);
    uint32_t val = m.lowercase;

    if (val & MULTICHAR_FLAG) {
        size_t count = (val >> 24) & 0x7F;
        size_t offset = val & 0xFFFFFF;
        if (cap < count) return BUFFER_OVERFLOW;
        for (size_t i = 0; i < count; i++) {
            mapping[i] = case_mapping_pool[offset + i];
        }
        *len = count;
        return OK;
    } else {
        if (cap > 0) {
            mapping[0] = val;
            *len = 1;
            return OK;
        }
        return BUFFER_OVERFLOW;
    }
}

/**
 * @brief Materialize the full case-fold mapping for one code point.
 */
int get_fold_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len) {
    if (!mapping || !len) return INVALID_INPUT;
    
    if ((cp >= 0x13A0 && cp <= 0x13EF) || (cp >= 0x13F0 && cp <= 0x13F5)) {
        if (cap > 0) {
            mapping[0] = cp;
            *len = 1;
            return OK;
        }
        return BUFFER_OVERFLOW;
    }

    case_mapping_t m = get_case_mapping_fast(cp);
    uint32_t val = m.fold;

    if (val & MULTICHAR_FLAG) {
        size_t count = (val >> 24) & 0x7F;
        size_t offset = val & 0xFFFFFF;
        if (cap < count) return BUFFER_OVERFLOW;
        for (size_t i = 0; i < count; i++) {
            mapping[i] = case_mapping_pool[offset + i];
        }
        *len = count;
        return OK;
    } else {
        if (cap > 0) {
            mapping[0] = val;
            *len = 1;
            return OK;
        }
        return BUFFER_OVERFLOW;
    }
}

/**
 * @brief Materialize the full titlecase mapping for one code point.
 */
int get_title_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len) {
    if (!mapping || !len) return INVALID_INPUT;

    case_mapping_t m = get_case_mapping_fast(cp);
    uint32_t val = m.titlecase;

    if (val & MULTICHAR_FLAG) {
        size_t count = (val >> 24) & 0x7F;
        size_t offset = val & 0xFFFFFF;
        if (cap < count) return BUFFER_OVERFLOW;
        for (size_t i = 0; i < count; i++) {
            mapping[i] = case_mapping_pool[offset + i];
        }
        *len = count;
        return OK;
    } else {
        if (cap > 0) {
            mapping[0] = val;
            *len = 1;
            return OK;
        }
        return BUFFER_OVERFLOW;
    }
}

int get_case_fold_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len) {
    if (!mapping || !len) return INVALID_INPUT;

    case_mapping_t m = get_case_mapping_fast(cp);
    uint32_t val = m.fold;

    if (val & MULTICHAR_FLAG) {
        size_t count = (val >> 24) & 0x7F;
        size_t offset = val & 0xFFFFFF;
        if (cap < count) return BUFFER_OVERFLOW;
        for (size_t i = 0; i < count; i++) {
            mapping[i] = case_mapping_pool[offset + i];
        }
        *len = count;
        return OK;
    } else {
        if (cap > 0) {
            mapping[0] = val;
            *len = 1;
            return OK;
        }
        return BUFFER_OVERFLOW;
    }
}

// =============================================================================
// Context-Aware Case Conversion
// =============================================================================
