#include "internal_api.h" // IWYU pragma: keep

// =============================================================================
// Character Properties (UAX #44)
// =============================================================================

// Performance optimization: Lookup table for general_category_t to decoder_category_t conversion
// Array index corresponds to general_category_t enum values (0-29)
static const decoder_category_t category_conversion_lut[30] = {
    DECODER_CATEGORY_UPPERCASE_LETTER,       // CATEGORY_LETTER_UPPERCASE = 0
    DECODER_CATEGORY_LOWERCASE_LETTER,       // CATEGORY_LETTER_LOWERCASE = 1
    DECODER_CATEGORY_TITLECASE_LETTER,       // CATEGORY_LETTER_TITLECASE = 2
    DECODER_CATEGORY_MODIFIER_LETTER,        // CATEGORY_LETTER_MODIFIER = 3
    DECODER_CATEGORY_OTHER_LETTER,           // CATEGORY_LETTER_OTHER = 4
    DECODER_CATEGORY_NONSPACING_MARK,        // CATEGORY_MARK_NONSPACING = 5
    DECODER_CATEGORY_SPACING_MARK,           // CATEGORY_MARK_SPACING_COMBINING = 6
    DECODER_CATEGORY_ENCLOSING_MARK,         // CATEGORY_MARK_ENCLOSING = 7
    DECODER_CATEGORY_DECIMAL_NUMBER,         // CATEGORY_NUMBER_DECIMAL = 8
    DECODER_CATEGORY_LETTER_NUMBER,          // CATEGORY_NUMBER_LETTER = 9
    DECODER_CATEGORY_OTHER_NUMBER,           // CATEGORY_NUMBER_OTHER = 10
    DECODER_CATEGORY_CONNECTOR_PUNCTUATION,  // CATEGORY_PUNCTUATION_CONNECTOR = 11
    DECODER_CATEGORY_DASH_PUNCTUATION,       // CATEGORY_PUNCTUATION_DASH = 12
    DECODER_CATEGORY_OPEN_PUNCTUATION,       // CATEGORY_PUNCTUATION_OPEN = 13
    DECODER_CATEGORY_CLOSE_PUNCTUATION,      // CATEGORY_PUNCTUATION_CLOSE = 14
    DECODER_CATEGORY_INITIAL_PUNCTUATION,    // CATEGORY_PUNCTUATION_INITIAL = 15
    DECODER_CATEGORY_FINAL_PUNCTUATION,      // CATEGORY_PUNCTUATION_FINAL = 16
    DECODER_CATEGORY_OTHER_PUNCTUATION,      // CATEGORY_PUNCTUATION_OTHER = 17
    DECODER_CATEGORY_MATH_SYMBOL,            // CATEGORY_SYMBOL_MATH = 18
    DECODER_CATEGORY_CURRENCY_SYMBOL,        // CATEGORY_SYMBOL_CURRENCY = 19
    DECODER_CATEGORY_MODIFIER_SYMBOL,        // CATEGORY_SYMBOL_MODIFIER = 20
    DECODER_CATEGORY_OTHER_SYMBOL,           // CATEGORY_SYMBOL_OTHER = 21
    DECODER_CATEGORY_SPACE_SEPARATOR,        // CATEGORY_SEPARATOR_SPACE = 22
    DECODER_CATEGORY_LINE_SEPARATOR,         // CATEGORY_SEPARATOR_LINE = 23
    DECODER_CATEGORY_PARAGRAPH_SEPARATOR,    // CATEGORY_SEPARATOR_PARAGRAPH = 24
    DECODER_CATEGORY_CONTROL,                // CATEGORY_OTHER_CONTROL = 25
    DECODER_CATEGORY_FORMAT,                 // CATEGORY_OTHER_FORMAT = 26
    DECODER_CATEGORY_SURROGATE,              // CATEGORY_OTHER_SURROGATE = 27
    DECODER_CATEGORY_PRIVATE_USE,            // CATEGORY_OTHER_PRIVATE_USE = 28
    DECODER_CATEGORY_UNASSIGNED              // CATEGORY_OTHER_NOT_ASSIGNED = 29
};

// Category checks
decoder_category_t decoder_get_category(uint32_t cp) {
    // Use character_database.h implementation
    // get_general_category returns internal enum values (0-29)
    // matching general_category_enum.h: CATEGORY_LETTER_UPPERCASE=0 .. CATEGORY_OTHER_NOT_ASSIGNED=29
    uint32_t gen_cat = (uint32_t)get_general_category(cp);
    // Convert internal enum to public enum using LUT (max internal value is 29)
    if (LIKELY(gen_cat < 30)) {
        return category_conversion_lut[gen_cat];
    }
    return DECODER_CATEGORY_UNASSIGNED;
}

bool decoder_is_letter(uint32_t cp) {
    decoder_category_t cat = decoder_get_category(cp);
    return (cat >= DECODER_CATEGORY_UPPERCASE_LETTER && cat <= DECODER_CATEGORY_OTHER_LETTER);
}

bool decoder_is_uppercase(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_UPPERCASE_LETTER;
}

bool decoder_is_lowercase(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_LOWERCASE_LETTER;
}

bool decoder_is_titlecase(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_TITLECASE_LETTER;
}

bool decoder_is_digit(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_DECIMAL_NUMBER;
}

bool decoder_is_number(uint32_t cp) {
    decoder_category_t cat = decoder_get_category(cp);
    return (cat >= DECODER_CATEGORY_DECIMAL_NUMBER && cat <= DECODER_CATEGORY_OTHER_NUMBER);
}

bool decoder_is_punctuation(uint32_t cp) {
    decoder_category_t cat = decoder_get_category(cp);
    return (cat >= DECODER_CATEGORY_CONNECTOR_PUNCTUATION &&
            cat <= DECODER_CATEGORY_OTHER_PUNCTUATION);
}

bool decoder_is_symbol(uint32_t cp) {
    decoder_category_t cat = decoder_get_category(cp);
    return (cat >= DECODER_CATEGORY_MATH_SYMBOL && cat <= DECODER_CATEGORY_OTHER_SYMBOL);
}

bool decoder_is_mark(uint32_t cp) {
    decoder_category_t cat = decoder_get_category(cp);
    return (cat >= DECODER_CATEGORY_NONSPACING_MARK && cat <= DECODER_CATEGORY_ENCLOSING_MARK);
}

bool decoder_is_separator(uint32_t cp) {
    decoder_category_t cat = decoder_get_category(cp);
    return (cat >= DECODER_CATEGORY_SPACE_SEPARATOR && cat <= DECODER_CATEGORY_PARAGRAPH_SEPARATOR);
}

bool decoder_is_control(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_CONTROL;
}

bool decoder_is_format(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_FORMAT;
}

bool decoder_is_whitespace(uint32_t cp) {
    // UAX #44 White_Space property + Bidirectional Control (usually considered whitespace in
    // programming)
    decoder_category_t cat = decoder_get_category(cp);
    if (cat == DECODER_CATEGORY_SPACE_SEPARATOR || cat == DECODER_CATEGORY_LINE_SEPARATOR ||
        cat == DECODER_CATEGORY_PARAGRAPH_SEPARATOR) {
        return true;
    }
    // Specific control characters
    if (cp >= 0x0009 && cp <= 0x000D)
        return true;
    if (cp == 0x0085)
        return true;  // NEXT LINE
    if (cp == 0x00A0)
        return true;  // NO-BREAK SPACE
    return false;
}

bool decoder_is_space(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_SPACE_SEPARATOR;
}

bool decoder_is_alphanumeric(uint32_t cp) {
    return decoder_is_letter(cp) || decoder_is_number(cp);
}

bool decoder_is_alphabetic(uint32_t cp) {
    // Approximated by Letter + Number (in some contexts), but strict UAX #44 Alphabetic is stricter
    // For this library, we use Lu+Ll+Lt+Lm+Lo+Nl
    decoder_category_t cat = decoder_get_category(cp);
    return (cat >= DECODER_CATEGORY_UPPERCASE_LETTER && cat <= DECODER_CATEGORY_OTHER_LETTER) ||
           (cat == DECODER_CATEGORY_LETTER_NUMBER);
}

// Script and blocks
decoder_script_t decoder_get_script(uint32_t cp) {
    // Use scripts.h implementation (via uax44_character_database or direct)
    // Here we use the character database module which aggregates script data
    return get_script(cp);
}

const char *decoder_get_script_name(decoder_script_t script) {
    // Use uax44 implementation which has script names
    return get_script_name(script);
}

const char *decoder_get_block_name(uint32_t cp) {
    // Use uax44 implementation
    return get_block_name(cp);
}

// Get public block index (0 reserved for No_Block)
decoder_block_t decoder_get_block(uint32_t cp) {
    return (decoder_block_t)get_block_index(cp);
}

// Check if codepoint is in specific block
bool decoder_is_in_block(uint32_t cp, decoder_block_t block) {
    return decoder_get_block(cp) == block;
}

// Get block range (start and end codepoints)
int decoder_get_block_range(decoder_block_t block, uint32_t *start, uint32_t *end) {
    if (!start || !end)
        return DECODER_ERROR_INVALID_INPUT;

    return get_block_range((uint16_t)block, start, end) == 0 ? DECODER_SUCCESS
                                                             : DECODER_ERROR_INVALID_ARGUMENT;
}

// Numeric properties
bool decoder_is_numeric(uint32_t cp) {
    decoder_category_t cat = decoder_get_category(cp);
    return (cat == DECODER_CATEGORY_DECIMAL_NUMBER || cat == DECODER_CATEGORY_LETTER_NUMBER ||
            cat == DECODER_CATEGORY_OTHER_NUMBER);
}

double decoder_get_numeric_value(uint32_t cp) {
    // Use character_database.h
    return get_numeric_value(cp);
}

int decoder_get_digit_value(uint32_t cp) {
    if (!decoder_is_digit(cp))
        return -1;
    return get_digit_value(cp);
}

// Character names
int decoder_get_name(uint32_t cp, char *buffer, size_t capacity) {
    if (!buffer || capacity == 0)
        return DECODER_ERROR_INVALID_INPUT;

    return get_name(cp, buffer, capacity);
}

uint32_t decoder_from_name(const char *name) {
    if (!name)
        return 0xFFFFFFFFu;
    return from_name(name);
}

// Age and version
const char *decoder_get_age(uint32_t cp) {
    // Use character_database.h
    return get_age(cp);
}

bool decoder_is_in_version(uint32_t cp, int major, int minor) {
    return is_in_version(cp, major, minor);
}

// Indic properties (UAX #44)
decoder_indic_syllabic_category_t decoder_get_indic_syllabic_category(uint32_t cp) {
    return get_indic_syllabic_category(cp);
}

decoder_indic_positional_category_t decoder_get_indic_positional_category(uint32_t cp) {
    return get_indic_positional_category(cp);
}

const char *
decoder_get_indic_syllabic_category_name(decoder_indic_syllabic_category_t category) {
    return get_indic_syllabic_category_name(category);
}

const char *
decoder_get_indic_positional_category_name(decoder_indic_positional_category_t category) {
    return get_indic_positional_category_name(category);
}

const char *decoder_get_unicode_version(void) {
    return DECODER_STANDARD_VERSION;
}

// Basic validity and property checks
bool decoder_is_valid(uint32_t cp) {
    return cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF);
}

bool decoder_is_assigned(uint32_t cp) {
    return decoder_is_valid(cp) && !decoder_is_noncharacter(cp) &&
           decoder_get_category(cp) != DECODER_CATEGORY_UNASSIGNED;
}

bool decoder_is_private_use(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_PRIVATE_USE;
}

bool decoder_is_surrogate(uint32_t cp) {
    return decoder_get_category(cp) == DECODER_CATEGORY_SURROGATE;
}

bool decoder_is_noncharacter(uint32_t cp) {
    if (cp >= 0xFDD0 && cp <= 0xFDEF)
        return true;
    if ((cp & 0xFFFE) == 0xFFFE && cp <= 0x10FFFF)
        return true;
    return false;
}

// =============================================================================
// Extended Script Queries (script.h)
// =============================================================================

const char *decoder_get_script_description(decoder_script_t script) {
    return get_script_description(script);
}

bool decoder_is_valid_script(decoder_script_t script) {
    return is_valid_script(script);
}

decoder_script_family_t decoder_get_script_family(decoder_script_t script) {
    return get_script_family(script);
}

const char *decoder_get_script_family_name(uint32_t cp) {
    return get_script_family_name(get_script_family(get_script(cp)));
}

// Script-specific character checks
bool decoder_is_latin(uint32_t cp) {
    return is_latin_character(cp);
}

bool decoder_is_cyrillic(uint32_t cp) {
    return is_cyrillic_character(cp);
}

bool decoder_is_greek(uint32_t cp) {
    return is_greek_character(cp);
}

bool decoder_is_arabic(uint32_t cp) {
    return is_arabic_character(cp);
}

bool decoder_is_hebrew(uint32_t cp) {
    return is_hebrew_character(cp);
}

bool decoder_is_devanagari(uint32_t cp) {
    return is_devanagari_character(cp);
}

bool decoder_is_thai(uint32_t cp) {
    return is_thai_character(cp);
}

bool decoder_is_cjk(uint32_t cp) {
    return is_cjk_character(cp);
}

bool decoder_is_hangul(uint32_t cp) {
    return is_hangul_character(cp);
}

bool decoder_is_hiragana(uint32_t cp) {
    return is_hiragana_character(cp);
}

bool decoder_is_katakana(uint32_t cp) {
    return is_katakana_character(cp);
}

// Multi-script string analysis
decoder_script_t decoder_get_primary_script(const uint32_t *str, size_t len) {
    return get_primary_script(str, len);
}

size_t decoder_count_scripts(const uint32_t *str, size_t len) {
    return count_scripts(str, len);
}

bool decoder_is_mixed_script(const uint32_t *str, size_t len) {
    return is_mixed_script(str, len);
}

// =============================================================================
// Batch Classification (for BPE pre-tokenization)
// =============================================================================

/**
 * Classify a single codepoint into a CharClass value.
 * Must match the JS PreTokenizer's CharClass enum exactly.
 */
static inline uint8_t classify_codepoint(uint32_t cp) {
    // Newlines first (specific codepoints)
    if (cp == 0x0A || cp == 0x0D || cp == 0x0085 || cp == 0x2028 || cp == 0x2029) {
        return DECODER_CHARCLASS_NEWLINE;
    }

    decoder_category_t cat = decoder_get_category(cp);

    // Letter (Lu|Ll|Lt|Lm|Lo) + Mark (Mn|Mc|Me) — marks stay with letters
    if ((cat >= DECODER_CATEGORY_UPPERCASE_LETTER && cat <= DECODER_CATEGORY_OTHER_LETTER) ||
        (cat >= DECODER_CATEGORY_NONSPACING_MARK && cat <= DECODER_CATEGORY_ENCLOSING_MARK)) {
        return DECODER_CHARCLASS_LETTER;
    }

    // Digit/Number (Nd|Nl|No)
    if (cat >= DECODER_CATEGORY_DECIMAL_NUMBER && cat <= DECODER_CATEGORY_OTHER_NUMBER) {
        return DECODER_CHARCLASS_DIGIT;
    }

    // Whitespace — same logic as decoder_is_whitespace()
    if (cat == DECODER_CATEGORY_SPACE_SEPARATOR || cat == DECODER_CATEGORY_LINE_SEPARATOR ||
        cat == DECODER_CATEGORY_PARAGRAPH_SEPARATOR) {
        return DECODER_CHARCLASS_WHITESPACE;
    }
    if (cp >= 0x0009 && cp <= 0x000D)
        return DECODER_CHARCLASS_WHITESPACE;
    if (cp == 0x00A0)
        return DECODER_CHARCLASS_WHITESPACE;

    // Punctuation (Pc|Pd|Ps|Pe|Pi|Pf|Po)
    if (cat >= DECODER_CATEGORY_CONNECTOR_PUNCTUATION &&
        cat <= DECODER_CATEGORY_OTHER_PUNCTUATION) {
        return DECODER_CHARCLASS_PUNCTUATION;
    }

    // Symbol (Sm|Sc|Sk|So)
    if (cat >= DECODER_CATEGORY_MATH_SYMBOL && cat <= DECODER_CATEGORY_OTHER_SYMBOL) {
        return DECODER_CHARCLASS_SYMBOL;
    }

    return DECODER_CHARCLASS_OTHER;
}

int decoder_classify_codepoints(const uint8_t *utf8, size_t utf8_len, uint8_t *classes_out,
                                size_t classes_cap, size_t *codepoint_count) {
    if (!utf8 || !classes_out || !codepoint_count)
        return DECODER_ERROR_INVALID_INPUT;

    if (utf8_len == 0) {
        *codepoint_count = 0;
        return DECODER_SUCCESS;
    }

    size_t input_pos = 0;
    size_t output_pos = 0;

    while (input_pos < utf8_len) {
        if (output_pos >= classes_cap) {
            return DECODER_ERROR_BUFFER_TOO_SMALL;
        }

        uint32_t cp;
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpointer-sign"
#endif
        utf_result_t result = utf8_decode((const char *)(utf8 + input_pos), utf8_len - input_pos, &cp);
#ifdef __clang__
#pragma clang diagnostic pop
#endif

        if (result != UTF_OK) {
            return DECODER_ERROR_INVALID_UTF8;
        }

        classes_out[output_pos++] = classify_codepoint(cp);
        input_pos += (cp <= 0x7F) ? 1 : (cp <= 0x7FF) ? 2 : (cp <= 0xFFFF) ? 3 : 4;
    }

    *codepoint_count = output_pos;
    return DECODER_SUCCESS;
}
