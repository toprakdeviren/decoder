/**
 * @file utf8.c
 * @brief Legacy internal UTF-8 case-conversion helpers.
 *
 * Public UTF-8 APIs are wired through `src/core/case.c`, but this file still
 * contains the lower-level byte-oriented helpers that decode UTF-8, apply the
 * UTF-32 mapping logic, and re-encode into UTF-8.
 *
 * The code is intentionally conservative: decode one scalar, map it, encode
 * the result, and stop on the first invalid sequence or output overflow.
 */
#include "utils.h"

/**
 * @brief Internal UTF-8 uppercase helper with optional locale selection.
 */
static CASEMAP_MAYBE_UNUSED int to_upper_utf8(const uint8_t *input, size_t input_len,
                                              case_locale_t locale, case_mode_t mode,
                                              uint8_t *output, size_t output_cap,
                                              size_t *output_len) {
    (void)locale;
    (void)mode;
    if (!input || !output || !output_len) {
        return INVALID_INPUT;
    }

    if (output_cap == 0) {
        return BUFFER_OVERFLOW;
    }

    size_t output_pos = 0;
    size_t input_pos = 0;

    while (input_pos < input_len && output_pos < output_cap) {
        uint32_t cp;
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
        utf_result_t result =
            utf8_decode((const char *)(input + input_pos), input_len - input_pos, &cp);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

        if (result != UTF_OK) {
            // Invalid UTF-8 sequence
            return INVALID_INPUT;
        }

        size_t cp_len = (cp <= 0x7F) ? 1 : (cp <= 0x7FF) ? 2 : (cp <= 0xFFFF) ? 3 : 4;

        uint32_t mapping[10];
        size_t mlen = 0;

        // Use Locale manually if requested (like Turkish)
        if (locale == CASE_LOCALE_TURKISH || locale == CASE_LOCALE_AZERBAIJANI) {
            if (cp == 0x0069) {
                mapping[0] = 0x0130;
                mlen = 1;
            } else
                get_upper_mapping(cp, mapping, 10, &mlen);
        } else {
            get_upper_mapping(cp, mapping, 10, &mlen);
        }

        for (size_t i = 0; i < mlen; i++) {
            uint32_t upper_cp = mapping[i];

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
            size_t encoded_len =
                utf8_encode(upper_cp, (char *)(output + output_pos), output_cap - output_pos);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

            if (encoded_len == 0) {
                return BUFFER_OVERFLOW;
            }
            output_pos += encoded_len;
        }

        input_pos += cp_len;
    }

    if (input_pos < input_len) {
        // Not all input was processed
        return BUFFER_OVERFLOW;
    }

    *output_len = output_pos;
    return OK;
}

/**
 * @brief Internal UTF-8 lowercase helper with optional locale selection.
 */
static CASEMAP_MAYBE_UNUSED int to_lower_utf8(const uint8_t *input, size_t input_len,
                                              case_locale_t locale, case_mode_t mode,
                                              uint8_t *output, size_t output_cap,
                                              size_t *output_len) {
    (void)locale;
    (void)mode;
    if (!input || !output || !output_len) {
        return INVALID_INPUT;
    }

    if (output_cap == 0) {
        return BUFFER_OVERFLOW;
    }

    size_t output_pos = 0;
    size_t input_pos = 0;

    while (input_pos < input_len && output_pos < output_cap) {
        uint32_t cp;
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
        utf_result_t result =
            utf8_decode((const char *)(input + input_pos), input_len - input_pos, &cp);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

        if (result != UTF_OK) {
            // Invalid UTF-8 sequence
            return INVALID_INPUT;
        }

        size_t cp_len = (cp <= 0x7F) ? 1 : (cp <= 0x7FF) ? 2 : (cp <= 0xFFFF) ? 3 : 4;

        uint32_t mapping[10];
        size_t mlen = 0;

        // Use Locale manually if requested (like Turkish)
        if (locale == CASE_LOCALE_TURKISH || locale == CASE_LOCALE_AZERBAIJANI) {
            if (cp == 0x0049) {
                mapping[0] = 0x0131;
                mlen = 1;
            } else if (cp == 0x0130) {
                mapping[0] = 0x0069;
                mlen = 1;
            } else
                get_lower_mapping(cp, mapping, 10, &mlen);
        } else {
            get_lower_mapping(cp, mapping, 10, &mlen);
        }

        for (size_t i = 0; i < mlen; i++) {
            uint32_t lower_cp = mapping[i];

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
            size_t encoded_len =
                utf8_encode(lower_cp, (char *)(output + output_pos), output_cap - output_pos);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

            if (encoded_len == 0) {
                return BUFFER_OVERFLOW;
            }
            output_pos += encoded_len;
        }

        input_pos += cp_len;
    }

    if (input_pos < input_len) {
        // Not all input was processed
        return BUFFER_OVERFLOW;
    }

    *output_len = output_pos;
    return OK;
}

static CASEMAP_MAYBE_UNUSED int to_title_utf8(const uint8_t *input, size_t input_len,
                                              case_locale_t locale, case_mode_t mode,
                                              uint8_t *output, size_t output_cap,
                                              size_t *output_len) {
    (void)locale;
    (void)mode;
    if (!input || !output || !output_len) {
        return INVALID_INPUT;
    }

    if (output_cap == 0) {
        return BUFFER_OVERFLOW;
    }

    size_t u32_cap = input_len + 1;
    uint32_t *u32_input = (uint32_t *)malloc(u32_cap * sizeof(uint32_t));
    if (!u32_input)
        return -1;  // Allocation failure

    size_t u32_len = 0;
    size_t input_pos = 0;

    while (input_pos < input_len) {
        uint32_t cp;
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
        utf_result_t result =
            utf8_decode((const char *)(input + input_pos), input_len - input_pos, &cp);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

        if (result != UTF_OK) {
            free(u32_input);
            return INVALID_INPUT;
        }

        u32_input[u32_len++] = cp;
        input_pos += (cp <= 0x7F) ? 1 : (cp <= 0x7FF) ? 2 : (cp <= 0xFFFF) ? 3 : 4;
    }

    size_t out_u32_cap = u32_len * 3 + 10;
    uint32_t *u32_output = (uint32_t *)malloc(out_u32_cap * sizeof(uint32_t));
    if (!u32_output) {
        free(u32_input);
        return -1;  // Allocation failure
    }

    size_t out_u32_len = 0;
    int res = to_title_string(u32_input, u32_len, u32_output, out_u32_cap, &out_u32_len);
    free(u32_input);

    if (res != OK) {
        free(u32_output);
        return res;
    }

    size_t output_pos = 0;
    for (size_t i = 0; i < out_u32_len; i++) {
        uint32_t cp = u32_output[i];

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
        size_t encoded_len =
            utf8_encode(cp, (char *)(output + output_pos), output_cap - output_pos);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

        if (encoded_len == 0) {
            free(u32_output);
            return BUFFER_OVERFLOW;
        }
        output_pos += encoded_len;
    }

    free(u32_output);
    *output_len = output_pos;
    return OK;
}

static CASEMAP_MAYBE_UNUSED int case_fold_utf8(const uint8_t *input, size_t input_len,
                                               fold_mode_t mode, uint8_t *output, size_t output_cap,
                                               size_t *output_len) {
    (void)mode;
    if (!input || !output || !output_len) {
        return INVALID_INPUT;
    }

    if (output_cap == 0) {
        return BUFFER_OVERFLOW;
    }

    size_t output_pos = 0;
    size_t input_pos = 0;

    while (input_pos < input_len && output_pos < output_cap) {
        uint32_t cp;
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
        utf_result_t result =
            utf8_decode((const char *)(input + input_pos), input_len - input_pos, &cp);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

        if (result != UTF_OK) {
            // Invalid UTF-8 sequence
            return INVALID_INPUT;
        }

        size_t cp_len = (cp <= 0x7F) ? 1 : (cp <= 0x7FF) ? 2 : (cp <= 0xFFFF) ? 3 : 4;

        uint32_t mapping[10];
        size_t mlen = 0;

        get_fold_mapping(cp, mapping, 10, &mlen);

        for (size_t i = 0; i < mlen; i++) {
            uint32_t folded_cp = mapping[i];

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
            size_t encoded_len =
                utf8_encode(folded_cp, (char *)(output + output_pos), output_cap - output_pos);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

            if (encoded_len == 0) {
                return BUFFER_OVERFLOW;
            }
            output_pos += encoded_len;
        }

        input_pos += cp_len;
    }

    if (input_pos < input_len) {
        // Not all input was processed
        return BUFFER_OVERFLOW;
    }

    *output_len = output_pos;
    return OK;
}
