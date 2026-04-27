/**
 * @file sanitize.c
 * @brief UTF-8 sanitization presets and filtering pipeline.
 */

#include "decoder_internal.h"

decoder_sanitize_options_t decoder_sanitize_defaults(void) {
    decoder_sanitize_options_t opts;
    memset(&opts, 0, sizeof(opts));
    return opts;
}

decoder_sanitize_options_t decoder_sanitize_preset_llm(void) {
    decoder_sanitize_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.strip_control_chars = true;
    opts.strip_format_chars = true;
    opts.strip_replacement_chars = true;
    opts.normalize_whitespace = true;
    opts.normalize_newlines = true;
    return opts;
}

decoder_sanitize_options_t decoder_sanitize_preset_pdf(void) {
    decoder_sanitize_options_t opts = decoder_sanitize_preset_llm();
    opts.unwrap_lines = true;
    return opts;
}

static bool should_strip_cp(uint32_t cp, const decoder_sanitize_options_t *opts) {
    if (opts->strip_control_chars) {
        if (cp < 0x20 && cp != 0x09 && cp != 0x0A && cp != 0x0D) {
            return true;
        }
        if (cp >= 0x7F && cp <= 0x9F && cp != 0x85) {
            return true;
        }
    }

    if (opts->strip_format_chars) {
        general_category_t cat = get_general_category(cp);
        if (cat == CATEGORY_OTHER_FORMAT) {
            return true;
        }
    }

    if (opts->strip_replacement_chars && cp == 0xFFFD) {
        return true;
    }

    if (opts->strip_private_use) {
        general_category_t cat = get_general_category(cp);
        if (cat == CATEGORY_OTHER_PRIVATE_USE) {
            return true;
        }
    }

    if (opts->strip_surrogates && cp >= 0xD800 && cp <= 0xDFFF) {
        return true;
    }

    return false;
}

decoder_status_t decoder_sanitize_text(const uint8_t *input, size_t input_len,
                                       const decoder_sanitize_options_t *options, uint8_t *output,
                                       size_t output_cap, size_t *output_len) {
    if (!input || !output || !output_len || !options) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    if (input_len == 0) {
        *output_len = 0;
        return DECODER_SUCCESS;
    }

    decoder_workspace_t *workspace = decoder_thread_workspace();
    uint32_t *codepoints;
    size_t chars_written = 0;

    WORKSPACE_DECODE_UTF8(input, input_len, workspace, &codepoints, &chars_written);

    if (!decoder_workspace_ensure_process(workspace, chars_written)) {
        return DECODER_ERROR_OUT_OF_MEMORY;
    }
    uint32_t *filtered = workspace->process_buf;

    size_t out_idx = 0;
    bool prev_was_ws = false;
    bool prev_was_newline = false;

    for (size_t i = 0; i < chars_written; i++) {
        uint32_t cp = codepoints[i];

        if (should_strip_cp(cp, options)) {
            continue;
        }

        if (options->normalize_newlines) {
            if (cp == 0x0D) {
                if (i + 1 < chars_written && codepoints[i + 1] == 0x0A) {
                    i++;
                }
                cp = 0x0A;
            } else if (cp == 0x85 || cp == 0x2028 || cp == 0x2029) {
                cp = 0x0A;
            }

            if (cp == 0x0A) {
                if (prev_was_newline && options->normalize_whitespace) {
                }
                prev_was_newline = true;
                prev_was_ws = true;
                filtered[out_idx++] = cp;
                continue;
            }
            prev_was_newline = false;
        }

        if (options->normalize_whitespace) {
            bool is_ws = is_whitespace(cp);
            if (is_ws) {
                if (prev_was_ws) {
                    continue;
                }
                prev_was_ws = true;
                filtered[out_idx++] = 0x20;
                continue;
            }
            prev_was_ws = false;
        }

        filtered[out_idx++] = cp;
    }

    if (options->unwrap_lines && out_idx > 0) {
        size_t dst = 0;
        for (size_t i = 0; i < out_idx; i++) {
            if (filtered[i] != 0x0A) {
                filtered[dst++] = filtered[i];
                continue;
            }

            if (i + 1 < out_idx && filtered[i + 1] == 0x0A) {
                filtered[dst++] = 0x0A;
                continue;
            }

            if (dst > 0 && filtered[dst - 1] == 0x0A) {
                filtered[dst++] = 0x0A;
                continue;
            }

            if (i + 1 >= out_idx) {
                filtered[dst++] = 0x0A;
                continue;
            }

            uint32_t prev_nonws = 0;
            for (size_t k = dst; k > 0; k--) {
                uint32_t c = filtered[k - 1];
                if (c != 0x20 && c != 0x09) {
                    prev_nonws = c;
                    break;
                }
            }

            uint32_t next_nonws = 0;
            for (size_t k = i + 1; k < out_idx; k++) {
                if (filtered[k] != 0x20 && filtered[k] != 0x09) {
                    next_nonws = filtered[k];
                    break;
                }
            }

            bool is_terminal = (prev_nonws == '.' || prev_nonws == '!' || prev_nonws == '?' ||
                                prev_nonws == ':' || prev_nonws == ';');
            bool next_is_upper = (next_nonws >= 'A' && next_nonws <= 'Z') ||
                                 (next_nonws >= 0xC0 && next_nonws <= 0x024F &&
                                  next_nonws != 0xDF);

            if (is_terminal && next_is_upper) {
                filtered[dst++] = 0x0A;
            } else if (next_nonws == 0 || next_nonws == 0x0A) {
                filtered[dst++] = 0x0A;
            } else if (dst > 0 && filtered[dst - 1] != 0x20) {
                filtered[dst++] = 0x20;
            }
        }
        out_idx = dst;
    }

    size_t bytes_written;
    int ret = decoder_utf32_to_utf8(filtered, out_idx, output, output_cap, &bytes_written);
    if (ret != 0) {
        *output_len = 0;
        return DECODER_ERROR_BUFFER_TOO_SMALL;
    }

    *output_len = bytes_written;
    return DECODER_SUCCESS;
}
