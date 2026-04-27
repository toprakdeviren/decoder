#ifndef TYPES_PROPERTIES_H
#define TYPES_PROPERTIES_H

/*
 * Internal compatibility layer for property, script, and metadata types.
 * Public APIs expose `decoder_*` enums; this header provides stable aliases
 * used by the generated tables and internal algorithms.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Dependencies: line_break_t, word_break_t from text.h
#include "text.h"

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Unicode Script Types (compatibility layer)
// =============================================================================

// Script definitions (public enum lives in include/script.h)
#include "script.h"

// Mapping Legacy/Internal Types to Public API
#define SCRIPT_UNKNOWN DECODER_SCRIPT_UNKNOWN
#define SCRIPT_COMMON DECODER_SCRIPT_COMMON
#define SCRIPT_INHERITED DECODER_SCRIPT_INHERITED
#define SCRIPT_LATIN DECODER_SCRIPT_LATIN
#define SCRIPT_GREEK DECODER_SCRIPT_GREEK
#define SCRIPT_CYRILLIC DECODER_SCRIPT_CYRILLIC
#define SCRIPT_ARMENIAN DECODER_SCRIPT_ARMENIAN
#define SCRIPT_HEBREW DECODER_SCRIPT_HEBREW
#define SCRIPT_ARABIC DECODER_SCRIPT_ARABIC
#define SCRIPT_SYRIAC DECODER_SCRIPT_SYRIAC
#define SCRIPT_THAANA DECODER_SCRIPT_THAANA
#define SCRIPT_DEVANAGARI DECODER_SCRIPT_DEVANAGARI
#define SCRIPT_BENGALI DECODER_SCRIPT_BENGALI
#define SCRIPT_GURMUKHI DECODER_SCRIPT_GURMUKHI
#define SCRIPT_GUJARATI DECODER_SCRIPT_GUJARATI
#define SCRIPT_ORIYA DECODER_SCRIPT_ORIYA
#define SCRIPT_TAMIL DECODER_SCRIPT_TAMIL
#define SCRIPT_TELUGU DECODER_SCRIPT_TELUGU
#define SCRIPT_KANNADA DECODER_SCRIPT_KANNADA
#define SCRIPT_MALAYALAM DECODER_SCRIPT_MALAYALAM
#define SCRIPT_SINHALA DECODER_SCRIPT_SINHALA
#define SCRIPT_THAI DECODER_SCRIPT_THAI
#define SCRIPT_LAO DECODER_SCRIPT_LAO
#define SCRIPT_TIBETAN DECODER_SCRIPT_TIBETAN
#define SCRIPT_MYANMAR DECODER_SCRIPT_MYANMAR
#define SCRIPT_GEORGIAN DECODER_SCRIPT_GEORGIAN
#define SCRIPT_HANGUL DECODER_SCRIPT_HANGUL
#define SCRIPT_ETHIOPIC DECODER_SCRIPT_ETHIOPIC
#define SCRIPT_CHEROKEE DECODER_SCRIPT_CHEROKEE
#define SCRIPT_CANADIAN_ABORIGINAL DECODER_SCRIPT_CANADIAN_ABORIGINAL
#define SCRIPT_OGHAM DECODER_SCRIPT_OGHAM
#define SCRIPT_RUNIC DECODER_SCRIPT_RUNIC
#define SCRIPT_KHMER DECODER_SCRIPT_KHMER
#define SCRIPT_MONGOLIAN DECODER_SCRIPT_MONGOLIAN
#define SCRIPT_HIRAGANA DECODER_SCRIPT_HIRAGANA
#define SCRIPT_KATAKANA DECODER_SCRIPT_KATAKANA
#define SCRIPT_BOPOMOFO DECODER_SCRIPT_BOPOMOFO
#define SCRIPT_HAN DECODER_SCRIPT_HAN
#define SCRIPT_YI DECODER_SCRIPT_YI
#define SCRIPT_OLD_ITALIC DECODER_SCRIPT_OLD_ITALIC
#define SCRIPT_GOTHIC DECODER_SCRIPT_GOTHIC
#define SCRIPT_DESERET DECODER_SCRIPT_DESERET
#define SCRIPT_TAGALOG DECODER_SCRIPT_TAGALOG
#define SCRIPT_HANUNOO DECODER_SCRIPT_HANUNOO
#define SCRIPT_BUHID DECODER_SCRIPT_BUHID
#define SCRIPT_TAGBANWA DECODER_SCRIPT_TAGBANWA
#define SCRIPT_LIMBU DECODER_SCRIPT_LIMBU
#define SCRIPT_TAI_LE DECODER_SCRIPT_TAI_LE
#define SCRIPT_LINEAR_B DECODER_SCRIPT_LINEAR_B
#define SCRIPT_UGARITIC DECODER_SCRIPT_UGARITIC
#define SCRIPT_SHAVIAN DECODER_SCRIPT_SHAVIAN
#define SCRIPT_OSMANYA DECODER_SCRIPT_OSMANYA
#define SCRIPT_CYPRIOT DECODER_SCRIPT_CYPRIOT
#define SCRIPT_BRAILLE DECODER_SCRIPT_BRAILLE
#define SCRIPT_BUGINESE DECODER_SCRIPT_BUGINESE
#define SCRIPT_COPTIC DECODER_SCRIPT_COPTIC
#define SCRIPT_NEW_TAI_LUE DECODER_SCRIPT_NEW_TAI_LUE
#define SCRIPT_GLAGOLITIC DECODER_SCRIPT_GLAGOLITIC
#define SCRIPT_TIFINAGH DECODER_SCRIPT_TIFINAGH
#define SCRIPT_SYLOTI_NAGRI DECODER_SCRIPT_SYLOTI_NAGRI
#define SCRIPT_OLD_PERSIAN DECODER_SCRIPT_OLD_PERSIAN
#define SCRIPT_KHAROSHTHI DECODER_SCRIPT_KHAROSHTHI
#define SCRIPT_BALINESE DECODER_SCRIPT_BALINESE
#define SCRIPT_CUNEIFORM DECODER_SCRIPT_CUNEIFORM
#define SCRIPT_PHOENICIAN DECODER_SCRIPT_PHOENICIAN
#define SCRIPT_PHAGS_PA DECODER_SCRIPT_PHAGS_PA
#define SCRIPT_NKO DECODER_SCRIPT_NKO
#define SCRIPT_SUNDANESE DECODER_SCRIPT_SUNDANESE
#define SCRIPT_LEPCHA DECODER_SCRIPT_LEPCHA
#define SCRIPT_OL_CHIKI DECODER_SCRIPT_OL_CHIKI
#define SCRIPT_VAI DECODER_SCRIPT_VAI
#define SCRIPT_SAURASHTRA DECODER_SCRIPT_SAURASHTRA
#define SCRIPT_KAYAH_LI DECODER_SCRIPT_KAYAH_LI
#define SCRIPT_REJANG DECODER_SCRIPT_REJANG
#define SCRIPT_LYCIAN DECODER_SCRIPT_LYCIAN
#define SCRIPT_CARIAN DECODER_SCRIPT_CARIAN
#define SCRIPT_LYDIAN DECODER_SCRIPT_LYDIAN
#define SCRIPT_CHAM DECODER_SCRIPT_CHAM
#define SCRIPT_TAI_THAM DECODER_SCRIPT_TAI_THAM
#define SCRIPT_TAI_VIET DECODER_SCRIPT_TAI_VIET
#define SCRIPT_AVESTAN DECODER_SCRIPT_AVESTAN
#define SCRIPT_EGYPTIAN_HIEROGLYPHS DECODER_SCRIPT_EGYPTIAN_HIEROGLYPHS
#define SCRIPT_SAMARITAN DECODER_SCRIPT_SAMARITAN
#define SCRIPT_LISU DECODER_SCRIPT_LISU
#define SCRIPT_BAMUM DECODER_SCRIPT_BAMUM
#define SCRIPT_JAVANESE DECODER_SCRIPT_JAVANESE
#define SCRIPT_MEETEI_MAYEK DECODER_SCRIPT_MEETEI_MAYEK
#define SCRIPT_IMPERIAL_ARAMAIC DECODER_SCRIPT_IMPERIAL_ARAMAIC
#define SCRIPT_OLD_SOUTH_ARABIAN DECODER_SCRIPT_OLD_SOUTH_ARABIAN
#define SCRIPT_INSCRIPTIONAL_PARTHIAN DECODER_SCRIPT_INSCRIPTIONAL_PARTHIAN
#define SCRIPT_INSCRIPTIONAL_PAHLAVI DECODER_SCRIPT_INSCRIPTIONAL_PAHLAVI
#define SCRIPT_OLD_TURKIC DECODER_SCRIPT_OLD_TURKIC
#define SCRIPT_KAITHI DECODER_SCRIPT_KAITHI
#define SCRIPT_BATAK DECODER_SCRIPT_BATAK
#define SCRIPT_BRAHMI DECODER_SCRIPT_BRAHMI
#define SCRIPT_MANDAIC DECODER_SCRIPT_MANDAIC
#define SCRIPT_CHAKMA DECODER_SCRIPT_CHAKMA
#define SCRIPT_MEROITIC_CURSIVE DECODER_SCRIPT_MEROITIC_CURSIVE
#define SCRIPT_MEROITIC_HIEROGLYPHS DECODER_SCRIPT_MEROITIC_HIEROGLYPHS
#define SCRIPT_MIAO DECODER_SCRIPT_MIAO
#define SCRIPT_SHARADA DECODER_SCRIPT_SHARADA
#define SCRIPT_SORA_SOMPENG DECODER_SCRIPT_SORA_SOMPENG
#define SCRIPT_TAKRI DECODER_SCRIPT_TAKRI
#define SCRIPT_CAUCASIAN_ALBANIAN DECODER_SCRIPT_CAUCASIAN_ALBANIAN
#define SCRIPT_BASSA_VAH DECODER_SCRIPT_BASSA_VAH
#define SCRIPT_DUPLOYAN DECODER_SCRIPT_DUPLOYAN
#define SCRIPT_ELBASAN DECODER_SCRIPT_ELBASAN
#define SCRIPT_GRANTHA DECODER_SCRIPT_GRANTHA
#define SCRIPT_KHOJKI DECODER_SCRIPT_KHOJKI
#define SCRIPT_KHUDAWADI DECODER_SCRIPT_KHUDAWADI
#define SCRIPT_LINEAR_A DECODER_SCRIPT_LINEAR_A
#define SCRIPT_MAHAJANI DECODER_SCRIPT_MAHAJANI
#define SCRIPT_MANICHAEAN DECODER_SCRIPT_MANICHAEAN
#define SCRIPT_MENDE_KIKAKUI DECODER_SCRIPT_MENDE_KIKAKUI
#define SCRIPT_MODI DECODER_SCRIPT_MODI
#define SCRIPT_MRO DECODER_SCRIPT_MRO
#define SCRIPT_NABATAEAN DECODER_SCRIPT_NABATAEAN
#define SCRIPT_OLD_NORTH_ARABIAN DECODER_SCRIPT_OLD_NORTH_ARABIAN
#define SCRIPT_OLD_PERMIC DECODER_SCRIPT_OLD_PERMIC
#define SCRIPT_PAHAWH_HMONG DECODER_SCRIPT_PAHAWH_HMONG
#define SCRIPT_PALMYRENE DECODER_SCRIPT_PALMYRENE
#define SCRIPT_PAU_CIN_HAU DECODER_SCRIPT_PAU_CIN_HAU
#define SCRIPT_PSALTER_PAHLAVI DECODER_SCRIPT_PSALTER_PAHLAVI
#define SCRIPT_SIDDHAM DECODER_SCRIPT_SIDDHAM
#define SCRIPT_TIRHUTA DECODER_SCRIPT_TIRHUTA
#define SCRIPT_WARANG_CITI DECODER_SCRIPT_WARANG_CITI
#define SCRIPT_AHOM DECODER_SCRIPT_AHOM
#define SCRIPT_ANATOLIAN_HIEROGLYPHS DECODER_SCRIPT_ANATOLIAN_HIEROGLYPHS
#define SCRIPT_HATRAN DECODER_SCRIPT_HATRAN
#define SCRIPT_MULTANI DECODER_SCRIPT_MULTANI
#define SCRIPT_OLD_HUNGARIAN DECODER_SCRIPT_OLD_HUNGARIAN
#define SCRIPT_SIGNWRITING DECODER_SCRIPT_SIGNWRITING
#define SCRIPT_ADLAM DECODER_SCRIPT_ADLAM
#define SCRIPT_BHAIKSUKI DECODER_SCRIPT_BHAIKSUKI
#define SCRIPT_MARCHEN DECODER_SCRIPT_MARCHEN
#define SCRIPT_NEWA DECODER_SCRIPT_NEWA
#define SCRIPT_OSAGE DECODER_SCRIPT_OSAGE
#define SCRIPT_TANGUT DECODER_SCRIPT_TANGUT
#define SCRIPT_MASARAM_GONDI DECODER_SCRIPT_MASARAM_GONDI
#define SCRIPT_NUSHU DECODER_SCRIPT_NUSHU
#define SCRIPT_SOYOMBO DECODER_SCRIPT_SOYOMBO
#define SCRIPT_ZANABAZAR_SQUARE DECODER_SCRIPT_ZANABAZAR_SQUARE
#define SCRIPT_DOGRA DECODER_SCRIPT_DOGRA
#define SCRIPT_GUNJALA_GONDI DECODER_SCRIPT_GUNJALA_GONDI
#define SCRIPT_HANIFI_ROHINGYA DECODER_SCRIPT_HANIFI_ROHINGYA
#define SCRIPT_MAKASAR DECODER_SCRIPT_MAKASAR
#define SCRIPT_MEDEFAIDRIN DECODER_SCRIPT_MEDEFAIDRIN
#define SCRIPT_OLD_SOGDIAN DECODER_SCRIPT_OLD_SOGDIAN
#define SCRIPT_SOGDIAN DECODER_SCRIPT_SOGDIAN
#define SCRIPT_ELYMAIC DECODER_SCRIPT_ELYMAIC
#define SCRIPT_NANDINAGARI DECODER_SCRIPT_NANDINAGARI
#define SCRIPT_NYIAKENG_PUACHUE_HMONG DECODER_SCRIPT_NYIAKENG_PUACHUE_HMONG
#define SCRIPT_WANCHO DECODER_SCRIPT_WANCHO
#define SCRIPT_CHORASMIAN DECODER_SCRIPT_CHORASMIAN
#define SCRIPT_DIVES_AKURU DECODER_SCRIPT_DIVES_AKURU
#define SCRIPT_KHITAN_SMALL_SCRIPT DECODER_SCRIPT_KHITAN_SMALL_SCRIPT
#define SCRIPT_YEZIDI DECODER_SCRIPT_YEZIDI
#define SCRIPT_CYPRO_MINOAN DECODER_SCRIPT_CYPRO_MINOAN
#define SCRIPT_OLD_UYGHUR DECODER_SCRIPT_OLD_UYGHUR
#define SCRIPT_TANGSA DECODER_SCRIPT_TANGSA
#define SCRIPT_TOTO DECODER_SCRIPT_TOTO
#define SCRIPT_VITHKUQI DECODER_SCRIPT_VITHKUQI
#define SCRIPT_KATAKANA_OR_HIRAGANA DECODER_SCRIPT_KATAKANA_OR_HIRAGANA
#define SCRIPT_KAWI DECODER_SCRIPT_KAWI
#define SCRIPT_NAG_MUNDARI DECODER_SCRIPT_NAG_MUNDARI
#define SCRIPT_OL_ONAL DECODER_SCRIPT_OL_ONAL
#define SCRIPT_TITUS DECODER_SCRIPT_TITUS
#define SCRIPT_TOLONG_SIKI DECODER_SCRIPT_TOLONG_SIKI
#define SCRIPT_SUNUWAR DECODER_SCRIPT_SUNUWAR
#define SCRIPT_TODHRI DECODER_SCRIPT_TODHRI
#define SCRIPT_ARA_NAUZ DECODER_SCRIPT_ARA_NAUZ
#define SCRIPT_GARAY DECODER_SCRIPT_GARAY
#define SCRIPT_GURUNG_KHEMA DECODER_SCRIPT_GURUNG_KHEMA
#define SCRIPT_KIRAT_RAI DECODER_SCRIPT_KIRAT_RAI
#define SCRIPT_ONEY DECODER_SCRIPT_ONEY
#define SCRIPT_TULU_TIGALARI DECODER_SCRIPT_TULU_TIGALARI
#define SCRIPT_SIDETIC DECODER_SCRIPT_SIDETIC

#define SCRIPT_PUNJABI DECODER_SCRIPT_GURMUKHI
#define SCRIPT_MUSICAL DECODER_SCRIPT_UNKNOWN
#define SCRIPT_SHORTHAND DECODER_SCRIPT_UNKNOWN
#define SCRIPT_PRIVATE_USE DECODER_SCRIPT_UNKNOWN
#define SCRIPT_CYPRIOT_SYLLABARY DECODER_SCRIPT_CYPRIOT
#define SCRIPT_CYPRIOT_MINOAN DECODER_SCRIPT_CYPRO_MINOAN
#define SCRIPT_EMOJI DECODER_SCRIPT_UNKNOWN
#define SCRIPT_MUSICAL_SYMBOLS DECODER_SCRIPT_UNKNOWN
#define SCRIPT_VARIATION_SELECTORS DECODER_SCRIPT_INHERITED

#define SCRIPT_COUNT DECODER_SCRIPT_COUNT

typedef decoder_script_t script_t;

// =============================================================================
// General Category — auto-generated from UnicodeData.txt
// =============================================================================

#include "general_category_enum.h"

// Numeric property types
typedef enum {
    NUMERIC_TYPE_NONE = 0,
    NUMERIC_TYPE_DECIMAL,
    NUMERIC_TYPE_DIGIT,
    NUMERIC_TYPE_NUMERIC
} numeric_type_t;

// Codepoint range structure
typedef struct {
    uint32_t start;
    uint32_t end;
} codepoint_range_t;

// Script definition structure
typedef struct {
    const char *name;
    script_t id;
    uint32_t start;
    uint32_t end;
    const codepoint_range_t *consonant_ranges;
    size_t consonant_count;
    const codepoint_range_t *vowel_ranges;
    size_t vowel_count;
    const codepoint_range_t *digit_ranges;
    size_t digit_count;
    const codepoint_range_t *punctuation_ranges;
    size_t punctuation_count;
    const codepoint_range_t *syllable_ranges;
    size_t syllable_count;
    const codepoint_range_t *ligature_ranges;
    size_t ligature_count;
    const codepoint_range_t *combining_mark_ranges;
    size_t combining_mark_count;
    const codepoint_range_t *symbol_ranges;
    size_t symbol_count;
} script_definition_t;

// =============================================================================
// Character Properties Structs
// =============================================================================

// Character properties structure
typedef struct {
    uint32_t codepoint;
    general_category_t general_category;
    numeric_type_t numeric_type;
    double numeric_value;
    line_break_t line_break;
    word_break_t word_break;
    bool has_numeric_value;
    bool is_alphabetic;
    bool is_ideographic;
    bool is_whitespace;
    bool is_control;
    bool is_format;
    bool is_surrogate;
    bool is_private_use;
    bool is_noncharacter;
    const char *category_name;
    const char *script_name;
    const char *character_name;
} character_properties_t;

// Extended character properties
typedef struct {
    uint32_t codepoint;
    bool is_emoji;
    bool is_emoji_presentation;
    bool is_emoji_modifier;
    bool is_emoji_modifier_base;
    bool is_emoji_component;
    bool is_extended_pictographic;
    bool is_ideographic;
    bool is_unified_ideograph;
    bool is_math_symbol;
    bool is_currency_symbol;
    bool is_arrow_symbol;
    bool is_geometric_symbol;
    bool is_miscellaneous_symbol;
    bool is_dingbat;
    bool is_braille_pattern;
    bool is_musical_symbol;
    bool is_ancient_symbol;
    bool is_private_use;
    bool is_surrogate;
    bool is_noncharacter;
    bool is_control;
    bool is_format;
    bool is_whitespace;
    bool is_alphabetic;
    bool is_numeric;
    bool is_punctuation;
    bool is_symbol;
    bool is_separator;
    bool is_other;
    const char *script_name;
    const char *category_name;
    const char *character_name;
    double numeric_value;
    bool has_numeric_value;
} extended_properties_t;

// Character name types
typedef enum {
    NAME_OFFICIAL = 0,      // Official Unicode name
    NAME_ALIAS = 1,         // Alias name
    NAME_ABBREVIATION = 2,  // Abbreviation
    NAME_CORRECTION = 3,    // Corrected name
    NAME_CONTROL = 4,       // Control character name
    NAME_ALTERNATE = 5      // Alternate name
} name_type_t;

// Character name structure
typedef struct {
    uint32_t code_point;
    const char *name;
    name_type_t type;
} character_name_t;

// Character name properties
typedef struct {
    uint32_t code_point;
    const char *name;
    bool is_named;
    bool is_control;
    bool is_private_use;
} name_property_t;

// Property range structure
typedef struct {
    uint32_t start;
    uint32_t end;
    uint32_t value;
} prop_range_t;

// Property alias structure
typedef struct {
    const char *alias;
    const char *canonical_name;
    const char *category;
} property_alias_t;

// Property value alias structure
typedef struct {
    const char *property_name;
    const char *value_alias;
    const char *canonical_value;
    const char *category;
} property_value_alias_t;

// Data-layer headers (auto-generated extern declarations)
#include "lut_general_category.h"
#include "lut_uts51_emoji.h"

#ifdef __cplusplus
}
#endif

#endif /* TYPES_PROPERTIES_H */
