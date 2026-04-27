/**
 * @file classification.c
 * @brief Script-family convenience predicates.
 */

#include "scripts_internal.h"

bool is_latin_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_LATIN;
}

bool is_cyrillic_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_CYRILLIC;
}

bool is_greek_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_GREEK;
}

bool is_arabic_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_ARABIC;
}

bool is_hebrew_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_HEBREW;
}

bool is_devanagari_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_DEVANAGARI;
}

bool is_thai_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_THAI;
}

bool is_cjk_character(uint32_t cp) {
    decoder_script_t script = get_script(cp);
    return script == SCRIPT_HAN || script == SCRIPT_HIRAGANA || script == SCRIPT_KATAKANA;
}

bool is_hangul_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_HANGUL;
}

bool is_hiragana_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_HIRAGANA;
}

bool is_katakana_character(uint32_t cp) {
    return get_script(cp) == SCRIPT_KATAKANA;
}
