/**
 * =============================================================================
 * UTF-8 Case Conversion Tests
 * Copyright (c) 2025 Ugur Toprakdeviren
 * Licensed under MIT License
 *
 * Tests for UTF-8 case conversion functionality
 * =============================================================================
 */

#include <string.h>
#include "decoder.h"
#include "test_framework.h"

static decoder_test_suite_t *utf8_case_suite = NULL;

DECODER_TEST_IMPLEMENT(utf8_to_upper_basic) {
    const uint8_t input[] = "hello world";
    const uint8_t expected[] = "HELLO WORLD";
    uint8_t output[256];
    size_t output_len = 0;

    int result = decoder_utf8_to_upper(input, sizeof(input) - 1, output, sizeof(output),
                                       &output_len);

    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS, result,
                              "UTF-8 uppercase conversion should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected) - 1, output_len,
                                     "Output length should match expected");
    DECODER_TEST_ASSERT(memcmp(output, expected, sizeof(expected) - 1) == 0,
                        "Output should match expected uppercase");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_to_lower_basic) {
    const uint8_t input[] = "HELLO WORLD";
    const uint8_t expected[] = "hello world";
    uint8_t output[256];
    size_t output_len = 0;

    int result = decoder_utf8_to_lower(input, sizeof(input) - 1, output, sizeof(output),
                                       &output_len);

    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS, result,
                              "UTF-8 lowercase conversion should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected) - 1, output_len,
                                     "Output length should match expected");
    DECODER_TEST_ASSERT(memcmp(output, expected, sizeof(expected) - 1) == 0,
                        "Output should match expected lowercase");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_case_fold_basic) {
    const uint8_t input[] = "HELLO World";
    const uint8_t expected[] = "hello world";
    uint8_t output[256];
    size_t output_len = 0;

    int result =
        decoder_utf8_case_fold(input, sizeof(input) - 1, output, sizeof(output), &output_len);

    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS, result, "UTF-8 case folding should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected) - 1, output_len,
                                     "Output length should match expected");
    DECODER_TEST_ASSERT(memcmp(output, expected, sizeof(expected) - 1) == 0,
                        "Output should match expected case folded text");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_unicode_characters) {
    const uint8_t input[] =
        "caf\xC3\xA9 r\xC3\xA9sum\xC3\xA9 na\xC3\xAFve";
    const uint8_t expected[] =
        "CAF\xC3\x89 R\xC3\x89SUM\xC3\x89 NA\xC3\x8FVE";
    uint8_t output[256];
    size_t output_len = 0;

    int result = decoder_utf8_to_upper(input, sizeof(input) - 1, output, sizeof(output),
                                       &output_len);

    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS, result,
                              "UTF-8 uppercase with Unicode should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected) - 1, output_len,
                                     "Unicode uppercase length should match expected");
    DECODER_TEST_ASSERT(memcmp(output, expected, sizeof(expected) - 1) == 0,
                        "Unicode uppercase output should match expected");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_ascii_fast_path) {
    const uint8_t input[] =
        "hello ascii simd lane 0123456789 abcdefghijklmnopqrstuvwxyz";
    const uint8_t expected[] =
        "HELLO ASCII SIMD LANE 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    uint8_t output[128];
    size_t output_len = 0;

    int result = decoder_utf8_to_upper(input, sizeof(input) - 1, output, sizeof(output),
                                       &output_len);

    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS, result,
                              "ASCII fast path uppercase should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected) - 1, output_len,
                                     "ASCII fast path length should match expected");
    DECODER_TEST_ASSERT(memcmp(output, expected, sizeof(expected) - 1) == 0,
                        "ASCII fast path should produce the expected uppercase output");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_case_fold_expansion) {
    const uint8_t input[] = "Stra\xC3\x9F" "e";
    const uint8_t expected[] = "strasse";
    uint8_t output[256];
    size_t output_len = 0;

    int result =
        decoder_utf8_case_fold(input, sizeof(input) - 1, output, sizeof(output), &output_len);

    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS, result,
                              "UTF-8 case folding with expansion should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected) - 1, output_len,
                                     "Case fold expansion length should match expected");
    DECODER_TEST_ASSERT(memcmp(output, expected, sizeof(expected) - 1) == 0,
                        "Case fold should expand sharp s to ss");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_buffer_overflow) {
    const uint8_t input[] = "hello world";
    uint8_t output[5];
    size_t output_len = 0;

    int result =
        decoder_utf8_to_upper(input, sizeof(input) - 1, output, sizeof(output), &output_len);

    DECODER_TEST_ASSERT_EQUAL(DECODER_ERROR_BUFFER_TOO_SMALL, result,
                              "Should return buffer too small for short output buffers");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_invalid_input) {
    uint8_t output[256];
    size_t output_len = 0;

    int result = decoder_utf8_to_upper(NULL, 10, output, sizeof(output), &output_len);
    DECODER_TEST_ASSERT_EQUAL(DECODER_ERROR_INVALID_INPUT, result,
                              "NULL input should return invalid input");

    result = decoder_utf8_to_upper((const uint8_t *)"hello", 5, NULL, sizeof(output), &output_len);
    DECODER_TEST_ASSERT_EQUAL(DECODER_ERROR_INVALID_INPUT, result,
                              "NULL output should return invalid input");

    result = decoder_utf8_to_upper((const uint8_t *)"hello", 5, output, sizeof(output), NULL);
    DECODER_TEST_ASSERT_EQUAL(DECODER_ERROR_INVALID_INPUT, result,
                              "NULL output_len should return invalid input");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_empty_string) {
    uint8_t output[32];
    size_t output_len = 123;

    int result = decoder_utf8_to_upper((const uint8_t *)"", 0, output, sizeof(output), &output_len);

    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS, result, "Empty string conversion should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, output_len, "Output length should be zero");

    DECODER_TEST_RETURN_PASS();
}

static void setup_utf8_case_test_suite(void) {
    utf8_case_suite = DECODER_TEST_SUITE_INIT("UTF-8 Case Conversion",
                                                "UTF-8 case conversion functionality tests");

    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_to_upper_basic",
                          "Basic UTF-8 uppercase conversion tests", test_utf8_to_upper_basic);
    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_to_lower_basic",
                          "Basic UTF-8 lowercase conversion tests", test_utf8_to_lower_basic);
    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_case_fold_basic",
                          "Basic UTF-8 case folding tests", test_utf8_case_fold_basic);
    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_unicode_characters",
                          "UTF-8 conversion with Unicode characters",
                          test_utf8_unicode_characters);
    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_ascii_fast_path",
                          "ASCII SIMD fast path should remain correct",
                          test_utf8_ascii_fast_path);
    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_case_fold_expansion",
                          "UTF-8 case folding should support multi-char expansion",
                          test_utf8_case_fold_expansion);
    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_buffer_overflow",
                          "UTF-8 buffer overflow handling", test_utf8_buffer_overflow);
    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_invalid_input",
                          "UTF-8 invalid input handling", test_utf8_invalid_input);
    DECODER_TEST_REGISTER(utf8_case_suite, "utf8_empty_string",
                          "UTF-8 empty string handling", test_utf8_empty_string);
}

int main(void) {
    decoder_test_init();
    setup_utf8_case_test_suite();

    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();

    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
