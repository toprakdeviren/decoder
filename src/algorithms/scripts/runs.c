/**
 * @file runs.c
 * @brief Script run detection and run-list lifetime helpers.
 */

#include "scripts_internal.h"

static script_runs_t *init_script_runs(size_t initial_capacity) {
    script_runs_t *runs = malloc(sizeof(script_runs_t));
    if (!runs) {
        return NULL;
    }

    runs->runs = malloc(initial_capacity * sizeof(script_run_t));
    if (!runs->runs) {
        free(runs);
        return NULL;
    }

    runs->count = 0;
    runs->capacity = initial_capacity;
    return runs;
}

static int resize_script_runs(script_runs_t *runs, size_t new_capacity) {
    if (!runs) {
        return -1;
    }

    script_run_t *new_runs = realloc(runs->runs, new_capacity * sizeof(script_run_t));
    if (!new_runs) {
        return -1;
    }

    runs->runs = new_runs;
    runs->capacity = new_capacity;
    return 0;
}

static bool is_nonspacing_mark(uint32_t cp) {
    return get_general_category(cp) == CATEGORY_MARK_NONSPACING;
}

static bool is_combining_mark(uint32_t cp) {
    return is_nonspacing_mark(cp);
}

static decoder_script_t resolve_script_for_character(const uint32_t *text, size_t length,
                                                     size_t pos) {
    if (pos >= length) {
        return SCRIPT_UNKNOWN;
    }

    uint32_t cp = text[pos];
    decoder_script_t script = get_script(cp);

    if (is_combining_mark(cp) && pos > 0) {
        decoder_script_t prev_script = get_script(text[pos - 1]);
        if (prev_script != SCRIPT_COMMON && prev_script != SCRIPT_INHERITED) {
            return prev_script;
        }
    }

    return script;
}

script_runs_t *detect_script_runs(const uint32_t *text, size_t length) {
    if (!text || length == 0) {
        return NULL;
    }

    script_runs_t *runs = init_script_runs(16);
    if (!runs) {
        return NULL;
    }

    size_t current_start = 0;
    decoder_script_t current_script = resolve_script_for_character(text, length, 0);
    bool current_is_common = (current_script == SCRIPT_COMMON);
    bool current_is_inherited = (current_script == SCRIPT_INHERITED);

    for (size_t i = 1; i <= length; i++) {
        decoder_script_t script =
            (i < length) ? resolve_script_for_character(text, length, i) : SCRIPT_UNKNOWN;
        bool is_common = (script == SCRIPT_COMMON);
        bool is_inherited = (script == SCRIPT_INHERITED);
        bool should_break = false;

        if (i == length) {
            should_break = true;
        } else if (script != current_script && !is_common && !is_inherited &&
                   !current_is_common && !current_is_inherited) {
            should_break = true;
        } else if (is_combining_mark(text[i])) {
            continue;
        } else if ((current_is_common || current_is_inherited) && !is_common && !is_inherited) {
            current_script = script;
            current_is_common = false;
            current_is_inherited = false;
        }

        if (should_break) {
            if (runs->count >= runs->capacity) {
                if (resize_script_runs(runs, runs->capacity * 2) != 0) {
                    script_runs_free(runs);
                    return NULL;
                }
            }

            script_run_t *run = &runs->runs[runs->count++];
            run->script = current_script;
            run->start = current_start;
            run->end = i;
            run->is_common = current_is_common;
            run->is_inherited = current_is_inherited;

            current_start = i;
            current_script = script;
            current_is_common = is_common;
            current_is_inherited = is_inherited;
        }
    }

    return runs;
}

void script_runs_free(script_runs_t *runs) {
    if (runs) {
        free(runs->runs);
        free(runs);
    }
}

script_run_t *script_runs_get(script_runs_t *runs, size_t index) {
    if (!runs || index >= runs->count) {
        return NULL;
    }
    return &runs->runs[index];
}
