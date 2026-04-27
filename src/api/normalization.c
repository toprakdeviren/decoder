/**
 * Public normalization wrappers built on top of the core normalization layer.
 */

#include "internal_api.h"

// =============================================================================
// Normalization (UAX #15)
// =============================================================================

// Ensure consistency with normalization_core.h enum values
static const normalization_form_t normalization_form_lut[4] = {
    NFC,   // DECODER_NFC = 0 -> NFC = 1
    NFD,   // DECODER_NFD = 1 -> NFD = 0
    NFKC,  // DECODER_NFKC = 2 -> NFKC = 3
    NFKD   // DECODER_NFKD = 3 -> NFKD = 2
};

/**
 * @brief Convert decoder_normalization_form_t to normalization_form_t (optimized with LUT)
 * @param form Unicode normalization form
 * @return Corresponding normalization form
 */
static normalization_form_t convert_normalization_form(decoder_normalization_form_t form) {
    if (LIKELY(form <= DECODER_NFKD)) {
        return normalization_form_lut[form];
    }
    return NFC;  // Default
}

// Helper function to convert quick_check_t to decoder_quick_check_t
static decoder_quick_check_t convert_quick_check(quick_check_t qc) {
    switch (qc) {
        case QC_YES:
            return DECODER_YES;
        case QC_NO:
            return DECODER_NO;
        case QC_MAYBE:
            return DECODER_MAYBE;
        default:
            return DECODER_NO;
    }
}

// The current parallel backend spawns threads per call, so it only pays off on
// substantially larger UTF-8 payloads.
static const size_t utf8_parallel_normalize_min_bytes = 512 * 1024;

static int normalize_utf32_dispatch(const uint32_t *src, size_t src_len,
                                    decoder_normalization_form_t form, size_t utf8_len,
                                    uint32_t *dst, size_t dst_capacity, size_t *dst_len) {
    switch (form) {
        case DECODER_NFC:
            if (utf8_len >= utf8_parallel_normalize_min_bytes) {
                return decoder_parallel_normalize_nfc(src, src_len, dst, dst_capacity, dst_len);
            }
            return decoder_normalize(src, src_len, form, dst, dst_capacity, dst_len);
        case DECODER_NFD:
            if (utf8_len >= utf8_parallel_normalize_min_bytes) {
                return decoder_parallel_normalize_nfd(src, src_len, dst, dst_capacity, dst_len);
            }
            return decoder_normalize(src, src_len, form, dst, dst_capacity, dst_len);
        case DECODER_NFKC:
        case DECODER_NFKD:
        default:
            return decoder_normalize(src, src_len, form, dst, dst_capacity, dst_len);
    }
}

// Check normalization
bool decoder_is_normalized(const uint32_t *str, size_t len, decoder_normalization_form_t form) {
    if (!str || len == 0)
        return true;

    normalization_form_t core_form = convert_normalization_form(form);
    return is_normalized(core_form, str, len);
}

// Quick check (can determine some cases without full normalization)
decoder_quick_check_t decoder_quick_check(const uint32_t *str, size_t len,
                                          decoder_normalization_form_t form) {
    if (!str || len == 0)
        return DECODER_YES;

    normalization_form_t core_form = convert_normalization_form(form);
    quick_check_t qc = quick_check(core_form, str, len);
    return convert_quick_check(qc);
}

// Normalize string
int decoder_normalize(const uint32_t *src, size_t src_len, decoder_normalization_form_t form,
                      uint32_t *dst, size_t dst_capacity, size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    normalization_form_t core_form = convert_normalization_form(form);
    size_t out_len = 0;
    int res = normalize(core_form, src, src_len, dst, dst_capacity, &out_len);

    if (res >= 0) {
        *dst_len = out_len;
        return DECODER_SUCCESS;
    }

    if (res == -2) {
        *dst_len = out_len;
        return DECODER_ERROR_BUFFER_TOO_SMALL;
    }
    return DECODER_ERROR_INVALID_INPUT;
}

// Compare two strings under normalization
int decoder_normalize_compare(const uint32_t *s1, size_t len1, const uint32_t *s2, size_t len2,
                              decoder_normalization_form_t form) {
    if (!s1 || !s2)
        return DECODER_ERROR_INVALID_INPUT;

    // Estimate buffer size (4x is usually safe for decomposition)
    size_t cap1 = len1 * 4 + 16;
    size_t cap2 = len2 * 4 + 16;

    uint32_t stack_norm1[256];
    uint32_t stack_norm2[256];

    uint32_t *norm1 = (cap1 <= 256) ? stack_norm1 : (uint32_t *)malloc(cap1 * sizeof(uint32_t));
    uint32_t *norm2 = (cap2 <= 256) ? stack_norm2 : (uint32_t *)malloc(cap2 * sizeof(uint32_t));

    if (!norm1 || !norm2) {
        if (norm1 && norm1 != stack_norm1) free(norm1);
        if (norm2 && norm2 != stack_norm2) free(norm2);
        return DECODER_ERROR_OUT_OF_MEMORY;
    }

    size_t out_len1, out_len2;
    int result1 = decoder_normalize(s1, len1, form, norm1, cap1, &out_len1);
    int result2 = decoder_normalize(s2, len2, form, norm2, cap2, &out_len2);

    if (result1 != DECODER_SUCCESS || result2 != DECODER_SUCCESS) {
        if (norm1 != stack_norm1) free(norm1);
        if (norm2 != stack_norm2) free(norm2);
        return (result1 != DECODER_SUCCESS) ? result1 : result2;
    }

    // Compare normalized strings
    int cmp_result = 0;
    size_t min_len = (out_len1 < out_len2) ? out_len1 : out_len2;

    for (size_t i = 0; i < min_len; i++) {
        if (norm1[i] < norm2[i]) {
            cmp_result = -1;
            break;
        } else if (norm1[i] > norm2[i]) {
            cmp_result = 1;
            break;
        }
    }

    if (cmp_result == 0) {
        if (out_len1 < out_len2)
            cmp_result = -1;
        else if (out_len1 > out_len2)
            cmp_result = 1;
    }

    if (norm1 != stack_norm1) free(norm1);
    if (norm2 != stack_norm2) free(norm2);
    return cmp_result;
}

// Combining character properties
uint8_t decoder_get_combining_class(uint32_t cp) {
    // Use normalization.h robust implementation
    return get_ccc(cp);
}

bool decoder_is_combining(uint32_t cp) {
    if (decoder_get_combining_class(cp) != 0)
        return true;

    general_category_t category = get_general_category(cp);
    return category == CATEGORY_MARK_NONSPACING ||
           category == CATEGORY_MARK_SPACING_COMBINING ||
           category == CATEGORY_MARK_ENCLOSING;
}

// Composition/decomposition
bool decoder_can_compose(uint32_t a, uint32_t b) {
    // Use normalization.h implementation
    uint32_t composed = find_composition(a, b);
    return composed != 0;
}

uint32_t decoder_compose(uint32_t a, uint32_t b) {
    // Use normalization.h implementation
    return find_composition(a, b);
}

size_t decoder_decompose(uint32_t cp, uint32_t *out, size_t capacity) {
    if (!out || capacity == 0)
        return 0;

    // Use normalization.h implementation
    const decomposition_entry_t *entry = find_decomposition(cp);
    if (!entry || entry->is_compatibility)
        return 0;

    size_t count = entry->decomposition_len;
    if (count > capacity)
        return 0;

    for (size_t i = 0; i < count; i++) {
        out[i] = entry->decomposition[i];
    }

    return count;
}

size_t decoder_decompose_compat(uint32_t cp, uint32_t *out, size_t capacity) {
    if (!out || capacity == 0)
        return 0;

    // Use normalization.h implementation
    const decomposition_entry_t *entry = find_decomposition(cp);
    if (!entry)
        return 0;

    size_t count = entry->decomposition_len;
    if (count > capacity)
        return 0;

    for (size_t i = 0; i < count; i++) {
        out[i] = entry->decomposition[i];
    }

    return count;
}

// =============================================================================
// UTF-8-native convenience functions
// =============================================================================

int decoder_normalize_utf8(const uint8_t *src, size_t src_len, decoder_normalization_form_t form,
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

    // Step 1: Decode
    WORKSPACE_DECODE_UTF8(src, src_len, workspace, &codepoints, &chars_written);

    // Step 2: Normalize
    size_t norm_cap = chars_written * 3 + 16;  // Decomposition can expand
    if (!decoder_workspace_ensure_process(workspace, norm_cap)) {
        return DECODER_ERROR_OUT_OF_MEMORY;
    }
    uint32_t *normalized = workspace->process_buf;

    size_t norm_len;
    int ret = normalize_utf32_dispatch(codepoints, chars_written, form, src_len, normalized,
                                       norm_cap, &norm_len);

    if (ret != DECODER_SUCCESS) {
        return ret;
    }

    // Step 3: Re-encode UTF-32 → UTF-8
    ret = decoder_utf32_to_utf8(normalized, norm_len, dst, dst_capacity, dst_len);

    if (ret != 0)
        return DECODER_ERROR_BUFFER_TOO_SMALL;
    return DECODER_SUCCESS;
}

bool decoder_is_normalized_utf8(const uint8_t *str, size_t len, decoder_normalization_form_t form) {
    if (!str || len == 0)
        return true;

    decoder_workspace_t *workspace = decoder_thread_workspace();
    uint32_t *codepoints = NULL;
    size_t chars_written = 0;

    // Decode with macro, which handles SIMD check and malloc transparently
    size_t cp_count = simd_count_codepoints_utf8((const uint8_t *)str, len);
    if (!decoder_workspace_ensure_decode(workspace, cp_count > 0 ? cp_count : 1)) {
        return false;
    }
    codepoints = workspace->decode_buf;
    bool is_allocated = false;
    utf_result_t utf_ret =
        utf8_to_utf32_auto((const char *)str, len, workspace->decode_buf, workspace->decode_cap,
                           &codepoints, &chars_written, &is_allocated);
    if (utf_ret != UTF_OK) {
        if (is_allocated) free(codepoints);
        return false;
    }

    bool result = decoder_is_normalized(codepoints, chars_written, form);
    if (is_allocated) free(codepoints);
    return result;
}
