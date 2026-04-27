/**
 * @file simd.c
 * @brief ASCII fast path and SIMD-assisted normalization entry points.
 *
 * Normalization is not "vectorizable" in the same way simple byte transforms
 * are, because decomposition and recomposition are highly data-dependent.
 * The SIMD contribution here is narrower and pragmatic:
 *
 *   - quickly detect pure-ASCII input
 *   - copy ASCII input directly for all normalization forms
 *   - route larger batches through the optional SIMD-aware batch wrapper
 *
 * Any mixed-content fallback still goes through the core normalization engine
 * so semantics stay identical to the public API.
 */
#include "utils.h"

static int normalization_simd_generic_process(const uint32_t *input, size_t input_length,
                                              uint32_t *output, size_t *output_length,
                                              normalization_form_t form);

// =============================================================================
// ASCII Fast Path (SWAR Optimized)
// =============================================================================

/**
 * @brief Check whether the entire UTF-32 buffer is pure ASCII.
 */
bool normalization_is_ascii_text(const uint32_t *text, size_t length) {
    if (!text || length == 0)
        return false;
    // Delegate to centralized SIMD HAL — handles NEON/SSE/scalar automatically
    return simd_all_below_threshold(text, length, 0x80);
}

/**
 * @brief Copy ASCII input unchanged for any normalization form.
 */
int normalization_ascii_fast_path(const uint32_t *restrict input, size_t input_length,
                                  uint32_t *restrict output, size_t *output_length,
                                  normalization_form_t form) {
    if (!input || !output || !output_length)
        return -1;

    // ASCII characters don't need normalization
    if (form == NFD || form == NFC || form == NFKD || form == NFKC) {
        if (input_length > *output_length) {
            *output_length = input_length;
            return -2;
        }

        memcpy(output, input, input_length * sizeof(uint32_t));
        *output_length = input_length;
        return 0;
    }

    return -1;
}

// =============================================================================
// SIMD Optimizations
// =============================================================================

/**
 * @brief Batch entry point that picks SIMD-friendly fast paths when possible.
 */
int normalization_simd_batch_process(const uint32_t *input, size_t input_length, uint32_t *output,
                                     size_t *output_length, normalization_form_t form) {
    if (!input || !output || !output_length)
        return -1;

    // Check if we can use SIMD
    if (input_length < 4) {
        // Fall back to scalar processing for small inputs
        return normalization_simd_generic_process(input, input_length, output, output_length, form);
    }

    // Use generic SIMD for bulk processing
    return normalization_simd_generic_process(input, input_length, output, output_length, form);
}

// Generic SIMD normalization processing
// Strategy: keep the whole-buffer ASCII fast path, but send mixed content
// through the core normalize() pipeline unchanged so composition/decomposition
// can span ASCII/non-ASCII boundaries correctly.
static int normalization_simd_generic_process(const uint32_t *input, size_t input_length,
                                              uint32_t *output, size_t *output_length,
                                              normalization_form_t form) {
    if (!input || !output || !output_length)
        return -1;

    size_t output_capacity = *output_length;

    // If the entire input is ASCII, normalization is a plain copy.
    if (simd_all_below_threshold(input, input_length, 0x80)) {
        if (input_length > output_capacity) {
            *output_length = input_length;
            return -2;
        }
        memcpy(output, input, input_length * sizeof(uint32_t));
        *output_length = input_length;
        return 0;
    }

    return normalize(form, input, input_length, output, output_capacity, output_length);
}
