#ifndef TYPES_ERROR_H
#define TYPES_ERROR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Error Handling Types
// =============================================================================

// Error handling modes
typedef enum {
    ERROR_MODE_STRICT = 0,   // Fail on any error
    ERROR_MODE_LENIENT = 1,  // Continue with best effort
    ERROR_MODE_REPLACE = 2,  // Replace invalid sequences
    ERROR_MODE_IGNORE = 3    // Skip invalid sequences
} error_mode_t;

// Error types
typedef enum {
    ERROR_NONE = 0,                 // No error
    ERROR_INVALID_UTF8_SEQ = 1,     // Invalid UTF-8 sequence
    ERROR_INVALID_UTF16_SEQ = 2,    // Invalid UTF-16 sequence
    ERROR_INVALID_UTF32_CP = 3,     // Invalid UTF-32 codepoint
    ERROR_INCOMPLETE_SEQUENCE = 4,  // Incomplete byte sequence
    ERROR_OVERFLOW = 5,             // Buffer overflow
    ERROR_UNMAPPABLE = 6            // Unmappable character
} error_type_t;

// Error information structure
typedef struct {
    error_type_t type;        // Type of error
    size_t position;          // Position in input where error occurred
    size_t length;            // Length of invalid sequence
    uint32_t replacement;     // Suggested replacement character
    const char *description;  // Human-readable description
} error_info_t;

// UTF-8 error recovery result
typedef struct {
    size_t bytes_consumed;      // Bytes consumed from input
    size_t codepoints_written;  // Codepoints written to output
    error_info_t error;         // Error information (if any)
    bool had_error;             // Whether an error occurred
} utf8_result_t;

// UTF-16 error recovery result
typedef struct {
    size_t codeunits_consumed;  // UTF-16 code units consumed
    size_t codepoints_written;  // Codepoints written to output
    error_info_t error;         // Error information (if any)
    bool had_error;             // Whether an error occurred
} utf16_result_t;

// Maximal subpart result
typedef struct {
    const uint8_t *valid_start;    // Start of valid sequence
    size_t valid_length;           // Length of valid sequence
    const uint8_t *invalid_start;  // Start of invalid sequence
    size_t invalid_length;         // Length of invalid sequence
    error_type_t error_type;       // Type of error found
} maximal_subpart_t;

// Error statistics
typedef struct {
    size_t total_errors;             // Total number of errors found
    size_t invalid_utf8_sequences;   // Invalid UTF-8 sequences
    size_t invalid_utf16_sequences;  // Invalid UTF-16 sequences
    size_t incomplete_sequences;     // Incomplete byte/codeunit sequences
    size_t overflow_errors;          // Buffer overflow errors
    size_t unmappable_characters;    // Unmappable character errors
} error_stats_t;

// Error handling context for streaming operations
typedef struct error_context {
    error_mode_t mode;        // Error handling mode
    bool in_error_state;      // Whether currently in error state
    error_info_t last_error;  // Last error encountered
    size_t total_errors;      // Total error count
} error_context_t;

#ifdef __cplusplus
}
#endif

#endif /* TYPES_ERROR_H */
