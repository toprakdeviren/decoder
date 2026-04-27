#include "decoder.h"
#include "test_framework.h"

DECODER_TEST_IMPLEMENT(confusable_detection_basic) {
    // Latin A (0x0041) and Cyrillic A (0x0410) are confusables
    bool is_confusable = decoder_is_confusable(0x0041, 0x0410);
    DECODER_TEST_ASSERT_TRUE(is_confusable, "Latin A and Cyrillic A should be confusable");

    // Symmetric check
    is_confusable = decoder_is_confusable(0x0410, 0x0041);
    DECODER_TEST_ASSERT_TRUE(is_confusable, "Cyrillic A and Latin A should be confusable");

    // Non-confusables
    is_confusable = decoder_is_confusable(0x0041, 0x0042);  // A, B
    DECODER_TEST_ASSERT_FALSE(is_confusable, "A and B should not be confusable");

    // Identity
    is_confusable = decoder_is_confusable(0x0041, 0x0041);
    DECODER_TEST_ASSERT_FALSE(is_confusable, "Identity should not be confusable");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(confusable_skeleton) {
    uint32_t src[] = {0x0410, 0x0430};  // Cyrillic A, a
    uint32_t dst[10];
    size_t dst_len = 0;

    int status = decoder_get_skeleton(src, 2, dst, 10, &dst_len);
    DECODER_TEST_ASSERT_EQUAL(0, status, "Skeleton generation should succeed");
    DECODER_TEST_ASSERT_EQUAL(2, dst_len, "Skeleton length should be 2");
    DECODER_TEST_ASSERT_EQUAL(0x0041, dst[0], "Cyrillic A should map to Latin A");
    DECODER_TEST_ASSERT_EQUAL(0x0061, dst[1], "Cyrillic a should map to Latin a");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(confusable_type_classification) {
    // Single script (Needs more logic in unicode.c to detect script properly unless we mock it or
    // rely on existing data) Assuming decoder_get_script works reasonably well or returns
    // UNKNOWN/COMMON. If our implementation relies on real script data, we might need to check if
    // that's available.

    // Cyrillic A vs Latin A -> Mixed script
    // confusable type = MIXED_SCRIPT
    // decoder_script_t of 0x0041 is LATIN
    // decoder_script_t of 0x0410 is CYRILLIC

    decoder_confusable_type_t type = decoder_get_confusable_type(0x0041, 0x0410);
    DECODER_TEST_ASSERT_EQUAL(DECODER_CONFUSABLE_MIXED_SCRIPT, type, "Type should be mixed script");

    DECODER_TEST_RETURN_PASS();
}

void register_confusable_tests(void) {
    decoder_test_suite_t *suite =
        DECODER_TEST_SUITE_INIT("Confusable Detection", "Tests for UTS #39 Confusables");

    DECODER_TEST_REGISTER(suite, "confusable_detection_basic", "Basic Confusables",
                          test_confusable_detection_basic);
    DECODER_TEST_REGISTER(suite, "confusable_skeleton", "Skeleton Generation",
                          test_confusable_skeleton);
    DECODER_TEST_REGISTER(suite, "confusable_type_classification", "Confusable Type",
                          test_confusable_type_classification);
}

int main(void) {
    decoder_test_init();
    register_confusable_tests();
    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
