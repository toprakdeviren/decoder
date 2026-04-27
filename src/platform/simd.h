/**
 * Public SIMD platform API used by the Unicode algorithms.
 */

#ifndef SIMD_H
#define SIMD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Branch prediction hints
#ifndef LIKELY
#if defined(__GNUC__) || defined(__clang__)
#define LIKELY(x) __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define LIKELY(x) (x)
#define UNLIKELY(x) (x)
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// SIMD Range Types (for LUT compatibility)
// =============================================================================

// SIMD range lookup structure
#ifndef SIMD_RANGE_DEFINED
#define SIMD_RANGE_DEFINED
typedef struct {
    uint32_t start;
    uint32_t end;
    uint32_t value;
} simd_range_t;
#endif

// SIMD property range lookup structure
typedef struct {
    uint32_t start;
    uint32_t end;
    uint8_t property_mask;  // Bit mask for multiple properties
} simd_property_range_t;

// SIMD batch configuration structure
typedef struct {
    size_t batch_size;
    size_t prefetch_distance;
    bool enable_prefetch;
} simd_batch_config_t;

// =============================================================================
// Unicode-Focused SIMD API
// =============================================================================

/**
 * Initialize runtime dispatch tables.
 *
 * GCC/Clang builds auto-initialize this layer at load time. Other toolchains
 * should call this explicitly before querying backend metadata.
 */
void simd_init(void);

/**
 * Reset runtime dispatch state and clear cached backend metadata.
 */
void simd_cleanup(void);

/**
 * Check if SIMD is available on this platform
 */
bool simd_is_available(void);

/**
 * Get the active backend description, or "uninitialized" before simd_init().
 */
const char *simd_get_cpu_info(void);

/**
 * Find first non-ASCII byte in buffer
 * @param data Input buffer
 * @param len Buffer length
 * @param idx Output: index of first non-ASCII byte (if found)
 * @return true if non-ASCII byte found, false if all ASCII
 */
bool simd_find_non_ascii(const uint8_t *data, size_t len, size_t *idx);

/**
 * Count UTF-8 codepoints in buffer
 * @param data UTF-8 buffer
 * @param len Buffer length
 * @return Number of codepoints
 */
size_t simd_count_codepoints_utf8(const uint8_t *data, size_t len);

/**
 * Validate UTF-8 buffer
 * @param data UTF-8 buffer
 * @param len Buffer length
 * @return true if valid UTF-8, false otherwise
 */
bool simd_utf8_validate(const uint8_t *data, size_t len);

/**
 * Classify UTF-8 bytes into lead/continuation/dud
 * @param data UTF-8 buffer
 * @param len Buffer length
 * @param lead_mask Output: mask for lead bytes
 * @param cont_mask Output: mask for continuation bytes
 * @return Number of bytes processed
 */
size_t simd_classify_utf8(const uint8_t *data, size_t len, uint64_t *lead_mask,
                          uint64_t *cont_mask);

/**
 * Compress ASCII bytes (remove non-ASCII)
 * @param data Input buffer
 * @param len Buffer length
 * @param out Output buffer
 * @return Number of ASCII bytes written
 */
size_t simd_compress_ascii(const uint8_t *data, size_t len, uint8_t *out);

/**
 * Optimize SIMD for current CPU
 * Sets up runtime dispatch tables
 */
void simd_optimize_for_cpu(void);

/**
 * Bulk range lookup for LUT operations
 * @param input Input codepoints
 * @param output Output values
 * @param length Number of codepoints
 * @param ranges Range table
 * @param range_count Number of ranges
 * @param default_value Default value for no match
 */
void simd_bulk_range_lookup(const uint32_t *input, uint32_t *output, size_t length,
                            const simd_range_t *ranges, size_t range_count, uint32_t default_value);

/**
 * Bulk property lookup for LUT operations
 * @param input Input codepoints
 * @param output Output boolean results
 * @param length Number of codepoints
 * @param ranges Property range table
 * @param range_count Number of ranges
 * @param property_mask Property mask to check
 */
void simd_bulk_property_lookup(const uint32_t *input, bool *output, size_t length,
                               const simd_property_range_t *ranges, size_t range_count,
                               uint8_t property_mask);

/**
 * Multi-property lookup for LUT operations
 * @param input Input codepoints
 * @param length Number of codepoints
 * @param ranges Property range table
 * @param range_count Number of ranges
 * @param output Output property masks
 */
void simd_multi_property_lookup(const uint32_t *input, size_t length,
                                const simd_property_range_t *ranges, size_t range_count,
                                uint8_t *output);

/**
 * Multi-property lookup with multiple outputs
 * @param input Input codepoints
 * @param length Number of codepoints
 * @param ranges Property range table
 * @param range_count Number of ranges
 * @param outputs Array of output arrays
 * @param masks Array of property masks
 * @param output_count Number of outputs
 */
void simd_multi_property_lookup_multi(const uint32_t *input, size_t length,
                                      const simd_property_range_t *ranges, size_t range_count,
                                      bool **outputs, uint8_t *masks, size_t output_count);

/**
 * Count codepoints with predicate
 * @param input Input codepoints
 * @param length Number of codepoints
 * @param predicate Predicate function
 * @return Number of matching codepoints
 */
size_t simd_count_with_predicate(const uint32_t *input, size_t length, bool (*predicate)(uint32_t));

/**
 * Calculate string length with width mapping
 * @param input Input codepoints
 * @param length Number of codepoints
 * @param width_func Function to map codepoint to display width
 * @return Total display width
 */
size_t simd_string_length_with_width(const uint32_t *input, size_t length,
                                     size_t (*width_func)(uint32_t));

/**
 * Check if text is ASCII
 * @param text Input text
 * @param length Text length
 * @return true if all characters are ASCII, false otherwise
 */
bool simd_is_ascii_text(const uint8_t *text, size_t length);

/**
 * Convert ASCII text to lowercase
 * @param input Input text
 * @param len Text length
 * @param output Output buffer
 */
void simd_to_lowercase_ascii(const uint8_t *input, size_t len, uint8_t *output);

/**
 * Convert ASCII text to uppercase
 * @param input Input text
 * @param len Text length
 * @param output Output buffer
 */
void simd_to_uppercase_ascii(const uint8_t *input, size_t len, uint8_t *output);

/**
 * Get optimal batch configuration for processing
 * @param data_size Size of data to process
 * @return Optimal batch configuration
 */
simd_batch_config_t simd_get_optimal_batch_config(size_t data_size);

// =============================================================================
// Memory Management
// =============================================================================

/**
 * Allocate aligned memory.
 * @param size Size in bytes
 * @param alignment Requested power-of-two alignment
 * @return Aligned pointer or NULL on invalid input / allocation failure
 */
void *simd_aligned_alloc(size_t size, size_t alignment);

/**
 * Free aligned memory
 * @param ptr Pointer returned by simd_aligned_alloc
 */
void simd_aligned_free(void *ptr);

// =============================================================================
// CPU Feature Detection and Dispatch
// =============================================================================

// CPU features structure
typedef struct {
    bool has_sse2;
    bool has_popcnt;
    bool has_avx2;
    bool has_bmi2;
    bool has_avx512;
    bool has_lzcnt;
    bool has_crc32;
    bool has_neon;
} cpu_features_t;

// Function pointer types for dispatch
typedef uint8_t (*simd_get_char_type_func_t)(uint32_t cp);
typedef bool (*simd_is_ascii_func_t)(const uint32_t *text, size_t len);

/**
 * Detect CPU features
 * @return CPU features structure
 */
cpu_features_t simd_detect_cpu_features(void);

/**
 * Initialize SIMD dispatch system
 */
void simd_init_dispatch(void);

// =============================================================================
// Bidi-specific SIMD Functions
// =============================================================================

/**
 * Get character type using AVX2
 * @param cp Unicode codepoint
 * @return Character type
 */
uint8_t simd_get_char_type_avx2(uint32_t cp);

/**
 * Get character type using AVX-512
 * @param cp Unicode codepoint
 * @return Character type
 */
uint8_t simd_get_char_type_avx512(uint32_t cp);

/**
 * Get character type using NEON
 * @param cp Unicode codepoint
 * @return Character type
 */
uint8_t simd_get_char_type_neon(uint32_t cp);

/**
 * Check if text is ASCII using AVX2
 * @param text Input text
 * @param len Text length
 * @return true if all characters are ASCII
 */
bool simd_is_ascii_avx2(const uint32_t *text, size_t len);

/**
 * Check if text is ASCII using AVX-512
 * @param text Input text
 * @param len Text length
 * @return true if all characters are ASCII
 */
bool simd_is_ascii_avx512(const uint32_t *text, size_t len);

/**
 * Check if text is ASCII using NEON
 * @param text Input text
 * @param len Text length
 * @return true if all characters are ASCII
 */
bool simd_is_ascii_neon(const uint32_t *text, size_t len);

/**
 * Check if ALL codepoints in text are below a given threshold.
 * SIMD-accelerated: processes 4 codepoints per cycle on ARM64.
 * Useful for bulk-skipping safe ranges (e.g., < 0x0300 for normalization).
 * @param text Input codepoints (uint32_t)
 * @param len Number of codepoints
 * @param threshold Upper bound (exclusive)
 * @return true if all codepoints < threshold
 */
bool simd_all_below_threshold(const uint32_t *text, size_t len, uint32_t threshold);

/**
 * Find the first codepoint >= threshold in text, starting from offset.
 * SIMD-accelerated: skips 4 codepoints per cycle when all are below threshold.
 * Returns the index of the first codepoint >= threshold, or len if none found.
 * @param text Input codepoints
 * @param len Number of codepoints
 * @param start Start offset
 * @param threshold Upper bound
 * @return Index of first codepoint >= threshold, or len
 */
size_t simd_find_above_threshold(const uint32_t *text, size_t len, size_t start,
                                 uint32_t threshold);

/**
 * Check whether a pointer satisfies a byte alignment.
 * @param ptr Pointer to check
 * @param alignment Non-zero alignment to check against
 * @return true if aligned
 */
bool simd_is_aligned(const void *ptr, size_t alignment);

#ifdef __cplusplus
}
#endif

#endif /* SIMD_H */
