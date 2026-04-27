/**
 * @file metadata.c
 * @brief Script metadata, names, descriptions, and validation helpers.
 */

#include "scripts_internal.h"

script_info_t get_script_info(uint32_t cp) {
    script_info_t info = {0};
    info.codepoint = cp;
    info.script = get_script(cp);
    info.script_name = get_script_name(info.script);
    info.description = get_script_description(info.script);

    switch (info.script) {
        case SCRIPT_COMMON:
        case SCRIPT_INHERITED:
        case SCRIPT_UNKNOWN:
            info.is_historical = false;
            info.is_alphabetic = false;
            break;
        case SCRIPT_ARABIC:
        case SCRIPT_HEBREW:
        case SCRIPT_SYRIAC:
        case SCRIPT_MANDAIC:
        case SCRIPT_YEZIDI:
            info.is_bidirectional = true;
            info.is_right_to_left = true;
            info.has_joining_behavior = true;
            info.is_alphabetic = true;
            break;
        case SCRIPT_LATIN:
        case SCRIPT_GREEK:
        case SCRIPT_CYRILLIC:
        case SCRIPT_ARMENIAN:
        case SCRIPT_GEORGIAN:
            info.has_case_mapping = true;
            info.is_alphabetic = true;
            break;
        case SCRIPT_HANGUL:
        case SCRIPT_HIRAGANA:
        case SCRIPT_KATAKANA:
            info.is_syllabic = true;
            info.is_alphabetic = true;
            break;
        case SCRIPT_HAN:
            info.is_alphabetic = true;
            break;
        case SCRIPT_BRAHMI:
        case SCRIPT_KHAROSHTHI:
        case SCRIPT_SIDDHAM:
            info.is_historical = true;
            info.is_alphabetic = true;
            break;
        default:
            info.is_alphabetic = true;
            break;
    }

    return info;
}

const char *get_script_name(decoder_script_t script) {
    if (script >= 0 && (size_t)script < script_names_count) {
        return script_names[script];
    }
    return "Unknown";
}

const char *get_script_description(decoder_script_t script) {
    if (script >= 0 && (size_t)script < script_descriptions_count) {
        return script_descriptions[script];
    }
    return "Unknown script";
}

bool is_valid_script(decoder_script_t script) {
    return script >= 0 && script < SCRIPT_COUNT;
}

bool is_implicit_script(decoder_script_t script) {
    return script == SCRIPT_COMMON || script == SCRIPT_INHERITED || script == SCRIPT_UNKNOWN;
}

/*
 * Map each Unicode 17.0 script to a broad regional/cultural family.
 *
 * The taxonomy is informal (Unicode does not standardise it). Choices use
 * cultural-region heuristics: e.g. Cherokee/Canadian Aboriginal Syllabics →
 * American; Tibetan and Mongolian → East Asian (Buddhist/Inner Asian sphere);
 * Hanifi Rohingya → South Asian (region of use, not script structure).
 * `decoder_script_family_t` documents the rationale.
 */
decoder_script_family_t get_script_family(decoder_script_t script) {
    switch (script) {
        case DECODER_SCRIPT_UNKNOWN:
            return DECODER_SCRIPT_FAMILY_UNKNOWN;

        case DECODER_SCRIPT_COMMON:
        case DECODER_SCRIPT_INHERITED:
            return DECODER_SCRIPT_FAMILY_COMMON;

        // ===== African =====
        case DECODER_SCRIPT_NKO:
        case DECODER_SCRIPT_TIFINAGH:
        case DECODER_SCRIPT_ADLAM:
        case DECODER_SCRIPT_BAMUM:
        case DECODER_SCRIPT_ETHIOPIC:
        case DECODER_SCRIPT_VAI:
        case DECODER_SCRIPT_BASSA_VAH:
        case DECODER_SCRIPT_MENDE_KIKAKUI:
        case DECODER_SCRIPT_MEDEFAIDRIN:
        case DECODER_SCRIPT_OSMANYA:
        case DECODER_SCRIPT_MEROITIC_CURSIVE:
        case DECODER_SCRIPT_MEROITIC_HIEROGLYPHS:
        case DECODER_SCRIPT_EGYPTIAN_HIEROGLYPHS:
        case DECODER_SCRIPT_GARAY:
        case DECODER_SCRIPT_BERIA_ERFE:
            return DECODER_SCRIPT_FAMILY_AFRICAN;

        // ===== American =====
        case DECODER_SCRIPT_CHEROKEE:
        case DECODER_SCRIPT_CANADIAN_ABORIGINAL:
        case DECODER_SCRIPT_OSAGE:
            return DECODER_SCRIPT_FAMILY_AMERICAN;

        // ===== East Asian =====
        case DECODER_SCRIPT_HAN:
        case DECODER_SCRIPT_HIRAGANA:
        case DECODER_SCRIPT_KATAKANA:
        case DECODER_SCRIPT_KATAKANA_OR_HIRAGANA:
        case DECODER_SCRIPT_HANGUL:
        case DECODER_SCRIPT_BOPOMOFO:
        case DECODER_SCRIPT_YI:
        case DECODER_SCRIPT_LISU:
        case DECODER_SCRIPT_TANGUT:
        case DECODER_SCRIPT_KHITAN_SMALL_SCRIPT:
        case DECODER_SCRIPT_NUSHU:
        case DECODER_SCRIPT_MIAO:
        case DECODER_SCRIPT_PHAGS_PA:
        case DECODER_SCRIPT_MONGOLIAN:
            return DECODER_SCRIPT_FAMILY_EAST_ASIAN;

        // ===== European =====
        case DECODER_SCRIPT_LATIN:
        case DECODER_SCRIPT_GREEK:
        case DECODER_SCRIPT_CYRILLIC:
        case DECODER_SCRIPT_ARMENIAN:
        case DECODER_SCRIPT_GEORGIAN:
        case DECODER_SCRIPT_COPTIC:
        case DECODER_SCRIPT_GLAGOLITIC:
        case DECODER_SCRIPT_RUNIC:
        case DECODER_SCRIPT_OGHAM:
        case DECODER_SCRIPT_OLD_ITALIC:
        case DECODER_SCRIPT_GOTHIC:
        case DECODER_SCRIPT_DESERET:
        case DECODER_SCRIPT_SHAVIAN:
        case DECODER_SCRIPT_OLD_HUNGARIAN:
        case DECODER_SCRIPT_OLD_PERMIC:
        case DECODER_SCRIPT_CAUCASIAN_ALBANIAN:
        case DECODER_SCRIPT_ELBASAN:
        case DECODER_SCRIPT_VITHKUQI:
        case DECODER_SCRIPT_LINEAR_A:
        case DECODER_SCRIPT_LINEAR_B:
        case DECODER_SCRIPT_CYPRIOT:
        case DECODER_SCRIPT_CYPRO_MINOAN:
        case DECODER_SCRIPT_TODHRI:
            return DECODER_SCRIPT_FAMILY_EUROPEAN;

        // ===== Middle Eastern =====
        case DECODER_SCRIPT_HEBREW:
        case DECODER_SCRIPT_ARABIC:
        case DECODER_SCRIPT_SYRIAC:
        case DECODER_SCRIPT_THAANA:
        case DECODER_SCRIPT_MANDAIC:
        case DECODER_SCRIPT_SAMARITAN:
        case DECODER_SCRIPT_PHOENICIAN:
        case DECODER_SCRIPT_IMPERIAL_ARAMAIC:
        case DECODER_SCRIPT_NABATAEAN:
        case DECODER_SCRIPT_PALMYRENE:
        case DECODER_SCRIPT_HATRAN:
        case DECODER_SCRIPT_AVESTAN:
        case DECODER_SCRIPT_OLD_PERSIAN:
        case DECODER_SCRIPT_INSCRIPTIONAL_PAHLAVI:
        case DECODER_SCRIPT_INSCRIPTIONAL_PARTHIAN:
        case DECODER_SCRIPT_PSALTER_PAHLAVI:
        case DECODER_SCRIPT_MANICHAEAN:
        case DECODER_SCRIPT_OLD_NORTH_ARABIAN:
        case DECODER_SCRIPT_OLD_SOUTH_ARABIAN:
        case DECODER_SCRIPT_OLD_TURKIC:
        case DECODER_SCRIPT_OLD_SOGDIAN:
        case DECODER_SCRIPT_SOGDIAN:
        case DECODER_SCRIPT_OLD_UYGHUR:
        case DECODER_SCRIPT_CUNEIFORM:
        case DECODER_SCRIPT_UGARITIC:
        case DECODER_SCRIPT_ANATOLIAN_HIEROGLYPHS:
        case DECODER_SCRIPT_CARIAN:
        case DECODER_SCRIPT_LYCIAN:
        case DECODER_SCRIPT_LYDIAN:
        case DECODER_SCRIPT_SIDETIC:
        case DECODER_SCRIPT_YEZIDI:
        case DECODER_SCRIPT_ELYMAIC:
        case DECODER_SCRIPT_CHORASMIAN:
            return DECODER_SCRIPT_FAMILY_MIDDLE_EASTERN;

        // ===== South Asian (Brahmic + regional) =====
        case DECODER_SCRIPT_DEVANAGARI:
        case DECODER_SCRIPT_BENGALI:
        case DECODER_SCRIPT_GURMUKHI:
        case DECODER_SCRIPT_GUJARATI:
        case DECODER_SCRIPT_ORIYA:
        case DECODER_SCRIPT_TAMIL:
        case DECODER_SCRIPT_TELUGU:
        case DECODER_SCRIPT_KANNADA:
        case DECODER_SCRIPT_MALAYALAM:
        case DECODER_SCRIPT_SINHALA:
        case DECODER_SCRIPT_BRAHMI:
        case DECODER_SCRIPT_KHAROSHTHI:
        case DECODER_SCRIPT_SHARADA:
        case DECODER_SCRIPT_KHOJKI:
        case DECODER_SCRIPT_KHUDAWADI:
        case DECODER_SCRIPT_MAHAJANI:
        case DECODER_SCRIPT_TIRHUTA:
        case DECODER_SCRIPT_MODI:
        case DECODER_SCRIPT_TAKRI:
        case DECODER_SCRIPT_SIDDHAM:
        case DECODER_SCRIPT_GRANTHA:
        case DECODER_SCRIPT_NEWA:
        case DECODER_SCRIPT_BHAIKSUKI:
        case DECODER_SCRIPT_SOYOMBO:
        case DECODER_SCRIPT_ZANABAZAR_SQUARE:
        case DECODER_SCRIPT_DOGRA:
        case DECODER_SCRIPT_NANDINAGARI:
        case DECODER_SCRIPT_DIVES_AKURU:
        case DECODER_SCRIPT_TULU_TIGALARI:
        case DECODER_SCRIPT_SORA_SOMPENG:
        case DECODER_SCRIPT_PAU_CIN_HAU:
        case DECODER_SCRIPT_LIMBU:
        case DECODER_SCRIPT_LEPCHA:
        case DECODER_SCRIPT_OL_CHIKI:
        case DECODER_SCRIPT_SAURASHTRA:
        case DECODER_SCRIPT_SYLOTI_NAGRI:
        case DECODER_SCRIPT_CHAKMA:
        case DECODER_SCRIPT_MARCHEN:
        case DECODER_SCRIPT_MASARAM_GONDI:
        case DECODER_SCRIPT_GUNJALA_GONDI:
        case DECODER_SCRIPT_WARANG_CITI:
        case DECODER_SCRIPT_WANCHO:
        case DECODER_SCRIPT_MRO:
        case DECODER_SCRIPT_OL_ONAL:
        case DECODER_SCRIPT_GURUNG_KHEMA:
        case DECODER_SCRIPT_KIRAT_RAI:
        case DECODER_SCRIPT_SUNUWAR:
        case DECODER_SCRIPT_TOLONG_SIKI:
        case DECODER_SCRIPT_NAG_MUNDARI:
        case DECODER_SCRIPT_AHOM:
        case DECODER_SCRIPT_TANGSA:
        case DECODER_SCRIPT_TOTO:
        case DECODER_SCRIPT_KAITHI:
        case DECODER_SCRIPT_MULTANI:
        case DECODER_SCRIPT_MEETEI_MAYEK:
        case DECODER_SCRIPT_HANIFI_ROHINGYA:
            return DECODER_SCRIPT_FAMILY_SOUTH_ASIAN;

        // ===== Southeast Asian =====
        case DECODER_SCRIPT_THAI:
        case DECODER_SCRIPT_LAO:
        case DECODER_SCRIPT_KHMER:
        case DECODER_SCRIPT_MYANMAR:
        case DECODER_SCRIPT_TIBETAN:
        case DECODER_SCRIPT_BALINESE:
        case DECODER_SCRIPT_JAVANESE:
        case DECODER_SCRIPT_SUNDANESE:
        case DECODER_SCRIPT_BUGINESE:
        case DECODER_SCRIPT_BATAK:
        case DECODER_SCRIPT_CHAM:
        case DECODER_SCRIPT_REJANG:
        case DECODER_SCRIPT_MAKASAR:
        case DECODER_SCRIPT_TAGALOG:
        case DECODER_SCRIPT_HANUNOO:
        case DECODER_SCRIPT_BUHID:
        case DECODER_SCRIPT_TAGBANWA:
        case DECODER_SCRIPT_TAI_LE:
        case DECODER_SCRIPT_TAI_VIET:
        case DECODER_SCRIPT_TAI_THAM:
        case DECODER_SCRIPT_NEW_TAI_LUE:
        case DECODER_SCRIPT_TAI_YO:
        case DECODER_SCRIPT_KAYAH_LI:
        case DECODER_SCRIPT_KAWI:
        case DECODER_SCRIPT_PAHAWH_HMONG:
        case DECODER_SCRIPT_NYIAKENG_PUACHUE_HMONG:
            return DECODER_SCRIPT_FAMILY_SOUTHEAST_ASIAN;

        // ===== Symbols / shorthand =====
        case DECODER_SCRIPT_BRAILLE:
        case DECODER_SCRIPT_SIGNWRITING:
        case DECODER_SCRIPT_DUPLOYAN:
            return DECODER_SCRIPT_FAMILY_SYMBOLS;

        // Non-standard / draft / unrecognised script enum values fall through.
        case DECODER_SCRIPT_TITUS:
        case DECODER_SCRIPT_ONEY:
        case DECODER_SCRIPT_ARA_NAUZ:
        case DECODER_SCRIPT_COUNT:
            return DECODER_SCRIPT_FAMILY_UNKNOWN;
    }
    return DECODER_SCRIPT_FAMILY_UNKNOWN;
}

const char *get_script_family_name(decoder_script_family_t family) {
    switch (family) {
        case DECODER_SCRIPT_FAMILY_AFRICAN:          return "African";
        case DECODER_SCRIPT_FAMILY_AMERICAN:         return "American";
        case DECODER_SCRIPT_FAMILY_EAST_ASIAN:       return "East Asian";
        case DECODER_SCRIPT_FAMILY_EUROPEAN:         return "European";
        case DECODER_SCRIPT_FAMILY_MIDDLE_EASTERN:   return "Middle Eastern";
        case DECODER_SCRIPT_FAMILY_SOUTH_ASIAN:      return "South Asian";
        case DECODER_SCRIPT_FAMILY_SOUTHEAST_ASIAN:  return "Southeast Asian";
        case DECODER_SCRIPT_FAMILY_SYMBOLS:          return "Symbols";
        case DECODER_SCRIPT_FAMILY_COMMON:           return "Common";
        case DECODER_SCRIPT_FAMILY_UNKNOWN:
        case DECODER_SCRIPT_FAMILY_COUNT:
            break;
    }
    return "Unknown";
}
