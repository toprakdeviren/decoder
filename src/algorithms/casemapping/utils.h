#ifndef DECODER_CASEMAPPING_UTILS_H
#define DECODER_CASEMAPPING_UTILS_H

/**
 * @file utils.h
 * @brief Shared internal declarations for the casemapping module.
 *
 * Internal helpers for Unicode case conversion and case folding.
 *
 * The implementation is LUT-backed and uses generated mappings from
 * UnicodeData.txt and CaseFolding.txt.
 */

#include <stdlib.h>
#include <string.h>
#include "casemapping.h"
#include "character_database.h"     // IWYU pragma: keep
#include "general_category_enum.h"  // IWYU pragma: keep
#include "lut_casemapping.h"
#include "utf_encoding.h"  // IWYU pragma: keep

#if defined(__GNUC__) || defined(__clang__)
#define CASEMAP_MAYBE_UNUSED __attribute__((unused))
#else
#define CASEMAP_MAYBE_UNUSED
#endif

// =============================================================================
// Case Converter Implementation
// =============================================================================

// Internal case converter structure
typedef struct case_converter {
    case_mode_t mode;
    case_locale_t locale;
    bool full_case_folding;
} case_converter_t;

// =============================================================================
// Single Character Case Conversion (LUT-backed)
// =============================================================================

// Character property constants
#define PROP_LETTER_UPPERCASE 0x00000001
#define PROP_LETTER_LOWERCASE 0x00000002
#define PROP_LETTER_TITLECASE 0x00000004
#define PROP_LETTER_MODIFIER 0x00000008
#define PROP_LETTER_OTHER 0x00000010
#define PROP_SEPARATOR_SPACE 0x00000020
#define PROP_SEPARATOR_LINE 0x00000040
#define PROP_SEPARATOR_PARAGRAPH 0x00000080
#define PROP_PUNCTUATION_CONN 0x00000100
#define PROP_PUNCTUATION_DASH 0x00000200
#define PROP_PUNCTUATION_OPEN 0x00000400
#define PROP_PUNCTUATION_CLOSE 0x00000800
#define PROP_PUNCTUATION_INITIAL 0x00001000
#define PROP_PUNCTUATION_FINAL 0x00002000
#define PROP_PUNCTUATION_OTHER 0x00004000

// Additional return codes
#define BUFFER_OVERFLOW -4
#define CASEMAP_MAX_MAPPING_LEN 10

// Additional case conversion constants
#define CASE_LOWERCASE 0
#define CASE_UPPERCASE 1
#define CASE_TITLECASE 2

const case_mapping_entry_t *lookup_case_mapping(uint32_t cp);
case_mapping_t get_case_mapping_fast(uint32_t cp);
bool is_ascii_case_range(const uint32_t *input, size_t len);
bool is_format_char(uint32_t cp);
uint32_t classify(uint32_t cp);
void convert_case_batch(const uint32_t *input, size_t len, uint32_t *output, int case_type);
void convert_ascii_case_fast(const uint32_t *input, size_t len, uint32_t *output,
                             bool to_uppercase);
bool is_letter_local(uint32_t cp);
bool is_whitespace_local(uint32_t cp);
bool is_punctuation_local(uint32_t cp);
bool needs_context_processing(uint32_t cp, case_locale_t locale);
int context_case_convert(const uint32_t *input, size_t len, case_locale_t locale, uint32_t *output,
                         size_t cap, size_t *out_len);
int get_upper_mapping_locale(uint32_t cp, case_locale_t locale, uint32_t *mapping, size_t cap,
                             size_t *len);
int get_lower_mapping_context(const uint32_t *input, size_t len, size_t index, case_locale_t locale,
                              uint32_t *mapping, size_t cap, size_t *mapping_len);
uint32_t to_upper_locale(uint32_t cp, case_locale_t locale);
uint32_t to_lower_locale(uint32_t cp, case_locale_t locale);
uint32_t to_title_locale(uint32_t cp, case_locale_t locale);
uint32_t to_upper(uint32_t cp);
uint32_t to_lower(uint32_t cp);
uint32_t to_title(uint32_t cp);
uint32_t case_fold_char(uint32_t cp);
int get_fold_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);
int get_upper_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);
int get_lower_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);
int get_title_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);
int get_case_fold_mapping(uint32_t cp, uint32_t *mapping, size_t cap, size_t *len);
const char *get_case_locale_name(case_locale_t locale);
case_locale_t get_case_locale_by_name(const char *locale_name);

#endif  // DECODER_CASEMAPPING_UTILS_H
