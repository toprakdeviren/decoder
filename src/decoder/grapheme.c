/**
 * @file grapheme.c
 * @brief UTF-8-native grapheme iterator and helpers.
 */

#include "decoder_internal.h"

typedef struct {
    const uint8_t *input;
    size_t input_len;
    uint32_t *codepoints;
    size_t cp_count;
    size_t *byte_offsets;
    decoder_grapheme_iter_t cp_iter;
    bool heap_alloc;
} utf8_grapheme_state_t;

_Static_assert(sizeof(utf8_grapheme_state_t) <= 128,
               "UTF-8 grapheme state exceeds opaque buffer size");

static bool grapheme_first_codepoint_is_emoji(const utf8_grapheme_state_t *state,
                                              const decoder_segment_t *seg) {
    if (seg->start >= state->cp_count) {
        return false;
    }

    uint32_t first_cp = state->codepoints[seg->start];
    if (first_cp >= 0x1F600 && first_cp <= 0x1F64F) return true;
    if (first_cp >= 0x1F300 && first_cp <= 0x1F5FF) return true;
    if (first_cp >= 0x1F680 && first_cp <= 0x1F6FF) return true;
    if (first_cp >= 0x1F900 && first_cp <= 0x1F9FF) return true;
    if (first_cp >= 0x1FA00 && first_cp <= 0x1FA6F) return true;
    if (first_cp >= 0x1FA70 && first_cp <= 0x1FAFF) return true;
    if (first_cp >= 0x2600 && first_cp <= 0x26FF) return true;
    if (first_cp >= 0x2700 && first_cp <= 0x27BF) return true;
    if (first_cp >= 0x1F1E6 && first_cp <= 0x1F1FF) return true;

    if ((seg->end - seg->start) > 1) {
        for (size_t j = seg->start + 1; j < seg->end && j < state->cp_count; j++) {
            if (state->codepoints[j] == 0x200D || state->codepoints[j] == 0xFE0F) {
                return true;
            }
        }
    }

    return false;
}

decoder_status_t decoder_utf8_grapheme_iter_init(decoder_utf8_grapheme_iter_t *it,
                                                 const uint8_t *input, size_t input_len) {
    if (!it || (!input && input_len > 0)) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    utf8_grapheme_state_t *state = (utf8_grapheme_state_t *)it->_state;
    memset(state, 0, sizeof(*state));
    state->input = input;
    state->input_len = input_len;

    if (input_len == 0) {
        return DECODER_SUCCESS;
    }

    size_t cp_count = decoder_utf8_char_count(input, input_len);
    if (cp_count == 0) {
        state->cp_count = 0;
        return DECODER_SUCCESS;
    }

    state->codepoints = (uint32_t *)malloc(cp_count * sizeof(uint32_t));
    state->byte_offsets = (size_t *)malloc((cp_count + 1) * sizeof(size_t));
    if (!state->codepoints || !state->byte_offsets) {
        free(state->codepoints);
        free(state->byte_offsets);
        state->codepoints = NULL;
        state->byte_offsets = NULL;
        return DECODER_ERROR_OUT_OF_MEMORY;
    }
    state->heap_alloc = true;

    size_t byte_pos = 0;
    size_t cp_idx = 0;
    while (byte_pos < input_len && cp_idx < cp_count) {
        state->byte_offsets[cp_idx] = byte_pos;
        size_t seq_len = utf8_sequence_length(input[byte_pos]);
        if (seq_len == 0) {
            seq_len = 1;
        }

        uint32_t cp = 0;
        switch (seq_len) {
            case 1:
                cp = input[byte_pos];
                break;
            case 2:
                cp = (input[byte_pos] & 0x1F) << 6 | (input[byte_pos + 1] & 0x3F);
                break;
            case 3:
                cp = (input[byte_pos] & 0x0F) << 12 | (input[byte_pos + 1] & 0x3F) << 6 |
                     (input[byte_pos + 2] & 0x3F);
                break;
            case 4:
                cp = (input[byte_pos] & 0x07) << 18 | (input[byte_pos + 1] & 0x3F) << 12 |
                     (input[byte_pos + 2] & 0x3F) << 6 | (input[byte_pos + 3] & 0x3F);
                break;
        }

        state->codepoints[cp_idx] = cp;
        byte_pos += seq_len;
        cp_idx++;
    }

    state->byte_offsets[cp_idx] = byte_pos;
    state->cp_count = cp_idx;
    decoder_grapheme_iter_init(&state->cp_iter, state->codepoints, state->cp_count);
    return DECODER_SUCCESS;
}

bool decoder_utf8_grapheme_iter_next(decoder_utf8_grapheme_iter_t *it,
                                     decoder_grapheme_t *grapheme) {
    if (!it || !grapheme) {
        return false;
    }

    utf8_grapheme_state_t *state = (utf8_grapheme_state_t *)it->_state;
    if (!state->codepoints || state->cp_count == 0) {
        return false;
    }

    decoder_segment_t seg;
    if (!decoder_grapheme_iter_next(&state->cp_iter, &seg)) {
        return false;
    }

    grapheme->byte_start = state->byte_offsets[seg.start];
    grapheme->byte_end = state->byte_offsets[seg.end];
    grapheme->codepoint_count = seg.end - seg.start;
    grapheme->is_emoji = grapheme_first_codepoint_is_emoji(state, &seg);
    return true;
}

void decoder_utf8_grapheme_iter_reset(decoder_utf8_grapheme_iter_t *it) {
    if (!it) {
        return;
    }

    utf8_grapheme_state_t *state = (utf8_grapheme_state_t *)it->_state;
    if (state->codepoints && state->cp_count > 0) {
        decoder_grapheme_iter_reset(&state->cp_iter);
    }
}

void decoder_utf8_grapheme_iter_free(decoder_utf8_grapheme_iter_t *it) {
    if (!it) {
        return;
    }

    utf8_grapheme_state_t *state = (utf8_grapheme_state_t *)it->_state;
    if (state->heap_alloc) {
        free(state->codepoints);
        free(state->byte_offsets);
        state->codepoints = NULL;
        state->byte_offsets = NULL;
        state->heap_alloc = false;
    }
}

size_t decoder_count_graphemes_utf8(const uint8_t *input, size_t input_len) {
    if (!input || input_len == 0) {
        return 0;
    }

    decoder_utf8_grapheme_iter_t it;
    decoder_status_t ret = decoder_utf8_grapheme_iter_init(&it, input, input_len);
    if (ret != DECODER_SUCCESS) {
        return 0;
    }

    size_t count = 0;
    decoder_grapheme_t grapheme;
    while (decoder_utf8_grapheme_iter_next(&it, &grapheme)) {
        count++;
    }

    decoder_utf8_grapheme_iter_free(&it);
    return count;
}
