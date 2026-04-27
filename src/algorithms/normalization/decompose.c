/**
 * @file decompose.c
 * @brief Recursive decomposition and canonical ordering.
 *
 * Normalization starts by expanding each code point into its canonical or
 * compatibility decomposition, then sorting each non-starter run by Canonical
 * Combining Class (CCC).
 *
 * This file provides:
 *
 *   recursive_decompose() -- recursive canonical / compatibility expansion
 *   canonical_ordering()  -- UAX #15 canonical ordering over combining runs
 *
 * Hangul syllables are decomposed algorithmically. All other mappings come
 * from generated decomposition tables.
 */
#include "utils.h"

static bool recursive_decompose_impl(uint32_t cp, normalization_form_t form, uint32_t *buffer,
                                     size_t cap, size_t *len, int depth) {
    if (depth > 18)
        return false;

    // 1. Hangul Decomposition
    if (cp >= HANGUL_S_BASE && cp < HANGUL_S_BASE + HANGUL_S_COUNT) {
        // Hangul syllable
        if (*len + 3 > cap)
            return false;

        uint32_t s_index = cp - HANGUL_S_BASE;
        uint32_t l_index = s_index / HANGUL_N_COUNT;
        uint32_t v_index = (s_index % HANGUL_N_COUNT) / HANGUL_T_COUNT;
        uint32_t t_index = s_index % HANGUL_T_COUNT;

        buffer[(*len)++] = HANGUL_L_BASE + l_index;
        buffer[(*len)++] = HANGUL_V_BASE + v_index;
        if (t_index > 0) {
            buffer[(*len)++] = HANGUL_T_BASE + t_index;
        }
        return true;
    }

    // 2. Find decomposition mapping
    const decomposition_entry_t *entry = find_decomposition(cp);

    // If no decomposition or (NFD/NFC and it's a compatibility decomposition), keep as is
    if (!entry || ((form == NFD || form == NFC) && entry->is_compatibility)) {
        if (*len + 1 > cap)
            return false;
        buffer[(*len)++] = cp;
        return true;
    }

    // 3. Copy decomposition data to stack BEFORE recursive calls.
    const uint32_t *decomp_data_ptr = entry->decomposition;
    size_t decomp_len = entry->decomposition_len;

    // 4. Recursively decompose each character in the mapping
    for (size_t i = 0; i < decomp_len; i++) {
        if (!recursive_decompose_impl(decomp_data_ptr[i], form, buffer, cap, len, depth + 1)) {
            return false;
        }
    }

    return true;
}

/**
 * @brief Public wrapper around the bounded recursive decomposition helper.
 */
bool recursive_decompose(uint32_t cp, normalization_form_t form, uint32_t *buffer, size_t cap,
                         size_t *len) {
    return recursive_decompose_impl(cp, form, buffer, cap, len, 0);
}

/**
 * @brief Canonically order each combining-mark run in place.
 *
 * Only the non-starter window between two starters is sorted. In practice
 * these windows are short, so insertion sort wins over more global strategies.
 */
void canonical_ordering(uint32_t *buffer, size_t len) {
    if (len < 2)
        return;

    size_t i = 0;
    while (i < len) {
        // Skip starters
        if (get_ccc(buffer[i]) == 0) {
            i++;
            continue;
        }

        // Found start of a combining sequence — find the end
        size_t window_start = i;
        while (i < len && get_ccc(buffer[i]) != 0) {
            i++;
        }
        size_t window_end = i;  // exclusive
        size_t window_len = window_end - window_start;

        if (window_len < 2)
            continue;

        // Insertion sort within this small window (typically 1-4 elements)
        // Cache CCC values to avoid redundant binary searches
        uint8_t ccc_cache[32];
        bool use_cache = (window_len <= 32);
        if (use_cache) {
            for (size_t j = 0; j < window_len; j++)
                ccc_cache[j] = get_ccc(buffer[window_start + j]);
        }

        for (size_t j = 1; j < window_len; j++) {
            uint32_t key = buffer[window_start + j];
            uint8_t key_ccc = use_cache ? ccc_cache[j] : get_ccc(key);
            int k = (int)j - 1;
            while (k >= 0) {
                uint8_t prev_ccc = use_cache ? ccc_cache[k] : get_ccc(buffer[window_start + k]);
                if (prev_ccc <= key_ccc)
                    break;
                buffer[window_start + k + 1] = buffer[window_start + k];
                if (use_cache)
                    ccc_cache[k + 1] = prev_ccc;
                k--;
            }
            buffer[window_start + k + 1] = key;
            if (use_cache)
                ccc_cache[k + 1] = key_ccc;
        }
    }
}

// Perfect-hash decomposition table accessors used by find_decomposition().
void get_canonical_decomposition(uint32_t cp, const uint32_t **map, size_t *len) {
    // O(1) lookup via perfect hash table (max 3 probes)
    if (decomp_hash_size > 0) {
        uint32_t h = decomp_hash_seed;
        h = ((h ^ (cp & 0xFFFF)) * 0x01000193u) & 0xFFFFFFFFu;
        h = ((h ^ (cp >> 16)) * 0x01000193u) & 0xFFFFFFFFu;
        uint32_t slot = h % (uint32_t)decomp_hash_size;

        for (uint32_t probe = 0; probe <= decomp_hash_max_probe; probe++) {
            uint32_t idx = (slot + probe) % (uint32_t)decomp_hash_size;
            const decomp_index_t *e = &decomp_hash_table[idx];
            if (e->codepoint == 0 && e->length == 0) {
                break;  // Empty slot → not found
            }
            if (e->codepoint == cp) {
                *map = &decomp_data[e->start_index];
                *len = e->length;
                return;
            }
        }
    }
    *map = NULL;
    *len = 0;
}

void get_compat_decomposition(uint32_t cp, const uint32_t **map, size_t *len) {
    // O(1) lookup via perfect hash table (max 7 probes)
    if (compat_hash_size > 0) {
        uint32_t h = compat_hash_seed;
        h = ((h ^ (cp & 0xFFFF)) * 0x01000193u) & 0xFFFFFFFFu;
        h = ((h ^ (cp >> 16)) * 0x01000193u) & 0xFFFFFFFFu;
        uint32_t slot = h % (uint32_t)compat_hash_size;

        for (uint32_t probe = 0; probe <= compat_hash_max_probe; probe++) {
            uint32_t idx = (slot + probe) % (uint32_t)compat_hash_size;
            const decomp_index_t *e = &compat_hash_table[idx];
            if (e->codepoint == 0 && e->length == 0) {
                break;  // Empty slot → not found
            }
            if (e->codepoint == cp) {
                *map = &compat_data[e->start_index];
                *len = e->length;
                return;
            }
        }
    }
    *map = NULL;
    *len = 0;
}
