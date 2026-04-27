/**
 * @file test_error_recovery.c
 * @brief Error Recovery Tests
 */

#include "test_framework.h"
#include "../src/core/error_recovery.h"
#include <string.h>

// Test UTF-8 validation with valid sequences
DECODER_TEST_IMPLEMENT(utf8_valid_sequences) {
    error_recovery_context_t ctx;
    DECODER_TEST_ASSERT(error_recovery_init(&ctx, RECOVERY_STRICT, false),
                        "Context init should succeed");

    // Valid UTF-8: "Hello 世界"
    const uint8_t input[] = {0x48, 0x65, 0x6C, 0x6C, 0x6F, 0x20,
                             0xE4, 0xB8, 0x96, 0xE7, 0x95, 0x8C};
    uint8_t output[32];
    size_t output_len;

    DECODER_TEST_ASSERT(utf8_recover(input, sizeof(input), output, sizeof(output),
                                      &output_len, &ctx),
                        "Valid UTF-8 should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(input), output_len,
                                      "Output length should match");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, ctx.error_count,
                                      "No errors should be found");

    error_recovery_free(&ctx);
    DECODER_TEST_RETURN_PASS();
}

// Test UTF-8 with invalid sequences
DECODER_TEST_IMPLEMENT(utf8_invalid_sequences) {
    error_recovery_context_t ctx;
    DECODER_TEST_ASSERT(error_recovery_init(&ctx, RECOVERY_REPLACE_FFFD, true),
                        "Context init should succeed");

    // Invalid UTF-8: broken continuation
    const uint8_t input[] = {0x48, 0x65, 0xC0, 0x80, 0x6C, 0x6C, 0x6F};  // Overlong
    uint8_t output[32];
    size_t output_len;

    DECODER_TEST_ASSERT(utf8_recover(input, sizeof(input), output, sizeof(output),
                                      &output_len, &ctx),
                        "Recovery should succeed");
    DECODER_TEST_ASSERT(ctx.error_count > 0, "Errors should be detected");
    DECODER_TEST_ASSERT(ctx.replacements_made > 0, "Replacements should be made");

    error_recovery_free(&ctx);
    DECODER_TEST_RETURN_PASS();
}

// Test UTF-8 truncated sequence
DECODER_TEST_IMPLEMENT(utf8_truncated_sequence) {
    error_recovery_context_t ctx;
    error_recovery_init(&ctx, RECOVERY_REPLACE_FFFD, true);

    // Truncated 3-byte sequence
    const uint8_t input[] = {0x48, 0x65, 0xE4, 0xB8};  // Incomplete 世
    uint8_t output[32];
    size_t output_len;

    utf8_recover(input, sizeof(input), output, sizeof(output), &output_len, &ctx);

    DECODER_TEST_ASSERT(ctx.error_count > 0, "Truncation error should be detected");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_ERROR_TRUNCATED_SEQUENCE,
                                      ctx.error_log[0],
                                      "Error type should be truncation");

    error_recovery_free(&ctx);
    DECODER_TEST_RETURN_PASS();
}

// Test UTF-32 validation
DECODER_TEST_IMPLEMENT(utf32_valid_codepoints) {
    error_recovery_context_t ctx;
    error_recovery_init(&ctx, RECOVERY_STRICT, false);

    const uint32_t input[] = {0x0048, 0x0065, 0x4E16, 0x754C};  // He世界
    uint32_t output[8];
    size_t output_len;

    DECODER_TEST_ASSERT(utf32_recover(input, 4, output, 8, &output_len, &ctx),
                        "Valid UTF-32 should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(4, output_len, "Output length should match");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, ctx.error_count, "No errors expected");

    error_recovery_free(&ctx);
    DECODER_TEST_RETURN_PASS();
}

// Test UTF-32 with surrogates
DECODER_TEST_IMPLEMENT(utf32_surrogate_codepoints) {
    error_recovery_context_t ctx;
    error_recovery_init(&ctx, RECOVERY_REPLACE_FFFD, true);

    const uint32_t input[] = {0x0048, 0xD800, 0x0065};  // Surrogate in middle
    uint32_t output[8];
    size_t output_len;

    utf32_recover(input, 3, output, 8, &output_len, &ctx);

    DECODER_TEST_ASSERT(ctx.error_count > 0, "Surrogate should be detected");
    DECODER_TEST_ASSERT(ctx.replacements_made > 0, "Replacement should be made");

    error_recovery_free(&ctx);
    DECODER_TEST_RETURN_PASS();
}

// Test UTF-32 out of range
DECODER_TEST_IMPLEMENT(utf32_out_of_range) {
    decoder_error_type_t error;

    DECODER_TEST_ASSERT(!is_valid_decoder_codepoint(0x110000, &error),
                        "U+110000 should be invalid");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_ERROR_OUT_OF_RANGE, error,
                                      "Error type should be out of range");

    DECODER_TEST_ASSERT(is_valid_decoder_codepoint(0x10FFFF, &error),
                        "U+10FFFF should be valid");

    DECODER_TEST_RETURN_PASS();
}

// Test recovery strategies
DECODER_TEST_IMPLEMENT(recovery_strategies) {
    const uint32_t invalid_cp = 0xD800;  // Surrogate

    uint32_t result = sanitize_codepoint(invalid_cp, RECOVERY_SKIP);
    DECODER_TEST_ASSERT_EQUAL_UINT32(0, result, "Skip should return 0");

    result = sanitize_codepoint(invalid_cp, RECOVERY_REPLACE_SPACE);
    DECODER_TEST_ASSERT_EQUAL_UINT32(' ', result, "Should replace with space");

    result = sanitize_codepoint(invalid_cp, RECOVERY_REPLACE_QUESTION);
    DECODER_TEST_ASSERT_EQUAL_UINT32('?', result, "Should replace with ?");

    result = sanitize_codepoint(invalid_cp, RECOVERY_REPLACE_FFFD);
    DECODER_TEST_ASSERT_EQUAL_UINT32(0xFFFD, result, "Should replace with U+FFFD");

    DECODER_TEST_RETURN_PASS();
}

// Test error logging
DECODER_TEST_IMPLEMENT(error_logging) {
    error_recovery_context_t ctx;
    error_recovery_init(&ctx, RECOVERY_REPLACE_FFFD, true);

    const uint8_t input[] = {0xC0, 0x80, 0xE0, 0x80, 0x80};  // Multiple overlong
    uint8_t output[32];
    size_t output_len;

    utf8_recover(input, sizeof(input), output, sizeof(output), &output_len, &ctx);

    DECODER_TEST_ASSERT(ctx.error_log_size > 0, "Errors should be logged");
    DECODER_TEST_ASSERT(ctx.error_log_size <= ctx.error_log_capacity,
                        "Log size should not exceed capacity");

    error_recovery_free(&ctx);
    DECODER_TEST_RETURN_PASS();
}

// Test sequence length detection
DECODER_TEST_IMPLEMENT(sequence_length_detection) {
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, utf8_sequence_length(0x41),
                                      "ASCII should be 1 byte");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, utf8_sequence_length(0xC2),
                                      "2-byte lead should return 2");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(3, utf8_sequence_length(0xE4),
                                      "3-byte lead should return 3");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(4, utf8_sequence_length(0xF0),
                                      "4-byte lead should return 4");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, utf8_sequence_length(0xFF),
                                      "Invalid lead should return 0");

    DECODER_TEST_RETURN_PASS();
}

// Test continuation byte detection
DECODER_TEST_IMPLEMENT(continuation_byte_detection) {
    DECODER_TEST_ASSERT(!is_utf8_continuation(0x41), "ASCII is not continuation");
    DECODER_TEST_ASSERT(is_utf8_continuation(0x80), "0x80 is continuation");
    DECODER_TEST_ASSERT(is_utf8_continuation(0xBF), "0xBF is continuation");
    DECODER_TEST_ASSERT(!is_utf8_continuation(0xC0), "0xC0 is not continuation");

    DECODER_TEST_RETURN_PASS();
}

// Main test suite
void register_error_recovery_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "Error Recovery Tests",
        "Tests for UTF-8/UTF-32 error recovery and validation"
    );

    DECODER_TEST_REGISTER(suite, "utf8_valid_sequences",
                         "Test valid UTF-8 sequences", test_utf8_valid_sequences);
    DECODER_TEST_REGISTER(suite, "utf8_invalid_sequences",
                         "Test invalid UTF-8 handling", test_utf8_invalid_sequences);
    DECODER_TEST_REGISTER(suite, "utf8_truncated_sequence",
                         "Test truncated UTF-8 sequence", test_utf8_truncated_sequence);
    DECODER_TEST_REGISTER(suite, "utf32_valid_codepoints",
                         "Test valid UTF-32 codepoints", test_utf32_valid_codepoints);
    DECODER_TEST_REGISTER(suite, "utf32_surrogate_codepoints",
                         "Test UTF-32 surrogate handling", test_utf32_surrogate_codepoints);
    DECODER_TEST_REGISTER(suite, "utf32_out_of_range",
                         "Test out of range codepoints", test_utf32_out_of_range);
    DECODER_TEST_REGISTER(suite, "recovery_strategies",
                         "Test different recovery strategies", test_recovery_strategies);
    DECODER_TEST_REGISTER(suite, "error_logging",
                         "Test error logging", test_error_logging);
    DECODER_TEST_REGISTER(suite, "sequence_length_detection",
                         "Test UTF-8 sequence length detection", test_sequence_length_detection);
    DECODER_TEST_REGISTER(suite, "continuation_byte_detection",
                         "Test continuation byte detection", test_continuation_byte_detection);

    DECODER_TEST_SUITE_RUN(suite);
}
