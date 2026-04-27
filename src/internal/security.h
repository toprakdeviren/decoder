/**
 * Internal UTS #39 security helpers and data structures.
 */

#ifndef UTS39_SECURITY_H
#define UTS39_SECURITY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "types_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SEC_SAFE = 0,
    SEC_WARNING = 1,
    SEC_DANGEROUS = 2,
    SEC_CRITICAL = 3
} security_level_t;

typedef struct {
    security_level_t level;
    decoder_confusable_type_t type;
    uint32_t suspicious_char;
    size_t position;
    char description[256];
} security_result_t;

typedef struct security_scanner security_scanner_t;

typedef enum {
    SECURITY_OPTION_CONFUSABLES = 1,
    SECURITY_OPTION_BIDI = 2,
    SECURITY_OPTION_MIXED_SCRIPT = 4
} security_option_t;

typedef enum {
    RESTRICTION_ASCII_ONLY = 0,
    RESTRICTION_SINGLE_SCRIPT = 1,
    RESTRICTION_HIGHLY_RESTRICTIVE = 2,
    RESTRICTION_MODERATELY_RESTRICTIVE = 3,
    RESTRICTION_MINIMALLY_RESTRICTIVE = 4,
    RESTRICTION_UNRESTRICTIVE = 5
} restriction_level_t;

typedef struct {
    size_t total_chars;
    size_t restricted_count;
    size_t confusable_count;
    size_t mixed_script_count;
    size_t private_use_count;
    size_t control_count;
    size_t format_count;
    size_t surrogate_count;
    size_t noncharacter_count;
    security_level_t max_level;
} security_statistics_t;

typedef struct {
    uint32_t source;
    uint32_t target;
    decoder_confusable_type_t type;
    const char *description;
} confusable_mapping_t;

security_scanner_t *security_scanner_init(void);
void security_scanner_destroy(security_scanner_t *scanner);
int security_scan(security_scanner_t *scanner, const uint32_t *text, size_t len,
                  security_result_t *results, size_t results_cap, size_t *results_len);

restriction_level_t get_restriction_level(const uint32_t *text, size_t len);
int get_security_statistics(const uint32_t *text, size_t len, security_statistics_t *stats);

const confusable_mapping_t *find_confusable_mapping(uint32_t cp);
size_t get_confusable_mappings(uint32_t cp, confusable_mapping_t *mappings, size_t max_count);

bool is_restricted_character(uint32_t cp);
bool is_private_use_character(uint32_t cp);
bool is_control_character(uint32_t cp);
bool is_format_character(uint32_t cp);
bool is_surrogate_character(uint32_t cp);
bool is_invisible_character(uint32_t cp);

bool contains_restricted_characters(const uint32_t *text, size_t len);
bool contains_confusable_characters(const uint32_t *text, size_t len);
bool contains_mixed_scripts(const uint32_t *text, size_t len);
bool contains_invisible_characters(const uint32_t *text, size_t len);
bool contains_mixed_numbers(const uint32_t *text, size_t len);
bool is_safe_identifier(const uint32_t *text, size_t len);
bool is_safe_filename(const uint32_t *text, size_t len);
bool is_safe_url(const uint32_t *text, size_t len);

uint32_t get_skeleton_character(uint32_t source);
size_t get_skeleton_mapping(uint32_t source, uint32_t *target, size_t cap);
bool has_skeleton_mapping(uint32_t source);
int skeleton(const uint32_t *input, size_t input_len, uint32_t *output, size_t output_cap,
             size_t *output_len);
bool are_confusable_with_skeleton(const uint32_t *text1, size_t len1, const uint32_t *text2,
                                  size_t len2);

bool simd_security_available(void);
const char *simd_security_impl_name(void);
size_t simd_detect_confusables(const uint32_t *text, size_t len, bool *confusable_flags);
size_t simd_detect_invisible(const uint32_t *text, size_t len, bool *invisible);
bool simd_skeleton_batch(const uint32_t *input, size_t len, uint32_t *output, size_t output_cap,
                         size_t *output_len);

#ifdef __cplusplus
}
#endif

#endif /* UTS39_SECURITY_H */
