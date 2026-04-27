/**
 * @file character_database.c
 * @brief UAX #44 character property lookups backed by generated LUT tables.
 *
 * This file is the logic layer for Unicode character property queries.
 * The generated LUTs provide the data; this translation unit provides the
 * small wrappers and convenience predicates used by the rest of the library.
 *
 * The implementation intentionally stays thin:
 * - range membership checks delegate to generated tables
 * - general category predicates are derived from a single category lookup
 * - block and script helpers expose stable public-facing names and indices
 *
 * The few non-LUT helpers here, such as numeric values and character names,
 * are deliberately conservative placeholders rather than a complete UCD clone.
 */

#include "character_database.h"
#include <stdio.h>
#include <string.h>
#include "decoder.h"
#include <ctype.h>
#include <stdlib.h>
#include "lut_uax24_blocks.h"
#include "lut_general_category.h"
#include "lut_uax44_age.h"
#include "lut_uax44_character_database.h"
#include "lut_uax44_indic.h"
#include "lut_uax44_names.h"
#include "lut_uax24_scripts.h"

#if defined(__GNUC__) || defined(__clang__)
#define CHARDB_MAYBE_UNUSED __attribute__((unused))
#else
#define CHARDB_MAYBE_UNUSED
#endif

static CHARDB_MAYBE_UNUSED bool is_valid_codepoint(uint32_t codepoint) {
    return codepoint <= 0x10FFFF;
}

static CHARDB_MAYBE_UNUSED bool is_valid_codepoint_range(uint32_t start, uint32_t end) {
    return start <= end && start <= 0x10FFFF && end <= 0x10FFFF;
}

/**
 * @brief Resolves the General_Category value for one code point.
 *
 * This is the shared internal lookup used by most category predicates below.
 * Unassigned code points fall back to `CATEGORY_OTHER_NOT_ASSIGNED`.
 *
 * @param cp Code point to classify.
 * @return Internal general category enum value.
 */
static inline general_category_t lookup_general_category(uint32_t cp) {
    uint32_t result;
    simd_bulk_range_lookup(&cp, &result, 1, general_category_ranges, general_category_ranges_count,
                           CATEGORY_OTHER_NOT_ASSIGNED);
    return (general_category_t)result;
}

/**
 * @brief Reports whether a code point falls in the UTF surrogate range.
 *
 * @param cp Code point to test.
 * @return `true` when `cp` is in U+D800..U+DFFF.
 */
bool is_surrogate(uint32_t cp) {
    uint32_t result;
    simd_bulk_range_lookup(&cp, &result, 1, character_surrogate_ranges,
                           character_surrogate_ranges_count, UINT32_MAX);
    return result != UINT32_MAX;
}

/**
 * @brief Reports whether a code point is in one of the Private Use Areas.
 *
 * @param cp Code point to test.
 * @return `true` when `cp` is private-use.
 */
bool is_private_use(uint32_t cp) {
    uint32_t result;
    simd_bulk_range_lookup(&cp, &result, 1, character_private_use_ranges,
                           character_private_use_ranges_count, UINT32_MAX);
    return result != UINT32_MAX;
}

/**
 * @brief Reports whether a code point is permanently reserved as a noncharacter.
 *
 * @param cp Code point to test.
 * @return `true` when `cp` is a Unicode noncharacter.
 */
bool is_noncharacter(uint32_t cp) {
    uint32_t result;
    simd_bulk_range_lookup(&cp, &result, 1, character_noncharacter_ranges,
                           character_noncharacter_ranges_count, UINT32_MAX);
    return result != UINT32_MAX;
}

static CHARDB_MAYBE_UNUSED bool is_assigned(uint32_t cp) {
    if (is_surrogate(cp) || is_private_use(cp) || is_noncharacter(cp)) {
        return false;
    }

    uint32_t result;
    simd_bulk_range_lookup(&cp, &result, 1, character_assigned_ranges,
                           character_assigned_ranges_count, UINT32_MAX);
    return result != UINT32_MAX;
}

/**
 * @brief Returns the code point's General_Category value.
 *
 * @param cp Code point to classify.
 * @return The internal `general_category_t` enum for `cp`.
 */
general_category_t get_general_category(uint32_t cp) {
    return lookup_general_category(cp);
}

/**
 * @brief Reports whether a code point is in any Unicode letter category.
 *
 * @param cp Code point to test.
 * @return `true` for `Lu`, `Ll`, `Lt`, `Lm`, and `Lo`.
 */
bool is_letter(uint32_t cp) {
    general_category_t gc = get_general_category(cp);
    return gc <= CATEGORY_LETTER_OTHER;
}

bool is_digit(uint32_t cp) {
    return get_general_category(cp) == CATEGORY_NUMBER_DECIMAL;
}

bool is_number(uint32_t cp) {
    general_category_t gc = get_general_category(cp);
    return gc >= CATEGORY_NUMBER_DECIMAL && gc <= CATEGORY_NUMBER_OTHER;
}

bool is_punctuation(uint32_t cp) {
    general_category_t gc = get_general_category(cp);
    return gc >= CATEGORY_PUNCTUATION_CONNECTOR && gc <= CATEGORY_PUNCTUATION_OTHER;
}

static CHARDB_MAYBE_UNUSED bool is_symbol(uint32_t cp) {
    general_category_t gc = get_general_category(cp);
    return gc >= CATEGORY_SYMBOL_MATH && gc <= CATEGORY_SYMBOL_OTHER;
}

static CHARDB_MAYBE_UNUSED bool is_mark(uint32_t cp) {
    general_category_t gc = get_general_category(cp);
    return gc >= CATEGORY_MARK_NONSPACING && gc <= CATEGORY_MARK_ENCLOSING;
}

static CHARDB_MAYBE_UNUSED bool is_separator(uint32_t cp) {
    general_category_t gc = get_general_category(cp);
    return gc >= CATEGORY_SEPARATOR_SPACE && gc <= CATEGORY_SEPARATOR_PARAGRAPH;
}

bool is_control(uint32_t cp) {
    return get_general_category(cp) == CATEGORY_OTHER_CONTROL;
}

bool is_format(uint32_t cp) {
    return get_general_category(cp) == CATEGORY_OTHER_FORMAT;
}

bool is_whitespace(uint32_t cp) {
    general_category_t gc = get_general_category(cp);
    return gc >= CATEGORY_SEPARATOR_SPACE && gc <= CATEGORY_SEPARATOR_PARAGRAPH;
}

static CHARDB_MAYBE_UNUSED bool is_space(uint32_t cp) {
    return get_general_category(cp) == CATEGORY_SEPARATOR_SPACE;
}

static CHARDB_MAYBE_UNUSED bool is_alphanumeric(uint32_t cp) {
    return is_alphabetic(cp) || is_number(cp);
}

bool is_alphabetic(uint32_t cp) {
    return get_general_category(cp) <= CATEGORY_LETTER_OTHER;
}

// =============================================================================
// NUMERIC PROPERTIES
// =============================================================================

static CHARDB_MAYBE_UNUSED bool is_numeric(uint32_t cp) {
    return is_number(cp);
}

/**
 * @brief Returns a numeric value for a small set of common decimal digits.
 *
 * This is a limited helper, not a full implementation of the Unicode
 * Numeric_Value property.
 *
 * @param cp Code point to inspect.
 * @return Decimal value for supported digits, or `-1.0` when unavailable.
 */
double get_numeric_value(uint32_t cp) {
    // Property-only implementation for common digits
    if (cp >= 0x30 && cp <= 0x39) {
        return cp - 0x30;  // ASCII digits
    }
    if (cp >= 0x0660 && cp <= 0x0669) return cp - 0x0660; // Arabic-Indic
    if (cp >= 0x06F0 && cp <= 0x06F9) return cp - 0x06F0; // Extended Arabic-Indic
    return -1.0;
}

/**
 * @brief Returns the integer digit value for common decimal digits.
 *
 * @param cp Code point to inspect.
 * @return Digit value for supported inputs, or `-1` when unavailable.
 */
int get_digit_value(uint32_t cp) {
    if (cp >= 0x30 && cp <= 0x39) {
        return cp - 0x30;  // ASCII digits
    }
    if (cp >= 0x0660 && cp <= 0x0669) return cp - 0x0660; // Arabic-Indic
    if (cp >= 0x06F0 && cp <= 0x06F9) return cp - 0x06F0; // Extended Arabic-Indic
    return -1;
}

// =============================================================================
// CHARACTER NAMES
// =============================================================================

// =============================================================================
// CHARACTER NAMES - Hangul algorithmic data (UCD Jamo.txt, Jamo_Short_Name)
// =============================================================================

#define HANGUL_S_BASE 0xAC00
#define HANGUL_L_COUNT 19
#define HANGUL_V_COUNT 21
#define HANGUL_T_COUNT 28
#define HANGUL_N_COUNT (HANGUL_V_COUNT * HANGUL_T_COUNT) // 588
#define HANGUL_S_COUNT (HANGUL_L_COUNT * HANGUL_N_COUNT) // 11172

static const char *const hangul_l_short[HANGUL_L_COUNT] = {
    "G", "GG", "N",  "D", "DD", "R", "M", "B", "BB", "S",
    "SS", "",  "J", "JJ", "C",  "K", "T", "P", "H"};
static const char *const hangul_v_short[HANGUL_V_COUNT] = {
    "A",  "AE",  "YA", "YAE", "EO", "E",   "YEO", "YE",  "O",  "WA", "WAE",
    "OE", "YO",  "U",  "WEO", "WE", "WI",  "YU",  "EU",  "YI", "I"};
static const char *const hangul_t_short[HANGUL_T_COUNT] = {
    "",   "G",  "GG", "GS", "N", "NJ", "NH", "D", "L",  "LG", "LM", "LB", "LS", "LT",
    "LP", "LH", "M",  "B",  "BS", "S", "SS", "NG", "J", "C",  "K",  "T",  "P",  "H"};

static int format_hangul_name(uint32_t cp, char *buffer, size_t capacity) {
    uint32_t n = cp - HANGUL_S_BASE;
    uint32_t l = n / HANGUL_N_COUNT;
    uint32_t v = (n % HANGUL_N_COUNT) / HANGUL_T_COUNT;
    uint32_t t = n % HANGUL_T_COUNT;
    return snprintf(buffer, capacity, "HANGUL SYLLABLE %s%s%s",
                    hangul_l_short[l], hangul_v_short[v], hangul_t_short[t]);
}

static int format_alg_name(uint32_t cp, uint32_t alg_id, char *buffer, size_t capacity) {
    const char *prefix = NULL;
    switch ((unicode_name_alg_t)alg_id) {
        case NAME_ALG_CJK_UNIFIED: prefix = "CJK UNIFIED IDEOGRAPH-"; break;
        case NAME_ALG_TANGUT:      prefix = "TANGUT IDEOGRAPH-"; break;
        case NAME_ALG_HANGUL:      return format_hangul_name(cp, buffer, capacity);
        default:                   return -1;
    }
    return snprintf(buffer, capacity, "%s%04X", prefix, cp);
}

static int compare_name_entry(const void *key, const void *elem) {
    uint32_t cp = *(const uint32_t *)key;
    const unicode_name_entry_t *e = (const unicode_name_entry_t *)elem;
    if (cp < e->cp) return -1;
    if (cp > e->cp) return 1;
    return 0;
}

/**
 * @brief Writes the Unicode character name for `cp` into `buffer`.
 *
 * Coverage:
 *   - explicit names from UnicodeData.txt
 *   - CJK Unified Ideograph and Tangut algorithmic ranges
 *   - Hangul syllables (computed from L/V/T jamo)
 *
 * @param cp Code point whose name is requested.
 * @param buffer Destination buffer for a NUL-terminated string.
 * @param capacity Size of `buffer` in bytes.
 * @return `DECODER_SUCCESS` on success, `DECODER_ERROR_BUFFER_TOO_SMALL` if the
 *         buffer cannot hold the name, `DECODER_ERROR_NOT_FOUND` if the code
 *         point has no Unicode name, or `DECODER_ERROR_INVALID_INPUT`.
 */
int get_name(uint32_t cp, char *buffer, size_t capacity) {
    if (!buffer || capacity == 0) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    // 1. Algorithmic ranges (CJK, Tangut, Hangul).
    uint32_t alg_id;
    simd_bulk_range_lookup(&cp, &alg_id, 1, unicode_name_alg_ranges,
                           unicode_name_alg_ranges_count, UINT32_MAX);
    if (alg_id != UINT32_MAX) {
        int written = format_alg_name(cp, alg_id, buffer, capacity);
        if (written < 0) {
            buffer[0] = '\0';
            return DECODER_ERROR_NOT_FOUND;
        }
        if ((size_t)written >= capacity) {
            return DECODER_ERROR_BUFFER_TOO_SMALL;
        }
        return DECODER_SUCCESS;
    }

    // 2. Explicit names — binary search.
    const unicode_name_entry_t *entry = (const unicode_name_entry_t *)bsearch(
        &cp, unicode_names, unicode_names_count, sizeof(unicode_names[0]),
        compare_name_entry);
    if (entry == NULL) {
        buffer[0] = '\0';
        return DECODER_ERROR_NOT_FOUND;
    }
    const char *name = unicode_name_pool + entry->name_offset;
    size_t len = strlen(name);
    if (len + 1 > capacity) {
        return DECODER_ERROR_BUFFER_TOO_SMALL;
    }
    memcpy(buffer, name, len + 1);
    return DECODER_SUCCESS;
}

// Case-insensitive ASCII compare; UCD names are uppercase ASCII.
static int ascii_icmp(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a;
        unsigned char cb = (unsigned char)*b;
        if (ca >= 'a' && ca <= 'z') ca -= 'a' - 'A';
        if (cb >= 'a' && cb <= 'z') cb -= 'a' - 'A';
        if (ca != cb) return (int)ca - (int)cb;
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

// Parse "PREFIX{HEX}" with case-insensitive prefix; returns code point on
// success or UINT32_MAX on failure (including hex out of allowed_min/max).
static uint32_t parse_alg_form(const char *name, const char *prefix,
                                uint32_t allowed_min, uint32_t allowed_max) {
    size_t plen = strlen(prefix);
    for (size_t i = 0; i < plen; i++) {
        unsigned char a = (unsigned char)name[i];
        unsigned char b = (unsigned char)prefix[i];
        if (!a) return UINT32_MAX;
        if (a >= 'a' && a <= 'z') a -= 'a' - 'A';
        if (a != b) return UINT32_MAX;
    }
    const char *hex = name + plen;
    if (*hex == '\0') return UINT32_MAX;
    uint32_t cp = 0;
    size_t digits = 0;
    while (*hex) {
        unsigned char c = (unsigned char)*hex++;
        uint32_t d;
        if (c >= '0' && c <= '9')      d = c - '0';
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else                            return UINT32_MAX;
        if (digits >= 8) return UINT32_MAX;
        cp = (cp << 4) | d;
        digits++;
    }
    if (cp < allowed_min || cp > allowed_max) return UINT32_MAX;
    return cp;
}

/**
 * @brief Resolves a Unicode character name (or alias) to its code point.
 *
 * Matching is case-insensitive but otherwise strict (no loose Unicode name
 * matching, i.e. medial hyphens and spaces must match). Algorithmic prefixes
 * `CJK UNIFIED IDEOGRAPH-{HEX}` and `TANGUT IDEOGRAPH-{HEX}` are recognised
 * directly. Hangul syllables are not yet reverse-resolved.
 *
 * @param name Character name to resolve.
 * @return Matching code point, or `0xFFFFFFFF` when unknown.
 */
uint32_t from_name(const char *name) {
    if (!name || !*name) return 0xFFFFFFFFu;

    // Algorithmic prefixes — covers ranges that don't appear in the explicit table.
    uint32_t cp;
    if ((cp = parse_alg_form(name, "CJK UNIFIED IDEOGRAPH-", 0x3400, 0x33479)) != UINT32_MAX) {
        // Validate against actual algorithmic ranges to reject hex outside any extension.
        uint32_t hit;
        simd_bulk_range_lookup(&cp, &hit, 1, unicode_name_alg_ranges,
                               unicode_name_alg_ranges_count, UINT32_MAX);
        if (hit == NAME_ALG_CJK_UNIFIED) return cp;
    }
    if ((cp = parse_alg_form(name, "TANGUT IDEOGRAPH-", 0x17000, 0x18D08)) != UINT32_MAX) {
        uint32_t hit;
        simd_bulk_range_lookup(&cp, &hit, 1, unicode_name_alg_ranges,
                               unicode_name_alg_ranges_count, UINT32_MAX);
        if (hit == NAME_ALG_TANGUT) return cp;
    }

    // Binary search the by-name table (sorted by upper-cased name).
    size_t lo = 0;
    size_t hi = unicode_names_by_name_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const unicode_name_lookup_t *m = &unicode_names_by_name[mid];
        const char *cand = unicode_name_pool + m->name_offset;
        int cmp = ascii_icmp(cand, name);
        if (cmp < 0) {
            lo = mid + 1;
        } else if (cmp > 0) {
            hi = mid;
        } else {
            return m->cp;
        }
    }
    return 0xFFFFFFFFu;
}

// =============================================================================
// AGE AND VERSION
// =============================================================================

/**
 * @brief Returns the Unicode age string for a code point.
 *
 * Backed by `DerivedAge.txt` via the generated `age_ranges` table.
 * Returns `NULL` for unassigned code points.
 *
 * @param cp Code point to inspect.
 * @return Version string such as `"1.1"` or `"17.0"`, or `NULL`.
 */
const char *get_age(uint32_t cp) {
    uint32_t idx;
    simd_bulk_range_lookup(&cp, &idx, 1, age_ranges, age_ranges_count, UINT32_MAX);
    if (idx == UINT32_MAX || idx >= age_versions_count) {
        return NULL;
    }
    return age_strings[idx];
}

/**
 * @brief Reports whether a code point was assigned in `major.minor` or earlier.
 *
 * @param cp Code point to inspect.
 * @param major Unicode major version.
 * @param minor Unicode minor version.
 * @return `true` when assigned at or before the requested version.
 */
bool is_in_version(uint32_t cp, int major, int minor) {
    uint32_t idx;
    simd_bulk_range_lookup(&cp, &idx, 1, age_ranges, age_ranges_count, UINT32_MAX);
    if (idx == UINT32_MAX || idx >= age_versions_count) {
        return false;
    }
    uint16_t cp_packed = age_packed[idx];
    uint16_t target = (uint16_t)(((unsigned)major << 8) | (unsigned)(minor & 0xFF));
    return cp_packed <= target;
}

/**
 * @brief Returns the Script property for a code point.
 *
 * ASCII code points use a tiny direct lookup table. Non-ASCII values fall back
 * to a binary search over generated script ranges.
 *
 * @param cp Code point to classify.
 * @return Script enum for `cp`, or `DECODER_SCRIPT_UNKNOWN` if no range matches.
 */
decoder_script_t get_script(uint32_t cp) {
    if (cp < 0x80) {
        return (decoder_script_t)ascii_script_table[cp];
    }

    intptr_t left = 0;
    intptr_t right = (intptr_t)script_ranges_count - 1;

    while (left <= right) {
        intptr_t mid = left + (right - left) / 2;
        if (cp < script_ranges[mid].start) {
            right = mid - 1;
        } else if (cp > script_ranges[mid].end) {
            left = mid + 1;
        } else {
            return (decoder_script_t)script_ranges[mid].value;
        }
    }

    return DECODER_SCRIPT_UNKNOWN;
}

/**
 * @brief Returns the Unicode block name for a code point.
 *
 * @param cp Code point to inspect.
 * @return Block name, or `"No_Block"` when no generated block contains `cp`.
 */
const char *get_block_name(uint32_t cp) {
    size_t left = 0;
    size_t right = block_ranges_count;

    while (left < right) {
        size_t mid = left + (right - left) / 2;

        if (cp < block_ranges[mid].start) {
            right = mid;
        } else if (cp > block_ranges[mid].end) {
            left = mid + 1;
        } else {
            return block_names[block_ranges[mid].value];
        }
    }

    return "No_Block";
}

/**
 * @brief Returns the public block index for a code point.
 *
 * Block indices are exposed as one-based values so that `0` can remain the
 * sentinel for "no block".
 *
 * @param cp Code point to inspect.
 * @return One-based block index, or `0` when `cp` is not in a named block.
 */
uint16_t get_block_index(uint32_t cp) {
    size_t left = 0;
    size_t right = block_ranges_count;

    while (left < right) {
        size_t mid = left + (right - left) / 2;

        if (cp < block_ranges[mid].start) {
            right = mid;
        } else if (cp > block_ranges[mid].end) {
            left = mid + 1;
        } else {
            return (uint16_t)(block_ranges[mid].value + 1);
        }
    }

    return 0;
}

static CHARDB_MAYBE_UNUSED bool is_in_block(uint32_t cp, uint16_t block_index) {
    return get_block_index(cp) == block_index;
}

/**
 * @brief Returns the inclusive code point range for a public block index.
 *
 * @param block_index One-based public block index.
 * @param start Output for the first code point in the block.
 * @param end Output for the last code point in the block.
 * @return `0` on success, or `-1` when the index or outputs are invalid.
 */
int get_block_range(uint16_t block_index, uint32_t *start, uint32_t *end) {
    if (!start || !end || block_index == 0 || block_index > block_names_count) {
        return -1;
    }

    *start = UINT32_MAX;
    *end = 0;

    for (size_t i = 0; i < block_ranges_count; i++) {
        if ((uint16_t)(block_ranges[i].value + 1) == block_index) {
            if (block_ranges[i].start < *start) {
                *start = block_ranges[i].start;
            }
            if (block_ranges[i].end > *end) {
                *end = block_ranges[i].end;
            }
        }
    }

    return (*start != UINT32_MAX) ? 0 : -1;
}

// =============================================================================
// INDIC PROPERTIES (UAX #44)
// =============================================================================

decoder_indic_syllabic_category_t get_indic_syllabic_category(uint32_t cp) {
    uint32_t value;
    simd_bulk_range_lookup(&cp, &value, 1, indic_syllabic_ranges,
                           indic_syllabic_ranges_count, DECODER_INDIC_SYLLABIC_OTHER);
    return (decoder_indic_syllabic_category_t)value;
}

decoder_indic_positional_category_t get_indic_positional_category(uint32_t cp) {
    uint32_t value;
    simd_bulk_range_lookup(&cp, &value, 1, indic_positional_ranges,
                           indic_positional_ranges_count, DECODER_INDIC_POSITIONAL_NA);
    return (decoder_indic_positional_category_t)value;
}

const char *get_indic_syllabic_category_name(decoder_indic_syllabic_category_t category) {
    switch (category) {
        case DECODER_INDIC_SYLLABIC_OTHER:                       return "Other";
        case DECODER_INDIC_SYLLABIC_AVAGRAHA:                    return "Avagraha";
        case DECODER_INDIC_SYLLABIC_BINDU:                       return "Bindu";
        case DECODER_INDIC_SYLLABIC_BRAHMI_JOINING_NUMBER:       return "Brahmi_Joining_Number";
        case DECODER_INDIC_SYLLABIC_CANTILLATION_MARK:           return "Cantillation_Mark";
        case DECODER_INDIC_SYLLABIC_CONSONANT:                   return "Consonant";
        case DECODER_INDIC_SYLLABIC_CONSONANT_DEAD:              return "Consonant_Dead";
        case DECODER_INDIC_SYLLABIC_CONSONANT_FINAL:             return "Consonant_Final";
        case DECODER_INDIC_SYLLABIC_CONSONANT_HEAD_LETTER:       return "Consonant_Head_Letter";
        case DECODER_INDIC_SYLLABIC_CONSONANT_INITIAL_POSTFIXED: return "Consonant_Initial_Postfixed";
        case DECODER_INDIC_SYLLABIC_CONSONANT_KILLER:            return "Consonant_Killer";
        case DECODER_INDIC_SYLLABIC_CONSONANT_MEDIAL:            return "Consonant_Medial";
        case DECODER_INDIC_SYLLABIC_CONSONANT_PLACEHOLDER:       return "Consonant_Placeholder";
        case DECODER_INDIC_SYLLABIC_CONSONANT_PRECEDING_REPHA:   return "Consonant_Preceding_Repha";
        case DECODER_INDIC_SYLLABIC_CONSONANT_PREFIXED:          return "Consonant_Prefixed";
        case DECODER_INDIC_SYLLABIC_CONSONANT_SUBJOINED:         return "Consonant_Subjoined";
        case DECODER_INDIC_SYLLABIC_CONSONANT_SUCCEEDING_REPHA:  return "Consonant_Succeeding_Repha";
        case DECODER_INDIC_SYLLABIC_CONSONANT_WITH_STACKER:      return "Consonant_With_Stacker";
        case DECODER_INDIC_SYLLABIC_GEMINATION_MARK:             return "Gemination_Mark";
        case DECODER_INDIC_SYLLABIC_INVISIBLE_STACKER:           return "Invisible_Stacker";
        case DECODER_INDIC_SYLLABIC_JOINER:                      return "Joiner";
        case DECODER_INDIC_SYLLABIC_MODIFYING_LETTER:            return "Modifying_Letter";
        case DECODER_INDIC_SYLLABIC_NON_JOINER:                  return "Non_Joiner";
        case DECODER_INDIC_SYLLABIC_NUKTA:                       return "Nukta";
        case DECODER_INDIC_SYLLABIC_NUMBER:                      return "Number";
        case DECODER_INDIC_SYLLABIC_NUMBER_JOINER:               return "Number_Joiner";
        case DECODER_INDIC_SYLLABIC_PURE_KILLER:                 return "Pure_Killer";
        case DECODER_INDIC_SYLLABIC_REGISTER_SHIFTER:            return "Register_Shifter";
        case DECODER_INDIC_SYLLABIC_REORDERING_KILLER:           return "Reordering_Killer";
        case DECODER_INDIC_SYLLABIC_SYLLABLE_MODIFIER:           return "Syllable_Modifier";
        case DECODER_INDIC_SYLLABIC_TONE_LETTER:                 return "Tone_Letter";
        case DECODER_INDIC_SYLLABIC_TONE_MARK:                   return "Tone_Mark";
        case DECODER_INDIC_SYLLABIC_VIRAMA:                      return "Virama";
        case DECODER_INDIC_SYLLABIC_VISARGA:                     return "Visarga";
        case DECODER_INDIC_SYLLABIC_VOWEL:                       return "Vowel";
        case DECODER_INDIC_SYLLABIC_VOWEL_DEPENDENT:             return "Vowel_Dependent";
        case DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT:           return "Vowel_Independent";
        case DECODER_INDIC_SYLLABIC_COUNT:                       break;
    }
    return "Other";
}

const char *get_indic_positional_category_name(decoder_indic_positional_category_t category) {
    switch (category) {
        case DECODER_INDIC_POSITIONAL_NA:                       return "NA";
        case DECODER_INDIC_POSITIONAL_RIGHT:                    return "Right";
        case DECODER_INDIC_POSITIONAL_LEFT:                     return "Left";
        case DECODER_INDIC_POSITIONAL_VISUAL_ORDER_LEFT:        return "Visual_Order_Left";
        case DECODER_INDIC_POSITIONAL_LEFT_AND_RIGHT:           return "Left_And_Right";
        case DECODER_INDIC_POSITIONAL_TOP:                      return "Top";
        case DECODER_INDIC_POSITIONAL_BOTTOM:                   return "Bottom";
        case DECODER_INDIC_POSITIONAL_TOP_AND_BOTTOM:           return "Top_And_Bottom";
        case DECODER_INDIC_POSITIONAL_TOP_AND_RIGHT:            return "Top_And_Right";
        case DECODER_INDIC_POSITIONAL_TOP_AND_LEFT:             return "Top_And_Left";
        case DECODER_INDIC_POSITIONAL_TOP_AND_LEFT_AND_RIGHT:   return "Top_And_Left_And_Right";
        case DECODER_INDIC_POSITIONAL_BOTTOM_AND_RIGHT:         return "Bottom_And_Right";
        case DECODER_INDIC_POSITIONAL_BOTTOM_AND_LEFT:          return "Bottom_And_Left";
        case DECODER_INDIC_POSITIONAL_TOP_AND_BOTTOM_AND_RIGHT: return "Top_And_Bottom_And_Right";
        case DECODER_INDIC_POSITIONAL_TOP_AND_BOTTOM_AND_LEFT:  return "Top_And_Bottom_And_Left";
        case DECODER_INDIC_POSITIONAL_OVERSTRUCK:               return "Overstruck";
        case DECODER_INDIC_POSITIONAL_COUNT:                    break;
    }
    return "NA";
}
