/**
 * @file properties.c
 * @brief Derived case-property predicates.
 *
 * These helpers answer "would this code point change if ..." questions on top
 * of the core mapping functions. They are lightweight wrappers, but keeping
 * them in a separate file makes the public API surface easier to map to the
 * implementation.
 */
#include "utils.h"

/**
 * @brief Return true if uppercasing changes the code point.
 */
bool changes_when_uppercased(uint32_t cp) {
    return to_upper(cp) != cp;
}

/**
 * @brief Return true if lowercasing changes the code point.
 */
bool changes_when_lowercased(uint32_t cp) {
    return to_lower(cp) != cp;
}

/**
 * @brief Return true if titlecasing changes the code point.
 */
bool changes_when_titlecased(uint32_t cp) {
    return to_title(cp) != cp;
}

/**
 * @brief Return true if case folding changes the code point.
 */
bool changes_when_case_folded(uint32_t cp) {
    return case_fold_char(cp) != cp;
}

static CASEMAP_MAYBE_UNUSED bool has_upper_mapping(uint32_t cp) {
    case_mapping_t m = get_case_mapping_fast(cp);
    return m.has_mapping && m.uppercase != cp;
}

static CASEMAP_MAYBE_UNUSED bool has_lower_mapping(uint32_t cp) {
    case_mapping_t m = get_case_mapping_fast(cp);
    return m.has_mapping && m.lowercase != cp;
}

static CASEMAP_MAYBE_UNUSED bool has_title_mapping(uint32_t cp) {
    case_mapping_t m = get_case_mapping_fast(cp);
    return m.has_mapping && m.titlecase != cp;
}

static CASEMAP_MAYBE_UNUSED bool has_case_folding_mapping(uint32_t cp) {
    case_mapping_t m = get_case_mapping_fast(cp);
    return m.has_mapping && m.fold != cp;
}

// Case statistics
static CASEMAP_MAYBE_UNUSED int get_case_statistics(const uint32_t *text, size_t len,
                                                    case_statistics_t *stats) {
    if (!text || !stats)
        return INVALID_INPUT;

    memset(stats, 0, sizeof(*stats));
    stats->total_chars = len;

    for (size_t i = 0; i < len; i++) {
        uint32_t cp = text[i];
        if (is_uppercase(cp))
            stats->uppercase_count++;
        if (is_lowercase(cp))
            stats->lowercase_count++;
        if (is_titlecase(cp))
            stats->titlecase_count++;
        if (is_case_ignorable(cp))
            stats->case_ignorable_count++;
    }

    return OK;
}
