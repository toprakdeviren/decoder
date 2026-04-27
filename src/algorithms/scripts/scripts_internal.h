/**
 * @file scripts_internal.h
 * @brief Shared internal helpers for the split UAX #24 scripts module.
 */

#ifndef DECODER_ALGORITHMS_SCRIPTS_INTERNAL_H
#define DECODER_ALGORITHMS_SCRIPTS_INTERNAL_H

#include "../../internal/scripts.h"
#include "character_database.h"
#include "lut_uax24_scripts.h"

#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define SCRIPTS_MAYBE_UNUSED __attribute__((unused))
#else
#define SCRIPTS_MAYBE_UNUSED
#endif

static inline decoder_script_t scripts_lookup_codepoint(uint32_t cp) {
    if (cp < 128) {
        return (decoder_script_t)ascii_script_table[cp];
    }

    if (cp > 0x10FFFF) {
        return SCRIPT_UNKNOWN;
    }

    uint32_t block = cp >> 8;
    size_t start = script_stage1_start[block];
    size_t end = script_stage1_end[block];

    for (size_t i = start; i < end; i++) {
        if (cp >= script_ranges[i].start && cp <= script_ranges[i].end) {
            return (decoder_script_t)script_ranges[i].value;
        }
    }

    return SCRIPT_UNKNOWN;
}

static inline decoder_script_t scripts_get_fast(uint32_t cp) {
    if (cp < 128) {
        return (decoder_script_t)ascii_script_table[cp];
    }

    size_t high = cp >> 8;
    if (high >= 4352) {
        return SCRIPT_UNKNOWN;
    }

    size_t left = script_stage1_start[high];
    size_t right = script_stage1_end[high];

    while (left < right) {
        size_t mid = left + (right - left) / 2;
        if (cp < script_ranges[mid].start) {
            right = mid;
        } else if (cp > script_ranges[mid].end) {
            left = mid + 1;
        } else {
            return (decoder_script_t)script_ranges[mid].value;
        }
    }

    return SCRIPT_UNKNOWN;
}

#endif /* DECODER_ALGORITHMS_SCRIPTS_INTERNAL_H */
