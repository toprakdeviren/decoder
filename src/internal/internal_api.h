#ifndef DECODER_INTERNAL_H
#define DECODER_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "decoder.h"

// Internal module headers (co-located in src/internal/)
#include "boundaries.h"
#include "casemapping.h"
#include "character_database.h"
#include "emoji.h"
#include "lut_uax24_blocks.h"
#include "normalization.h"
#include "scripts.h"
#include "security.h"
#include "utf_encoding.h"

// Branch prediction hints for better CPU pipeline efficiency
#ifndef LIKELY
#define LIKELY(x) __builtin_expect(!!(x), 1)
#endif

#ifndef UNLIKELY
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#endif

// =============================================================================
// Internal Helper Functions (Static Inline)
// =============================================================================

/**
 * @brief Get UTF-8 sequence length from first byte
 * @param first_byte First byte of UTF-8 sequence
 * @return Number of bytes in sequence, 0 if invalid
 */
static inline size_t utf8_sequence_length(uint8_t first_byte) {
    if (first_byte < 0x80) {
        return 1;
    }
    if (first_byte < 0xC0) {
        return 0;  // Invalid
    }
    if (first_byte < 0xE0) {
        return 2;
    }
    if (first_byte < 0xF0) {
        return 3;
    }
    if (first_byte < 0xF8) {
        return 4;
    }
    return 0;  // Invalid
}

/**
 * @brief Convert utf_result_t to decoder_status_t (performance optimization)
 * @param result UTF encoding result code
 * @return Corresponding unicode status code
 */
static inline int utf_result_to_decoder_status(utf_result_t result) {
    switch (result) {
        case UTF_OK:
            return DECODER_SUCCESS;
        case UTF_BUFFER_OVERFLOW:
            return DECODER_ERROR_BUFFER_TOO_SMALL;
        case UTF_INVALID_UTF8:
            return DECODER_ERROR_INVALID_UTF8;
        case UTF_INVALID_UTF16:
            return DECODER_ERROR_INVALID_UTF16;
        case UTF_INVALID_UTF32:
            return DECODER_ERROR_INVALID_CODEPOINT;
        case UTF_INVALID_INPUT:
        default:
            return DECODER_ERROR_INVALID_INPUT;
    }
}

/**
 * @brief Convert case mapping result code to decoder_status_t (performance optimization)
 * @param result Case mapping result code (0=success, -1=invalid, -2=buffer too small)
 * @return Corresponding unicode status code
 */
static inline int case_mapping_result_to_decoder_status(int result) {
    switch (result) {
        case 0:
            return DECODER_SUCCESS;
        case -1:
            return DECODER_ERROR_INVALID_INPUT;
        case -2:
            return DECODER_ERROR_BUFFER_TOO_SMALL;
        case -4:  // internal BUFFER_OVERFLOW
            return DECODER_ERROR_BUFFER_TOO_SMALL;
        default:
            return DECODER_ERROR_NOT_IMPLEMENTED;
    }
}

// Internal cleanup hooks for subsystems with background workers.
void decoder_parallel_internal_cleanup(void);

#endif  // DECODER_INTERNAL_H
