/**
 * @file analysis.c
 * @brief Higher-level mixed-script and dominant-script analysis.
 */

#include "scripts_internal.h"

bool is_script_mixed(const uint32_t *text, size_t length) {
    if (!text || length == 0) {
        return false;
    }

    script_runs_t *runs = detect_script_runs(text, length);
    if (!runs) {
        return false;
    }

    bool is_mixed = (runs->count > 1);
    script_runs_free(runs);
    return is_mixed;
}

bool is_mixed_script(const uint32_t *text, size_t len) {
    return is_script_mixed(text, len);
}

decoder_script_t get_primary_script(const uint32_t *text, size_t length) {
    if (!text || length == 0) {
        return SCRIPT_UNKNOWN;
    }

    script_runs_t *runs = detect_script_runs(text, length);
    if (!runs || runs->count == 0) {
        return SCRIPT_UNKNOWN;
    }

    size_t max_length = 0;
    decoder_script_t primary_script = SCRIPT_UNKNOWN;

    for (size_t i = 0; i < runs->count; i++) {
        size_t run_length = runs->runs[i].end - runs->runs[i].start;
        if (run_length > max_length) {
            max_length = run_length;
            primary_script = runs->runs[i].script;
        }
    }

    script_runs_free(runs);
    return primary_script;
}

size_t count_scripts(const uint32_t *text, size_t length) {
    if (!text || length == 0) {
        return 0;
    }

    script_runs_t *runs = detect_script_runs(text, length);
    if (!runs) {
        return 0;
    }

    size_t count = runs->count;
    script_runs_free(runs);
    return count;
}
