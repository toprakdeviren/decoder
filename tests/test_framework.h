/**
 * =============================================================================
 * Unicode Library Test Framework
 * Copyright (c) 2025 Ugur Toprakdeviren
 * Licensed under MIT License
 *
 * Simple C-based test framework for Unicode library testing
 * =============================================================================
 */

#ifndef DECODER_TEST_FRAMEWORK_H
#define DECODER_TEST_FRAMEWORK_H

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

// Test framework configuration
#define DECODER_TEST_MAX_NAME_LENGTH 256
#define DECODER_TEST_MAX_DESCRIPTION_LENGTH 512
#define DECODER_TEST_MAX_TESTS_PER_SUITE 1000

// Test result enumeration
typedef enum {
    DECODER_TEST_PASS = 0,
    DECODER_TEST_FAIL = 1,
    DECODER_TEST_SKIP = 2,
    DECODER_TEST_ERROR = 3
} decoder_test_result_t;

// Test statistics
typedef struct {
    size_t total_tests;
    size_t passed_tests;
    size_t failed_tests;
    size_t skipped_tests;
    size_t error_tests;
    double total_time_ms;
} decoder_test_stats_t;

// Individual test structure
typedef struct decoder_test {
    char name[DECODER_TEST_MAX_NAME_LENGTH];
    char description[DECODER_TEST_MAX_DESCRIPTION_LENGTH];
    decoder_test_result_t (*test_func)(void);
    decoder_test_result_t result;
    double execution_time_ms;
    char error_message[512];
    struct decoder_test *next;
} decoder_test_t;

// Test suite structure
typedef struct decoder_test_suite {
    char name[DECODER_TEST_MAX_NAME_LENGTH];
    char description[DECODER_TEST_MAX_DESCRIPTION_LENGTH];
    decoder_test_t *tests;
    size_t test_count;
    decoder_test_stats_t stats;
    struct decoder_test_suite *next;
} decoder_test_suite_t;

// Test framework context
typedef struct {
    decoder_test_suite_t *suites;
    size_t suite_count;
    decoder_test_stats_t global_stats;
    int verbose;
    int stop_on_failure;
    size_t current_assertion_failures;
} decoder_test_context_t;

// Global test context
extern decoder_test_context_t g_test_context;

// Framework initialization
void decoder_test_init(void);
void decoder_test_cleanup(void);

// Test suite management
decoder_test_suite_t *decoder_test_suite_init(const char *name, const char *description);
void decoder_test_suite_destroy(decoder_test_suite_t *suite);
int decoder_test_suite_add_test(decoder_test_suite_t *suite, const char *name,
                                const char *description, decoder_test_result_t (*test_func)(void));

// Test execution
decoder_test_result_t decoder_test_suite_run(decoder_test_suite_t *suite);
decoder_test_result_t decoder_test_suite_run_all(void);

// Test utilities
void decoder_test_assert_true(int condition, const char *message);
void decoder_test_assert_false(int condition, const char *message);
void decoder_test_assert_equal_int(int expected, int actual, const char *message);
void decoder_test_assert_equal_uint32(uint32_t expected, uint32_t actual, const char *message);
void decoder_test_assert_equal_size_t(size_t expected, size_t actual, const char *message);
void decoder_test_assert_equal_string(const char *expected, const char *actual,
                                      const char *message);
void decoder_test_assert_not_null(const void *ptr, const char *message);
void decoder_test_assert_null(const void *ptr, const char *message);
void decoder_test_assert_in_range(int value, int min, int max, const char *message);

// Test result reporting
void decoder_test_print_stats(const decoder_test_stats_t *stats);
void decoder_test_print_summary(void);
void decoder_test_print_suite_summary(const decoder_test_suite_t *suite);

// Configuration
void decoder_test_set_verbose(int verbose);
void decoder_test_set_stop_on_failure(int stop_on_failure);

// Test registration macros
#define DECODER_TEST_REGISTER(suite, name, description, test_func)                   \
    do {                                                                             \
        if (decoder_test_suite_add_test(suite, name, description, test_func) != 0) { \
            fprintf(stderr, "Failed to register test: %s\n", name);                  \
            exit(1);                                                                 \
        }                                                                            \
    } while (0)

// Test implementation macros
#define DECODER_TEST_IMPLEMENT(name) static decoder_test_result_t test_##name(void)

#define DECODER_TEST_ASSERT(condition, message) decoder_test_assert_true(condition, message)
#define DECODER_TEST_ASSERT_TRUE(condition, message) decoder_test_assert_true(condition, message)
#define DECODER_TEST_ASSERT_FALSE(condition, message) decoder_test_assert_false(condition, message)

#define DECODER_TEST_ASSERT_EQUAL(expected, actual, message) \
    decoder_test_assert_equal_int(expected, actual, message)

#define DECODER_TEST_ASSERT_EQUAL_UINT32(expected, actual, message) \
    decoder_test_assert_equal_uint32(expected, actual, message)

#define DECODER_TEST_ASSERT_EQUAL_SIZE_T(expected, actual, message) \
    decoder_test_assert_equal_size_t(expected, actual, message)

#define DECODER_TEST_ASSERT_EQUAL_STRING(expected, actual, message) \
    decoder_test_assert_equal_string(expected, actual, message)

#define DECODER_TEST_ASSERT_NOT_NULL(ptr, message) decoder_test_assert_not_null(ptr, message)

#define DECODER_TEST_ASSERT_NULL(ptr, message) decoder_test_assert_null(ptr, message)

#define DECODER_TEST_ASSERT_IN_RANGE(value, min, max, message) \
    decoder_test_assert_in_range(value, min, max, message)

#define DECODER_TEST_RETURN_PASS() return DECODER_TEST_PASS
#define DECODER_TEST_RETURN_FAIL() return DECODER_TEST_FAIL
#define DECODER_TEST_RETURN_SKIP() return DECODER_TEST_SKIP
#define DECODER_TEST_RETURN_ERROR() return DECODER_TEST_ERROR

// Test suite creation macro
#define DECODER_TEST_SUITE_INIT(name, description) decoder_test_suite_init(name, description)

// Test suite run macro
#define DECODER_TEST_SUITE_RUN(suite) decoder_test_suite_run(suite)

// Conformance test functions
void decoder_test_add_conformance_suite(void);

// Main test runner macro
#define DECODER_TEST_MAIN()                                          \
    int main(void) {                                                 \
        decoder_test_init();                                         \
        decoder_test_add_conformance_suite();                        \
        decoder_test_result_t result = decoder_test_suite_run_all(); \
        decoder_test_print_summary();                                \
        decoder_test_cleanup();                                      \
        return (result == DECODER_TEST_PASS) ? 0 : 1;                \
    }

#ifdef __cplusplus
}
#endif

#endif /* DECODER_TEST_FRAMEWORK_H */
