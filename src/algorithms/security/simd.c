/**
 * @file simd.c
 * @brief Bulk-oriented helpers for security scanning and skeleton generation.
 */

#include "security_internal.h"

size_t simd_detect_confusables(const uint32_t *text, size_t len, bool *confusable_flags) {
    if (!text || !confusable_flags) {
        return 0;
    }

    size_t count = 0;
    for (size_t i = 0; i < len; i++) {
        confusable_flags[i] = (text[i] >= 0x80 && lookup_confusable(text[i]) != NULL);
        if (confusable_flags[i]) {
            count++;
        }
    }
    return count;
}

size_t simd_detect_invisible(const uint32_t *text, size_t len, bool *invisible) {
    if (!text || !invisible) {
        return 0;
    }

    size_t count = 0;
    for (size_t i = 0; i < len; i++) {
        uint32_t cp = text[i];
        invisible[i] =
            (cp == 0x200B || cp == 0x200C || cp == 0x200D || cp == 0x2060 || cp == 0xFEFF);
        if (invisible[i]) {
            count++;
        }
    }
    return count;
}

bool simd_skeleton_batch(const uint32_t *input, size_t len, uint32_t *output, size_t output_cap,
                         size_t *output_len) {
    if (!input || !output || !output_len) {
        return false;
    }

    size_t out_pos = 0;
    for (size_t i = 0; i < len && out_pos < output_cap; i++) {
        uint32_t tmptarget[16];
        size_t mapped = get_skeleton_mapping(input[i], tmptarget, 16);
        for (size_t j = 0; j < mapped; j++) {
            if (out_pos >= output_cap) {
                break;
            }
            output[out_pos++] = tmptarget[j];
        }
    }

    *output_len = out_pos;
    return true;
}

const char *simd_security_impl_name(void) {
    return simd_is_available() ? simd_get_cpu_info() : "Scalar";
}

bool simd_security_available(void) {
    return simd_is_available();
}
