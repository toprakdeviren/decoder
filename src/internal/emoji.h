/**
 * Internal UTS #51 emoji helpers.
 */

#ifndef EMOJI_H
#define EMOJI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "types_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

bool is_emoji(uint32_t cp);
bool is_emoji_presentation(uint32_t cp);
bool is_emoji_modifier(uint32_t cp);
bool is_emoji_modifier_base(uint32_t cp);
bool is_emoji_component(uint32_t cp);
bool is_extended_pictographic(uint32_t cp);
bool is_skin_tone_modifier(uint32_t cp);
emoji_skin_tone_t get_skin_tone(uint32_t cp);
bool is_regional_indicator(uint32_t cp);
bool is_emoji_variation_selector(uint32_t cp);
bool is_valid_flag_sequence(const uint32_t *text, size_t len);
bool is_keycap_sequence(const uint32_t *text, size_t len);
size_t count_emoji(const uint32_t *text, size_t len);
int next_emoji_sequence(const uint32_t *text, size_t len, size_t start_pos,
                        emoji_sequence_info_t *info);

#ifdef __cplusplus
}
#endif

#endif /* EMOJI_H */
