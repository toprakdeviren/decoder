/**
 * @file security_internal.h
 * @brief Shared internal helpers for the split UTS #39 security module.
 */

#ifndef DECODER_ALGORITHMS_SECURITY_INTERNAL_H
#define DECODER_ALGORITHMS_SECURITY_INTERNAL_H

#include "../../internal/security.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "character_database.h"
#include "confusables.h"
#include "lut_uts39_confusables.h"
#include "scripts.h"
#include "simd.h"
#include "skeleton_data.h"

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define SECURITY_THREAD_LOCAL _Thread_local
#elif defined(__GNUC__) || defined(__clang__)
#define SECURITY_THREAD_LOCAL __thread
#else
#define SECURITY_THREAD_LOCAL
#endif

#ifndef LIKELY
#define LIKELY(x) __builtin_expect(!!(x), 1)
#endif

#ifndef UNLIKELY
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#endif

#if defined(__GNUC__) || defined(__clang__)
#define SECURITY_MAYBE_UNUSED __attribute__((unused))
#else
#define SECURITY_MAYBE_UNUSED
#endif

struct security_scanner {
    security_level_t level;
    bool check_confusables;
    bool check_bidi;
    bool check_mixed_script;
};

static inline const confusable_entry_t *lookup_confusable(uint32_t cp) {
    if (confusable_hash_size > 0) {
        uint32_t h = confusable_hash_seed;
        h = ((h ^ (cp & 0xFFFF)) * 0x01000193u) & 0xFFFFFFFFu;
        h = ((h ^ (cp >> 16)) * 0x01000193u) & 0xFFFFFFFFu;
        uint32_t slot = h % (uint32_t)confusable_hash_size;

        for (uint32_t probe = 0; probe <= confusable_hash_max_probe; probe++) {
            uint32_t idx = (slot + probe) % (uint32_t)confusable_hash_size;
            const confusable_entry_t *entry = &confusable_hash_table[idx];
            if (entry->source == 0 && entry->target == 0) {
                return NULL;
            }
            if (entry->source == cp) {
                return entry;
            }
        }
    }

    return NULL;
}

#endif /* DECODER_ALGORITHMS_SECURITY_INTERNAL_H */
