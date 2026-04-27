#ifndef DECODER_NORMALIZATION_UTILS_H
#define DECODER_NORMALIZATION_UTILS_H

/**
 * @file utils.h
 * @brief Shared internal declarations for the normalization module.
 *
 * This header ties the handwritten normalization engine to the private
 * normalization interfaces and the SIMD/platform helpers. It centralizes the
 * cross-file declarations needed by compose/decompose/core/lookup/simd/pipeline.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "normalization.h"
#include "simd.h"

#if defined(__GNUC__) || defined(__clang__)
#define NORMALIZATION_MAYBE_UNUSED __attribute__((unused))
#else
#define NORMALIZATION_MAYBE_UNUSED
#endif

#define NQC_SAFE_THRESHOLD 0x80

static inline bool is_safe_normalization_chunk_boundary(uint32_t cp) {
    if (cp <= 0x007F)
        return true;
    if (cp >= 0x4E00 && cp <= 0x9FFF)
        return true;
    if (cp == 0x3000 || cp == 0x3001 || cp == 0x3002)
        return true;
    return false;
}

bool recursive_decompose(uint32_t cp, normalization_form_t form, uint32_t *buffer, size_t cap,
                         size_t *len);
void canonical_ordering(uint32_t *buffer, size_t len);
size_t recompose(uint32_t *buffer, size_t len);
int decompose_hangul(uint32_t cp, uint32_t *output, size_t cap, size_t *out_len);
uint32_t compose_hangul(uint32_t l_part, uint32_t v_part, uint32_t t_part);
bool normalization_requires_decomposition(uint32_t cp, normalization_form_t form);
void init_compose_hash(void);
void add_compose_pair(uint32_t base, uint32_t combiner, uint32_t combined);
uint32_t compose_fast(uint32_t base, uint32_t combiner);
int normalization_simd_batch_process(const uint32_t *input, size_t input_length, uint32_t *output,
                                     size_t *output_length, normalization_form_t form);
int normalization_ascii_fast_path(const uint32_t *restrict input, size_t input_length,
                                  uint32_t *restrict output, size_t *output_length,
                                  normalization_form_t form);
int normalize(normalization_form_t form, const uint32_t *input, size_t len, uint32_t *output,
              size_t cap, size_t *out_len);
quick_check_result_t get_quick_check(uint32_t codepoint, int form);
void precomputed_decomposition_table_destroy(precomputed_decomposition_table_t *table);
precomputed_decomposition_table_t *precomputed_decomposition_table_init(void);
int normalization_cache_init(size_t cache_size);
void normalization_cache_cleanup(void);
bool normalization_cache_get(uint32_t cp, decomposition_entry_t *entry);
void normalization_cache_put(uint32_t cp, const decomposition_entry_t *entry);
const decomposition_entry_t *precomputed_decomposition_table_lookup(
    const precomputed_decomposition_table_t *table, uint32_t codepoint);
uint8_t get_ccc(uint32_t cp);
void get_canonical_decomposition(uint32_t cp, const uint32_t **map, size_t *len);
void get_compat_decomposition(uint32_t cp, const uint32_t **map, size_t *len);
const decomposition_entry_t *find_decomposition(uint32_t codepoint);
uint32_t get_composition(uint32_t first, uint32_t second);
uint32_t find_composition(uint32_t first, uint32_t second);
bool normalization_is_ascii_text(const uint32_t *text, size_t length);

#endif // DECODER_NORMALIZATION_UTILS_H
