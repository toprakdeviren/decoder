/**
 * @file stream.c
 * @brief Streaming normalization and case-folding pipeline.
 */

#include "decoder_internal.h"

typedef struct {
    decoder_normalization_form_t form;
    bool case_fold;
    uint8_t pending[256];
    size_t pending_len;
    bool opened;
} stream_state_t;

_Static_assert(sizeof(stream_state_t) <= 512, "Stream state exceeds opaque buffer size");

decoder_stream_config_t decoder_stream_defaults(void) {
    decoder_stream_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.form = DECODER_NFC;
    cfg.case_fold = false;
    return cfg;
}

decoder_status_t decoder_stream_open(decoder_stream_t *stream,
                                     const decoder_stream_config_t *config) {
    if (!stream || !config) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    stream_state_t *state = (stream_state_t *)stream->_state;
    memset(state, 0, sizeof(*state));
    state->form = config->form;
    state->case_fold = config->case_fold;
    state->pending_len = 0;
    state->opened = true;
    return DECODER_SUCCESS;
}

static size_t find_safe_boundary(const uint8_t *buf, size_t len) {
    if (len == 0) {
        return 0;
    }

    size_t pos = len;
    while (pos > 0 && (buf[pos - 1] & 0xC0) == 0x80) {
        pos--;
    }

    if (pos > 0) {
        size_t seq_start = pos - 1;
        size_t expected_len = utf8_sequence_length(buf[seq_start]);
        size_t actual_len = len - seq_start;
        if (actual_len < expected_len) {
            return seq_start;
        }
    }

    size_t check_pos = len;
    size_t boundary = len;
    int checked = 0;

    while (check_pos > 0 && checked < 32) {
        size_t cp_start = check_pos;
        if (cp_start > 0) {
            cp_start--;
        }
        while (cp_start > 0 && (buf[cp_start] & 0xC0) == 0x80) {
            cp_start--;
        }

        size_t seq_len = utf8_sequence_length(buf[cp_start]);
        if (seq_len == 0 || cp_start + seq_len > len) {
            break;
        }

        uint32_t cp = 0;
        switch (seq_len) {
            case 1:
                cp = buf[cp_start];
                break;
            case 2:
                cp = (buf[cp_start] & 0x1F) << 6 | (buf[cp_start + 1] & 0x3F);
                break;
            case 3:
                cp = (buf[cp_start] & 0x0F) << 12 | (buf[cp_start + 1] & 0x3F) << 6 |
                     (buf[cp_start + 2] & 0x3F);
                break;
            case 4:
                cp = (buf[cp_start] & 0x07) << 18 | (buf[cp_start + 1] & 0x3F) << 12 |
                     (buf[cp_start + 2] & 0x3F) << 6 | (buf[cp_start + 3] & 0x3F);
                break;
        }

        uint8_t ccc = decoder_get_combining_class(cp);
        if (ccc == 0) {
            if (boundary < len) {
                boundary = cp_start;
            }
            break;
        }

        boundary = cp_start;
        check_pos = cp_start;
        checked++;
    }

    return boundary;
}

decoder_status_t decoder_stream_feed(decoder_stream_t *stream, const uint8_t *chunk,
                                     size_t chunk_len, uint8_t *output, size_t output_cap,
                                     size_t *output_len) {
    if (!stream || !chunk || !output || !output_len) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    stream_state_t *state = (stream_state_t *)stream->_state;
    if (!state->opened) {
        return DECODER_ERROR_INVALID_ARGUMENT;
    }

    *output_len = 0;

    size_t total_len = state->pending_len + chunk_len;
    if (total_len == 0) {
        return DECODER_SUCCESS;
    }

    uint8_t stack_combined[4096];
    uint8_t *combined =
        (total_len <= sizeof(stack_combined)) ? stack_combined : (uint8_t *)malloc(total_len);
    if (!combined) {
        return DECODER_ERROR_OUT_OF_MEMORY;
    }

    if (state->pending_len > 0) {
        memcpy(combined, state->pending, state->pending_len);
    }
    memcpy(combined + state->pending_len, chunk, chunk_len);

    size_t safe_end = find_safe_boundary(combined, total_len);
    state->pending_len = total_len - safe_end;

    if (state->pending_len > sizeof(state->pending)) {
        if (combined != stack_combined) {
            free(combined);
        }
        return DECODER_ERROR_BUFFER_TOO_SMALL;
    }
    if (state->pending_len > 0) {
        memcpy(state->pending, combined + safe_end, state->pending_len);
    }

    if (safe_end == 0) {
        if (combined != stack_combined) {
            free(combined);
        }
        return DECODER_SUCCESS;
    }

    size_t norm_len;
    decoder_status_t ret =
        decoder_normalize_text(combined, safe_end, state->form, output, output_cap, &norm_len);
    if (combined != stack_combined) {
        free(combined);
    }
    if (ret != DECODER_SUCCESS) {
        return ret;
    }

    if (state->case_fold && norm_len > 0) {
        uint8_t stack_folded[4096];
        bool fold_heap = (norm_len * 2 > sizeof(stack_folded));
        size_t fold_cap = fold_heap ? norm_len * 2 : sizeof(stack_folded);
        uint8_t *fold_buf = fold_heap ? (uint8_t *)malloc(fold_cap) : stack_folded;
        if (!fold_buf) {
            return DECODER_ERROR_OUT_OF_MEMORY;
        }

        size_t folded_len;
        ret = decoder_casefold_text(output, norm_len, fold_buf, fold_cap, &folded_len);
        if (ret == DECODER_SUCCESS) {
            if (folded_len <= output_cap) {
                memcpy(output, fold_buf, folded_len);
                norm_len = folded_len;
            } else {
                ret = DECODER_ERROR_BUFFER_TOO_SMALL;
            }
        }
        if (fold_heap) {
            free(fold_buf);
        }
        if (ret != DECODER_SUCCESS) {
            return ret;
        }
    }

    *output_len = norm_len;
    return DECODER_SUCCESS;
}

decoder_status_t decoder_stream_finish(decoder_stream_t *stream, uint8_t *output, size_t output_cap,
                                       size_t *output_len) {
    if (!stream || !output || !output_len) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    stream_state_t *state = (stream_state_t *)stream->_state;
    *output_len = 0;

    if (!state->opened) {
        return DECODER_ERROR_INVALID_ARGUMENT;
    }

    if (state->pending_len == 0) {
        state->opened = false;
        return DECODER_SUCCESS;
    }

    size_t norm_len;
    decoder_status_t ret = decoder_normalize_text(state->pending, state->pending_len, state->form,
                                                  output, output_cap, &norm_len);
    if (ret != DECODER_SUCCESS) {
        return ret;
    }

    if (state->case_fold && norm_len > 0) {
        uint8_t stack_folded[512];
        size_t fold_cap =
            (norm_len * 2 > sizeof(stack_folded)) ? norm_len * 2 : sizeof(stack_folded);
        bool fold_heap = (fold_cap > sizeof(stack_folded));
        uint8_t *fold_buf = fold_heap ? (uint8_t *)malloc(fold_cap) : stack_folded;
        if (!fold_buf) {
            return DECODER_ERROR_OUT_OF_MEMORY;
        }

        size_t folded_len;
        ret = decoder_casefold_text(output, norm_len, fold_buf, fold_cap, &folded_len);
        if (ret == DECODER_SUCCESS && folded_len <= output_cap) {
            memcpy(output, fold_buf, folded_len);
            norm_len = folded_len;
        }
        if (fold_heap) {
            free(fold_buf);
        }
    }

    *output_len = norm_len;
    state->pending_len = 0;
    state->opened = false;
    return DECODER_SUCCESS;
}
