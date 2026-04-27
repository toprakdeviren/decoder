/**
 * @file hangul.c
 * @brief Algorithmic Hangul decomposition and composition helpers.
 *
 * Unicode normalization treats Hangul as a special case: modern Hangul
 * syllables do not need table-driven decomposition/composition data because
 * their behavior can be derived directly from the standard arithmetic
 * formulas over L, V, T, LV, and LVT pieces.
 *
 * This file isolates that logic so the core normalization pipeline can ask
 * simple questions like:
 *
 *   get_hangul_type()
 *   decompose_hangul()
 *   compose_hangul()
 */
#include "utils.h"

/**
 * @brief Classify a code point into Hangul normalization categories.
 */
hangul_type_t get_hangul_type(uint32_t cp) {
    if (cp >= HANGUL_S_BASE && cp < HANGUL_S_BASE + HANGUL_S_COUNT) {
        return ((cp - HANGUL_S_BASE) % HANGUL_T_COUNT) == 0 ? HANGUL_LV : HANGUL_LVT;
    } else if (cp >= HANGUL_L_BASE && cp < HANGUL_L_BASE + HANGUL_L_COUNT) {
        return HANGUL_L;
    } else if (cp >= HANGUL_V_BASE && cp < HANGUL_V_BASE + HANGUL_V_COUNT) {
        return HANGUL_V;
    } else if (cp >= HANGUL_T_BASE && cp < HANGUL_T_BASE + HANGUL_T_COUNT) {
        return HANGUL_T;
    }
    return HANGUL_NONE;
}

/**
 * @brief Decompose a modern Hangul syllable into its L/V[/T] parts.
 */
int decompose_hangul(uint32_t cp, uint32_t *output, size_t cap, size_t *count) {
    if (!output || !count)
        return -1;

    if (cp < HANGUL_S_BASE || cp >= HANGUL_S_BASE + HANGUL_S_COUNT) {
        *count = 0;
        return 0;
    }

    uint32_t s_index = cp - HANGUL_S_BASE;
    uint32_t l_index = s_index / HANGUL_N_COUNT;
    uint32_t v_index = (s_index % HANGUL_N_COUNT) / HANGUL_T_COUNT;
    uint32_t t_index = s_index % HANGUL_T_COUNT;

    size_t required = (t_index > 0) ? 3 : 2;
    if (cap < required)
        return -1;

    output[0] = HANGUL_L_BASE + l_index;
    output[1] = HANGUL_V_BASE + v_index;
    *count = 2;

    if (t_index > 0) {
        output[2] = HANGUL_T_BASE + t_index;
        *count = 3;
    }

    return 0;
}

/**
 * @brief Compose Hangul L, V, and optional T pieces into a syllable.
 */
uint32_t compose_hangul(uint32_t l_part, uint32_t v_part, uint32_t t_part) {
    if (l_part < HANGUL_L_BASE || l_part >= HANGUL_L_BASE + HANGUL_L_COUNT ||
        v_part < HANGUL_V_BASE || v_part >= HANGUL_V_BASE + HANGUL_V_COUNT) {
        return 0;
    }

    uint32_t l_index = l_part - HANGUL_L_BASE;
    uint32_t v_index = v_part - HANGUL_V_BASE;
    uint32_t t_index = 0;

    if (t_part >= HANGUL_T_BASE && t_part < HANGUL_T_BASE + HANGUL_T_COUNT) {
        t_index = t_part - HANGUL_T_BASE;
    }

    uint32_t s_index = l_index * HANGUL_N_COUNT + v_index * HANGUL_T_COUNT + t_index;
    return HANGUL_S_BASE + s_index;
}
