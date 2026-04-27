/**
 * @file core.c
 * @brief Scanner and high-level policy helpers for the security module.
 */

#include "security_internal.h"

security_scanner_t *security_scanner_init(void) {
    security_scanner_t *scanner = malloc(sizeof(security_scanner_t));
    if (UNLIKELY(!scanner)) {
        return NULL;
    }

    scanner->level = SEC_SAFE;
    scanner->check_confusables = true;
    scanner->check_bidi = true;
    scanner->check_mixed_script = true;
    return scanner;
}

void security_scanner_destroy(security_scanner_t *scanner) {
    if (LIKELY(scanner)) {
        free(scanner);
    }
}

static SECURITY_MAYBE_UNUSED int security_scanner_set_level(security_scanner_t *scanner,
                                                            security_level_t level) {
    if (UNLIKELY(!scanner)) {
        return -1;
    }

    scanner->level = level;
    return 0;
}

static SECURITY_MAYBE_UNUSED int security_scanner_set_options(security_scanner_t *scanner,
                                                              uint32_t options) {
    if (UNLIKELY(!scanner)) {
        return -1;
    }

    scanner->check_confusables = (options & SECURITY_OPTION_CONFUSABLES) != 0;
    scanner->check_bidi = (options & SECURITY_OPTION_BIDI) != 0;
    scanner->check_mixed_script = (options & SECURITY_OPTION_MIXED_SCRIPT) != 0;
    return 0;
}

int security_scan(security_scanner_t *scanner, const uint32_t *text, size_t len,
                  security_result_t *results, size_t results_cap, size_t *results_len) {
    if (UNLIKELY(!scanner || !text || !results || !results_len)) {
        return -1;
    }

    *results_len = 0;

    for (size_t i = 0; i < len && *results_len < results_cap; i++) {
        uint32_t cp = text[i];
        security_result_t *result = &results[*results_len];
        memset(result, 0, sizeof(security_result_t));

        if (is_control(cp)) {
            result->level = SEC_WARNING;
            result->type = DECODER_CONFUSABLE_RESTRICTED;
            result->suspicious_char = cp;
            result->position = i;
            strcpy(result->description, "Control character detected");
            (*results_len)++;
            continue;
        }

        if (is_private_use(cp)) {
            result->level = SEC_WARNING;
            result->type = DECODER_CONFUSABLE_RESTRICTED;
            result->suspicious_char = cp;
            result->position = i;
            strcpy(result->description, "Private use character detected");
            (*results_len)++;
            continue;
        }

        if (is_noncharacter(cp)) {
            result->level = SEC_DANGEROUS;
            result->type = DECODER_CONFUSABLE_RESTRICTED;
            result->suspicious_char = cp;
            result->position = i;
            strcpy(result->description, "Non-character detected");
            (*results_len)++;
            continue;
        }

        if (scanner->check_confusables && cp >= 0x80 && lookup_confusable(cp) != NULL) {
            result->level = SEC_WARNING;
            result->type = DECODER_CONFUSABLE_MIXED_SCRIPT;
            result->suspicious_char = cp;
            result->position = i;
            strcpy(result->description, "Potentially confusable character detected");
            (*results_len)++;
            continue;
        }

        if (scanner->check_bidi && (cp == 0x202E || cp == 0x202D || cp == 0x202C)) {
            result->level = SEC_WARNING;
            result->type = DECODER_CONFUSABLE_RESTRICTED;
            result->suspicious_char = cp;
            result->position = i;
            strcpy(result->description, "Bidirectional override character detected");
            (*results_len)++;
            continue;
        }
    }

    return 0;
}

bool contains_restricted_characters(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text)) {
        return false;
    }

    for (size_t i = 0; i < len; i++) {
        uint32_t cp = text[i];
        if (is_control(cp) || is_private_use(cp) || is_noncharacter(cp)) {
            return true;
        }
    }

    return false;
}

bool contains_confusable_characters(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text)) {
        return false;
    }

    for (size_t i = 0; i < len; i++) {
        if (text[i] < 0x80) {
            continue;
        }
        if (lookup_confusable(text[i]) != NULL) {
            return true;
        }
    }

    return false;
}

bool contains_mixed_scripts(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text)) {
        return false;
    }

    return is_mixed_script(text, len);
}

security_level_t get_character_security_level(uint32_t cp) {
    if (is_noncharacter(cp)) {
        return SEC_DANGEROUS;
    }
    if (is_control(cp) || is_private_use(cp)) {
        return SEC_WARNING;
    }
    if (cp == 0x202E || cp == 0x202D || cp == 0x202C) {
        return SEC_WARNING;
    }
    if (cp == 0x0430 || cp == 0x0435 || cp == 0x043E || cp == 0x0440 || cp == 0x0445) {
        return SEC_WARNING;
    }

    return SEC_SAFE;
}

static SECURITY_MAYBE_UNUSED int sanitize_text(const uint32_t *input, size_t input_len,
                                               uint32_t *output, size_t output_cap,
                                               size_t *output_len) {
    if (!input || !output || !output_len) {
        return -1;
    }

    size_t out_idx = 0;
    for (size_t i = 0; i < input_len && out_idx < output_cap; i++) {
        uint32_t cp = input[i];

        if (is_noncharacter(cp)) {
            continue;
        }

        if (is_control(cp)) {
            output[out_idx++] = 0x0020;
            continue;
        }

        output[out_idx++] = cp;
    }

    *output_len = out_idx;
    return 0;
}

static SECURITY_MAYBE_UNUSED int sanitize_safe(const uint32_t *input, size_t input_len,
                                               uint32_t *output, size_t output_cap,
                                               size_t *output_len) {
    if (!input || !output || !output_len) {
        return -1;
    }

    size_t out_idx = 0;
    for (size_t i = 0; i < input_len && out_idx < output_cap; i++) {
        uint32_t cp = input[i];
        if (get_character_security_level(cp) == SEC_SAFE) {
            output[out_idx++] = cp;
        }
    }

    *output_len = out_idx;
    return 0;
}

bool is_safe_identifier(const uint32_t *text, size_t len) {
    if (!text || len == 0) {
        return false;
    }

    if (contains_restricted_characters(text, len)) {
        return false;
    }

    if (contains_mixed_scripts(text, len)) {
        return false;
    }

    return true;
}

bool is_safe_filename(const uint32_t *text, size_t len) {
    if (!text || len == 0) {
        return false;
    }

    if (contains_restricted_characters(text, len)) {
        return false;
    }

    for (size_t i = 0; i < len; i++) {
        uint32_t cp = text[i];
        if (cp == 0x002F || cp == 0x005C || cp == 0x003A || cp == 0x002A || cp == 0x003F ||
            cp == 0x0022 || cp == 0x003C || cp == 0x003E || cp == 0x007C) {
            return false;
        }
    }

    return true;
}

bool is_safe_url(const uint32_t *text, size_t len) {
    if (!text || len == 0) {
        return false;
    }

    if (contains_restricted_characters(text, len)) {
        return false;
    }

    if (contains_mixed_scripts(text, len)) {
        return false;
    }

    return true;
}

static SECURITY_MAYBE_UNUSED int get_security_report(const uint32_t *text, size_t len,
                                                     char *report, size_t report_size) {
    if (!text || !report || report_size == 0) {
        return -1;
    }

    security_scanner_t *scanner = security_scanner_init();
    if (!scanner) {
        return -1;
    }

    security_result_t results[10];
    size_t results_len;
    int ret = security_scan(scanner, text, len, results, 10, &results_len);

    if (ret == 0 && results_len > 0) {
        snprintf(report, report_size, "Security issues found: %zu", results_len);
    } else {
        snprintf(report, report_size, "No security issues found");
    }

    security_scanner_destroy(scanner);
    return ret;
}

static SECURITY_MAYBE_UNUSED const char *get_security_level_name(security_level_t level) {
    switch (level) {
        case SEC_SAFE:
            return "Safe";
        case SEC_WARNING:
            return "Warning";
        case SEC_DANGEROUS:
            return "Dangerous";
        case SEC_CRITICAL:
            return "Critical";
        default:
            return "Unknown";
    }
}

static SECURITY_MAYBE_UNUSED const char *get_confusable_type_name(decoder_confusable_type_t type) {
    switch (type) {
        case DECODER_CONFUSABLE_NONE:
            return "None";
        case DECODER_CONFUSABLE_SINGLE_SCRIPT:
            return "Single Script";
        case DECODER_CONFUSABLE_MIXED_SCRIPT:
            return "Mixed Script";
        case DECODER_CONFUSABLE_WHOLE_SCRIPT:
            return "Whole Script";
        case DECODER_CONFUSABLE_RESTRICTED:
            return "Restricted";
        default:
            return "Unknown";
    }
}

static SECURITY_MAYBE_UNUSED bool is_security_safe(const uint32_t *text, size_t len) {
    if (!text) {
        return true;
    }

    return !contains_restricted_characters(text, len) &&
           !contains_confusable_characters(text, len) &&
           !contains_mixed_scripts(text, len);
}
