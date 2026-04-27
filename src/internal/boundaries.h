/**
 * @file boundaries.h
 * @brief Internal boundary primitives shared by the segmentation API.
 *
 * This header backs the public API declared in `include/segment.h`. Keep the
 * two headers aligned whenever boundary entry points or behavior change.
 */

#ifndef DECODER_BOUNDARIES_H
#define DECODER_BOUNDARIES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Unicode Text Boundary Detection API
// =============================================================================

/**
 * @brief Boundary types supported by the library
 */
typedef enum {
    DECODER_BOUNDARY_GRAPHEME = 0, /**< Grapheme cluster boundaries */
    DECODER_BOUNDARY_WORD = 1,     /**< Word boundaries */
    DECODER_BOUNDARY_SENTENCE = 2  /**< Sentence boundaries */
} decoder_boundary_type_t;

// Grapheme break property values (UAX#29)
typedef enum {
    GRAPHEME_BREAK_OTHER = 0,
    GRAPHEME_BREAK_CR = 1,
    GRAPHEME_BREAK_LF = 2,
    GRAPHEME_BREAK_CONTROL = 3,
    GRAPHEME_BREAK_EXTEND = 4,
    GRAPHEME_BREAK_ZWJ = 5,
    GRAPHEME_BREAK_REGIONAL_INDICATOR = 6,
    GRAPHEME_BREAK_PREPEND = 7,
    GRAPHEME_BREAK_SPACING_MARK = 8,
    GRAPHEME_BREAK_L = 9,
    GRAPHEME_BREAK_V = 10,
    GRAPHEME_BREAK_T = 11,
    GRAPHEME_BREAK_LV = 12,
    GRAPHEME_BREAK_LVT = 13,
    GRAPHEME_BREAK_EXTENDED_PICTOGRAPHIC = 14
} grapheme_break_property_t;

// Word break property values (UAX#29)
typedef enum {
    WB_PROP_OTHER = 0,
    WB_PROP_CR = 1,
    WB_PROP_LF = 2,
    WB_PROP_NEWLINE = 3,
    WB_PROP_EXTEND = 4,
    WB_PROP_ZWJ = 5,
    WB_PROP_REGIONAL_INDICATOR = 6,
    WB_PROP_FORMAT = 7,
    WB_PROP_KATAKANA = 8,
    WB_PROP_HEBREW_LETTER = 9,
    WB_PROP_ALETTER = 10,
    WB_PROP_SINGLE_QUOTE = 11,
    WB_PROP_DOUBLE_QUOTE = 12,
    WB_PROP_MID_NUM_LET = 13,
    WB_PROP_MID_LETTER = 14,
    WB_PROP_MID_NUM = 15,
    WB_PROP_NUMERIC = 16,
    WB_PROP_EXTEND_NUM_LET = 17,
    WB_PROP_WSEG_SPACE = 18,
    WB_PROP_EXTENDED_PICTOGRAPHIC = 19
} word_break_property_t;

// Sentence break property values (UAX#29)
typedef enum {
    SENTENCE_BREAK_OTHER = 0,
    SENTENCE_BREAK_CR = 1,
    SENTENCE_BREAK_LF = 2,
    SENTENCE_BREAK_NEWLINE = 3,
    SENTENCE_BREAK_FORMAT = 4,
    SENTENCE_BREAK_UPPER = 5,
    SENTENCE_BREAK_LOWER = 6,
    SENTENCE_BREAK_OLETTER = 7,
    SENTENCE_BREAK_NUMERIC = 8,
    SENTENCE_BREAK_STERM = 9,
    SENTENCE_BREAK_SCONTINUE = 10,
    SENTENCE_BREAK_ATERM = 11,
    SENTENCE_BREAK_CLOSE = 12,
    SENTENCE_BREAK_SP = 13,
    SENTENCE_BREAK_SEP = 14,
    SENTENCE_BREAK_EXTEND = 15
} sentence_break_property_t;

// Indic Conjunct Break property (DerivedCoreProperties.txt)
typedef enum {
    INCB_NONE = 0,
    INCB_LINKER = 1,
    INCB_CONSONANT = 2,
    INCB_EXTEND = 3
} indic_conjunct_break_property_t;

// =============================================================================
// Boundary Detection Functions
// =============================================================================

/**
 * @brief Check if position is a grapheme cluster boundary
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param pos Position to check
 * @return true if boundary, false otherwise
 */
bool decoder_is_grapheme_boundary(const uint32_t *text, size_t len, size_t pos);

/**
 * @brief Check if position is a word boundary
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param pos Position to check
 * @return true if boundary, false otherwise
 */
bool decoder_is_word_boundary(const uint32_t *text, size_t len, size_t pos);

/**
 * @brief Check if position is a sentence boundary
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param pos Position to check
 * @return true if boundary, false otherwise
 */
bool decoder_is_sentence_boundary(const uint32_t *text, size_t len, size_t pos);

// =============================================================================
// Boundary Segmenter
// =============================================================================

/**
 * @brief Boundary segmenter structure
 */
typedef struct decoder_boundary_segmenter {
    decoder_boundary_type_t type; /**< Type of boundary to segment. */
} decoder_boundary_segmenter_t;

/**
 * @brief Segment text into boundaries
 * @param segmenter Segmenter instance
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param boundaries Output array for boundary positions
 * @param boundaries_cap Capacity of boundaries array
 * @param boundaries_len Output: actual number of boundaries found
 * @return DECODER_OK on success, DECODER_INVALID_INPUT on invalid input, or
 *         DECODER_BUFFER_TOO_SMALL if only a prefix fits in the output buffer.
 */
int decoder_segment_boundaries(decoder_boundary_segmenter_t *segmenter, const uint32_t *text,
                               size_t len, size_t *boundaries, size_t boundaries_cap,
                               size_t *boundaries_len);

// =============================================================================
// Simple Boundary Functions
// =============================================================================

/**
 * @brief Find all grapheme boundaries in text
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param boundaries Output array for boundary positions
 * @param boundaries_cap Capacity of boundaries array
 * @param boundaries_len Output: actual number of boundaries found
 * @return DECODER_OK on success, DECODER_INVALID_INPUT on invalid input, or
 *         DECODER_BUFFER_TOO_SMALL if only a prefix fits in the output buffer.
 */
int decoder_find_grapheme_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                     size_t boundaries_cap, size_t *boundaries_len);

/**
 * @brief Find all word boundaries in text
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param boundaries Output array for boundary positions
 * @param boundaries_cap Capacity of boundaries array
 * @param boundaries_len Output: actual number of boundaries found
 * @return DECODER_OK on success, DECODER_INVALID_INPUT on invalid input, or
 *         DECODER_BUFFER_TOO_SMALL if only a prefix fits in the output buffer.
 */
int decoder_find_word_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                 size_t boundaries_cap, size_t *boundaries_len);

/**
 * @brief Find all sentence boundaries in text
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param boundaries Output array for boundary positions
 * @param boundaries_cap Capacity of boundaries array
 * @param boundaries_len Output: actual number of boundaries stored
 * @return DECODER_OK on success, DECODER_INVALID_INPUT on invalid input, or
 *         DECODER_BUFFER_TOO_SMALL if only a prefix fits in the output buffer.
 */
int decoder_find_sentence_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                     size_t boundaries_cap, size_t *boundaries_len);

/**
 * @brief Count grapheme clusters in text.
 */
size_t decoder_count_graphemes(const uint32_t *text, size_t len);

/**
 * @brief Count word segments in text.
 */
size_t decoder_count_words(const uint32_t *text, size_t len);

/**
 * @brief Count sentence segments in text.
 */
size_t decoder_count_sentences(const uint32_t *text, size_t len);

// =============================================================================
// Boundary Statistics
// =============================================================================

/**
 * @brief Boundary statistics structure
 */
typedef struct {
    size_t total_chars;       /**< Total number of characters */
    size_t grapheme_count;    /**< Number of grapheme clusters */
    size_t word_count;        /**< Number of words */
    size_t sentence_count;    /**< Number of sentences */
    size_t whitespace_count;  /**< Number of whitespace characters */
    size_t punctuation_count; /**< Number of punctuation characters */
} decoder_boundary_statistics_t;

/**
 * @brief Get comprehensive boundary statistics for text
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param stats Output statistics structure
 * @return DECODER_OK on success, DECODER_INVALID_INPUT on error
 */
int decoder_collect_boundary_statistics(const uint32_t *text, size_t len,
                                        decoder_boundary_statistics_t *stats);

#ifdef __cplusplus
}
#endif

#endif /* DECODER_BOUNDARIES_H */
