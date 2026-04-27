/**
 * @file strings.c
 * @brief UTF-32 string-level case conversion and titlecasing.
 *
 * This file assembles whole-string outputs from the single-codepoint mapping
 * primitives. It is where multi-codepoint expansions, locale-sensitive
 * overrides, titlecasing by word segments, and buffer accounting come
 * together.
 *
 * In practice:
 *
 *   chars.c    answers "how does one code point map?"
 *   context.c  answers "does this mapping depend on neighbors or locale?"
 *   strings.c  walks the string and builds the final output buffer
 */
#include "utils.h"

#define MULTICHAR_FLAG 0x80000000

/**
 * @brief Append an already materialized mapping into the output buffer.
 */
static inline int append_codepoints(const uint32_t *mapping, size_t mapping_len, uint32_t **out_ptr,
                                    size_t *cap_left) {
    if (*cap_left < mapping_len)
        return BUFFER_OVERFLOW;

    for (size_t i = 0; i < mapping_len; i++) {
        *(*out_ptr)++ = mapping[i];
    }
    *cap_left -= mapping_len;
    return OK;
}

/**
 * @brief Append either a direct code point or a pooled multi-codepoint mapping.
 */
static inline int append_mapping(uint32_t mapped_val, uint32_t **out_ptr, size_t *cap_left) {
    if (mapped_val & MULTICHAR_FLAG) {
        size_t mlen = (mapped_val >> 24) & 0x7F;
        size_t offset = mapped_val & 0xFFFFFF;
        return append_codepoints(&case_mapping_pool[offset], mlen, out_ptr, cap_left);
    }

    return append_codepoints(&mapped_val, 1, out_ptr, cap_left);
}

static inline int append_upper_mapping_locale(uint32_t cp, case_locale_t locale, uint32_t **out_ptr,
                                              size_t *cap_left) {
    uint32_t mapping[CASEMAP_MAX_MAPPING_LEN];
    size_t mapping_len = 0;
    int rc = get_upper_mapping_locale(cp, locale, mapping, CASEMAP_MAX_MAPPING_LEN, &mapping_len);
    if (rc != OK)
        return rc;

    return append_codepoints(mapping, mapping_len, out_ptr, cap_left);
}

static inline int append_lower_mapping_context(const uint32_t *input, size_t len, size_t index,
                                               case_locale_t locale, uint32_t **out_ptr,
                                               size_t *cap_left) {
    uint32_t mapping[CASEMAP_MAX_MAPPING_LEN];
    size_t mapping_len = 0;
    int rc = get_lower_mapping_context(input, len, index, locale, mapping, CASEMAP_MAX_MAPPING_LEN,
                                       &mapping_len);
    if (rc != OK)
        return rc;

    return append_codepoints(mapping, mapping_len, out_ptr, cap_left);
}

/**
 * @brief Uppercase a UTF-32 string using full mappings.
 */
int to_upper_string(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                    size_t *out_len) {
    if (!input || !output || !out_len)
        return INVALID_INPUT;

    // ASCII fast path
    if (is_ascii_case_range(input, len)) {
        if (cap < len)
            return BUFFER_OVERFLOW;
        convert_ascii_case_fast(input, len, output, true);
        *out_len = len;
        return OK;
    }

    uint32_t *out_start = output;
    size_t cap_left = cap;

    for (size_t i = 0; i < len; i++) {
        case_mapping_t mapping = get_case_mapping_fast(input[i]);
        if (append_mapping(mapping.uppercase, &output, &cap_left) != OK) {
            return BUFFER_OVERFLOW;
        }
    }
    *out_len = output - out_start;
    return OK;
}

/**
 * @brief Lowercase a UTF-32 string using full mappings.
 */
int to_lower_string(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                    size_t *out_len) {
    if (!input || !output || !out_len)
        return INVALID_INPUT;

    // ASCII fast path
    if (is_ascii_case_range(input, len)) {
        if (cap < len)
            return BUFFER_OVERFLOW;
        convert_ascii_case_fast(input, len, output, false);
        *out_len = len;
        return OK;
    }

    for (size_t i = 0; i < len; i++) {
        if (needs_context_processing(input[i], CASE_LOCALE_DEFAULT)) {
            return context_case_convert(input, len, CASE_LOCALE_DEFAULT, output, cap, out_len);
        }
    }

    uint32_t *out_start = output;
    size_t cap_left = cap;

    for (size_t i = 0; i < len; i++) {
        case_mapping_t mapping = get_case_mapping_fast(input[i]);
        if (append_mapping(mapping.lowercase, &output, &cap_left) != OK) {
            return BUFFER_OVERFLOW;
        }
    }
    *out_len = output - out_start;
    return OK;
}

/**
 * @brief Titlecase a UTF-32 string by walking Unicode word segments.
 */
int to_title_string(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                    size_t *out_len) {
    if (!input || !output || !out_len)
        return INVALID_INPUT;

    decoder_word_iter_t it;
    decoder_word_iter_init(&it, input, len);
    decoder_segment_t seg;

    uint32_t *out_start = output;
    size_t cap_left = cap;

    while (decoder_word_iter_next(&it, &seg)) {
        bool found_cased = false;
        bool is_word = false;

        for (size_t i = seg.start; i < seg.end; i++) {
            if (decoder_is_cased(input[i])) {
                is_word = true;
                break;
            }
        }

        for (size_t i = seg.start; i < seg.end; i++) {
            uint32_t cp = input[i];

            if (is_word && !found_cased && decoder_is_cased(cp)) {
                case_mapping_t mapping = get_case_mapping_fast(cp);
                if (append_mapping(mapping.titlecase, &output, &cap_left) != OK)
                    return BUFFER_OVERFLOW;
                found_cased = true;
            } else {
                if (append_lower_mapping_context(input, len, i, CASE_LOCALE_DEFAULT, &output,
                                                 &cap_left) != OK) {
                    return BUFFER_OVERFLOW;
                }
            }
        }
    }

    *out_len = output - out_start;
    return OK;
}

/**
 * @brief Locale-aware uppercase for UTF-32 strings.
 */
int to_upper_string_locale(const uint32_t *input, size_t len, case_locale_t locale,
                           uint32_t *output, size_t cap, size_t *out_len) {
    if (!input || !output || !out_len)
        return INVALID_INPUT;
    if (locale == CASE_LOCALE_DEFAULT)
        return to_upper_string(input, len, output, cap, out_len);

    uint32_t *out_start = output;
    size_t cap_left = cap;

    for (size_t i = 0; i < len; i++) {
        if (append_upper_mapping_locale(input[i], locale, &output, &cap_left) != OK)
            return BUFFER_OVERFLOW;
    }

    *out_len = output - out_start;
    return OK;
}

/**
 * @brief Locale-aware lowercase for UTF-32 strings.
 */
int to_lower_string_locale(const uint32_t *input, size_t len, case_locale_t locale,
                           uint32_t *output, size_t cap, size_t *out_len) {
    if (!input || !output || !out_len)
        return INVALID_INPUT;
    if (locale == CASE_LOCALE_DEFAULT)
        return to_lower_string(input, len, output, cap, out_len);

    bool needs_ctx = false;
    for (size_t i = 0; i < len; i++) {
        if (needs_context_processing(input[i], locale)) {
            needs_ctx = true;
            break;
        }
    }

    if (needs_ctx) {
        return context_case_convert(input, len, locale, output, cap, out_len);
    }

    uint32_t *out_start = output;
    size_t cap_left = cap;

    for (size_t i = 0; i < len; i++) {
        if (append_lower_mapping_context(input, len, i, locale, &output, &cap_left) != OK)
            return BUFFER_OVERFLOW;
    }

    *out_len = output - out_start;
    return OK;
}

static CASEMAP_MAYBE_UNUSED int to_title_string_locale(const uint32_t *input, size_t len,
                                                       case_locale_t locale, uint32_t *output,
                                                       size_t cap, size_t *out_len) {
    (void)locale;
    if (!input || !output || !out_len)
        return INVALID_INPUT;

    // We would need word segments for proper title case, just fallback to global title string
    return to_title_string(input, len, output, cap, out_len);
}
