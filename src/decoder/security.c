/**
 * @file security.c
 * @brief UTF-8-native security, skeleton, and text analysis wrappers.
 */

#include "decoder_internal.h"

decoder_status_t decoder_security_scan(const uint8_t *input, size_t input_len,
                                       decoder_security_scan_t *result) {
    if (!input || !result) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    memset(result, 0, sizeof(*result));

    if (input_len == 0) {
        result->is_safe = true;
        return DECODER_SUCCESS;
    }

    decoder_workspace_t *workspace = decoder_thread_workspace();
    uint32_t *codepoints;
    size_t chars_written = 0;

    WORKSPACE_DECODE_UTF8(input, input_len, workspace, &codepoints, &chars_written);

    size_t threats = 0;
    decoder_script_t current_script = SCRIPT_UNKNOWN;

    for (size_t i = 0; i < chars_written; i++) {
        uint32_t cp = codepoints[i];

        if (!result->has_restricted_chars && is_restricted_character(cp)) {
            result->has_restricted_chars = true;
            threats++;
        }

        if (!result->has_invisible_chars && is_invisible_character(cp)) {
            result->has_invisible_chars = true;
            threats++;
        }

        if (!result->has_bidi_override &&
            (cp == 0x202A || cp == 0x202B || cp == 0x202C || cp == 0x202D || cp == 0x202E ||
             cp == 0x2066 || cp == 0x2067 || cp == 0x2068 || cp == 0x2069)) {
            result->has_bidi_override = true;
            threats++;
        }

        if (!result->has_confusable_chars && cp >= 0x80 && find_confusable_mapping(cp) != NULL) {
            result->has_confusable_chars = true;
            threats++;
        }

        if (!result->has_mixed_scripts) {
            decoder_script_t script = get_script(cp);
            if (script != SCRIPT_COMMON && script != SCRIPT_INHERITED) {
                if (current_script == SCRIPT_UNKNOWN) {
                    current_script = script;
                } else if (current_script != script &&
                           get_general_category(cp) != CATEGORY_MARK_NONSPACING) {
                    result->has_mixed_scripts = true;
                    threats++;
                }
            }
        }
    }

    result->threat_count = threats;
    result->is_safe = (threats == 0);
    return DECODER_SUCCESS;
}

decoder_status_t decoder_skeleton_text(const uint8_t *input, size_t input_len, uint8_t *output,
                                       size_t output_cap, size_t *output_len) {
    if (!input || !output || !output_len) {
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

    size_t skel_cap = chars_written * 4 + 16;
    if (!decoder_workspace_ensure_process(workspace, skel_cap)) {
        return DECODER_ERROR_OUT_OF_MEMORY;
    }
    uint32_t *skeleton = workspace->process_buf;

    size_t skel_len;
    int ret = decoder_get_skeleton(codepoints, chars_written, skeleton, skel_cap, &skel_len);
    if (ret != DECODER_SUCCESS) {
        *output_len = 0;
        return (decoder_status_t)ret;
    }

    size_t bytes_written;
    ret = decoder_utf32_to_utf8(skeleton, skel_len, output, output_cap, &bytes_written);
    if (ret != 0) {
        *output_len = 0;
        return DECODER_ERROR_BUFFER_TOO_SMALL;
    }

    *output_len = bytes_written;
    return DECODER_SUCCESS;
}

bool decoder_are_confusable(const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len) {
    if (!a || !b) {
        return false;
    }
    if (a_len == 0 && b_len == 0) {
        return true;
    }
    if (a_len == 0 || b_len == 0) {
        return false;
    }

    uint8_t skel_a[1024];
    uint8_t skel_b[1024];
    size_t skel_a_len;
    size_t skel_b_len;

    decoder_status_t ret_a = decoder_skeleton_text(a, a_len, skel_a, sizeof(skel_a), &skel_a_len);
    decoder_status_t ret_b = decoder_skeleton_text(b, b_len, skel_b, sizeof(skel_b), &skel_b_len);

    if (ret_a != DECODER_SUCCESS || ret_b != DECODER_SUCCESS) {
        return false;
    }
    if (skel_a_len != skel_b_len) {
        return false;
    }

    return memcmp(skel_a, skel_b, skel_a_len) == 0;
}

decoder_status_t decoder_analyze_text(const uint8_t *input, size_t input_len,
                                      decoder_text_stats_t *stats) {
    if (!input || !stats) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    memset(stats, 0, sizeof(*stats));
    stats->bytes = input_len;

    if (input_len == 0) {
        return DECODER_SUCCESS;
    }

    decoder_workspace_t *workspace = decoder_thread_workspace();
    uint32_t *codepoints;
    size_t chars_written = 0;

    WORKSPACE_DECODE_UTF8(input, input_len, workspace, &codepoints, &chars_written);
    stats->codepoints = chars_written;

    for (size_t i = 0; i < chars_written; i++) {
        uint32_t cp = codepoints[i];
        general_category_t cat = get_general_category(cp);

        if (cp <= 0x7F) {
            stats->ascii_count++;
        }
        if (decoder_get_script(cp) == DECODER_SCRIPT_LATIN) {
            stats->latin_count++;
        }
        if (decoder_get_combining_class(cp) > 0 || cat == CATEGORY_MARK_NONSPACING ||
            cat == CATEGORY_MARK_SPACING_COMBINING || cat == CATEGORY_MARK_ENCLOSING) {
            stats->combining_count++;
        }
        if (is_whitespace(cp)) {
            stats->whitespace_count++;
        }
        if (cat == CATEGORY_OTHER_CONTROL) {
            stats->control_count++;
        }
        if (cat >= CATEGORY_PUNCTUATION_CONNECTOR && cat <= CATEGORY_PUNCTUATION_OTHER) {
            stats->punctuation_count++;
        }
    }

    stats->graphemes = decoder_count_graphemes(codepoints, chars_written);
    stats->words = decoder_count_words(codepoints, chars_written);
    stats->sentences = decoder_count_sentences(codepoints, chars_written);

    decoder_utf8_grapheme_iter_t git;
    if (decoder_utf8_grapheme_iter_init(&git, input, input_len) == DECODER_SUCCESS) {
        decoder_grapheme_t grapheme;
        while (decoder_utf8_grapheme_iter_next(&git, &grapheme)) {
            if (grapheme.is_emoji) {
                stats->emoji_count++;
            }
        }
        decoder_utf8_grapheme_iter_free(&git);
    }

    if (chars_written > 0) {
        stats->ascii_ratio = (float)stats->ascii_count / (float)chars_written;
        stats->combining_ratio = (float)stats->combining_count / (float)chars_written;
    }

    return DECODER_SUCCESS;
}
