/**
 * @file core.c
 * @brief Main normalization engine and exact/quick-check predicates.
 *
 * This file is the center of the normalization module. It owns:
 *
 *   quick_check() / is_normalized() scans
 *   normalize_with_workspace()      -- the main UTF-32 engine
 *   normalize()                     -- thin wrapper over thread workspace
 *   normalize_advanced()            -- legacy internal flag-driven variant
 *
 * The core pipeline is:
 *
 *   1. quick ASCII stability fast path
 *   2. recursive decomposition
 *   3. canonical ordering
 *   4. optional recomposition for NFC / NFKC
 *
 * Large inputs are processed through a workspace-backed chunking strategy so
 * the engine can flush at safe boundaries instead of requiring one monolithic
 * temporary buffer.
 */
#include "utils.h"

static bool is_hangul_l_jamo(uint32_t cp) {
    return cp >= HANGUL_L_BASE && cp < HANGUL_L_BASE + HANGUL_L_COUNT;
}

static bool is_hangul_v_jamo(uint32_t cp) {
    return cp >= HANGUL_V_BASE && cp < HANGUL_V_BASE + HANGUL_V_COUNT;
}

static bool is_hangul_t_jamo(uint32_t cp) {
    return cp > HANGUL_T_BASE && cp < HANGUL_T_BASE + HANGUL_T_COUNT;
}

static bool is_hangul_lv_syllable(uint32_t cp) {
    return cp >= HANGUL_S_BASE && cp < HANGUL_S_BASE + HANGUL_S_COUNT &&
           ((cp - HANGUL_S_BASE) % HANGUL_T_COUNT) == 0;
}

static bool can_canonically_compose(uint32_t starter, uint32_t cp) {
    if (is_hangul_l_jamo(starter) && is_hangul_v_jamo(cp))
        return true;
    if (is_hangul_lv_syllable(starter) && is_hangul_t_jamo(cp))
        return true;
    return find_composition(starter, cp) != 0;
}

/**
 * @brief Scan text for quick-check failures and reordering/composition hazards.
 *
 * `exact == false` returns QC_MAYBE when the quick-check tables alone cannot
 * prove stability. `exact == true` upgrades those MAYBE cases into a stricter
 * rejection-only scan used by is_normalized().
 */
static quick_check_t scan_normalization(normalization_form_t form, const uint32_t *text, size_t len,
                                        bool exact) {
    quick_check_t result = QC_YES_ALT;
    uint8_t last_ccc = 0;
    bool has_starter = false;
    uint32_t last_starter = 0;
    uint8_t max_ccc_since_starter = 0;
    bool has_nonstarter_since_starter = false;

    for (size_t i = 0; i < len; i++) {
        uint32_t cp = text[i];
        quick_check_result_t qc = get_quick_check(cp, form);
        if (qc == QC_NO)
            return QC_NO_ALT;
        if (!exact && qc == QC_MAYBE)
            result = QC_MAYBE_ALT;

        uint8_t ccc = get_ccc(cp);
        if (ccc > 0 && ccc < last_ccc)
            return QC_NO_ALT;

        if ((form == NFC || form == NFKC) && has_starter) {
            bool blocked =
                (ccc == 0) ? has_nonstarter_since_starter : (max_ccc_since_starter >= ccc);
            if (!blocked && can_canonically_compose(last_starter, cp))
                return QC_NO_ALT;
        }

        if (ccc == 0) {
            has_starter = true;
            last_starter = cp;
            max_ccc_since_starter = 0;
            has_nonstarter_since_starter = false;
        } else if (has_starter) {
            has_nonstarter_since_starter = true;
            if (ccc > max_ccc_since_starter)
                max_ccc_since_starter = ccc;
        }

        last_ccc = ccc;
    }

    return result;
}

static bool normalized_output_matches_input(normalization_form_t form, const uint32_t *text,
                                            size_t len) {
    decoder_workspace_t *workspace = decoder_thread_workspace();
    size_t cap = len * 4 + 64;

    if (!decoder_workspace_ensure_process(workspace, cap))
        return false;

    size_t normalized_len = 0;
    if (normalize_with_workspace(form, text, len, workspace->process_buf, workspace->process_cap,
                                 &normalized_len, workspace) != 0) {
        return false;
    }

    return normalized_len == len &&
           memcmp(workspace->process_buf, text, len * sizeof(uint32_t)) == 0;
}

/**
 * @brief Exact normalization predicate for UTF-32 input.
 */
bool is_normalized(normalization_form_t form, const uint32_t *text, size_t len) {
    if (!text || len == 0)
        return true;

    // Fast path: if entire text is below threshold, it's trivially normalized
    if (simd_all_below_threshold(text, len, NQC_SAFE_THRESHOLD))
        return true;

    if (scan_normalization(form, text, len, true) == QC_NO_ALT)
        return false;

    return normalized_output_matches_input(form, text, len);
}

// Quick check for normalization (SIMD-accelerated via simd.h)
/**
 * @brief Quick-check predicate for UTF-32 input.
 */
quick_check_t quick_check(normalization_form_t form, const uint32_t *text, size_t len) {
    if (!text || len == 0)
        return QC_YES_ALT;

    // Fast path: if entire text is below threshold, trivially QC_YES
    if (simd_all_below_threshold(text, len, NQC_SAFE_THRESHOLD))
        return QC_YES_ALT;

    return scan_normalization(form, text, len, false);
}

/**
 * @brief Normalize UTF-32 input using a caller-supplied or thread-local workspace.
 */
int normalize_with_workspace(normalization_form_t form, const uint32_t *input, size_t len,
                             uint32_t *output, size_t cap, size_t *output_length,
                             decoder_workspace_t *workspace) {
    if (!input || !output || !output_length || len == 0) {
        if (output_length)
            *output_length = 0;
        return -1;
    }

    if (!workspace)
        workspace = decoder_thread_workspace();

    // ASCII is normalization-stable for every form.
    if (simd_all_below_threshold(input, len, NQC_SAFE_THRESHOLD)) {
        if (len > cap) {
            *output_length = len;
            return -2;  // Output buffer too small
        }
        memcpy(output, input, len * sizeof(uint32_t));
        *output_length = len;
        return 0;
    }

    // Full normalization pipeline with safe chunking
    // Strategy: accumulate into temp_buffer up to a target size, flush at a safe boundary.
    size_t temp_cap = (len * 4) > 4096 ? 4096 : (len * 4 + 64);
    if (!decoder_workspace_ensure_scratch(workspace, temp_cap))
        return -1;

    uint32_t *temp_buffer = workspace->scratch_buf;
    size_t temp_len = 0;
    size_t total_out_len = 0;

    // Step 1: Decomposition (iterative with chunking)
    for (size_t i = 0; i < len; i++) {
        uint32_t cp = input[i];

        // Safe Chunk Flush: If buffer is large enough and we found a safe boundary, process & flush
        if (temp_len >= 2048 && is_safe_normalization_chunk_boundary(cp)) {
            canonical_ordering(temp_buffer, temp_len);
            if (form == NFC || form == NFKC) {
                temp_len = recompose(temp_buffer, temp_len);
            }
            if (total_out_len + temp_len > cap) {
                *output_length = total_out_len + temp_len;
                return -2;
            }
            memcpy(output + total_out_len, temp_buffer, temp_len * sizeof(uint32_t));
            total_out_len += temp_len;
            temp_len = 0;
        }

        size_t checkpoint = temp_len;
        while (!recursive_decompose(cp, form, temp_buffer, temp_cap, &temp_len)) {
            temp_len = checkpoint;
            size_t next_cap = (temp_cap > 0) ? (temp_cap * 2) : 256;
            if (next_cap <= temp_cap)
                next_cap = temp_cap + 256;
            if (!decoder_workspace_ensure_scratch(workspace, next_cap))
                return -1;
            temp_buffer = workspace->scratch_buf;
            temp_cap = workspace->scratch_cap;
        }
    }

    // Flush any remaining characters
    if (temp_len > 0) {
        canonical_ordering(temp_buffer, temp_len);
        if (form == NFC || form == NFKC) {
            temp_len = recompose(temp_buffer, temp_len);
        }
        if (total_out_len + temp_len > cap) {
            *output_length = total_out_len + temp_len;
            return -2;
        }
        memcpy(output + total_out_len, temp_buffer, temp_len * sizeof(uint32_t));
        total_out_len += temp_len;
    }

    *output_length = total_out_len;
    return 0;
}

/**
 * @brief Normalize UTF-32 input using the thread-local workspace.
 */
int normalize(normalization_form_t form, const uint32_t *input, size_t len, uint32_t *output,
              size_t cap, size_t *output_length) {
    return normalize_with_workspace(form, input, len, output, cap, output_length,
                                    decoder_thread_workspace());
}

// =============================================================================
// Hangul Normalization Functions
// =============================================================================

// Get Hangul syllable type
/**
 * @brief Internal flag-driven normalization wrapper used by legacy call sites.
 */
int normalize_advanced(normalization_form_t form, uint32_t flags, const uint32_t *input, size_t len,
                       uint32_t *output, size_t cap, size_t *out_len) {
    if (!input || !output || !out_len || len == 0) {
        if (out_len)
            *out_len = 0;
        return -1;
    }

    // If no flags, delegate directly to normalize()
    if (flags == 0)
        return normalize(form, input, len, output, cap, out_len);

    decoder_workspace_t *workspace = decoder_thread_workspace();
    if (!decoder_workspace_ensure_scratch(workspace, len))
        return -1;

    uint32_t *filtered = workspace->scratch_buf;
    size_t filtered_len = 0;
    for (size_t i = 0; i < len; i++) {
        uint32_t cp = input[i];

        if ((flags & NORM_CONTROL_CHARS) && (cp < 0x20 || (cp >= 0x7F && cp < 0xA0)))
            continue;

        if ((flags & NORM_NEWLINES) && cp == 0x0D)
            cp = 0x0A;

        filtered[filtered_len++] = cp;
    }

    return normalize_with_workspace(form, filtered, filtered_len, output, cap, out_len, workspace);
}
