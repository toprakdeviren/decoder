#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "decoder.h"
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

// Helper for buffer management
#define BUF_SIZE 4096

DECODER_TEST_IMPLEMENT(normalization_idempotency) {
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

    srand((unsigned int)time(NULL));

    for (size_t i = 0; i < NUM_TESTS; i++) {
        size_t len = (rand() % MAX_LEN) + 1;
        generate_random_text(input, len);

        size_t out1_len = 0;
        size_t out2_len = 0;

        // NFC(x)
        decoder_normalize(input, len, DECODER_NFC, output1, BUF_SIZE, &out1_len);

        // NFC(NFC(x))
        decoder_normalize(output1, out1_len, DECODER_NFC, output2, BUF_SIZE, &out2_len);

        // Assert equal
        if (out1_len != out2_len || memcmp(output1, output2, out1_len * sizeof(uint32_t)) != 0) {
            free(input);
            free(output1);
            free(output2);
            decoder_test_assert_equal_size_t(out1_len, out2_len, "NFC idempotency length mismatch");
            DECODER_TEST_RETURN_FAIL();
        }

        // NFD(x)
        decoder_normalize(input, len, DECODER_NFD, output1, BUF_SIZE, &out1_len);

        // NFD(NFD(x))
        decoder_normalize(output1, out1_len, DECODER_NFD, output2, BUF_SIZE, &out2_len);

        // Assert equal
        if (out1_len != out2_len || memcmp(output1, output2, out1_len * sizeof(uint32_t)) != 0) {
            free(input);
            free(output1);
            free(output2);
            decoder_test_assert_equal_size_t(out1_len, out2_len, "NFD idempotency length mismatch");
            DECODER_TEST_RETURN_FAIL();
        }
    }

    free(input);
    free(output1);
    free(output2);
    DECODER_TEST_RETURN_PASS();
}

void register_normalization_property_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "Normalization Properties", "Property-based tests for normalization invariants");

    DECODER_TEST_REGISTER(suite, "normalization_idempotency",
                          "Test that normalization is idempotent", test_normalization_idempotency);
}

int main(void) {
    decoder_test_init();
    register_normalization_property_tests();
    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
