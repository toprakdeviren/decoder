/**
 * @file folding.c
 * @brief Full case folding and case-insensitive comparison.
 *
 * Folding is the "compare text without case distinctions" side of the module.
 * Unlike simple lowercase, full case folding may expand one code point into
 * multiple code points, so this file works with caller-provided output buffers
 * and temporary folded buffers for comparisons.
 */
#include "utils.h"

/**
 * @brief Fold a UTF-32 string with full Unicode case-fold mappings.
 */
int case_fold(const uint32_t *input, size_t len, uint32_t *output, size_t cap, size_t *out_len) {
    if (!input || !output || !out_len) {
        return INVALID_INPUT;
    }

    if (cap < len) {
        return BUFFER_OVERFLOW;
    }

    size_t out_pos = 0;
    for (size_t i = 0; i < len; i++) {
        uint32_t cp = input[i];
        size_t mlen = 0;
        uint32_t mapping[10];

        if (get_fold_mapping(cp, mapping, 10, &mlen) == OK) {
            if (out_pos + mlen > cap) {
                return BUFFER_OVERFLOW;
            }
            for (size_t j = 0; j < mlen; j++) {
                output[out_pos++] = mapping[j];
            }
        }
    }

    *out_len = out_pos;
    return OK;
}

/**
 * @brief Fold a UTF-32 string with locale-aware Turkic overrides.
 */
int case_fold_locale(const uint32_t *input, size_t len, case_locale_t locale, uint32_t *output,
                     size_t cap, size_t *out_len) {
    if (!input || !output || !out_len) {
        return INVALID_INPUT;
    }

    if (cap < len) {
        return BUFFER_OVERFLOW;
    }

    size_t out_pos = 0;
    for (size_t i = 0; i < len; i++) {
        uint32_t cp = input[i];

        if (locale == CASE_LOCALE_TURKISH || locale == CASE_LOCALE_AZERBAIJANI) {
            if (cp == 0x0049) { // I -> ı
                if (out_pos + 1 > cap) return BUFFER_OVERFLOW;
                output[out_pos++] = 0x0131;
                continue;
            }
            if (cp == 0x0130) { // İ -> i
                if (out_pos + 1 > cap) return BUFFER_OVERFLOW;
                output[out_pos++] = 0x0069;
                continue;
            }
        }

        size_t mlen = 0;
        uint32_t mapping[10];

        if (get_fold_mapping(cp, mapping, 10, &mlen) == OK) {
            if (out_pos + mlen > cap) {
                return BUFFER_OVERFLOW;
            }
            for (size_t j = 0; j < mlen; j++) {
                output[out_pos++] = mapping[j];
            }
        }
    }

    *out_len = out_pos;
    return OK;
}

/**
 * @brief Compare two strings after full case folding.
 */
int compare_case_insensitive(const uint32_t *str1, size_t len1, const uint32_t *str2, size_t len2) {
    uint32_t f1_buf[512];
    uint32_t *fold1 = f1_buf;
    size_t cap1 = 512;
    size_t out1 = 0;
    if (len1 * 3 > 512) {
        cap1 = len1 * 3 + 64;
        fold1 = (uint32_t *)malloc(cap1 * sizeof(uint32_t));
    }
    case_fold(str1, len1, fold1, cap1, &out1);

    uint32_t f2_buf[512];
    uint32_t *fold2 = f2_buf;
    size_t cap2 = 512;
    size_t out2 = 0;
    if (len2 * 3 > 512) {
        cap2 = len2 * 3 + 64;
        fold2 = (uint32_t *)malloc(cap2 * sizeof(uint32_t));
    }
    case_fold(str2, len2, fold2, cap2, &out2);

    size_t min_len = (out1 < out2) ? out1 : out2;
    int cmp = 0;

    for (size_t i = 0; i < min_len; i++) {
        if (fold1[i] < fold2[i]) {
            cmp = -1;
            break;
        }
        if (fold1[i] > fold2[i]) {
            cmp = 1;
            break;
        }
    }

    if (cmp == 0) {
        if (out1 < out2) cmp = -1;
        else if (out1 > out2) cmp = 1;
    }

    if (fold1 != f1_buf) free(fold1);
    if (fold2 != f2_buf) free(fold2);

    return cmp;
}

/**
 * @brief Return true when two strings are equal after case folding.
 */
bool equal_case_insensitive(const uint32_t *str1, size_t len1, const uint32_t *str2, size_t len2) {
    return compare_case_insensitive(str1, len1, str2, len2) == 0;
}

// =============================================================================
// Case Property Checks
// =============================================================================
