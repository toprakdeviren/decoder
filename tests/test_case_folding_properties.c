#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "decoder.h"
#include "../src/internal/casemapping.h"
#include "test_framework.h"

// Helper to generate random UTF-32 string
static void generate_random_text(uint32_t *text, size_t length) {
    for (size_t i = 0; i < length; i++) {
        uint32_t val;
        do {
            val = rand() % 0x110000;
        } while ((val >= 0xD800 && val <= 0xDFFF));
        text[i] = val;
    }
}

// Helper for buffer buffer management
#define BUF_SIZE 4096

DECODER_TEST_IMPLEMENT(case_folding_idempotency) {
    const size_t NUM_TESTS = 100;
    const size_t MAX_LEN = 100;

    uint32_t *input = malloc(BUF_SIZE * sizeof(uint32_t));
    uint32_t *output1 = malloc(BUF_SIZE * sizeof(uint32_t));
    uint32_t *output2 = malloc(BUF_SIZE * sizeof(uint32_t));

    if (!input || !output1 || !output2) {
        free(input);
        free(output1);
        free(output2);
        DECODER_TEST_RETURN_ERROR();
    }

    srand(0xC0DEF00Du);

    for (size_t i = 0; i < NUM_TESTS; i++) {
        size_t len = (rand() % MAX_LEN) + 1;
        generate_random_text(input, len);

        size_t out1_len = 0;
        size_t out2_len = 0;

        // Fold(x)
        decoder_string_case_fold(input, len, output1, BUF_SIZE, &out1_len);

        // Fold(Fold(x))
        decoder_string_case_fold(output1, out1_len, output2, BUF_SIZE, &out2_len);

        // Assert equal (Stability)
        // Note: For some characters, case folding might not be idempotent in rare cases?
        // Actually, Case folding is stable. Fold(Fold(x)) == Fold(x).

        if (out1_len != out2_len || memcmp(output1, output2, out1_len * sizeof(uint32_t)) != 0) {
            // Check for specific failures?
            // "Case folding is idempotent" Property.
            free(input);
            free(output1);
            free(output2);
            decoder_test_assert_equal_size_t(out1_len, out2_len,
                                             "Case folding idempotency length mismatch");
            DECODER_TEST_RETURN_FAIL();
        }
    }

    free(input);
    free(output1);
    free(output2);
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(case_folding_cherokee_canonical) {
    uint32_t upper_input[] = {0x13A0};
    uint32_t lower_input[] = {0xAB70};
    uint32_t upper_output[4];
    uint32_t lower_output[4];
    size_t upper_len = 0;
    size_t lower_len = 0;

    DECODER_TEST_ASSERT_EQUAL(
        0, decoder_string_case_fold(upper_input, 1, upper_output, 4, &upper_len),
        "Cherokee uppercase case fold should succeed");
    DECODER_TEST_ASSERT_EQUAL(
        0, decoder_string_case_fold(lower_input, 1, lower_output, 4, &lower_len),
        "Cherokee lowercase case fold should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, upper_len, "Cherokee uppercase fold length");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, lower_len, "Cherokee lowercase fold length");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x13A0, upper_output[0],
                                     "Cherokee uppercase should fold to canonical uppercase");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x13A0, lower_output[0],
                                     "Cherokee lowercase should fold to canonical uppercase");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(case_folding_ascii_invariant) {
    // Tests that ASCII characters fold correctly ('A' -> 'a', 'a' -> 'a', etc)
    // And non-letters are invariant

    for (uint32_t cp = 0; cp < 128; cp++) {
        uint32_t folded = case_fold_char(cp);

        if (cp >= 'A' && cp <= 'Z') {
            DECODER_TEST_ASSERT_EQUAL_UINT32(cp + 32, folded,
                                             "ASCII Uppercase should fold to lowercase");
        } else if (cp >= 'a' && cp <= 'z') {
            DECODER_TEST_ASSERT_EQUAL_UINT32(cp, folded, "ASCII Lowercase should be invariant");
        } else {
            // Most other ASCII are invariant, except maybe some symbols?
            // Actually, μ (micro) is not ASCII.
            // Common invariant: Digits, Punctuation.
            if (isdigit(cp) || ispunct(cp)) {
                // Wait, ispunct uses locale? standard ASCII is safe.
                // Except I for Turkic? But default fold is default locale.
                DECODER_TEST_ASSERT_EQUAL_UINT32(cp, folded,
                                                 "ASCII symbols/digits should be invariant");
            }
        }
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(case_folding_type_distinction) {
    // Simple folding (char -> char)
    uint32_t simple = case_fold_char(0x00DF);
    if (simple == 0x00DF) {
        // Simple folding of ß is invariant
    }

    // Full folding (string -> string)
    uint32_t input[] = {0x00DF};
    uint32_t output[16];
    size_t out_len = 0;
    decoder_string_case_fold(input, 1, output, 16, &out_len);

    DECODER_TEST_ASSERT_EQUAL(2, out_len, "Full folding should expand ß");
    DECODER_TEST_ASSERT_EQUAL(0x0073, output[0], "First char should be 's'");
    DECODER_TEST_ASSERT_EQUAL(0x0073, output[1], "Second char should be 's'");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(case_folding_locale_independence) {
    const size_t NUM_TESTS = 100;
    uint32_t input[64];
    uint32_t out1[64];
    uint32_t out2[64];

    // Stack-allocated Turkic locale
    decoder_locale_t tr = {.language = "tr", .country = NULL, .variant = NULL, .encoding = NULL};

    for (size_t i = 0; i < NUM_TESTS; i++) {
        // Generate random ASCII letters (skipping I/i)
        size_t len = 10;
        for (size_t j = 0; j < len; j++) {
            uint32_t c = (rand() % 26) + 'A';
            if (c == 'I' || c == 'i')
                c = 'J';  // Skip I/i
            input[j] = c;
        }

        size_t out1_len = 0, out2_len = 0;
        decoder_string_case_fold(input, len, out1, 64, &out1_len);
        decoder_string_case_fold_locale(input, len, &tr, out2, 64, &out2_len);

        DECODER_TEST_ASSERT_EQUAL(out1_len, out2_len, "Length mismatch for non-Turkic chars");
        if (memcmp(out1, out2, out1_len * sizeof(uint32_t)) != 0) {
            DECODER_TEST_RETURN_FAIL();
        }
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(case_folding_buffer_safety) {
    uint32_t buf[10] = {0x0041, 0x0042, 0x0043, 0, 0, 0};  // ABC
    size_t out_len = 0;

    // Fold in-place
    int status = decoder_string_case_fold(buf, 3, buf, 10, &out_len);
    DECODER_TEST_ASSERT_EQUAL(0, status, "In-place folding should succeed");
    DECODER_TEST_ASSERT_EQUAL(3, out_len, "Length should be 3");
    DECODER_TEST_ASSERT_EQUAL(0x0061, buf[0], "A -> a");

    DECODER_TEST_RETURN_PASS();
}

void register_case_folding_property_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "Case Folding Properties", "Property-based tests for case folding invariants");

    DECODER_TEST_REGISTER(suite, "case_folding_idempotency", "Test that case folding is idempotent",
                          test_case_folding_idempotency);

    DECODER_TEST_REGISTER(suite, "case_folding_ascii_invariant",
                          "Test ASCII case folding invariants", test_case_folding_ascii_invariant);

    DECODER_TEST_REGISTER(suite, "case_folding_cherokee_canonical",
                          "Cherokee folding should use canonical uppercase",
                          test_case_folding_cherokee_canonical);
    DECODER_TEST_REGISTER(suite, "case_folding_type_distinction", "Type distinction",
                          test_case_folding_type_distinction);
    DECODER_TEST_REGISTER(suite, "case_folding_locale_independence", "Locale independence",
                          test_case_folding_locale_independence);
    DECODER_TEST_REGISTER(suite, "case_folding_buffer_safety", "Buffer safety",
                          test_case_folding_buffer_safety);
}

int main(void) {
    decoder_test_init();
    register_case_folding_property_tests();
    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
