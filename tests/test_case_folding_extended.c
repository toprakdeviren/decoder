#include <string.h>
#include "../include/case.h"
#include "test_framework.h"

DECODER_TEST_IMPLEMENT(full_case_folding_expansion) {
    uint32_t input[] = {0x00DF};  // ß
    uint32_t output[16];
    size_t out_len = 0;

    // decoder_string_case_fold should map ß to ss
    int status = decoder_string_case_fold(input, 1, output, 16, &out_len);

    DECODER_TEST_ASSERT_EQUAL(0, status, "Case fold should succeed");
    DECODER_TEST_ASSERT_EQUAL(2, out_len, "Output length should be 2");
    DECODER_TEST_ASSERT_EQUAL(0x0073, output[0], "First char should be 's'");
    DECODER_TEST_ASSERT_EQUAL(0x0073, output[1], "Second char should be 's'");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(turkic_case_folding) {
    uint32_t input_I = {0x0049};     // I
    uint32_t input_Idot = {0x0130};  // İ
    uint32_t output[16];
    size_t out_len = 0;

    // Stack-allocated Turkic locale
    decoder_locale_t tr = {.language = "tr", .country = NULL, .variant = NULL, .encoding = NULL};

    // Test I -> ı (dotless i) in Turkic
    int status = decoder_string_case_fold_locale(&input_I, 1, &tr, output, 16, &out_len);
    DECODER_TEST_ASSERT_EQUAL(0, status, "Case fold locale should succeed");
    DECODER_TEST_ASSERT_EQUAL(1, out_len, "Output length should be 1");
    DECODER_TEST_ASSERT_EQUAL(0x0131, output[0], "I should map to dotless i (0x0131)");

    // Test İ -> i (dotted i) in Turkic
    status = decoder_string_case_fold_locale(&input_Idot, 1, &tr, output, 16, &out_len);
    DECODER_TEST_ASSERT_EQUAL(0, status, "Case fold locale should succeed");
    DECODER_TEST_ASSERT_EQUAL(1, out_len, "Output length should be 1");
    DECODER_TEST_ASSERT_EQUAL(0x0069, output[0], "İ should map to i (0x0069)");

    // Test with Default locale (should produce usual results)
    // I -> i
    status = decoder_string_case_fold(&input_I, 1, output, 16, &out_len);
    DECODER_TEST_ASSERT_EQUAL(0x0069, output[0], "I should map to i in default");

    DECODER_TEST_RETURN_PASS();
}

void register_case_folding_extended_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "Case Folding Extended", "Full case folding and locale specific tests");
    DECODER_TEST_REGISTER(suite, "full_case_folding_expansion", "Full folding expansion",
                          test_full_case_folding_expansion);
    DECODER_TEST_REGISTER(suite, "turkic_case_folding", "Turkic locale folding",
                          test_turkic_case_folding);
}

int main(void) {
    decoder_test_init();
    register_case_folding_extended_tests();
    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
