/**
 * @file normalization.h
 * @brief Internal interfaces for the Unicode normalization engine.
 *
 * This header is private to the library implementation. It exposes the core
 * normalization pipeline, table lookups, optional batch helpers, and a few
 * legacy internal structs still used across the normalization module.
 */

#ifndef DECODER_INTERNAL_NORMALIZATION_H
#define DECODER_INTERNAL_NORMALIZATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "lut_uax15_normalization.h"
#include "workspace.h"

#ifdef __cplusplus
extern "C" {
#endif

// Internal normalization flags used by normalize_advanced().
#define NORM_NFKC_COMPAT (1U << 0)    // Apply NFKC compatibility mappings
#define NORM_CONTROL_CHARS (1U << 1)  // Strip control characters
#define NORM_NEWLINES (1U << 2)       // Normalize newlines
#define NORM_QUOTES (1U << 3)         // Normalize smart quotes
#define NORM_FRACTIONS (1U << 4)      // Normalize fractions
#define NORM_SUPERSCRIPT (1U << 5)    // Convert superscripts
#define NORM_SUBSCRIPT (1U << 6)      // Convert subscripts

// Legacy aliases retained for older internal call sites.
typedef enum {
    NORMALIZATION_NFD = NFD,    // Canonical decomposition
    NORMALIZATION_NFC = NFC,    // Canonical composition
    NORMALIZATION_NFKD = NFKD,  // Compatibility decomposition
    NORMALIZATION_NFKC = NFKC   // Compatibility composition
} normalization_form_alt_t;

// Hangul syllable types for normalization
typedef enum {
    HANGUL_NONE = 0,
    HANGUL_L = 1,   // Leading consonant
    HANGUL_V = 2,   // Vowel
    HANGUL_T = 3,   // Trailing consonant
    HANGUL_LV = 4,  // Leading consonant + Vowel
    HANGUL_LVT = 5  // Leading consonant + Vowel + Trailing consonant
} hangul_type_t;

// Legacy quick-check alias type.
typedef enum {
    QC_YES_ALT = QC_YES,     // Yes, normalized
    QC_NO_ALT = QC_NO,       // No, not normalized
    QC_MAYBE_ALT = QC_MAYBE  // Maybe, need to check
} quick_check_t;

// Hangul constants
#define HANGUL_S_BASE 0xAC00
#define HANGUL_L_BASE 0x1100
#define HANGUL_V_BASE 0x1161
#define HANGUL_T_BASE 0x11A7
#define HANGUL_L_COUNT 19
#define HANGUL_V_COUNT 21
#define HANGUL_T_COUNT 28
#define HANGUL_N_COUNT (HANGUL_V_COUNT * HANGUL_T_COUNT)
#define HANGUL_S_COUNT (HANGUL_L_COUNT * HANGUL_N_COUNT)

// Core normalization engine.
int normalize(normalization_form_t form, const uint32_t *input, size_t len, uint32_t *output,
              size_t cap, size_t *out_len);

int normalize_with_workspace(normalization_form_t form, const uint32_t *input, size_t len,
                             uint32_t *output, size_t cap, size_t *out_len,
                             decoder_workspace_t *workspace);

// Exact and quick normalization predicates.
bool is_normalized(normalization_form_t form, const uint32_t *text, size_t len);
quick_check_t quick_check(normalization_form_t form, const uint32_t *text, size_t len);

// Decomposition and composition lookups.
const decomposition_entry_t *find_decomposition(uint32_t codepoint);
uint32_t find_composition(uint32_t first, uint32_t second);

// Hangul helpers.
hangul_type_t get_hangul_type(uint32_t cp);

static inline bool normalization_requires_composition(uint32_t cp, normalization_form_t form) {
    if (cp <= 0x7F)
        return false;
    if (form == NFC || form == NFKC) {
        return (cp >= 0x00C0 && cp <= 0x00D6) || (cp >= 0x00D8 && cp <= 0x00DE) ||
               (cp >= 0x00E0 && cp <= 0x00F6) || (cp >= 0x00F8 && cp <= 0x00FE);
    }
    return false;
}

typedef struct {
    size_t hits;
    size_t misses;
    size_t entries;
    size_t collisions;
} normalization_cache_stats_t;

// Optional cache management hooks.
int normalization_cache_init(size_t capacity);
void normalization_cache_cleanup(void);
bool normalization_cache_get(uint32_t cp, decomposition_entry_t *entry);
void normalization_cache_put(uint32_t cp, const decomposition_entry_t *entry);
void normalization_cache_clear(void);
void normalization_cache_get_stats(normalization_cache_stats_t *stats);
void normalization_cache_reset_stats(void);

typedef struct precomputed_decomposition_table_t precomputed_decomposition_table_t;

precomputed_decomposition_table_t *precomputed_decomposition_table_init(void);
void precomputed_decomposition_table_destroy(precomputed_decomposition_table_t *table);
const decomposition_entry_t *precomputed_decomposition_table_lookup(
    const precomputed_decomposition_table_t *table, uint32_t cp);

// ASCII fast path and SIMD-assisted entry points.
bool normalization_is_ascii_text(const uint32_t *text, size_t length);
int normalization_ascii_fast_path(const uint32_t *input, size_t input_length, uint32_t *output,
                                  size_t *output_length, normalization_form_t form);
int normalization_simd_batch_process(const uint32_t *input, size_t input_length, uint32_t *output,
                                     size_t *output_length, normalization_form_t form);

typedef struct {
    uint64_t characters_processed;    // Characters processed
    uint64_t decompositions_applied;  // Decompositions applied
    uint64_t compositions_applied;    // Compositions applied
    uint64_t cache_hits;              // Cache hits
    uint64_t cache_misses;            // Cache misses
    double processing_time;           // Processing time in seconds
    double characters_per_second;     // Processing rate
} normalization_performance_stats_t;

// Optional batch/pipeline support.
typedef struct {
    bool enable_batch_processing;  // Enable batch processing
    bool enable_caching;           // Enable decomposition caching
    bool enable_simd;              // Enable SIMD optimizations
    size_t batch_size;             // Batch size for processing
    size_t cache_size;             // Cache size
} normalization_pipeline_config_t;

typedef struct {
    uint32_t *input_buffer;     // Input text buffer
    uint32_t *output_buffer;    // Output text buffer
    size_t input_length;        // Input length
    size_t output_length;       // Output length
    size_t output_capacity;     // Output capacity
    normalization_form_t form;  // Normalization form
} normalization_batch_context_t;

int normalization_pipeline_batch_process(const uint32_t *input, size_t input_length,
                                         uint32_t *output, size_t *output_length,
                                         normalization_form_t form,
                                         normalization_performance_stats_t *stats);
int normalization_pipeline_init(const normalization_pipeline_config_t *config);
void normalization_pipeline_cleanup(void);
void normalization_performance_stats_reset(normalization_performance_stats_t *stats);

// Internal advanced normalization entry point.
int normalize_advanced(normalization_form_t form, uint32_t flags, const uint32_t *input, size_t len,
                       uint32_t *output, size_t cap, size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* DECODER_INTERNAL_NORMALIZATION_H */
