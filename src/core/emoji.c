/**
 * @file emoji.c
 * @brief Public API wrappers for emoji.h (UTS #51).
 * Delegates to internal implementations in src/algorithms/emoji.c.
 */
#include "internal_api.h"  // IWYU pragma: keep

// =============================================================================
// Single Code Point Properties
// =============================================================================

bool decoder_is_emoji(uint32_t cp) {
    return is_emoji(cp);
}

bool decoder_is_emoji_presentation(uint32_t cp) {
    return is_emoji_presentation(cp);
}

bool decoder_is_emoji_modifier(uint32_t cp) {
    return is_emoji_modifier(cp);
}

bool decoder_is_emoji_modifier_base(uint32_t cp) {
    return is_emoji_modifier_base(cp);
}

bool decoder_is_emoji_component(uint32_t cp) {
    return is_emoji_component(cp);
}

bool decoder_is_extended_pictographic(uint32_t cp) {
    return is_extended_pictographic(cp);
}

bool decoder_is_regional_indicator(uint32_t cp) {
    return is_regional_indicator(cp);
}

bool decoder_is_emoji_variation_selector(uint32_t cp) {
    return is_emoji_variation_selector(cp);
}

bool decoder_is_skin_tone_modifier(uint32_t cp) {
    return is_skin_tone_modifier(cp);
}

// =============================================================================
// Skin Tone
// =============================================================================

decoder_emoji_skin_tone_t decoder_get_skin_tone(uint32_t cp) {
    return (decoder_emoji_skin_tone_t)get_skin_tone(cp);
}

// =============================================================================
// Emoji Sequences
// =============================================================================

int decoder_next_emoji_sequence(const uint32_t *text, size_t len, size_t start_pos,
                                decoder_emoji_sequence_info_t *info) {
    if (!info) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    emoji_sequence_info_t internal_info;
    int result = next_emoji_sequence(text, len, start_pos, &internal_info);

    if (result == EMOJI_OK) {
        info->type = (decoder_emoji_sequence_type_t)internal_info.type;
        info->length = internal_info.length;
        info->base_emoji = internal_info.base_emoji;
        info->skin_tone = (decoder_emoji_skin_tone_t)internal_info.skin_tone;
        info->has_variation_selector = internal_info.has_variation_selector;
        info->has_zwj = internal_info.has_zwj;
        return DECODER_SUCCESS;
    } else if (result == EMOJI_NOT_FOUND) {
        return DECODER_ERROR_NOT_FOUND;
    } else if (result == EMOJI_MEMORY_ERROR) {
        return DECODER_ERROR_OUT_OF_MEMORY;
    }

    return DECODER_ERROR_INVALID_INPUT;
}

bool decoder_is_valid_flag_sequence(const uint32_t *text, size_t len) {
    return is_valid_flag_sequence(text, len);
}

bool decoder_is_keycap_sequence(const uint32_t *text, size_t len) {
    return is_keycap_sequence(text, len);
}

// =============================================================================
// Counting
// =============================================================================

size_t decoder_count_emoji(const uint32_t *text, size_t len) {
    return count_emoji(text, len);
}
