#ifndef TYPES_TEXT_H
#define TYPES_TEXT_H

/* Internal segmentation/statistics types shared by boundary algorithms. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Auto-generated boundary property enums from UCD
#include "indic_syllabic_category_enum.h"
#include "line_break_enum.h"
#include "vertical_orientation_enum.h"

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Text Segmentation Types
// =============================================================================

// Text segmentation types
typedef enum {
    SEGMENT_GRAPHEME = 0,
    SEGMENT_WORD = 1,
    SEGMENT_SENTENCE = 2,
    SEGMENT_LINE = 3
} segment_type_t;

// Text segment
typedef struct {
    size_t start;
    size_t length;
    segment_type_t type;
    const uint32_t *text;
} text_segment_t;

// Text segmenter (opaque)
typedef struct text_segmenter text_segmenter_t;

// =============================================================================
// Word Break Types (UAX #29)
// NOTE: Not auto-generated — no auxiliary/WordBreakProperty.txt in UCD.
//       These values are stable across Unicode versions.
// =============================================================================

typedef enum {
    WORD_BREAK_UNKNOWN = 0,
    WORD_BREAK_ALETTER = 1,
    WORD_BREAK_FORMAT = 2,
    WORD_BREAK_KATAKANA = 3,
    WORD_BREAK_MIDLETTER = 4,
    WORD_BREAK_MIDNUM = 5,
    WORD_BREAK_MIDNUMLET = 6,
    WORD_BREAK_NUMERIC = 7,
    WORD_BREAK_EXTEND = 8,
    WORD_BREAK_EXTENDNUMLET = 9,
    WORD_BREAK_OTHER = 10,
    WORD_BREAK_CR = 11,
    WORD_BREAK_LF = 12,
    WORD_BREAK_NEWLINE = 13,
    WORD_BREAK_EXTENDED_PICTOGRAPHIC = 14,
    WORD_BREAK_REGIONAL_INDICATOR = 15,
    WORD_BREAK_HEBREW_LETTER = 16,
    WORD_BREAK_SINGLE_QUOTE = 17,
    WORD_BREAK_DOUBLE_QUOTE = 18,
    WORD_BREAK_NUMERIC_SEPARATOR = 19,
    WORD_BREAK_ZWJ = 20
} word_break_t;

// =============================================================================
// Text Statistics & Processing Types
// =============================================================================

// Text statistics
typedef struct {
    size_t total_chars;
    size_t grapheme_count;
    size_t word_count;
    size_t sentence_count;
    size_t line_count;
    size_t letter_count;
    size_t digit_count;
    size_t punctuation_count;
    size_t whitespace_count;
    size_t control_count;
    size_t symbol_count;
} text_statistics_t;

// Extended text analysis
typedef struct {
    size_t total_chars;
    size_t emoji_count;
    size_t symbol_count;
    size_t math_symbol_count;
    size_t currency_symbol_count;
    size_t arrow_symbol_count;
    size_t geometric_symbol_count;
    size_t miscellaneous_symbol_count;
    size_t dingbat_count;
    size_t braille_pattern_count;
    size_t musical_symbol_count;
    size_t ancient_symbol_count;
    size_t private_use_count;
    size_t surrogate_count;
    size_t noncharacter_count;
    size_t control_count;
    size_t format_count;
} extended_statistics_t;

// Text encoding detection
typedef enum {
    ENCODING_UTF8 = 0,
    ENCODING_UTF16_LE = 1,
    ENCODING_UTF16_BE = 2,
    ENCODING_UTF32_LE = 3,
    ENCODING_UTF32_BE = 4,
    ENCODING_ASCII = 5,
    ENCODING_LATIN1 = 6,
    ENCODING_UNKNOWN = 7
} encoding_t;

// Text normalization configuration
typedef struct {
    bool normalize_whitespace;
    bool normalize_quotes;
    bool normalize_dashes;
    bool normalize_ellipsis;
    bool remove_control_chars;
    bool remove_format_chars;
    bool remove_private_use;
    bool remove_noncharacters;
} text_normalization_config_t;

// Text formatting
typedef struct {
    size_t max_line_length;
    bool break_on_whitespace;
    bool break_on_punctuation;
    bool preserve_paragraphs;
    const char *line_break;
} text_wrap_config_t;

#ifdef __cplusplus
}
#endif

#endif /* TYPES_TEXT_H */
