/**
 * @file unification.c
 * @brief Mutable script-range manager with priority-based conflict resolution.
 *
 * The engine is an in-memory tool — distinct from the static UCD-backed
 * `decoder_get_script` lookup. Callers build up a list of script ranges
 * (potentially from multiple sources: UCD, legacy mappings, custom labels),
 * then use the engine to detect overlaps, resolve conflicts by priority,
 * and look up which script "wins" at a given code point.
 *
 * Algorithmic notes:
 *   - Ranges live in a dynamic array; capacity grows by doubling.
 *   - Overlap detection is O(n²). Acceptable for the diagnostic workloads
 *     this engine is meant for (tens to a few hundred ranges).
 *   - Lookup walks all ranges and returns the best (highest-priority)
 *     match; UCD-authoritative status is the tie-breaker.
 *   - Gap detection merges overlapping inputs before reporting gaps so the
 *     output is a clean uncovered-region list.
 */

#include "scripts_internal.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "decoder.h"

#define INITIAL_CAPACITY 16

static void copy_label(char *dst, const char *src) {
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    for (; i + 1 < DECODER_SCRIPT_LABEL_MAX && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static bool grow_if_needed(decoder_script_unification_t *engine) {
    if (engine->range_count < engine->range_capacity) {
        return true;
    }
    size_t new_cap = engine->range_capacity == 0 ? INITIAL_CAPACITY : engine->range_capacity * 2;
    decoder_script_range_t *new_ranges =
        (decoder_script_range_t *)realloc(engine->ranges, new_cap * sizeof(decoder_script_range_t));
    if (!new_ranges) {
        return false;
    }
    engine->ranges = new_ranges;
    engine->range_capacity = new_cap;
    return true;
}

// Returns positive when `a` outranks `b`, negative when `b` outranks `a`, 0 on tie.
//
// In STRICT mode the resolver compares by priority (lower priority value
// wins) and uses `ucd_authoritative` as a tie-breaker. In LENIENT mode the
// resolver ignores both: the caller's add-order is the only signal, so this
// helper always reports a tie and `get_script` / `resolve_conflicts` keep
// the first-added entry.
static int compare_authority(const decoder_script_range_t *a,
                              const decoder_script_range_t *b,
                              decoder_script_resolution_mode_t mode) {
    if (mode == DECODER_SCRIPT_RESOLUTION_LENIENT) {
        return 0;
    }
    if (a->priority != b->priority) {
        return (int)b->priority - (int)a->priority;
    }
    if (a->ucd_authoritative != b->ucd_authoritative) {
        return a->ucd_authoritative ? 1 : -1;
    }
    return 0;
}

bool decoder_script_unification_init(decoder_script_unification_t *engine,
                                     decoder_script_resolution_mode_t mode, bool strict_mode) {
    if (!engine) {
        return false;
    }
    engine->ranges = NULL;
    engine->range_count = 0;
    engine->range_capacity = 0;
    engine->mode = mode;
    engine->strict_mode = strict_mode;
    return true;
}

void decoder_script_unification_cleanup(decoder_script_unification_t *engine) {
    if (!engine) {
        return;
    }
    free(engine->ranges);
    engine->ranges = NULL;
    engine->range_count = 0;
    engine->range_capacity = 0;
}

bool decoder_script_unification_add_range(decoder_script_unification_t *engine, uint32_t start,
                                          uint32_t end, const char *script,
                                          decoder_script_priority_t priority,
                                          bool ucd_authoritative, const char *source) {
    if (!engine || !script || start > end) {
        return false;
    }
    if (!grow_if_needed(engine)) {
        return false;
    }
    decoder_script_range_t *slot = &engine->ranges[engine->range_count];
    memset(slot, 0, sizeof(*slot));
    slot->start = start;
    slot->end = end;
    slot->priority = priority;
    slot->ucd_authoritative = ucd_authoritative;
    copy_label(slot->script, script);
    copy_label(slot->source, source);
    engine->range_count++;
    return true;
}

static bool ranges_overlap(const decoder_script_range_t *a, const decoder_script_range_t *b,
                            uint32_t *out_start, uint32_t *out_end) {
    uint32_t s = a->start > b->start ? a->start : b->start;
    uint32_t e = a->end < b->end ? a->end : b->end;
    if (s > e) {
        return false;
    }
    if (out_start) *out_start = s;
    if (out_end) *out_end = e;
    return true;
}

bool decoder_script_unification_resolve_conflicts(decoder_script_unification_t *engine,
                                                  decoder_script_conflict_result_t *conflicts,
                                                  size_t max_conflicts, size_t *conflict_count) {
    if (!engine || !conflict_count) {
        return false;
    }
    *conflict_count = 0;
    if (!conflicts || max_conflicts == 0) {
        return true;
    }
    for (size_t i = 0; i < engine->range_count; i++) {
        for (size_t j = i + 1; j < engine->range_count; j++) {
            uint32_t s, e;
            if (!ranges_overlap(&engine->ranges[i], &engine->ranges[j], &s, &e)) {
                continue;
            }
            // Tie / LENIENT: i was added first, so it wins.
            const decoder_script_range_t *winner =
                compare_authority(&engine->ranges[i], &engine->ranges[j], engine->mode) >= 0
                    ? &engine->ranges[i]
                    : &engine->ranges[j];
            if (*conflict_count >= max_conflicts) {
                return true;  // truncated; not an error
            }
            decoder_script_conflict_result_t *out = &conflicts[*conflict_count];
            out->start = s;
            out->end = e;
            copy_label(out->resolved_script, winner->script);
            (*conflict_count)++;
        }
    }
    return true;
}

const char *decoder_script_unification_get_script(const decoder_script_unification_t *engine,
                                                  uint32_t cp) {
    if (!engine) {
        return NULL;
    }
    const decoder_script_range_t *best = NULL;
    for (size_t i = 0; i < engine->range_count; i++) {
        const decoder_script_range_t *r = &engine->ranges[i];
        if (cp < r->start || cp > r->end) {
            continue;
        }
        // Tie / LENIENT: keep the first-added range that covers cp.
        if (!best || compare_authority(r, best, engine->mode) > 0) {
            best = r;
        }
    }
    return best ? best->script : NULL;
}

// Sort + merge a copy of the engine's ranges, then walk [lo, hi] to emit gaps.
typedef struct {
    uint32_t start;
    uint32_t end;
} interval_t;

static int compare_interval(const void *a, const void *b) {
    uint32_t sa = ((const interval_t *)a)->start;
    uint32_t sb = ((const interval_t *)b)->start;
    if (sa < sb) return -1;
    if (sa > sb) return 1;
    return 0;
}

bool decoder_script_unification_find_gaps(const decoder_script_unification_t *engine,
                                          uint32_t start, uint32_t end,
                                          decoder_script_range_t *gaps, size_t max_gaps,
                                          size_t *gap_count) {
    if (!engine || !gap_count || start > end) {
        return false;
    }
    *gap_count = 0;
    if (!gaps || max_gaps == 0) {
        return true;
    }

    interval_t *iv = NULL;
    size_t iv_count = 0;
    if (engine->range_count > 0) {
        iv = (interval_t *)malloc(engine->range_count * sizeof(interval_t));
        if (!iv) {
            return false;
        }
        for (size_t i = 0; i < engine->range_count; i++) {
            uint32_t rs = engine->ranges[i].start;
            uint32_t re = engine->ranges[i].end;
            if (re < start || rs > end) continue;  // outside window
            iv[iv_count].start = rs < start ? start : rs;
            iv[iv_count].end = re > end ? end : re;
            iv_count++;
        }
        qsort(iv, iv_count, sizeof(interval_t), compare_interval);
    }

    // Merge adjacent / overlapping intervals.
    size_t merged = 0;
    for (size_t i = 0; i < iv_count; i++) {
        if (merged == 0 || iv[i].start > iv[merged - 1].end + 1) {
            iv[merged++] = iv[i];
        } else if (iv[i].end > iv[merged - 1].end) {
            iv[merged - 1].end = iv[i].end;
        }
    }

    // Walk [start, end], emitting gaps.
    uint32_t cursor = start;
    for (size_t i = 0; i < merged; i++) {
        if (iv[i].start > cursor) {
            if (*gap_count >= max_gaps) goto done;
            decoder_script_range_t *g = &gaps[*gap_count];
            memset(g, 0, sizeof(*g));
            g->start = cursor;
            g->end = iv[i].start - 1;
            (*gap_count)++;
        }
        if (iv[i].end + 1 > cursor) {
            cursor = iv[i].end + 1;
        }
        if (cursor > end) break;
    }
    if (cursor <= end && *gap_count < max_gaps) {
        decoder_script_range_t *g = &gaps[*gap_count];
        memset(g, 0, sizeof(*g));
        g->start = cursor;
        g->end = end;
        (*gap_count)++;
    }

done:
    free(iv);
    return true;
}
