#include "test_framework.h"

DECODER_TEST_IMPLEMENT(assertion_failure_marks_test_failed) {
    DECODER_TEST_ASSERT_FALSE(1, "Assertion failure should mark the test as failed");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(passing_test_still_passes) {
    DECODER_TEST_ASSERT_TRUE(1, "Passing assertions should keep the test green");
    DECODER_TEST_RETURN_PASS();
}

int main(void) {
    decoder_test_init();

    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "Framework Self-Check", "Ensures failed assertions fail the suite");
    if (!suite) {
        decoder_test_cleanup();
        return 1;
    }

    DECODER_TEST_REGISTER(suite, "assertion_failure_marks_test_failed",
                          "A failed assertion must flip the test result to FAIL",
                          test_assertion_failure_marks_test_failed);
    DECODER_TEST_REGISTER(suite, "passing_test_still_passes",
                          "Passing assertions must remain PASS", test_passing_test_still_passes);

    decoder_test_result_t result = DECODER_TEST_SUITE_RUN(suite);
    int ok = (result == DECODER_TEST_FAIL && suite->stats.total_tests == 2 &&
              suite->stats.failed_tests == 1 && suite->stats.passed_tests == 1);

    decoder_test_cleanup();
    return ok ? 0 : 1;
}
