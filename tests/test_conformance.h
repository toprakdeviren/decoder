#ifndef TEST_CONFORMANCE_H
#define TEST_CONFORMANCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "test_framework.h"

// =============================================================================
// Unicode Conformance Test Suite
// =============================================================================

// Test result types
typedef enum {
    CONFORMANCE_PASS = 0,
    CONFORMANCE_FAIL = 1,
    CONFORMANCE_ERROR = 2,
    CONFORMANCE_SKIP = 3
} conformance_result_t;

// Test statistics
typedef struct {
    size_t total_tests;
    size_t passed;
    size_t failed;
    size_t errors;
    size_t skipped;
} conformance_stats_t;

// =============================================================================
// Normalization Conformance Tests (Unicode Annex #15)
// =============================================================================

// Normalization test data structure
typedef struct {
    const char *source;       // Source string
    const char *nfc;          // NFC normalized form
    const char *nfd;          // NFD normalized form
    const char *nfkc;         // NFKC normalized form
    const char *nfkd;         // NFKD normalized form
    const char *description;  // Test description
} normalization_test_case_t;

// Load normalization test data from file
int load_normalization_test_data(const char *filename, normalization_test_case_t **tests,
                                 size_t *num_tests);

// Run normalization conformance tests
conformance_result_t run_normalization_conformance_tests(normalization_test_case_t *tests,
                                                         size_t num_tests,
                                                         conformance_stats_t *stats);

// Free normalization test data
void free_normalization_test_data(normalization_test_case_t *tests, size_t num_tests);

// =============================================================================
// Case Folding Conformance Tests (Unicode Annex #21)
// =============================================================================

// Case folding test data structure
typedef struct {
    const char *source;       // Source string
    const char *folded;       // Case folded result
    const char *description;  // Test description
} case_folding_test_case_t;

// Load case folding test data
int load_case_folding_test_data(const char *filename, case_folding_test_case_t **tests,
                                size_t *num_tests);

// Run case folding conformance tests
conformance_result_t run_case_folding_conformance_tests(case_folding_test_case_t *tests,
                                                        size_t num_tests,
                                                        conformance_stats_t *stats);

// Free case folding test data
void free_case_folding_test_data(case_folding_test_case_t *tests, size_t num_tests);

// =============================================================================
// Boundary Analysis Conformance Tests (Unicode Annex #29)
// =============================================================================

// Grapheme cluster boundary test
typedef struct {
    const char *text;         // Test text
    const char *breaks;       // Expected break positions (÷ for breaks, × for no breaks)
    const char *description;  // Test description
} grapheme_boundary_test_case_t;

// Word boundary test
typedef struct {
    const char *text;         // Test text
    const char *breaks;       // Expected break positions
    const char *description;  // Test description
} word_boundary_test_case_t;

// Sentence boundary test
typedef struct {
    const char *text;         // Test text
    const char *breaks;       // Expected break positions
    const char *description;  // Test description
} sentence_boundary_test_case_t;

// Load grapheme boundary test data
int load_grapheme_boundary_test_data(const char *filename, grapheme_boundary_test_case_t **tests,
                                     size_t *num_tests);

// Load word boundary test data
int load_word_boundary_test_data(const char *filename, word_boundary_test_case_t **tests,
                                 size_t *num_tests);

// Load sentence boundary test data
int load_sentence_boundary_test_data(const char *filename, sentence_boundary_test_case_t **tests,
                                     size_t *num_tests);

// Run boundary conformance tests
conformance_result_t run_grapheme_boundary_conformance_tests(grapheme_boundary_test_case_t *tests,
                                                             size_t num_tests,
                                                             conformance_stats_t *stats);

conformance_result_t run_word_boundary_conformance_tests(word_boundary_test_case_t *tests,
                                                         size_t num_tests,
                                                         conformance_stats_t *stats);

conformance_result_t run_sentence_boundary_conformance_tests(sentence_boundary_test_case_t *tests,
                                                             size_t num_tests,
                                                             conformance_stats_t *stats);

// Free boundary test data
void free_grapheme_boundary_test_data(grapheme_boundary_test_case_t *tests, size_t num_tests);
void free_word_boundary_test_data(word_boundary_test_case_t *tests, size_t num_tests);
void free_sentence_boundary_test_data(sentence_boundary_test_case_t *tests, size_t num_tests);

// =============================================================================
// Identifier Conformance Tests (Unicode Annex #31)
// =============================================================================

// Identifier test data structure
typedef struct {
    const char *text;         // Test text
    bool is_valid_start;      // Valid start of identifier
    bool is_valid_continue;   // Valid continuation of identifier
    bool is_recommended;      // Recommended for identifiers
    const char *description;  // Test description
} identifier_test_case_t;

// Load identifier test data
int load_identifier_test_data(const char *filename, identifier_test_case_t **tests,
                              size_t *num_tests);

// Run identifier conformance tests
conformance_result_t run_identifier_conformance_tests(identifier_test_case_t *tests,
                                                      size_t num_tests, conformance_stats_t *stats);

// Free identifier test data
void free_identifier_test_data(identifier_test_case_t *tests, size_t num_tests);

// =============================================================================
// Collation Conformance Tests (Unicode Technical Standard #10)
// =============================================================================

// Collation test data structure
typedef struct {
    const char *source;       // Source string
    const char *target;       // Target string
    int expected_order;       // Expected comparison result (-1, 0, 1)
    const char *description;  // Test description
} collation_test_case_t;

// Load collation test data
int load_collation_test_data(const char *filename, collation_test_case_t **tests,
                             size_t *num_tests);

// Run collation conformance tests
conformance_result_t run_collation_conformance_tests(collation_test_case_t *tests, size_t num_tests,
                                                     conformance_stats_t *stats);

// Free collation test data
void free_collation_test_data(collation_test_case_t *tests, size_t num_tests);

// =============================================================================
// Security Conformance Tests (Unicode Technical Standard #39)
// =============================================================================

// Confusable detection test
typedef struct {
    const char *source;       // Source string
    const char *target;       // Target string
    bool are_confusable;      // Whether strings are confusable
    const char *description;  // Test description
} confusable_test_case_t;

// Mixed script detection test
typedef struct {
    const char *text;                // Test text
    bool has_mixed_scripts;          // Whether text has mixed scripts
    const char *recommended_script;  // Recommended script
    const char *description;         // Test description
} mixed_script_test_case_t;

// Load security test data
int load_confusable_test_data(const char *filename, confusable_test_case_t **tests,
                              size_t *num_tests);

int load_mixed_script_test_data(const char *filename, mixed_script_test_case_t **tests,
                                size_t *num_tests);

// Run security conformance tests
conformance_result_t run_confusable_conformance_tests(confusable_test_case_t *tests,
                                                      size_t num_tests, conformance_stats_t *stats);

conformance_result_t run_mixed_script_conformance_tests(mixed_script_test_case_t *tests,
                                                        size_t num_tests,
                                                        conformance_stats_t *stats);

// Free security test data
void free_confusable_test_data(confusable_test_case_t *tests, size_t num_tests);
void free_mixed_script_test_data(mixed_script_test_case_t *tests, size_t num_tests);

// =============================================================================
// Test Runner Functions
// =============================================================================

// Run all conformance tests
conformance_result_t run_all_conformance_tests(conformance_stats_t *stats);

// Run specific test suite
conformance_result_t run_conformance_test_suite(const char *suite_name, conformance_stats_t *stats);

// Get test data directory
const char *get_conformance_test_data_directory(void);

// Set test data directory
void set_conformance_test_data_directory(const char *directory);

// =============================================================================
// Utility Functions
// =============================================================================

// Parse Unicode test data line
int parse_decoder_test_line(const char *line, char **fields, size_t max_fields);

// Convert hex string to UTF-32
int hex_string_to_utf32(const char *hex_str, uint32_t **result, size_t *length);

// Convert UTF-32 to hex string
int utf32_to_hex_string(const uint32_t *text, size_t length, char **result);

// Compare two UTF-32 strings
int compare_utf32_strings(const uint32_t *a, size_t len_a, const uint32_t *b, size_t len_b);

// Print conformance test results
void print_conformance_results(const conformance_stats_t *stats);

// Export test results to file
int export_conformance_results(const char *filename, const conformance_stats_t *stats);

#endif /* TEST_CONFORMANCE_H */
