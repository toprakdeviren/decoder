#ifndef TYPES_EMOJI_H
#define TYPES_EMOJI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Emoji Types
// =============================================================================

// Emoji category enumeration
typedef enum {
    EMOJI_CATEGORY_SMILEYS_EMOTION = 0,
    EMOJI_CATEGORY_PEOPLE_BODY = 1,
    EMOJI_CATEGORY_ANIMALS_NATURE = 2,
    EMOJI_CATEGORY_FOOD_DRINK = 3,
    EMOJI_CATEGORY_TRAVEL_PLACES = 4,
    EMOJI_CATEGORY_ACTIVITIES = 5,
    EMOJI_CATEGORY_OBJECTS = 6,
    EMOJI_CATEGORY_SYMBOLS = 7,
    EMOJI_CATEGORY_FLAGS = 8
} emoji_category_t;

// Emoji range structure
typedef struct {
    uint32_t start, end;
    emoji_category_t category;
    const char *description;
} emoji_range_t;

// Emoji sequence types
typedef enum {
    EMOJI_SEQ_BASIC = 0,
    EMOJI_SEQ_MODIFIER = 1,
    EMOJI_SEQ_ZWJ = 2,
    EMOJI_SEQ_FLAG = 3,
    EMOJI_SEQ_KEYCAP = 4
} emoji_sequence_type_t;

// Emoji skin tone types
typedef enum {
    EMOJI_SKIN_TONE_NONE = 0,
    EMOJI_SKIN_TONE_LIGHT = 1,
    EMOJI_SKIN_TONE_MEDIUM_LIGHT = 2,
    EMOJI_SKIN_TONE_MEDIUM = 3,
    EMOJI_SKIN_TONE_MEDIUM_DARK = 4,
    EMOJI_SKIN_TONE_DARK = 5
} emoji_skin_tone_t;

// Emoji sequence information
typedef struct {
    emoji_sequence_type_t type;
    size_t length;
    uint32_t base_emoji;
    emoji_skin_tone_t skin_tone;
    bool has_variation_selector;
    bool has_zwj;
} emoji_sequence_info_t;

// Emoji properties flags
#define EMOJI_PROP_EMOJI 0x01
#define EMOJI_PROP_EMOJI_PRESENTATION 0x02
#define EMOJI_PROP_EMOJI_MODIFIER 0x04
#define EMOJI_PROP_EMOJI_MODIFIER_BASE 0x08
#define EMOJI_PROP_EMOJI_COMPONENT 0x10
#define EMOJI_PROP_EXTENDED_PICTOGRAPHIC 0x20

// Emoji result codes
typedef enum {
    EMOJI_OK = 0,
    EMOJI_NOT_FOUND = 1,
    EMOJI_INVALID_INPUT = -1,
    EMOJI_MEMORY_ERROR = -2
} emoji_result_t;

#ifdef __cplusplus
}
#endif

#endif /* TYPES_EMOJI_H */
