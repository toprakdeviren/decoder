/**
 * @file context.c
 * @brief Context-sensitive case rules and locale-specific overrides.
 *
 * Most case mappings are table lookups. A small number are not:
 *
 *   - Greek capital sigma lowercases differently at word-final position
 *   - Turkish / Azerbaijani dotted and dotless I need locale-specific handling
 *
 * This file centralizes those cases so the string-level APIs can decide
 * whether a plain table lookup is enough or whether the whole surrounding
 * string must be inspected.
 */
#include "utils.h"

static bool is_turkic_locale(case_locale_t locale) {
    return locale == CASE_LOCALE_TURKISH || locale == CASE_LOCALE_AZERBAIJANI;
}

static bool is_cased_local(uint32_t cp) {
    return is_uppercase(cp) || is_lowercase(cp) || is_titlecase(cp);
}

static int write_single_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *mapping_len) {
    if (!mapping || !mapping_len)
        return INVALID_INPUT;
    if (cap == 0)
        return BUFFER_OVERFLOW;

    mapping[0] = cp;
    *mapping_len = 1;
    return OK;
}

static bool has_cased_before(const uint32_t *input, size_t index) {
    for (size_t i = index; i > 0;) {
        i--;
        if (is_case_ignorable(input[i]))
            continue;
        return is_cased_local(input[i]);
    }

    return false;
}

static bool has_cased_after(const uint32_t *input, size_t len, size_t index) {
    for (size_t i = index + 1; i < len; i++) {
        if (is_case_ignorable(input[i]))
            continue;
        return is_cased_local(input[i]);
    }

    return false;
}

/**
 * @brief Report whether a code point needs context-sensitive processing.
 */
bool needs_context_processing(uint32_t cp, case_locale_t locale) {
    if (is_turkic_locale(locale) &&
        (cp == 0x0049 || cp == 0x0069 || cp == 0x0130 || cp == 0x0131)) {
        return true;
    }

    return cp == 0x03A3;
}

/**
 * @brief Get locale-aware uppercase mapping for a single code point.
 */
int get_upper_mapping_locale(uint32_t cp, case_locale_t locale, uint32_t *mapping, size_t cap,
                             size_t *len) {
    if (is_turkic_locale(locale)) {
        if (cp == 0x0069)
            return write_single_mapping(0x0130, mapping, cap, len);
        if (cp == 0x0131)
            return write_single_mapping(0x0049, mapping, cap, len);
    }

    return get_upper_mapping(cp, mapping, cap, len);
}

/**
 * @brief Get lowercase mapping with full string context when required.
 */
int get_lower_mapping_context(const uint32_t *input, size_t len, size_t index, case_locale_t locale,
                              uint32_t *mapping, size_t cap, size_t *mapping_len) {
    if (!input || !mapping || !mapping_len || index >= len)
        return INVALID_INPUT;

    uint32_t cp = input[index];

    if (is_turkic_locale(locale)) {
        if (cp == 0x0049)
            return write_single_mapping(0x0131, mapping, cap, mapping_len);
        if (cp == 0x0130)
            return write_single_mapping(0x0069, mapping, cap, mapping_len);
    }

    if (cp == 0x03A3) {
        bool cased_before = has_cased_before(input, index);
        bool cased_after = has_cased_after(input, len, index);
        uint32_t sigma = (cased_before && !cased_after) ? 0x03C2 : 0x03C3;
        return write_single_mapping(sigma, mapping, cap, mapping_len);
    }

    return get_lower_mapping(cp, mapping, cap, mapping_len);
}

/**
 * @brief Lowercase an entire string through the context-sensitive path.
 */
int context_case_convert(const uint32_t *input, size_t len, case_locale_t locale, uint32_t *output,
                         size_t cap, size_t *out_len) {
    if (!input || !output || !out_len)
        return INVALID_INPUT;

    size_t out_pos = 0;
    for (size_t i = 0; i < len; i++) {
        uint32_t mapping[CASEMAP_MAX_MAPPING_LEN];
        size_t mapping_len = 0;
        int rc = get_lower_mapping_context(input, len, i, locale, mapping, CASEMAP_MAX_MAPPING_LEN,
                                           &mapping_len);
        if (rc != OK)
            return rc;
        if (out_pos + mapping_len > cap)
            return BUFFER_OVERFLOW;

        for (size_t j = 0; j < mapping_len; j++) {
            output[out_pos++] = mapping[j];
        }
    }

    *out_len = out_pos;
    return OK;
}

// =============================================================================
// Locale Information
// =============================================================================

const char *get_case_locale_name(case_locale_t locale) {
    switch (locale) {
        case CASE_LOCALE_DEFAULT:
            return "Default";
        case CASE_LOCALE_TURKISH:
            return "Turkish";
        case CASE_LOCALE_LITHUANIAN:
            return "Lithuanian";
        case CASE_LOCALE_POLISH:
            return "Polish";
        case CASE_LOCALE_DUTCH:
            return "Dutch";
        case CASE_LOCALE_GREEK:
            return "Greek";
        case CASE_LOCALE_ARMENIAN:
            return "Armenian";
        case CASE_LOCALE_GEORGIAN:
            return "Georgian";
        case CASE_LOCALE_AZERBAIJANI:
            return "Azerbaijani";
        default:
            return "Unknown";
    }
}

case_locale_t get_case_locale_by_name(const char *locale_name) {
    if (!locale_name)
        return CASE_LOCALE_DEFAULT;

    typedef struct {
        const char *name;
        case_locale_t locale;
    } locale_mapping_t;

    static const locale_mapping_t mappings[] = {
        {"tr", CASE_LOCALE_TURKISH},     {"turkish", CASE_LOCALE_TURKISH},
        {"lt", CASE_LOCALE_LITHUANIAN},  {"lithuanian", CASE_LOCALE_LITHUANIAN},
        {"pl", CASE_LOCALE_POLISH},      {"polish", CASE_LOCALE_POLISH},
        {"nl", CASE_LOCALE_DUTCH},       {"dutch", CASE_LOCALE_DUTCH},
        {"el", CASE_LOCALE_GREEK},       {"greek", CASE_LOCALE_GREEK},
        {"hy", CASE_LOCALE_ARMENIAN},    {"armenian", CASE_LOCALE_ARMENIAN},
        {"ka", CASE_LOCALE_GEORGIAN},    {"georgian", CASE_LOCALE_GEORGIAN},
        {"az", CASE_LOCALE_AZERBAIJANI}, {"azerbaijani", CASE_LOCALE_AZERBAIJANI},
        {NULL, CASE_LOCALE_DEFAULT}};

    for (const locale_mapping_t *map = mappings; map->name != NULL; map++) {
        if (strcmp(locale_name, map->name) == 0) {
            return map->locale;
        }
    }

    return CASE_LOCALE_DEFAULT;
}

static CASEMAP_MAYBE_UNUSED size_t get_supported_case_locale_count(void) {
    return 9;
}

static CASEMAP_MAYBE_UNUSED int get_supported_case_locale_names(const char **names, size_t count) {
    if (!names)
        return INVALID_INPUT;

    static const char *locale_names[] = {"default",     "turkish", "lithuanian", "polish",
                                         "dutch",       "greek",   "armenian",   "georgian",
                                         "azerbaijani", NULL};

    size_t copy_count = (count < 9) ? count : 9;
    for (size_t i = 0; i < copy_count; i++) {
        names[i] = locale_names[i];
    }

    return OK;
}
