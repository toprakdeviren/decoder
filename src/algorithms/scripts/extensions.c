/**
 * @file extensions.c
 * @brief Script_Extensions allocation and lookup helpers.
 */

#include "scripts_internal.h"

static script_extensions_t *init_script_extensions(size_t initial_capacity) {
    script_extensions_t *ext = malloc(sizeof(script_extensions_t));
    if (!ext) {
        return NULL;
    }

    ext->scripts = malloc(initial_capacity * sizeof(decoder_script_t));
    if (!ext->scripts) {
        free(ext);
        return NULL;
    }

    ext->count = 0;
    ext->capacity = initial_capacity;
    return ext;
}

script_extensions_t *get_script_extensions(uint32_t cp) {
    for (size_t i = 0; i < script_extensions_data_count; i++) {
        if (script_extensions_data[i].codepoint == cp) {
            script_extensions_t *ext = init_script_extensions(script_extensions_data[i].count);
            if (!ext) {
                return NULL;
            }

            for (size_t j = 0; j < script_extensions_data[i].count; j++) {
                ext->scripts[j] = script_extensions_data[i].scripts[j];
            }
            ext->count = script_extensions_data[i].count;
            return ext;
        }
    }

    script_extensions_t *ext = init_script_extensions(1);
    if (!ext) {
        return NULL;
    }

    ext->scripts[0] = get_script(cp);
    ext->count = 1;
    return ext;
}

void script_extensions_free(script_extensions_t *extensions) {
    if (extensions) {
        free(extensions->scripts);
        free(extensions);
    }
}
