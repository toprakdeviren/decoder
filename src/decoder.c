/**
 * @file decoder.c
 * @brief Top-level UTF-8 pipeline entry points.
 *
 * This file is the public implementation-facing entry point for the high-level
 * Decoder pipeline API declared in include/decoder.h. The heavy lifting lives
 * in focused helper modules under src/decoder/, but the most visible lifecycle
 * and convenience APIs stay here so the source tree still has a clear
 * "decoder.c" facade at the top level.
 */

#include "decoder/decoder_internal.h"

void decoder_pipeline_init(void) {
    decoder_init();
}

void decoder_pipeline_cleanup(void) {
    decoder_cleanup();
}

const char *decoder_pipeline_version(void) {
    return DECODER_VERSION_FULL;
}

decoder_status_t decoder_normalize_text(const uint8_t *input, size_t input_len,
                                        decoder_normalization_form_t form, uint8_t *output,
                                        size_t output_cap, size_t *output_len) {
    if (!input || !output || !output_len) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    return (decoder_status_t)decoder_normalize_utf8(input, input_len, form, output, output_cap,
                                                    output_len);
}

bool decoder_text_is_normalized(const uint8_t *input, size_t input_len,
                                decoder_normalization_form_t form) {
    if (!input || input_len == 0) {
        return true;
    }

    return decoder_is_normalized_utf8(input, input_len, form);
}

decoder_status_t decoder_casefold_text(const uint8_t *input, size_t input_len, uint8_t *output,
                                       size_t output_cap, size_t *output_len) {
    if (!input || !output || !output_len) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    if (input_len == 0) {
        *output_len = 0;
        return DECODER_SUCCESS;
    }

    return (decoder_status_t)decoder_utf8_case_fold(input, input_len, output, output_cap,
                                                    output_len);
}

decoder_pipeline_config_t decoder_pipeline_defaults(void) {
    decoder_pipeline_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.norm_form = DECODER_NFC;
    cfg.case_fold = false;
    cfg.sanitize = false;
    cfg.security_scan = false;
    cfg.sanitize_opts = decoder_sanitize_defaults();
    return cfg;
}

decoder_pipeline_config_t decoder_pipeline_preset_llm(void) {
    decoder_pipeline_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.norm_form = DECODER_NFC;
    cfg.case_fold = true;
    cfg.sanitize = true;
    cfg.security_scan = true;
    cfg.sanitize_opts = decoder_sanitize_preset_llm();
    return cfg;
}

decoder_status_t decoder_pipeline_process(const uint8_t *input, size_t input_len,
                                          const decoder_pipeline_config_t *config, uint8_t *output,
                                          size_t output_cap, decoder_pipeline_result_t *result) {
    if (!input || !config || !output || !result) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    memset(result, 0, sizeof(*result));

    if (input_len == 0) {
        result->status = DECODER_SUCCESS;
        result->output_len = 0;
        result->was_normalized = true;
        return DECODER_SUCCESS;
    }

    if (!decoder_is_valid_utf8(input, input_len)) {
        result->status = DECODER_ERROR_INVALID_UTF8;
        return DECODER_ERROR_INVALID_UTF8;
    }

    result->was_normalized = decoder_text_is_normalized(input, input_len, config->norm_form);

    if (input_len > (SIZE_MAX / 4) - 16) {
        result->status = DECODER_ERROR_OUT_OF_MEMORY;
        return DECODER_ERROR_OUT_OF_MEMORY;
    }

    uint8_t stack_tmp[4096];
    size_t tmp_cap = (input_len * 4 > sizeof(stack_tmp)) ? input_len * 4 : sizeof(stack_tmp);
    bool tmp_heap = (tmp_cap > sizeof(stack_tmp));
    uint8_t *tmp_buf = tmp_heap ? (uint8_t *)malloc(tmp_cap) : stack_tmp;
    if (!tmp_buf) {
        result->status = DECODER_ERROR_OUT_OF_MEMORY;
        return DECODER_ERROR_OUT_OF_MEMORY;
    }

    const uint8_t *current = input;
    size_t current_len = input_len;
    size_t written;
    decoder_status_t ret;

    if (!result->was_normalized) {
        ret = decoder_normalize_text(current, current_len, config->norm_form, tmp_buf, tmp_cap,
                                     &written);
        if (ret != DECODER_SUCCESS) {
            if (tmp_heap) {
                free(tmp_buf);
            }
            result->status = ret;
            return ret;
        }
        current = tmp_buf;
        current_len = written;
    }

    if (config->sanitize) {
        uint8_t *sanitize_dst = (current == tmp_buf) ? output : tmp_buf;
        size_t sanitize_cap = (current == tmp_buf) ? output_cap : tmp_cap;

        ret = decoder_sanitize_text(current, current_len, &config->sanitize_opts, sanitize_dst,
                                    sanitize_cap, &written);
        if (ret != DECODER_SUCCESS) {
            if (tmp_heap) {
                free(tmp_buf);
            }
            result->status = ret;
            return ret;
        }
        current = sanitize_dst;
        current_len = written;
    }

    if (config->case_fold) {
        uint8_t *fold_dst = (current == tmp_buf) ? output : tmp_buf;
        size_t fold_cap = (current == tmp_buf) ? output_cap : tmp_cap;

        ret = decoder_casefold_text(current, current_len, fold_dst, fold_cap, &written);
        if (ret != DECODER_SUCCESS) {
            if (tmp_heap) {
                free(tmp_buf);
            }
            result->status = ret;
            return ret;
        }
        current = fold_dst;
        current_len = written;
    }

    if (config->security_scan) {
        ret = decoder_security_scan(current, current_len, &result->security);
        if (ret != DECODER_SUCCESS) {
            if (tmp_heap) {
                free(tmp_buf);
            }
            result->status = ret;
            return ret;
        }
    }

    if (current != output) {
        if (current_len > output_cap) {
            if (tmp_heap) {
                free(tmp_buf);
            }
            result->status = DECODER_ERROR_BUFFER_TOO_SMALL;
            return DECODER_ERROR_BUFFER_TOO_SMALL;
        }
        memcpy(output, current, current_len);
    }

    result->output_len = current_len;
    result->status = DECODER_SUCCESS;

    if (tmp_heap) {
        free(tmp_buf);
    }
    return DECODER_SUCCESS;
}
