#include "internal_api.h"
#include "simd.h"

// Public case-mapping wrappers over the internal casemapping engine.

// Map the public locale descriptor onto the internal locale enum. Unknown or
// unsupported locale tags fall back to default Unicode behavior.
static case_locale_t convert_case_locale(const decoder_locale_t *locale) {
    if (!locale || !locale->language || locale->language[0] == '\0')
        return CASE_LOCALE_DEFAULT;

    if (strncmp(locale->language, "tr", 2) == 0) {
        return CASE_LOCALE_TURKISH;
    }
    if (strncmp(locale->language, "lt", 2) == 0) {
        return CASE_LOCALE_LITHUANIAN;
    }
    if (strncmp(locale->language, "az", 2) == 0) {
        return CASE_LOCALE_AZERBAIJANI;
    }
    if (strncmp(locale->language, "el", 2) == 0) {
        return CASE_LOCALE_GREEK;
    }
    if (strncmp(locale->language, "nl", 2) == 0) {
        return CASE_LOCALE_DUTCH;
    }

    return CASE_LOCALE_DEFAULT;
}

uint32_t decoder_to_upper(uint32_t cp) {
    return to_upper(cp);
}

uint32_t decoder_to_lower(uint32_t cp) {
    return to_lower(cp);
}

uint32_t decoder_to_title(uint32_t cp) {
    return to_title(cp);
}

uint32_t decoder_case_fold(uint32_t cp) {
    return case_fold_char(cp);
}

size_t decoder_to_upper_full(uint32_t cp, uint32_t *out, size_t capacity) {
    if (!out || capacity == 0)
        return 0;

    size_t len = 0;
    int res = get_upper_mapping(cp, out, capacity, &len);
    if (res != 0)
        return 0;
    return len;
}

size_t decoder_to_lower_full(uint32_t cp, uint32_t *out, size_t capacity) {
    if (!out || capacity == 0)
        return 0;

    size_t len = 0;
    int res = get_lower_mapping(cp, out, capacity, &len);
    if (res != 0)
        return 0;
    return len;
}

size_t decoder_to_title_full(uint32_t cp, uint32_t *out, size_t capacity) {
    if (!out || capacity == 0)
        return 0;

    size_t len = 0;
    int res = get_title_mapping(cp, out, capacity, &len);
    if (res != 0)
        return 0;
    return len;
}

size_t decoder_case_fold_full(uint32_t cp, uint32_t *out, size_t capacity) {
    if (!out || capacity == 0)
        return 0;

    size_t len = 0;
    int res = get_case_fold_mapping(cp, out, capacity, &len);
    if (res != 0)
        return 0;
    return len;
}

int decoder_string_to_upper(const uint32_t *src, size_t src_len, uint32_t *dst, size_t dst_capacity,
                            size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    return case_mapping_result_to_decoder_status(
        to_upper_string(src, src_len, dst, dst_capacity, dst_len));
}

int decoder_string_to_lower(const uint32_t *src, size_t src_len, uint32_t *dst, size_t dst_capacity,
                            size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    return case_mapping_result_to_decoder_status(
        to_lower_string(src, src_len, dst, dst_capacity, dst_len));
}

int decoder_string_to_title(const uint32_t *src, size_t src_len, uint32_t *dst, size_t dst_capacity,
                            size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    // Delegate to casemapping.h
    // Since we don't pass locale, assume DEFAULT
    int res = to_title_string(src, src_len, dst, dst_capacity, dst_len);
    if (res == 0) {  // OK
        return DECODER_SUCCESS;
    }
    return case_mapping_result_to_decoder_status(res);
}

int decoder_string_case_fold(const uint32_t *src, size_t src_len, uint32_t *dst,
                             size_t dst_capacity, size_t *dst_len) {
    // Default to root locale
    return decoder_string_case_fold_locale(src, src_len, NULL, dst, dst_capacity, dst_len);
}

int decoder_string_to_upper_locale(const uint32_t *src, size_t src_len,
                                   const decoder_locale_t *locale, uint32_t *dst,
                                   size_t dst_capacity, size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    case_locale_t cl = convert_case_locale(locale);
    int res = (cl == CASE_LOCALE_DEFAULT)
                  ? to_upper_string(src, src_len, dst, dst_capacity, dst_len)
                  : to_upper_string_locale(src, src_len, cl, dst, dst_capacity, dst_len);

    if (res == 0) {
        return DECODER_SUCCESS;
    }
    return case_mapping_result_to_decoder_status(res);
}

int decoder_string_to_lower_locale(const uint32_t *src, size_t src_len,
                                   const decoder_locale_t *locale, uint32_t *dst,
                                   size_t dst_capacity, size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    case_locale_t cl = convert_case_locale(locale);
    int res = (cl == CASE_LOCALE_DEFAULT)
                  ? to_lower_string(src, src_len, dst, dst_capacity, dst_len)
                  : to_lower_string_locale(src, src_len, cl, dst, dst_capacity, dst_len);

    if (res == 0) {
        return DECODER_SUCCESS;
    }
    return case_mapping_result_to_decoder_status(res);
}

int decoder_string_case_fold_locale(const uint32_t *src, size_t src_len,
                                    const decoder_locale_t *locale, uint32_t *dst,
                                    size_t dst_capacity, size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    case_locale_t cl = convert_case_locale(locale);
    // case_fold_locale handles simple/full folding + locale specifics
    int res = case_fold_locale(src, src_len, cl, dst, dst_capacity, dst_len);

    if (res == 0) {
        return DECODER_SUCCESS;
    }
    return case_mapping_result_to_decoder_status(res);
}

bool decoder_is_case_ignorable(uint32_t cp) {
    return is_case_ignorable(cp);
}

bool decoder_is_cased(uint32_t cp) {
    // Basic implementation based on standard properties
    // Cased = Uppercase | Lowercase | Titlecase
    return is_uppercase(cp) || is_lowercase(cp) || is_titlecase(cp);
}

int decoder_case_compare(const uint32_t *s1, size_t len1, const uint32_t *s2, size_t len2) {
    // Delegate to compare_case_insensitive from casemapping.h
    return compare_case_insensitive(s1, len1, s2, len2);
}

static bool _utf8_ascii_case_fast_path(const uint8_t *src, size_t src_len, bool to_uppercase,
                                       uint8_t *dst, size_t dst_capacity, size_t *dst_len,
                                       int *status) {
    if (!simd_is_ascii_text(src, src_len)) {
        return false;
    }

    if (dst_capacity < src_len) {
        *status = DECODER_ERROR_BUFFER_TOO_SMALL;
        return true;
    }

    if (to_uppercase) {
        simd_to_uppercase_ascii(src, src_len, dst);
    } else {
        simd_to_lowercase_ascii(src, src_len, dst);
    }

    *dst_len = src_len;
    *status = DECODER_SUCCESS;
    return true;
}

static int _utf8_case_transform(const uint8_t *src, size_t src_len,
                                int (*transform)(const uint32_t *, size_t, uint32_t *, size_t,
                                                 size_t *),
                                uint8_t *dst, size_t dst_capacity, size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    if (src_len == 0) {
        *dst_len = 0;
        return DECODER_SUCCESS;
    }

    decoder_workspace_t *workspace = decoder_thread_workspace();
    uint32_t *codepoints = NULL;
    size_t chars_written = 0;

    WORKSPACE_DECODE_UTF8(src, src_len, workspace, &codepoints, &chars_written);

    size_t out_cap = chars_written * 3 + 16;
    if (!decoder_workspace_ensure_process(workspace, out_cap)) {
        return DECODER_ERROR_OUT_OF_MEMORY;
    }
    uint32_t *transformed = workspace->process_buf;

    size_t trans_len;
    int ret = transform(codepoints, chars_written, transformed, out_cap, &trans_len);

    if (ret != DECODER_SUCCESS) {
        return ret;
    }

    ret = decoder_utf32_to_utf8(transformed, trans_len, dst, dst_capacity, dst_len);

    if (ret != 0)
        return DECODER_ERROR_BUFFER_TOO_SMALL;
    return DECODER_SUCCESS;
}

int decoder_utf8_to_upper(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_capacity,
                          size_t *dst_len) {
    int status = DECODER_SUCCESS;

    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;
    if (src_len == 0) {
        *dst_len = 0;
        return DECODER_SUCCESS;
    }
    if (_utf8_ascii_case_fast_path(src, src_len, true, dst, dst_capacity, dst_len, &status)) {
        return status;
    }

    return _utf8_case_transform(src, src_len, decoder_string_to_upper, dst, dst_capacity, dst_len);
}

int decoder_utf8_to_lower(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_capacity,
                          size_t *dst_len) {
    int status = DECODER_SUCCESS;

    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;
    if (src_len == 0) {
        *dst_len = 0;
        return DECODER_SUCCESS;
    }
    if (_utf8_ascii_case_fast_path(src, src_len, false, dst, dst_capacity, dst_len, &status)) {
        return status;
    }

    return _utf8_case_transform(src, src_len, decoder_string_to_lower, dst, dst_capacity, dst_len);
}

int decoder_utf8_case_fold(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_capacity,
                           size_t *dst_len) {
    int status = DECODER_SUCCESS;

    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;
    if (src_len == 0) {
        *dst_len = 0;
        return DECODER_SUCCESS;
    }
    if (_utf8_ascii_case_fast_path(src, src_len, false, dst, dst_capacity, dst_len, &status)) {
        return status;
    }

    return _utf8_case_transform(src, src_len, decoder_string_case_fold, dst, dst_capacity, dst_len);
}

// =============================================================================
// Extended Case Property Predicates (case.h)
// =============================================================================

bool decoder_changes_when_uppercased(uint32_t cp) {
    return changes_when_uppercased(cp);
}

bool decoder_changes_when_lowercased(uint32_t cp) {
    return changes_when_lowercased(cp);
}

bool decoder_changes_when_titlecased(uint32_t cp) {
    return changes_when_titlecased(cp);
}

bool decoder_changes_when_casefolded(uint32_t cp) {
    return changes_when_case_folded(cp);
}

bool decoder_case_equal(const uint32_t *s1, size_t len1, const uint32_t *s2, size_t len2) {
    return equal_case_insensitive(s1, len1, s2, len2);
}
