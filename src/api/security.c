/**
 * Public security and identifier wrappers built on top of the core security layer.
 */

#include "internal_api.h"

// =============================================================================
// Security and Validation (UTS #39)
// =============================================================================

// Identifier security
bool decoder_is_identifier_start(uint32_t cp) {
    // UAX #31: Identifier properties
    // Must be ID_Start or be in XID_Start
    decoder_category_t cat = decoder_get_category(cp);

    // Letters, Letter_Numbers, Other_Letter
    if (cat == DECODER_CATEGORY_UPPERCASE_LETTER || cat == DECODER_CATEGORY_LOWERCASE_LETTER ||
        cat == DECODER_CATEGORY_TITLECASE_LETTER || cat == DECODER_CATEGORY_MODIFIER_LETTER ||
        cat == DECODER_CATEGORY_OTHER_LETTER || cat == DECODER_CATEGORY_LETTER_NUMBER) {
        return true;
    }

    // Pattern_Syntax and Pattern_Whitespace are not allowed
    if (decoder_is_pattern_syntax(cp) || decoder_is_pattern_whitespace(cp)) {
        return false;
    }

    // Check for restricted characters
    if (is_restricted_character(cp) || is_private_use_character(cp) || is_control_character(cp) ||
        is_format_character(cp) || is_surrogate_character(cp) || is_noncharacter(cp)) {
        return false;
    }

    return false;  // Default: not identifier start
}

bool decoder_is_identifier_continue(uint32_t cp) {
    // If it's identifier start, it's also continue
    if (decoder_is_identifier_start(cp))
        return true;

    decoder_category_t cat = decoder_get_category(cp);

    // Also includes marks, numbers, connector punctuation
    if (cat == DECODER_CATEGORY_NONSPACING_MARK || cat == DECODER_CATEGORY_SPACING_MARK ||
        cat == DECODER_CATEGORY_ENCLOSING_MARK || cat == DECODER_CATEGORY_DECIMAL_NUMBER ||
        cat == DECODER_CATEGORY_OTHER_NUMBER || cat == DECODER_CATEGORY_CONNECTOR_PUNCTUATION) {
        return true;
    }

    // Check restrictions
    if (decoder_is_pattern_syntax(cp) || decoder_is_pattern_whitespace(cp)) {
        return false;
    }

    if (is_restricted_character(cp) || is_private_use_character(cp) || is_control_character(cp) ||
        is_format_character(cp) || is_surrogate_character(cp) || is_noncharacter(cp)) {
        return false;
    }

    return false;
}

bool decoder_is_valid_identifier(const uint32_t *str, size_t len) {
    if (!str || len == 0)
        return false;

    // First character must be identifier start
    if (!decoder_is_identifier_start(str[0]))
        return false;

    // All other characters must be identifier continue
    for (size_t i = 1; i < len; i++) {
        if (!decoder_is_identifier_continue(str[i]))
            return false;
    }

    // Additional UTS #39 checks: must not be confusable, must be safe
    if (!is_safe_identifier(str, len))
        return false;

    return true;
}

bool decoder_is_pattern_syntax(uint32_t cp) {
    // Pattern_Syntax characters from UTS #39
    // Characters that are syntactic in regex patterns
    decoder_category_t cat = decoder_get_category(cp);

    // Most punctuation and symbols are pattern syntax
    if (cat >= DECODER_CATEGORY_CONNECTOR_PUNCTUATION && cat <= DECODER_CATEGORY_OTHER_SYMBOL) {
        // But exclude some safe punctuation
        if (cp == 0x005F || cp == 0x002D) {  // _ and -
            return false;                    // Safe for identifiers
        }
        return true;
    }

    // Some control characters
    if (cat == DECODER_CATEGORY_CONTROL) {
        return true;
    }

    return false;
}

bool decoder_is_pattern_whitespace(uint32_t cp) {
    // Pattern_Whitespace characters from UTS #39
    decoder_category_t cat = decoder_get_category(cp);

    // Separators
    if (cat == DECODER_CATEGORY_SPACE_SEPARATOR || cat == DECODER_CATEGORY_LINE_SEPARATOR ||
        cat == DECODER_CATEGORY_PARAGRAPH_SEPARATOR) {
        return true;
    }

    // Common whitespace control characters
    if (cp == 0x0009 || cp == 0x000A || cp == 0x000B || cp == 0x000C || cp == 0x000D ||
        cp == 0x0020) {
        return true;
    }

    return false;
}

// Confusables and spoofing
bool decoder_is_confusable(uint32_t a, uint32_t b) {
    // Use UTS #39 skeleton algorithm
    // Two characters are confusable if their skeletons are identical
    uint32_t skeleton_a = get_skeleton_character(a);
    uint32_t skeleton_b = get_skeleton_character(b);
    return skeleton_a == skeleton_b && a != b;
}

decoder_confusable_type_t decoder_get_confusable_type(uint32_t a, uint32_t b) {
    if (!decoder_is_confusable(a, b))
        return DECODER_CONFUSABLE_NONE;

    // Check if characters are from same script
    decoder_script_t script_a = decoder_get_script(a);
    decoder_script_t script_b = decoder_get_script(b);

    if (script_a == script_b && script_a != DECODER_SCRIPT_COMMON &&
        script_a != DECODER_SCRIPT_INHERITED) {
        return DECODER_CONFUSABLE_SINGLE_SCRIPT;
    }

    // Check if restricted
    if (is_restricted_character(a) || is_restricted_character(b)) {
        return DECODER_CONFUSABLE_RESTRICTED;
    }

    // Mixed script
    if (script_a != script_b) {
        return DECODER_CONFUSABLE_MIXED_SCRIPT;
    }

    return DECODER_CONFUSABLE_NONE;
}

int decoder_check_confusables(const uint32_t *s1, size_t len1, const uint32_t *s2, size_t len2) {
    if (!s1 || !s2)
        return DECODER_ERROR_INVALID_INPUT;

    // Use UTS #39 skeleton algorithm to check if strings are confusable
    if (are_confusable_with_skeleton(s1, len1, s2, len2)) {
        return 1;  // Confusable
    }
    return 0;  // Not confusable
}

int decoder_check_confusables_with_options(const uint32_t *s1, size_t len1, const uint32_t *s2,
                                           size_t len2, const decoder_security_options_t *options) {
    if (!s1 || !s2)
        return DECODER_ERROR_INVALID_INPUT;

    // Use default options if not provided
    if (!options) {
        return decoder_check_confusables(s1, len1, s2, len2);
    }

    // Check confusability based on options
    decoder_confusable_type_t type = DECODER_CONFUSABLE_NONE;

    // Compare character by character
    size_t min_len = (len1 < len2) ? len1 : len2;
    for (size_t i = 0; i < min_len; i++) {
        decoder_confusable_type_t char_type = decoder_get_confusable_type(s1[i], s2[i]);

        switch (char_type) {
            case DECODER_CONFUSABLE_SINGLE_SCRIPT:
                if (options->check_single_script_confusables) {
                    type = char_type;
                }
                break;
            case DECODER_CONFUSABLE_MIXED_SCRIPT:
                if (options->check_mixed_script_confusables) {
                    type = char_type;
                }
                break;
            case DECODER_CONFUSABLE_RESTRICTED:
                if (options->check_restricted_confusables) {
                    type = char_type;
                }
                break;
            default:
                break;
        }

        if (type != DECODER_CONFUSABLE_NONE)
            break;
    }

    return (type != DECODER_CONFUSABLE_NONE) ? (int)type : 0;
}

// Mixed script detection
int decoder_analyze_scripts(const uint32_t *str, size_t len, decoder_script_analysis_t *analysis) {
    if (!str || !analysis)
        return DECODER_ERROR_INVALID_INPUT;

    // Initialize analysis structure
    analysis->is_suspicious = false;
    analysis->count = 0;
    analysis->has_common = false;
    analysis->has_inherited = false;
    analysis->scripts = NULL;

    if (len == 0)
        return DECODER_SUCCESS;

    // Use UTS #39 mixed script detection
    analysis->is_suspicious = contains_mixed_scripts(str, len);

    // Count unique scripts using decoder_get_script
    decoder_script_t scripts[64];
    size_t script_count = 0;
    bool seen[256] = {0};  // Track seen scripts

    for (size_t i = 0; i < len && script_count < 64; i++) {
        decoder_script_t script = decoder_get_script(str[i]);
        if (!seen[script]) {
            scripts[script_count++] = script;
            seen[script] = true;

            if (script == DECODER_SCRIPT_COMMON)
                analysis->has_common = true;
            if (script == DECODER_SCRIPT_INHERITED)
                analysis->has_inherited = true;
        }
    }

    if (script_count > 0) {
        analysis->scripts = (decoder_script_t *)malloc(script_count * sizeof(decoder_script_t));
        if (!analysis->scripts) {
            return DECODER_ERROR_OUT_OF_MEMORY;
        }
        memcpy(analysis->scripts, scripts, script_count * sizeof(decoder_script_t));
        analysis->count = script_count;
    }

    return DECODER_SUCCESS;
}

// Script run detection using UAX #24 SIMD+LUT+Perfect Hash fusion
int decoder_detect_script_runs(const uint32_t *text, size_t length, decoder_script_run_t **runs, size_t *count) {
    if (!text || !runs || !count)
        return DECODER_ERROR_INVALID_INPUT;

    *runs = NULL;
    *count = 0;

    if (length == 0) {
        return DECODER_SUCCESS;
    }

    size_t capacity = 16;
    decoder_script_run_t *result = (decoder_script_run_t *)malloc(capacity * sizeof(decoder_script_run_t));
    if (!result) {
        return DECODER_ERROR_OUT_OF_MEMORY;
    }

    size_t run_idx = 0;
    decoder_script_t current_run_script = DECODER_SCRIPT_COMMON;
    size_t start_idx = 0;

    for (size_t i = 0; i < length; i++) {
        decoder_script_t char_script = decoder_get_script(text[i]);
        bool belongs_to_run = false;

        if (i == 0) {
            belongs_to_run = true;
            current_run_script = char_script;
        } else {
            if (char_script == DECODER_SCRIPT_COMMON || char_script == DECODER_SCRIPT_INHERITED) {
                belongs_to_run = true;
            } else if (current_run_script == DECODER_SCRIPT_COMMON || current_run_script == DECODER_SCRIPT_INHERITED) {
                current_run_script = char_script;
                belongs_to_run = true;
            } else if (char_script == current_run_script) {
                belongs_to_run = true;
            } else {
                belongs_to_run = false;
            }
        }

        if (!belongs_to_run) {
            if (run_idx >= capacity) {
                capacity *= 2;
                decoder_script_run_t *new_result = (decoder_script_run_t *)realloc(result, capacity * sizeof(decoder_script_run_t));
                if (!new_result) {
                    free(result);
                    return DECODER_ERROR_OUT_OF_MEMORY;
                }
                result = new_result;
            }
            result[run_idx].start = start_idx;
            result[run_idx].end = i;
            result[run_idx].script = current_run_script;
            run_idx++;

            start_idx = i;
            current_run_script = char_script;
        }
    }

    if (run_idx >= capacity) {
        capacity += 1;
        decoder_script_run_t *new_result = (decoder_script_run_t *)realloc(result, capacity * sizeof(decoder_script_run_t));
        if (!new_result) {
            free(result);
            return DECODER_ERROR_OUT_OF_MEMORY;
        }
        result = new_result;
    }
    result[run_idx].start = start_idx;
    result[run_idx].end = length;
    result[run_idx].script = current_run_script;
    run_idx++;

    *runs = result;
    *count = run_idx;

    return DECODER_SUCCESS;
}

// Bulk script detection using UAX #24 SIMD+LUT+Perfect Hash fusion
int decoder_detect_scripts_bulk(const uint32_t *input, size_t length, uint8_t *output) {
    if (!input || !output || length == 0)
        return DECODER_ERROR_INVALID_INPUT;

    // Use optimized UAX #24 implementation
    detect_scripts_bulk(input, length, output);
    return DECODER_SUCCESS;
}

// Script mixing detection using UAX #24 SIMD+LUT+Perfect Hash fusion
bool decoder_is_script_mixed_bulk(const uint32_t *input, size_t length) {
    if (!input || length == 0)
        return false;

    // Use optimized UAX #24 implementation
    return is_script_mixed_bulk(input, length);
}

void decoder_script_analysis_free(decoder_script_analysis_t *analysis) {
    if (!analysis)
        return;

    // Free allocated memory if any
    if (analysis->scripts) {
        free(analysis->scripts);
        analysis->scripts = NULL;
    }
    analysis->count = 0;
}

// Input validation
bool decoder_is_well_formed(const uint32_t *str, size_t len) {
    if (!str || len == 0)
        return true;

    // Check for invalid characters
    for (size_t i = 0; i < len; i++) {
        uint32_t cp = str[i];

        // Check for invalid codepoints
        if (cp > 0x10FFFF)
            return false;

        // Check for surrogates (should only appear in UTF-16)
        if ((cp >= 0xD800 && cp <= 0xDFFF))
            return false;

        // Check for non-characters
        if (is_noncharacter(cp))
            return false;
    }

    return true;
}

int decoder_sanitize(const uint32_t *src, size_t src_len, uint32_t *dst, size_t dst_capacity,
                     size_t *dst_len, size_t *errors_removed) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    size_t errors = 0;
    size_t out_len = 0;
    bool truncated = false;

    for (size_t i = 0; i < src_len; i++) {
        uint32_t cp = src[i];

        // Skip invalid characters
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF) || is_noncharacter(cp)) {
            errors++;
            continue;
        }

        if (out_len < dst_capacity) {
            dst[out_len++] = cp;
        } else {
            truncated = true;
        }
    }

    *dst_len = out_len;
    if (errors_removed)
        *errors_removed = errors;

    return truncated ? DECODER_ERROR_BUFFER_TOO_SMALL : DECODER_SUCCESS;
}

// Skeleton generation (UTS #39)
int decoder_get_skeleton(const uint32_t *src, size_t src_len, uint32_t *dst, size_t dst_capacity,
                         size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    // Use UTS #39 skeleton algorithm
    return skeleton(src, src_len, dst, dst_capacity, dst_len);
}

// Suspicious text detection
bool decoder_is_suspicious(const uint32_t *str, size_t len) {
    if (!str || len == 0)
        return false;

    // Check for mixed scripts
    if (contains_mixed_scripts(str, len))
        return true;

    // Check for restricted characters
    if (contains_restricted_characters(str, len))
        return true;

    // Check for confusable characters
    if (contains_confusable_characters(str, len))
        return true;

    // Check for invisible characters
    if (contains_invisible_characters(str, len))
        return true;

    return false;
}

// Spoofing detection
bool decoder_is_spoofable(const uint32_t *str, size_t len) {
    if (!str || len == 0)
        return false;

    // Check restriction level
    restriction_level_t level = get_restriction_level(str, len);
    if (level >= RESTRICTION_MINIMALLY_RESTRICTIVE)
        return true;

    // Check for mixed scripts with confusables
    if (contains_mixed_scripts(str, len) && contains_confusable_characters(str, len))
        return true;

    return false;
}

bool decoder_is_highly_spoofable(const uint32_t *str, size_t len) {
    if (!str || len == 0)
        return false;

    restriction_level_t level = get_restriction_level(str, len);
    return (level >= RESTRICTION_MODERATELY_RESTRICTIVE);
}

// Identifier restrictions
bool decoder_is_restricted_identifier_start(uint32_t cp) {
    // Restricted characters cannot start identifiers
    return is_restricted_character(cp) || is_private_use_character(cp) ||
           is_control_character(cp) || is_format_character(cp) || is_surrogate_character(cp) ||
           is_noncharacter(cp);
}

bool decoder_is_restricted_identifier_continue(uint32_t cp) {
    return decoder_is_restricted_identifier_start(cp);
}

bool decoder_has_restricted_characters(const uint32_t *str, size_t len) {
    if (!str || len == 0)
        return false;

    return contains_restricted_characters(str, len);
}

// Homoglyph detection
int decoder_find_homoglyphs(uint32_t cp, decoder_homoglyph_result_t *result) {
    if (!result)
        return DECODER_ERROR_INVALID_INPUT;

    result->homoglyphs = NULL;
    result->count = 0;

    // Use stack buffer for mappings (256 * ~8 bytes = ~2KB, safe for stack)
    confusable_mapping_t mappings[256];

    // Get confusables
    size_t count = get_confusable_mappings(cp, mappings, 256);
    if (count == 0) {
        return DECODER_SUCCESS;
    }

    // Allocate memory for homoglyphs
    result->homoglyphs = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!result->homoglyphs) {
        return DECODER_ERROR_OUT_OF_MEMORY;
    }

    // Copy homoglyphs
    for (size_t i = 0; i < count; i++) {
        result->homoglyphs[i] = mappings[i].target;
    }

    result->count = count;

    return DECODER_SUCCESS;
}

void decoder_homoglyph_result_free(decoder_homoglyph_result_t *result) {
    if (result && result->homoglyphs) {
        free(result->homoglyphs);
        result->homoglyphs = NULL;
        result->count = 0;
    }
}

// =============================================================================
// Regular Expressions (UTS #18)
// =============================================================================

// Character class shortcuts
bool decoder_matches_property(uint32_t cp, const char *property) {
    if (!property)
        return false;

    // UTS #18: Unicode property matching
    // Support common property names
    if (strcmp(property, "L") == 0 || strcmp(property, "Letter") == 0) {
        return decoder_is_letter(cp);
    }
    if (strcmp(property, "Lu") == 0 || strcmp(property, "Uppercase_Letter") == 0) {
        return decoder_is_uppercase(cp);
    }
    if (strcmp(property, "Ll") == 0 || strcmp(property, "Lowercase_Letter") == 0) {
        return decoder_is_lowercase(cp);
    }
    if (strcmp(property, "N") == 0 || strcmp(property, "Number") == 0) {
        return decoder_is_number(cp);
    }
    if (strcmp(property, "Nd") == 0 || strcmp(property, "Decimal_Number") == 0) {
        return decoder_get_category(cp) == DECODER_CATEGORY_DECIMAL_NUMBER;
    }
    if (strcmp(property, "P") == 0 || strcmp(property, "Punctuation") == 0) {
        return decoder_is_punctuation(cp);
    }
    if (strcmp(property, "S") == 0 || strcmp(property, "Symbol") == 0) {
        return decoder_is_symbol(cp);
    }
    if (strcmp(property, "M") == 0 || strcmp(property, "Mark") == 0) {
        return decoder_is_mark(cp);
    }
    if (strcmp(property, "Z") == 0 || strcmp(property, "Separator") == 0) {
        return decoder_is_separator(cp);
    }
    if (strcmp(property, "C") == 0 || strcmp(property, "Other") == 0) {
        decoder_category_t cat = decoder_get_category(cp);
        return cat >= DECODER_CATEGORY_CONTROL && cat <= DECODER_CATEGORY_PRIVATE_USE;
    }
    if (strcmp(property, "Cc") == 0 || strcmp(property, "Control") == 0) {
        return decoder_is_control(cp);
    }
    if (strcmp(property, "Cf") == 0 || strcmp(property, "Format") == 0) {
        return decoder_is_format(cp);
    }
    if (strcmp(property, "Zs") == 0 || strcmp(property, "Space_Separator") == 0) {
        return decoder_get_category(cp) == DECODER_CATEGORY_SPACE_SEPARATOR;
    }
    if (strcmp(property, "White_Space") == 0 || strcmp(property, "ws") == 0) {
        return decoder_is_whitespace(cp);
    }
    if (strcmp(property, "Alphabetic") == 0 || strcmp(property, "Alpha") == 0) {
        return decoder_is_alphabetic(cp);
    }

    // Script properties (e.g., "Script=Latin")
    if (strncmp(property, "Script=", 7) == 0) {
        const char *script_name = property + 7;
        decoder_script_t script = decoder_get_script(cp);
        const char *cp_script_name = decoder_get_script_name(script);
        if (cp_script_name && strcasecmp(cp_script_name, script_name) == 0) {
            return true;
        }
    }

    return false;
}

bool decoder_in_range(uint32_t cp, uint32_t start, uint32_t end) {
    // UTS #18: Simple range check
    return (cp >= start && cp <= end);
}

// =============================================================================
// Extended Security Checks (security.h)
// =============================================================================

bool decoder_is_invisible(uint32_t cp) {
    return is_invisible_character(cp);
}

bool decoder_is_restricted(uint32_t cp) {
    return is_restricted_character(cp);
}

bool decoder_contains_invisible(const uint32_t *str, size_t len) {
    return contains_invisible_characters(str, len);
}

bool decoder_contains_mixed_numbers(const uint32_t *str, size_t len) {
    return contains_mixed_numbers(str, len);
}

bool decoder_is_safe_filename(const uint32_t *str, size_t len) {
    return is_safe_filename(str, len);
}

bool decoder_is_safe_url(const uint32_t *str, size_t len) {
    return is_safe_url(str, len);
}
