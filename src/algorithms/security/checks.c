/**
 * @file checks.c
 * @brief Character-level and policy-level security predicates.
 */

#include "security_internal.h"

bool is_restricted_character(uint32_t cp) {
    return is_control(cp) || is_private_use(cp) || is_surrogate(cp) || is_noncharacter(cp);
}

bool is_private_use_character(uint32_t cp) {
    return is_private_use(cp);
}

bool is_control_character(uint32_t cp) {
    return is_control(cp);
}

bool is_format_character(uint32_t cp) {
    return (cp >= 0x200C && cp <= 0x200D) ||
           (cp >= 0x202A && cp <= 0x202E) ||
           (cp >= 0x2066 && cp <= 0x2069);
}

bool is_surrogate_character(uint32_t cp) {
    return is_surrogate(cp);
}

bool is_invisible_character(uint32_t cp) {
    if (cp == 0x200B || cp == 0x200C || cp == 0x200D || cp == 0x2060) {
        return true;
    }

    if (is_format_character(cp)) {
        return true;
    }

    if (cp <= 0x001F && cp != 0x0009 && cp != 0x000A && cp != 0x000D) {
        return true;
    }

    return false;
}

bool contains_invisible_characters(const uint32_t *text, size_t len) {
    if (!text) {
        return false;
    }

    for (size_t i = 0; i < len; i++) {
        if (is_invisible_character(text[i])) {
            return true;
        }
    }

    return false;
}

bool contains_mixed_numbers(const uint32_t *text, size_t len) {
    if (!text) {
        return false;
    }

    decoder_script_t number_script = DECODER_SCRIPT_UNKNOWN;

    for (size_t i = 0; i < len; i++) {
        uint32_t cp = text[i];
        if (cp >= 0x0030 && cp <= 0x0039) {
            if (number_script == DECODER_SCRIPT_UNKNOWN) {
                number_script = DECODER_SCRIPT_LATIN;
            } else if (number_script != DECODER_SCRIPT_LATIN) {
                return true;
            }
        } else if (cp >= 0x0660 && cp <= 0x0669) {
            if (number_script == DECODER_SCRIPT_UNKNOWN) {
                number_script = DECODER_SCRIPT_ARABIC;
            } else if (number_script != DECODER_SCRIPT_ARABIC) {
                return true;
            }
        }
    }

    return false;
}

restriction_level_t get_restriction_level(const uint32_t *text, size_t len) {
    if (!text || len == 0) {
        return RESTRICTION_UNRESTRICTIVE;
    }

    bool has_non_ascii = false;
    bool has_mixed_script = contains_mixed_scripts(text, len);
    bool has_restricted = contains_restricted_characters(text, len);
    bool has_confusable = contains_confusable_characters(text, len);

    for (size_t i = 0; i < len; i++) {
        if (text[i] > 0x007F) {
            has_non_ascii = true;
            break;
        }
    }

    if (has_restricted) {
        return RESTRICTION_ASCII_ONLY;
    }
    if (!has_non_ascii) {
        return RESTRICTION_ASCII_ONLY;
    }
    if (!has_mixed_script && !has_confusable) {
        return RESTRICTION_SINGLE_SCRIPT;
    }
    if (has_mixed_script) {
        return RESTRICTION_MODERATELY_RESTRICTIVE;
    }
    if (has_confusable) {
        return RESTRICTION_MINIMALLY_RESTRICTIVE;
    }

    return RESTRICTION_UNRESTRICTIVE;
}

static SECURITY_MAYBE_UNUSED bool satisfies_restriction_level(const uint32_t *text, size_t len,
                                                              restriction_level_t level) {
    restriction_level_t actual_level = get_restriction_level(text, len);
    return actual_level <= level;
}
