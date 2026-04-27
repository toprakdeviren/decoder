#include <string.h>
#include "decoder.h"
#include "test_framework.h"

DECODER_TEST_IMPLEMENT(error_message_consistency) {
    // Check all known error codes have distinct messages
    DECODER_TEST_ASSERT_EQUAL_STRING("Success", decoder_error_message(DECODER_SUCCESS),
                                     "Success code mismatch");
    DECODER_TEST_ASSERT_EQUAL_STRING("Invalid input",
                                     decoder_error_message(DECODER_ERROR_INVALID_INPUT),
                                     "Invalid input code mismatch");
    DECODER_TEST_ASSERT_EQUAL_STRING("Buffer too small",
                                     decoder_error_message(DECODER_ERROR_BUFFER_TOO_SMALL),
                                     "Buffer code mismatch");

    // Check unknown
    DECODER_TEST_ASSERT_EQUAL_STRING("Unknown error", decoder_error_message((decoder_status_t)9999),
                                     "Unknown code mismatch");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(api_error_propagation) {
    // Test that API propagates errors correctly

    // Case folding with NULL input
    uint32_t output[10];
    size_t out_len = 0;

    // Ensure unicode/case.h is included via unicode.h
    // decoder_string_case_fold returns int (status)
    int status = decoder_string_case_fold(NULL, 0, output, 10, &out_len);
    DECODER_TEST_ASSERT_EQUAL(DECODER_ERROR_INVALID_INPUT, status,
                              "Should return INVALID_INPUT for NULL");

    // Test buffer too small logic if possible
    // We need a case where output expands or input is simply too large for buffer
    // Unicode string copy or similar?
    // Let's try case fold with small buffer
    uint32_t input[] = {'A', 'B', 'C'};
    status = decoder_string_case_fold(input, 3, output, 1, &out_len);  // Buffer size 1
    // Usually this should return BUFFER_TOO_SMALL or write partial?
    // UAX implementation often returns overflow.
    // Check implementation specific behavior

    if (status != DECODER_ERROR_BUFFER_TOO_SMALL && status != DECODER_ERROR_OVERFLOW) {
        // Either is acceptable error for buffer/overflow scenarios depending on impl
        // But it should NOT be success.
        DECODER_TEST_ASSERT(0, "Should return error for small buffer");
    }

    DECODER_TEST_RETURN_PASS();
}

void register_error_handling_tests(void) {
    decoder_test_suite_t *suite =
        DECODER_TEST_SUITE_INIT("Error Handling", "Tests for Error Handling Consistency");

    DECODER_TEST_REGISTER(suite, "error_message_consistency", "Error Messages",
                          test_error_message_consistency);
    DECODER_TEST_REGISTER(suite, "api_error_propagation", "API Error Propagation",
                          test_api_error_propagation);
}

int main(void) {
    decoder_test_init();
    register_error_handling_tests();
    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
