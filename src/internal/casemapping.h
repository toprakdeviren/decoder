#ifndef DECODER_INTERNAL_CASEMAPPING_H
#define DECODER_INTERNAL_CASEMAPPING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Internal Unicode case mapping interfaces.
//
// Implemented locale tailoring is intentionally narrow:
// - CASE_LOCALE_DEFAULT: standard Unicode full mappings
// - CASE_LOCALE_TURKISH / CASE_LOCALE_AZERBAIJANI: dotted/dotless I rules
// - Lowercasing paths also apply Greek final sigma context handling
//
// Other locale enum values currently fall back to the default Unicode mapping
// tables without dedicated tailoring.

// Return codes
typedef enum { OK = 0, INVALID_INPUT = -1, BUFFER_TOO_SMALL = -2, NOT_FOUND = -3 } case_result_t;

// Case conversion modes
typedef enum {
    CASE_SIMPLE = 0,  // Single-character conversions
    CASE_FULL = 1     // Multi-character conversions (e.g., ß -> SS)
} case_mode_t;

// Case folding modes
typedef enum {
    FOLD_DEFAULT = 0,  // Standard Unicode case folding
    FOLD_TURKIC = 1    // Turkic case folding variant
} fold_mode_t;

// Locale identifiers for case conversion
typedef enum {
    CASE_LOCALE_DEFAULT = 0,     // Default Unicode case mapping
    CASE_LOCALE_TURKISH = 1,     // Turkish (tr) and Azerbaijani (az)
    CASE_LOCALE_LITHUANIAN = 2,  // Lithuanian (lt)
    CASE_LOCALE_POLISH = 3,      // Polish (pl)
    CASE_LOCALE_DUTCH = 4,       // Dutch (nl)
    CASE_LOCALE_GREEK = 5,       // Greek (el)
    CASE_LOCALE_ARMENIAN = 6,    // Armenian (hy)
    CASE_LOCALE_GEORGIAN = 7,    // Georgian (ka)
    CASE_LOCALE_AZERBAIJANI = 8  // Azerbaijani (az) - same as Turkish
} case_locale_t;

// Case conversion result
// Case converter (opaque)
typedef struct case_converter case_converter_t;

// Case converter creation and destruction
case_converter_t *case_converter_init(void);
case_converter_t *case_converter_init_locale(case_locale_t locale);

// =============================================================================
// Core Case Conversion Functions
// =============================================================================

// Single codepoint case conversion
uint32_t to_upper(uint32_t cp);
uint32_t to_lower(uint32_t cp);
uint32_t to_title(uint32_t cp);
uint32_t case_fold_char(uint32_t cp);

// Case property queries
bool is_uppercase(uint32_t cp);
bool is_lowercase(uint32_t cp);
bool is_titlecase(uint32_t cp);
bool is_case_ignorable(uint32_t cp);

// Multi-codepoint mapping retrieval
int get_upper_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);
int get_lower_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);
int get_title_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);
int get_case_fold_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);

// String-level case conversion
int to_upper_string(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                    size_t *out_len);
int to_lower_string(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                    size_t *out_len);
int to_title_string(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                    size_t *out_len);
int to_upper_string_locale(const uint32_t *input, size_t len, case_locale_t locale,
                           uint32_t *output, size_t cap, size_t *out_len);
int to_lower_string_locale(const uint32_t *input, size_t len, case_locale_t locale,
                           uint32_t *output, size_t cap, size_t *out_len);
int case_fold_locale(const uint32_t *input, size_t len, case_locale_t locale, uint32_t *output,
                     size_t cap, size_t *out_len);

// String comparison
int compare_case_insensitive(const uint32_t *str1, size_t len1, const uint32_t *str2, size_t len2);
bool equal_case_insensitive(const uint32_t *str1, size_t len1, const uint32_t *str2, size_t len2);

// Derived case properties
bool changes_when_uppercased(uint32_t cp);
bool changes_when_lowercased(uint32_t cp);
bool changes_when_titlecased(uint32_t cp);
bool changes_when_case_folded(uint32_t cp);

// Case conversion statistics
typedef struct {
    size_t total_chars;
    size_t uppercase_count;
    size_t lowercase_count;
    size_t titlecase_count;
    size_t case_ignorable_count;
    size_t multi_char_mappings;
    size_t context_sensitive_count;
} case_statistics_t;

// =============================================================================
// Case Conversion Data Integration
// =============================================================================

// Case conversion result structure
typedef struct {
    uint32_t uppercase;
    uint32_t lowercase;
    uint32_t titlecase;
    uint32_t fold;
    bool has_uppercase;
    bool has_lowercase;
    bool has_titlecase;
    bool has_mapping;
} case_mapping_t;

// ASCII case conversion tables (0x00-0x7F)
extern case_mapping_t ascii_case_mappings[128];

// SIMD-optimized case conversion functions
case_mapping_t get_ascii_case_mapping(uint32_t cp);
void convert_case_simd(const uint32_t *input, uint32_t *output, size_t length, bool to_uppercase);
void init_case_mappings(void);

// Block-based case mappings for common Unicode ranges
typedef struct {
    uint32_t start_cp;
    uint32_t end_cp;
    const case_mapping_t *mappings;
    size_t mapping_count;
} case_block_t;

extern const case_block_t case_blocks[];
extern const size_t case_blocks_count;

// Range-based case mappings for special cases
typedef struct {
    uint32_t start_cp;
    uint32_t end_cp;
    uint32_t uppercase;
    uint32_t lowercase;
    uint32_t titlecase;
    bool has_mapping;
} case_range_t;

extern const case_range_t case_ranges[];
extern const size_t case_ranges_count;

// =============================================================================
// Case Mapping Data Integration
// =============================================================================

// Bit-packed case mapping structure for memory efficiency
typedef struct {
    uint32_t codepoint;
    uint32_t uppercase;
    uint32_t lowercase;
    uint32_t titlecase;
    uint32_t fold;
    uint8_t has_mapping;
} case_mapping_optimized_t;

// Optimized case mapping table (bit-packed)
extern const case_mapping_optimized_t case_mappings_optimized[];
extern const size_t case_mappings_optimized_count;

// Range-based lookup table for SIMD processing
extern const case_range_t case_ranges[];
extern const size_t case_ranges_count;

#ifdef __cplusplus
}
#endif

#endif /* DECODER_INTERNAL_CASEMAPPING_H */
