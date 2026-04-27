/**
 * @file iterators.c
 * @brief Public boundary wrappers, counters, and iterator entry points.
 *
 * This file is the thin adapter layer between `include/segment.h` and the
 * internal rule engines. It does not decide Unicode rules itself.
 *
 * Responsibilities:
 *
 *   - expose decoder_find_*_boundaries() by delegating to segmenter.c
 *   - expose decoder_count_*() with the same cached / fast-path decisions
 *     used by bulk collection
 *   - expose stateful grapheme / word / sentence iterators
 *
 * Grapheme iteration reuses the dedicated forward scanner from grapheme.c.
 * Word and sentence iterators stay intentionally simple and call the stateless
 * predicate while walking forward: they are convenience APIs, not the hot
 * bulk path.
 */
#include "utils.h"

// =============================================================================
// Boundary Collection Helpers
// =============================================================================

/**
 * @brief Helper to generate a segmenter, run segmentation, and destroy.
 */
static int decoder_find_boundaries_impl(decoder_boundary_type_t type, const uint32_t *text,
                                        size_t len, size_t *boundaries, size_t boundaries_cap,
                                        size_t *boundaries_len) {
    if (UNLIKELY(!text || !boundaries || !boundaries_len)) {
        return DECODER_INVALID_INPUT;
    }

    decoder_boundary_segmenter_t seg = {.type = type};
    return decoder_segment_boundaries(&seg, text, len, boundaries, boundaries_cap,
                                      boundaries_len);
}

/**
 * @brief Collect all grapheme boundary offsets into a caller-provided buffer.
 */
int decoder_find_grapheme_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                     size_t boundaries_cap, size_t *boundaries_len) {
    return decoder_find_boundaries_impl(DECODER_BOUNDARY_GRAPHEME, text, len, boundaries,
                                        boundaries_cap, boundaries_len);
}

/**
 * @brief Collect all word boundary offsets into a caller-provided buffer.
 */
int decoder_find_word_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                 size_t boundaries_cap, size_t *boundaries_len) {
    return decoder_find_boundaries_impl(DECODER_BOUNDARY_WORD, text, len, boundaries,
                                        boundaries_cap, boundaries_len);
}

/**
 * @brief Collect all sentence boundary offsets into a caller-provided buffer.
 */
int decoder_find_sentence_boundaries(const uint32_t *text, size_t len, size_t *boundaries,
                                     size_t boundaries_cap, size_t *boundaries_len) {
    return decoder_find_boundaries_impl(DECODER_BOUNDARY_SENTENCE, text, len, boundaries,
                                        boundaries_cap, boundaries_len);
}

// =============================================================================
// Boundary Counting Functions
// =============================================================================

static size_t decoder_count_graphemes_impl(const uint32_t *text, size_t len) {
    if (LIKELY(can_use_ascii_grapheme_bulk_path(text, len))) {
        size_t boundary_count = 1;
        for (size_t i = 1; i <= len; i++) {
            if (i == len || !(text[i - 1] == 0x000D && text[i] == 0x000A)) {
                boundary_count++;
            }
        }
        return boundary_count - 1;
    }

    grapheme_break_property_t *grapheme_props_cache =
        prepare_grapheme_break_property_cache(text, len);
    size_t count = 0;
    size_t pos = 0;

    while (pos < len) {
        pos = grapheme_props_cache ? find_next_grapheme_boundary_cached(text, grapheme_props_cache, len, pos)
                                   : find_next_grapheme_boundary(text, len, pos);
        count++;
    }

    return count;
}

static size_t decoder_count_words_impl(const uint32_t *text, size_t len) {
    size_t boundary_count = 1;
    word_break_property_t *word_props_cache = prepare_word_break_property_cache(text, len);

    for (size_t i = 1; i <= len; i++) {
        if (word_props_cache) {
            boundary_count += decoder_is_word_boundary_cached(word_props_cache, len, i);
        } else {
            boundary_count += decoder_is_word_boundary(text, len, i);
        }
    }

    return boundary_count - 1;
}

static size_t decoder_count_sentences_impl(const uint32_t *text, size_t len) {
    size_t boundary_count = 1;
    sentence_break_property_t *sentence_props_cache =
        prepare_sentence_break_property_cache(text, len);

    for (size_t i = 1; i <= len; i++) {
        if (sentence_props_cache) {
            boundary_count += decoder_is_sentence_boundary_cached(sentence_props_cache, len, i);
        } else {
            boundary_count += decoder_is_sentence_boundary(text, len, i);
        }
    }

    return boundary_count - 1;
}

/**
 * @brief Count grapheme clusters without materializing the boundary array.
 */
size_t decoder_count_graphemes(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text || len == 0)) {
        return 0;
    }
    return decoder_count_graphemes_impl(text, len);
}

/**
 * @brief Count word segments without materializing the boundary array.
 */
size_t decoder_count_words(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text || len == 0)) {
        return 0;
    }
    return decoder_count_words_impl(text, len);
}

/**
 * @brief Count sentence segments without materializing the boundary array.
 */
size_t decoder_count_sentences(const uint32_t *text, size_t len) {
    if (UNLIKELY(!text || len == 0)) {
        return 0;
    }
    return decoder_count_sentences_impl(text, len);
}

// =============================================================================
// Stateful Iterator API
// =============================================================================

// ── Grapheme Iterator ────────────────────────────────────────────────────────

/**
 * @brief Initialize the UTF-32 grapheme iterator.
 */
void decoder_grapheme_iter_init(decoder_grapheme_iter_t *it, const uint32_t *text, size_t len) {
    if (!it)
        return;
    it->text = text;
    it->len = len;
    it->pos = 0;
    it->_prev_prop = 0;
    it->_ri_count = 0;
    it->_in_emoji_seq = false;
    it->_started = false;
}

/**
 * @brief Reset the grapheme iterator to the start of the same input.
 */
void decoder_grapheme_iter_reset(decoder_grapheme_iter_t *it) {
    if (!it)
        return;
    const uint32_t *text = it->text;
    size_t len = it->len;
    decoder_grapheme_iter_init(it, text, len);
}

/**
 * @brief Return the next grapheme segment as a `[start, end)` range.
 */
bool decoder_grapheme_iter_next(decoder_grapheme_iter_t *it, decoder_segment_t *seg) {
    if (!it || !seg || !it->text || it->pos >= it->len)
        return false;

    size_t start = it->pos;
    size_t end = find_next_grapheme_boundary(it->text, it->len, start);

    seg->start = start;
    seg->end = end;
    it->pos = end;
    it->_started = true;
    return true;
}

// ── Word Iterator ────────────────────────────────────────────────────────────

/**
 * @brief Initialize the UTF-32 word iterator.
 */
void decoder_word_iter_init(decoder_word_iter_t *it, const uint32_t *text, size_t len) {
    if (!it)
        return;
    it->text = text;
    it->len = len;
    it->pos = 0;
    it->_prev_prop = 0;
    it->_ri_count = 0;
    it->_started = false;
}

/**
 * @brief Reset the word iterator to the start of the same input.
 */
void decoder_word_iter_reset(decoder_word_iter_t *it) {
    if (!it)
        return;
    const uint32_t *text = it->text;
    size_t len = it->len;
    decoder_word_iter_init(it, text, len);
}

/**
 * @brief Return the next word segment as a `[start, end)` range.
 */
bool decoder_word_iter_next(decoder_word_iter_t *it, decoder_segment_t *seg) {
    if (!it || !seg || !it->text || it->pos >= it->len)
        return false;

    size_t start = it->pos;
    size_t i = start + 1;

    while (i < it->len) {
        if (decoder_is_word_boundary(it->text, it->len, i)) {
            seg->start = start;
            seg->end = i;
            it->pos = i;
            return true;
        }
        i++;
    }

    seg->start = start;
    seg->end = it->len;
    it->pos = it->len;
    return true;
}

// ── Sentence Iterator ────────────────────────────────────────────────────────

/**
 * @brief Initialize the UTF-32 sentence iterator.
 */
void decoder_sentence_iter_init(decoder_sentence_iter_t *it, const uint32_t *text, size_t len) {
    if (!it)
        return;
    it->text = text;
    it->len = len;
    it->pos = 0;
    it->_prev_prop = 0;
    it->_after_term = false;
    it->_started = false;
}

/**
 * @brief Reset the sentence iterator to the start of the same input.
 */
void decoder_sentence_iter_reset(decoder_sentence_iter_t *it) {
    if (!it)
        return;
    const uint32_t *text = it->text;
    size_t len = it->len;
    decoder_sentence_iter_init(it, text, len);
}

/**
 * @brief Return the next sentence segment as a `[start, end)` range.
 */
bool decoder_sentence_iter_next(decoder_sentence_iter_t *it, decoder_segment_t *seg) {
    if (!it || !seg || !it->text || it->pos >= it->len)
        return false;

    size_t start = it->pos;
    for (size_t i = start + 1; i <= it->len; i++) {
        if (decoder_is_sentence_boundary(it->text, it->len, i)) {
            seg->start = start;
            seg->end = i;
            it->pos = i;
            it->_started = true;
            return true;
        }
    }

    return false;
}
