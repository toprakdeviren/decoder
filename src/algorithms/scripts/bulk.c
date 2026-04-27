/**
 * @file bulk.c
 * @brief Bulk script lookup and mixed-script scanning helpers.
 */

#include "scripts_internal.h"

void detect_scripts_bulk(const uint32_t *input, size_t length, uint8_t *output) {
    if (!input || !output) {
        return;
    }

    size_t i = 0;
    for (; i + 4 <= length; i += 4) {
        output[i] = (uint8_t)scripts_get_fast(input[i]);
        output[i + 1] = (uint8_t)scripts_get_fast(input[i + 1]);
        output[i + 2] = (uint8_t)scripts_get_fast(input[i + 2]);
        output[i + 3] = (uint8_t)scripts_get_fast(input[i + 3]);
    }

    for (; i < length; i++) {
        output[i] = (uint8_t)scripts_get_fast(input[i]);
    }
}

bool is_script_mixed_bulk(const uint32_t *input, size_t length) {
    if (!input || length == 0) {
        return false;
    }

    decoder_script_t first_strong = SCRIPT_UNKNOWN;

    for (size_t i = 0; i < length; i++) {
        decoder_script_t script = scripts_get_fast(input[i]);

        if (script == SCRIPT_COMMON || script == SCRIPT_INHERITED || script == SCRIPT_UNKNOWN) {
            continue;
        }

        if (first_strong == SCRIPT_UNKNOWN) {
            first_strong = script;
        } else if (script != first_strong) {
            return true;
        }
    }

    return false;
}
