#include "internal_api.h"  // IWYU pragma: keep

// =============================================================================
// Text Segmentation (UAX #29)
// =============================================================================

// Grapheme clusters
size_t decoder_next_grapheme(const uint32_t *str, size_t len, size_t pos) {
    if (!str || pos >= len)
        return len;

    decoder_grapheme_iter_t it;
    decoder_grapheme_iter_init(&it, str, len);
    decoder_segment_t seg;

    while (decoder_grapheme_iter_next(&it, &seg)) {
        if (seg.end > pos) {
            return seg.end;
        }
    }
    return len;
}

size_t decoder_prev_grapheme(const uint32_t *str, size_t len, size_t pos) {
    if (!str || pos == 0 || pos > len)
        return 0;

    for (size_t i = pos - 1; i > 0; i--) {
        if (decoder_is_grapheme_boundary(str, len, i)) {
            return i;
        }
    }
    return 0;
}

// decoder_count_graphemes is implemented in the boundaries module.

// Word boundaries
size_t decoder_next_word(const uint32_t *str, size_t len, size_t pos) {
    if (!str || pos >= len)
        return len;

    decoder_word_iter_t it;
    decoder_word_iter_init(&it, str, len);
    decoder_segment_t seg;

    while (decoder_word_iter_next(&it, &seg)) {
        if (seg.end > pos) {
            return seg.end;
        }
    }
    return len;
}

size_t decoder_prev_word(const uint32_t *str, size_t len, size_t pos) {
    if (!str || pos == 0 || pos > len)
        return 0;

    for (size_t i = pos - 1; i > 0; i--) {
        if (decoder_is_word_boundary(str, len, i)) {
            return i;
        }
    }
    return 0;
}

// decoder_count_words is implemented in the boundaries module.

// decoder_is_word_boundary is implemented in the boundaries module.

// Sentence boundaries
size_t decoder_next_sentence(const uint32_t *str, size_t len, size_t pos) {
    if (!str || pos >= len)
        return len;

    decoder_sentence_iter_t it;
    decoder_sentence_iter_init(&it, str, len);
    decoder_segment_t seg;

    while (decoder_sentence_iter_next(&it, &seg)) {
        if (seg.end > pos) {
            return seg.end;
        }
    }
    return len;
}

size_t decoder_prev_sentence(const uint32_t *str, size_t len, size_t pos) {
    if (!str || pos == 0 || pos > len)
        return 0;

    for (size_t i = pos - 1; i > 0; i--) {
        if (decoder_is_sentence_boundary(str, len, i)) {
            return i;
        }
    }
    return 0;
}

// decoder_count_sentences is implemented in the boundaries module.

// decoder_is_sentence_boundary is implemented in the boundaries module.

// =============================================================================
// Boundary Statistics (segment.h)
// =============================================================================

int decoder_get_boundary_stats(const uint32_t *str, size_t len, decoder_boundary_stats_t *stats) {
    if (!str || !stats)
        return DECODER_ERROR_INVALID_INPUT;

    decoder_boundary_statistics_t internal;
    int res = decoder_collect_boundary_statistics(str, len, &internal);
    if (res != 0)
        return DECODER_ERROR_INVALID_INPUT;

    stats->total_chars = internal.total_chars;
    stats->grapheme_count = internal.grapheme_count;
    stats->word_count = internal.word_count;
    stats->sentence_count = internal.sentence_count;
    stats->whitespace_count = internal.whitespace_count;
    stats->punctuation_count = internal.punctuation_count;

    return DECODER_SUCCESS;
}
