#ifndef TYPES_MODULE_H
#define TYPES_MODULE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Dependencies: name_type_t from properties.h
#include "properties.h"

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Module & Lazy Loading State Types
// =============================================================================

// Module loading state enumeration
typedef enum {
    MODULE_NOT_LOADED = 0,
    MODULE_LOADING = 1,
    MODULE_LOADED = 2,
    MODULE_ERROR = -1
} module_state_enum_t;

// Individual module state
typedef struct {
    module_state_enum_t state;
    bool is_initialized;
    size_t memory_usage;
    const char *last_error;
} individual_module_state_t;

// Global module state structure
typedef struct {
    individual_module_state_t decoder_core;
    individual_module_state_t decoder_data;
    individual_module_state_t decoder_algorithms;
    individual_module_state_t decoder_normalization;
    individual_module_state_t decoder_collation;
    individual_module_state_t decoder_segmentation;
    individual_module_state_t decoder_bidirectional;
    individual_module_state_t decoder_case_mapping;
    individual_module_state_t decoder_scripts;
    individual_module_state_t decoder_emoji;
    individual_module_state_t decoder_security;
    bool scripts_loaded;
    bool normalization_loaded;
} module_state_t;

// Script loading state enumeration
typedef enum {
    SCRIPT_NOT_LOADED = 0,
    SCRIPT_LOADING = 1,
    SCRIPT_LOADED = 2,
    SCRIPT_ERROR = -1
} script_loading_state_enum_t;

// Individual script loading state
typedef struct {
    script_loading_state_enum_t state;
    bool is_initialized;
    size_t memory_usage;
    const char *last_error;
} individual_script_state_t;

// Global script loading state structure
typedef struct {
    individual_script_state_t latin;
    individual_script_state_t greek;
    individual_script_state_t cyrillic;
    individual_script_state_t arabic;
    individual_script_state_t hebrew;
    individual_script_state_t devanagari;
    individual_script_state_t bengali;
    individual_script_state_t gurmukhi;
    individual_script_state_t gujarati;
    individual_script_state_t oriya;
    individual_script_state_t tamil;
    individual_script_state_t telugu;
    individual_script_state_t kannada;
    individual_script_state_t malayalam;
    individual_script_state_t sinhala;
    individual_script_state_t thai;
    individual_script_state_t lao;
    individual_script_state_t tibetan;
    individual_script_state_t myanmar;
    individual_script_state_t georgian;
    individual_script_state_t hangul;
    individual_script_state_t hiragana;
    individual_script_state_t katakana;
    individual_script_state_t bopomofo;
    individual_script_state_t han;
    individual_script_state_t yi;
    individual_script_state_t lisu;
    individual_script_state_t vai;
    individual_script_state_t bamum;
    individual_script_state_t syloti_nagri;
    individual_script_state_t phags_pa;
    individual_script_state_t saurashtra;
    individual_script_state_t kayah_li;
    individual_script_state_t rejang;
    individual_script_state_t javanese;
    individual_script_state_t cham;
    individual_script_state_t tai_viet;
    individual_script_state_t meetei_mayek;
    individual_script_state_t chakma;
    individual_script_state_t sharada;
    individual_script_state_t takri;
    individual_script_state_t mende_kikakui;
    individual_script_state_t ahom;
    individual_script_state_t warang_citi;
    individual_script_state_t zanabazar_square;
    individual_script_state_t soyombo;
    individual_script_state_t pau_cin_hau;
    individual_script_state_t bhaiksuki;
    individual_script_state_t marchen;
    individual_script_state_t newa;
    individual_script_state_t osage;
    individual_script_state_t hanifi_rohingya;
    individual_script_state_t wancho;
    individual_script_state_t medefaidrin;
    individual_script_state_t tangsa;
    individual_script_state_t toto;
    individual_script_state_t nag_mundari;
    individual_script_state_t khitan_small_script;
    individual_script_state_t tangut;
    individual_script_state_t cypro_minoan;
    individual_script_state_t cuneiform;
    individual_script_state_t egyptian_hieroglyphs;
    individual_script_state_t anatolian_hieroglyphs;
    individual_script_state_t bamum_supplement;
    individual_script_state_t mro;
    individual_script_state_t bassa_vah;
    individual_script_state_t pahawh_hmong;
    individual_script_state_t pollard_phonetic;
    individual_script_state_t ideographic_symbols;
    individual_script_state_t tangut_components;
    individual_script_state_t kana_supplement;
    individual_script_state_t kana_extended_a;
    individual_script_state_t small_kana_extension;
    individual_script_state_t nushu;
    individual_script_state_t duployan;
    individual_script_state_t shorthand_format_controls;
    individual_script_state_t byzantine_musical_symbols;
    individual_script_state_t musical_symbols;
    individual_script_state_t ancient_greek_musical_notation;
    individual_script_state_t kaktovik_numerals;
    individual_script_state_t mayan_numerals;
    individual_script_state_t tai_xuan_jing_symbols;
    individual_script_state_t counting_rod_numerals;
    individual_script_state_t mathematical_alphanumeric_symbols;
    individual_script_state_t sutton_signwriting;
    individual_script_state_t latin_extended_g;
    individual_script_state_t glagolitic_supplement;
    individual_script_state_t cyrillic_extended_d;
    individual_script_state_t nandinagari;
    individual_script_state_t tamil_supplement;
    individual_script_state_t ethiopic_extended_b;
    individual_script_state_t adlam;
    individual_script_state_t indic_siyaq_numbers;
    individual_script_state_t ottoman_siyaq_numbers;
    individual_script_state_t arabic_mathematical_alphabetic_symbols;
    individual_script_state_t mahjong_tiles;
    individual_script_state_t domino_tiles;
    individual_script_state_t playing_cards;
    individual_script_state_t enclosed_alphanumeric_supplement;
    individual_script_state_t enclosed_ideographic_supplement;
    individual_script_state_t miscellaneous_symbols_and_pictographs;
    individual_script_state_t emoticons;
    individual_script_state_t ornamental_dingbats;
    individual_script_state_t transport_and_map_symbols;
    individual_script_state_t alchemical_symbols;
    individual_script_state_t geometric_shapes_extended;
    individual_script_state_t supplemental_arrows_c;
    individual_script_state_t supplemental_symbols_and_pictographs;
    individual_script_state_t chess_symbols;
    individual_script_state_t symbols_and_pictographs_extended_a;
    individual_script_state_t symbols_for_legacy_computing;
} script_loading_state_t;

// =============================================================================
// Utility Types
// =============================================================================

// Range structure for general use
typedef struct {
    uint32_t start;
    uint32_t end;
    uint8_t properties;
} range_t;

// Name result codes
typedef enum {
    NAME_OK = 0,
    NAME_NOT_FOUND = 1,
    NAME_INVALID_INPUT = -1,
    NAME_MEMORY_ERROR = -2,
    NAME_DATABASE_ERROR = -3
} name_result_t;

// Alias type enumeration
typedef enum {
    ALIAS_CORRECTION = 0,   // Corrected name
    ALIAS_CONTROL = 1,      // Control character name
    ALIAS_ALTERNATIVE = 2,  // Alternative name
    ALIAS_FIGMENT = 3,      // Name invented for control character
    ALIAS_ABBREVIATION = 4  // Common abbreviation
} alias_type_t;

// Name alias information
typedef struct {
    alias_type_t type;        // Type of alias
    const char *alias;        // The alias name
    const char *description;  // Description of alias type
} name_alias_t;

// Name entry (depends on name_type_t from properties.h)
typedef struct {
    uint32_t codepoint;
    const char *name;
    name_type_t type;
} name_entry_t;

// Character name entry (legacy compatibility)
typedef struct {
    uint32_t codepoint;
    const char *name;
    const char *alias;
} char_name_entry_t;

// Modifier letter info structure
typedef struct {
    uint32_t codepoint;
    uint8_t category;
    const char *name;
    const char *description;
    bool is_spacing;
    bool is_tone;
    bool is_ipa;
    bool is_transliteration;
    bool is_stress;
    bool is_length;
    const char *script;
} modifier_letter_info_t;

// Numeric result enumeration
typedef enum {
    NUMERIC_OK = 0,
    NUMERIC_NOT_FOUND = 1,
    NUMERIC_INVALID_INPUT = -1,
    NUMERIC_MEMORY_ERROR = -2
} numeric_result_t;

// Ideographic value structure
typedef struct {
    double value;
    bool is_fraction;
    uint32_t numerator;
    uint32_t denominator;
    const char *type;
} ideographic_value_t;

#ifdef __cplusplus
}
#endif

#endif /* TYPES_MODULE_H */
