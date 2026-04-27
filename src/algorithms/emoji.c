/**
 * @file emoji.c
 * @brief UTS #51 emoji property and sequence helpers.
 *
 * This file exposes two related layers:
 * - code point predicates such as `is_emoji()` and `is_emoji_modifier()`
 * - small sequence walkers for flags, keycaps, modifier sequences, and ZWJ chains
 *
 * Property data lives in generated lookup tables. The logic here focuses on
 * assembling those low-level properties into practical emoji-oriented helpers.
 */

#include "../internal/emoji.h"
#include <string.h>
#include "lut_uts51_emoji.h"
#include "simd.h"

#if defined(__GNUC__) || defined(__clang__)
#define EMOJI_MAYBE_UNUSED __attribute__((unused))
#else
#define EMOJI_MAYBE_UNUSED
#endif

bool is_skin_tone_modifier(uint32_t cp);
emoji_skin_tone_t get_skin_tone(uint32_t cp);

/**
 * @brief Tests one emoji property bit against the generated LUT.
 *
 * @param cp Code point to inspect.
 * @param property_mask Property bit to test in the packed emoji table.
 * @return `true` when the property is set for `cp`.
 */
static inline bool emoji_range_check_simd(uint32_t cp, uint8_t property_mask) {
    bool result;
    simd_bulk_property_lookup(&cp, &result, 1, emoji_ranges, emoji_ranges_count, property_mask);
    return result;
}

static inline bool is_emoji_joiner(uint32_t cp) {
    return cp == 0x200D;
}

bool is_emoji(uint32_t cp) {
    return emoji_range_check_simd(cp, 0x01);
}

bool is_emoji_presentation(uint32_t cp) {
    return emoji_range_check_simd(cp, 0x02);
}

bool is_emoji_modifier(uint32_t cp) {
    return emoji_range_check_simd(cp, 0x04);
}

bool is_emoji_modifier_base(uint32_t cp) {
    return emoji_range_check_simd(cp, 0x08);
}

/**
 * @brief Reports whether a code point should be treated as an emoji component.
 *
 * This helper includes joiners, variation selectors, skin-tone modifiers, and
 * the keycap combining mark in addition to the generated emoji data.
 *
 * @param cp Code point to inspect.
 * @return `true` when `cp` participates in emoji sequence construction.
 */
bool is_emoji_component(uint32_t cp) {
    if (is_emoji_joiner(cp))
        return true;

    if (is_emoji_variation_selector(cp))
        return true;

    if (is_emoji_modifier(cp))
        return true;

    if (cp == 0x20E3)
        return true;

    return false;
}

/**
 * @brief Reports whether a code point is Extended_Pictographic for boundary logic.
 *
 * The current implementation treats emoji bases and known emoji components as
 * extended pictographs because those are the values needed by the boundary code.
 *
 * @param cp Code point to inspect.
 * @return `true` when `cp` should participate in emoji-aware grapheme rules.
 */
bool is_extended_pictographic(uint32_t cp) {
    return is_emoji(cp) || is_emoji_component(cp);
}

static EMOJI_MAYBE_UNUSED void emoji_properties_simd(const uint32_t *input, bool *emoji_output,
                                                     bool *emoji_presentation_output,
                                                     bool *emoji_modifier_output,
                                                     bool *emoji_modifier_base_output,
                                                     size_t length) {
    bool *outputs[] = {emoji_output, emoji_presentation_output, emoji_modifier_output,
                       emoji_modifier_base_output};
    uint8_t masks[] = {0x01, 0x02, 0x04, 0x08};
    simd_multi_property_lookup_multi(input, length, (const simd_property_range_t *)emoji_ranges,
                                     emoji_ranges_count, outputs, masks, 4);
}

static EMOJI_MAYBE_UNUSED size_t count_emojis_simd(const uint32_t *input, size_t length) {
    return simd_count_with_predicate(input, length, is_emoji);
}

static EMOJI_MAYBE_UNUSED uint32_t get_emoji_properties(uint32_t cp) {
    uint32_t props = 0;

    if (is_emoji(cp))
        props |= EMOJI_PROP_EMOJI;
    if (is_emoji_presentation(cp))
        props |= EMOJI_PROP_EMOJI_PRESENTATION;
    if (is_emoji_modifier(cp))
        props |= EMOJI_PROP_EMOJI_MODIFIER;
    if (is_emoji_modifier_base(cp))
        props |= EMOJI_PROP_EMOJI_MODIFIER_BASE;
    if (is_emoji_component(cp))
        props |= EMOJI_PROP_EMOJI_COMPONENT;
    if (is_extended_pictographic(cp))
        props |= EMOJI_PROP_EXTENDED_PICTOGRAPHIC;

    return props;
}

/**
 * @brief Consumes trailing modifiers and variation selectors in-place.
 *
 * This helper updates the sequence descriptor while advancing `*pos` past any
 * recognized modifier tail immediately following an emoji base.
 *
 * @param text Source UTF-32 text.
 * @param len Number of code points in `text`.
 * @param pos Current cursor, advanced on success.
 * @param info Sequence descriptor being populated.
 */
static void consume_emoji_modifiers(const uint32_t *text, size_t len, size_t *pos,
                                    emoji_sequence_info_t *info) {
    while (*pos < len) {
        uint32_t cp = text[*pos];

        if (is_skin_tone_modifier(cp)) {
            info->skin_tone = get_skin_tone(cp);
            info->length++;
            if (info->type == EMOJI_SEQ_BASIC) {
                info->type = EMOJI_SEQ_MODIFIER;
            }
            (*pos)++;
            continue;
        }

        if (cp == 0xFE0F || cp == 0xFE0E) {
            info->has_variation_selector = true;
            info->length++;
            (*pos)++;
            continue;
        }

        break;
    }
}

/**
 * @brief Parses the next emoji-oriented sequence starting at `start_pos`.
 *
 * Supported sequence shapes are:
 * - regional-indicator flags
 * - keycap sequences
 * - base emoji with optional modifier / variation-selector tail
 * - ZWJ chains of emoji bases
 *
 * @param text Source UTF-32 text.
 * @param len Number of code points in `text`.
 * @param start_pos Start offset inside `text`.
 * @param info Output sequence descriptor.
 * @return `EMOJI_OK`, `EMOJI_NOT_FOUND`, or `EMOJI_INVALID_INPUT`.
 */
int next_emoji_sequence(const uint32_t *text, size_t len, size_t start_pos,
                        emoji_sequence_info_t *info) {
    if (!text || !info || start_pos >= len) {
        return EMOJI_INVALID_INPUT;
    }

    memset(info, 0, sizeof(emoji_sequence_info_t));

    uint32_t first = text[start_pos];

    if (is_regional_indicator(first) && start_pos + 1 < len &&
        is_regional_indicator(text[start_pos + 1])) {
        info->type = EMOJI_SEQ_FLAG;
        info->length = 2;
        info->base_emoji = first;
        return EMOJI_OK;
    }

    if (start_pos + 1 < len && is_keycap_sequence(text + start_pos, 2)) {
        info->type = EMOJI_SEQ_KEYCAP;
        info->length = 2;
        info->base_emoji = first;
        return EMOJI_OK;
    }

    if (!is_emoji(first)) {
        return EMOJI_NOT_FOUND;
    }

    info->type = EMOJI_SEQ_BASIC;
    info->length = 1;
    info->base_emoji = first;

    size_t pos = start_pos + 1;
    consume_emoji_modifiers(text, len, &pos, info);

    while (pos + 1 < len && is_emoji_joiner(text[pos]) && is_emoji(text[pos + 1])) {
        info->has_zwj = true;
        info->type = EMOJI_SEQ_ZWJ;
        info->length += 2;
        pos += 2;
        consume_emoji_modifiers(text, len, &pos, info);
    }

    return EMOJI_OK;
}

/**
 * @brief Reports whether a code point is one of the Fitzpatrick skin-tone modifiers.
 *
 * @param cp Code point to inspect.
 * @return `true` when `cp` is U+1F3FB..U+1F3FF.
 */
bool is_skin_tone_modifier(uint32_t cp) {
    return (cp >= 0x1F3FB && cp <= 0x1F3FF);
}

/**
 * @brief Maps a skin-tone modifier code point to the library enum.
 *
 * @param cp Code point to inspect.
 * @return Matching skin-tone enum, or `EMOJI_SKIN_TONE_NONE`.
 */
emoji_skin_tone_t get_skin_tone(uint32_t cp) {
    switch (cp) {
        case 0x1F3FB:
            return EMOJI_SKIN_TONE_LIGHT;
        case 0x1F3FC:
            return EMOJI_SKIN_TONE_MEDIUM_LIGHT;
        case 0x1F3FD:
            return EMOJI_SKIN_TONE_MEDIUM;
        case 0x1F3FE:
            return EMOJI_SKIN_TONE_MEDIUM_DARK;
        case 0x1F3FF:
            return EMOJI_SKIN_TONE_DARK;
        default:
            return EMOJI_SKIN_TONE_NONE;
    }
}

/**
 * @brief Reports whether a code point is a Regional Indicator symbol.
 *
 * @param cp Code point to inspect.
 * @return `true` for U+1F1E6..U+1F1FF.
 */
bool is_regional_indicator(uint32_t cp) {
    return (cp >= 0x1F1E6 && cp <= 0x1F1FF);
}

/**
 * @brief Validates a two-code-point flag sequence.
 *
 * @param text Pointer to exactly two UTF-32 code points.
 * @param len Number of code points available in `text`.
 * @return `true` when both code points are Regional Indicators.
 */
bool is_valid_flag_sequence(const uint32_t *text, size_t len) {
    if (!text || len != 2)
        return false;
    return is_regional_indicator(text[0]) && is_regional_indicator(text[1]);
}

/**
 * @brief Validates a two-code-point keycap sequence.
 *
 * The accepted form is `[0-9#*] + U+20E3`.
 *
 * @param text Pointer to exactly two UTF-32 code points.
 * @param len Number of code points available in `text`.
 * @return `true` when `text` matches the supported keycap pattern.
 */
bool is_keycap_sequence(const uint32_t *text, size_t len) {
    if (!text || len != 2)
        return false;
    uint32_t c = text[0];
    return ((c >= 0x30 && c <= 0x39) || c == 0x23 || c == 0x2A) && text[1] == 0x20E3;
}

/**
 * @brief Reports whether a code point is one of the emoji variation selectors.
 *
 * @param cp Code point to inspect.
 * @return `true` for U+FE0E or U+FE0F.
 */
bool is_emoji_variation_selector(uint32_t cp) {
    return (cp == 0xFE0F || cp == 0xFE0E);
}

/**
 * @brief Counts emoji-oriented sequences in a UTF-32 buffer.
 *
 * The counter advances by whole parsed sequence lengths where possible and
 * falls back to single-code-point advancement when no emoji sequence starts
 * at the current offset.
 *
 * @param text Source UTF-32 text.
 * @param len Number of code points in `text`.
 * @return Number of parsed emoji sequences.
 */
size_t count_emoji(const uint32_t *text, size_t len) {
    if (!text)
        return 0;

    size_t count = 0;
    size_t pos = 0;

    while (pos < len) {
        emoji_sequence_info_t info;
        int result = next_emoji_sequence(text, len, pos, &info);

        if (result == EMOJI_OK) {
            count++;
            pos += info.length;
        } else {
            pos++;
        }
    }

    return count;
}
