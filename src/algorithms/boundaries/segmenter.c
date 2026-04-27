/**
 * @file segmenter.c
 * @brief Bulk boundary collection and aggregate segmentation statistics.
 *
 * This file materializes full boundary arrays of the form:
 *
 *   [0, ..., len]
 *
 * It is the shared engine behind decoder_find_grapheme_boundaries(),
 * decoder_find_word_boundaries(), and decoder_find_sentence_boundaries().
 *
 * Each boundary type has a dedicated collector:
 *
 *   segment_grapheme_boundaries()
 *   segment_word_boundaries()
 *   segment_sentence_boundaries()
 *
 * The collectors share one push helper so buffer-too-small behavior stays
 * consistent: write as much prefix as fits, report how many entries were
 * stored, and stop with DECODER_BUFFER_TOO_SMALL.
 *
 * This file also computes the aggregate stats structure used by the public
 * boundary statistics API.
 */
#include "utils.h"

// =============================================================================
// Boundary Segmenter Implementation
// =============================================================================

static int decoder_push_boundary(size_t boundary, size_t *boundaries, size_t boundaries_cap,
                                 size_t *count) {
    if (UNLIKELY(*count >= boundaries_cap)) {
        return DECODER_BUFFER_TOO_SMALL;
    }

    boundaries[(*count)++] = boundary;
    return DECODER_OK;
}

/**
 * @brief Collect grapheme boundaries, preferring the scanner hot path.
 */
static int segment_grapheme_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                       size_t boundaries_cap, size_t *count) {
    int status;

    if (LIKELY(can_use_ascii_grapheme_bulk_path(text, len))) {
        for (size_t i = 1; i <= len; i++) {
            if (i == len || !(text[i - 1] == 0x000D && text[i] == 0x000A)) {
                status = decoder_push_boundary(i, boundaries, boundaries_cap, count);
                if (UNLIKELY(status != DECODER_OK)) {
                    return status;
                }
            }
        }
        return DECODER_OK;
    }

    grapheme_break_property_t *grapheme_props_cache = prepare_grapheme_break_property_cache(text, len);
    size_t pos = 0;

    while (pos < len) {
        pos = grapheme_props_cache ? find_next_grapheme_boundary_cached(text, grapheme_props_cache, len, pos)
                                   : find_next_grapheme_boundary(text, len, pos);

        status = decoder_push_boundary(pos, boundaries, boundaries_cap, count);
        if (UNLIKELY(status != DECODER_OK)) {
            return status;
        }
    }

    return DECODER_OK;
}

/**
 * @brief Collect word boundaries by evaluating each candidate position.
 */
static int segment_word_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                   size_t boundaries_cap, size_t *count) {
    int status;
    word_break_property_t *word_props_cache = prepare_word_break_property_cache(text, len);

    for (size_t i = 1; i <= len; i++) {
        bool is_boundary = word_props_cache ? decoder_is_word_boundary_cached(word_props_cache, len, i)
                                            : decoder_is_word_boundary(text, len, i);
        if (!is_boundary) {
            continue;
        }

        status = decoder_push_boundary(i, boundaries, boundaries_cap, count);
        if (UNLIKELY(status != DECODER_OK)) {
            return status;
        }
    }

    return DECODER_OK;
}

/**
 * @brief Collect sentence boundaries by evaluating each candidate position.
 */
static int segment_sentence_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                       size_t boundaries_cap, size_t *count) {
    int status;
    sentence_break_property_t *sentence_props_cache =
        prepare_sentence_break_property_cache(text, len);

    for (size_t i = 1; i <= len; i++) {
        bool is_boundary = sentence_props_cache
                               ? decoder_is_sentence_boundary_cached(sentence_props_cache, len, i)
                               : decoder_is_sentence_boundary(text, len, i);
        if (!is_boundary) {
            continue;
        }

        status = decoder_push_boundary(i, boundaries, boundaries_cap, count);
        if (UNLIKELY(status != DECODER_OK)) {
            return status;
        }
    }

    return DECODER_OK;
}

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
                               size_t *boundaries_len) {
    if (UNLIKELY(!segmenter || !text || !boundaries || !boundaries_len)) {
        return DECODER_INVALID_INPUT;
    }

    if (UNLIKELY(boundaries_cap == 0)) {
        return DECODER_INVALID_INPUT;
    }

    size_t count = 0;
    int status = decoder_push_boundary(0, boundaries, boundaries_cap, &count);
    if (UNLIKELY(status != DECODER_OK)) {
        *boundaries_len = count;
        return status;
    }

    switch (segmenter->type) {
        case DECODER_BOUNDARY_GRAPHEME:
            status = segment_grapheme_boundaries(text, len, boundaries, boundaries_cap, &count);
            break;
        case DECODER_BOUNDARY_WORD:
            status = segment_word_boundaries(text, len, boundaries, boundaries_cap, &count);
            break;
        case DECODER_BOUNDARY_SENTENCE:
            status = segment_sentence_boundaries(text, len, boundaries, boundaries_cap, &count);
            break;
    }

    if (UNLIKELY(status != DECODER_OK)) {
        *boundaries_len = count;
        return status;
    }

    *boundaries_len = count;
    return DECODER_OK;
}

// =============================================================================
// Boundary Statistics
// =============================================================================

/**
 * @brief Get comprehensive boundary statistics for text
 * @param text Input text as Unicode codepoints
 * @param len Length of text
 * @param stats Output statistics structure
 * @return DECODER_OK on success, DECODER_INVALID_INPUT on error
 */
int decoder_collect_boundary_statistics(const uint32_t *text, size_t len,
                                        decoder_boundary_statistics_t *stats) {
    if (UNLIKELY(!text || !stats)) {
        return DECODER_INVALID_INPUT;
    }

    memset(stats, 0, sizeof(decoder_boundary_statistics_t));
    stats->total_chars = len;

    stats->grapheme_count = decoder_count_graphemes(text, len);
    stats->word_count = decoder_count_words(text, len);
    stats->sentence_count = decoder_count_sentences(text, len);

    // Count whitespace and punctuation for additional statistics
    for (size_t i = 0; i < len; i++) {
        if (is_whitespace(text[i])) {
            stats->whitespace_count++;
        }
        if (is_punctuation(text[i])) {
            stats->punctuation_count++;
        }
    }

    return DECODER_OK;
}
