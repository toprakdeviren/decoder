/**
 * @file lookup.c
 * @brief Generated table lookup helpers for normalization data.
 *
 * This file is the bridge between generated Unicode data and the handwritten
 * normalization engine. It assembles decomposition entries, exposes
 * composition lookup, answers quick-check queries, and serves Canonical
 * Combining Class (CCC) lookups.
 *
 * In other words:
 *
 *   generated tables provide the data
 *   lookup.c turns that data into usable engine primitives
 */
#include "utils.h"

/**
 * @brief Build a decomposition entry view for a single code point.
 */
const decomposition_entry_t *find_decomposition(uint32_t codepoint) {
    static __thread decomposition_entry_t static_entry;

    const uint32_t *map;
    size_t len;

    get_canonical_decomposition(codepoint, &map, &len);
    if (map) {
        static_entry.codepoint = codepoint;
        static_entry.decomposition = map;
        static_entry.decomposition_len = len;
        static_entry.is_compatibility = false;
        static_entry.combining_class = get_ccc(codepoint);
        return &static_entry;
    }

    get_compat_decomposition(codepoint, &map, &len);
    if (map) {
        static_entry.codepoint = codepoint;
        static_entry.decomposition = map;
        static_entry.decomposition_len = len;
        static_entry.is_compatibility = true;
        static_entry.combining_class = get_ccc(codepoint);
        return &static_entry;
    }

    return NULL;
}

/**
 * @brief Forward composition lookup through the generated composition table.
 */
uint32_t find_composition(uint32_t first, uint32_t second) {
    return get_composition(first, second);
}

static bool normalize_single_codepoint(uint32_t codepoint, normalization_form_t form,
                                       uint32_t *buffer, size_t cap, size_t *length) {
    size_t len = 0;
    if (!recursive_decompose(codepoint, form, buffer, cap, &len))
        return false;

    canonical_ordering(buffer, len);
    if (form == NFC || form == NFKC)
        len = recompose(buffer, len);

    *length = len;
    return true;
}

/**
 * @brief Return the normalization quick-check class for a single code point.
 *
 * This is a hot path during quick-check scans, so ASCII and simple
 * decomposition-presence checks are handled first.
 */
quick_check_result_t get_quick_check(uint32_t codepoint, int form) {
    if (codepoint <= 0x7F) {
        return QC_YES;  // ASCII is always normalized
    }

    if (form == NFD || form == NFKD) {
        if (codepoint >= 0xAC00 && codepoint <= 0xD7A3)
            return QC_NO;

        // NFD/NFKD: has decomposition → QC_NO (must decompose)
        const uint32_t *map;
        size_t dlen;
        get_canonical_decomposition(codepoint, &map, &dlen);
        if (map) {
            return QC_NO;
        }
        if (form == NFKD) {
            get_compat_decomposition(codepoint, &map, &dlen);
            if (map)
                return QC_NO;
        }
        return QC_YES;
    }

    // NFC / NFKC path
    uint8_t ccc = get_ccc(codepoint);

    const uint32_t *map = NULL;
    size_t dlen = 0;
    get_canonical_decomposition(codepoint, &map, &dlen);
    if (!map && form == NFKC)
        get_compat_decomposition(codepoint, &map, &dlen);

    if (!map) {
        // Combining marks are sequence-sensitive in NFC/NFKC.
        if (ccc > 0)
            return QC_MAYBE;
        return QC_YES;
    }

    uint32_t normalized[64];
    size_t normalized_len = 0;
    if (!normalize_single_codepoint(codepoint, (normalization_form_t)form, normalized,
                                    sizeof(normalized) / sizeof(normalized[0]), &normalized_len)) {
        return QC_MAYBE;
    }

    if (normalized_len == 1 && normalized[0] == codepoint)
        return (ccc > 0) ? QC_MAYBE : QC_YES;

    return QC_NO;
}

/**
 * @brief Test whether a code point requires decomposition for the target form.
 */
bool normalization_requires_decomposition(uint32_t cp, normalization_form_t form) {
    if (cp <= 0x7F) {
        return false;  // ASCII doesn't need decomposition
    }

    // Check if character has decomposition
    const decomposition_entry_t *decomp = find_decomposition(cp);
    if (!decomp) {
        return false;  // No decomposition available
    }

    // Check form-specific requirements
    if (form == NFD || form == NFC) {
        return !decomp->is_compatibility;  // Canonical decomposition
    } else if (form == NFKD || form == NFKC) {
        return true;  // Compatibility decomposition
    }

    return false;
}

/**
 * @brief Return the Canonical Combining Class for a code point.
 */
uint8_t get_ccc(uint32_t cp) {
    // Fast path: direct O(1) lookup for hot range U+0300-U+036F
    // This covers most Latin/Cyrillic/Greek combining marks.
    if (cp >= ccc_flat_start && cp <= ccc_flat_end) {
        return ccc_flat_0300[cp - ccc_flat_start];
    }

    // Outside hot range: binary search on CCC range table (403 ranges)
    int left = 0, right = (int)ccc_ranges_count - 1;
    while (left <= right) {
        int mid = left + (right - left) / 2;
        if (cp < ccc_ranges[mid].start)
            right = mid - 1;
        else if (cp > ccc_ranges[mid].end)
            left = mid + 1;
        else
            return (uint8_t)ccc_ranges[mid].value;
    }
    return 0;
}
