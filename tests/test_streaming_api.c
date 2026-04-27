/**
 * @file test_streaming_api.c
 * @brief Streaming API Tests (Bidi)
 */

#include <string.h>
#include "../src/internal/uax09_bidi.h"
#include "test_framework.h"

// ============================================================================
// Bidi Streaming Tests
// ============================================================================

static size_t bidi_callback_count = 0;

static bool bidi_test_callback(const uint32_t *text, size_t length, const uint32_t *reordered,
                               const uint8_t *levels, uint8_t paragraph_level, void *user_data) {
    (void)text;
    (void)length;
    (void)reordered;
    (void)levels;
    (void)paragraph_level;
    size_t *count = (size_t *)user_data;
    (*count)++;
    return true;  // Continue processing
}

DECODER_TEST_IMPLEMENT(bidi_stream_init) {
    bidi_stream_t stream;
    bidi_stream_config_t config = bidi_stream_config_default();

    DECODER_TEST_ASSERT(
        bidi_stream_init(&stream, &config, bidi_test_callback, &bidi_callback_count),
        "Bidi stream init should succeed");

    bidi_stream_free(&stream);
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(bidi_stream_simple_text) {
    bidi_stream_t stream;
    bidi_stream_config_t config = bidi_stream_config_default();
    bidi_callback_count = 0;

    bidi_stream_init(&stream, &config, bidi_test_callback, &bidi_callback_count);

    // Simple ASCII text with paragraph separator
    const uint32_t text[] = {'H', 'e', 'l', 'l', 'o', 0x000A,  // Hello\n
                             'W', 'o', 'r', 'l', 'd'};         // World

    DECODER_TEST_ASSERT(bidi_stream_process(&stream, text, 11), "Processing should succeed");
    DECODER_TEST_ASSERT(bidi_stream_finalize(&stream), "Finalization should succeed");

    DECODER_TEST_ASSERT(bidi_callback_count >= 1, "At least one paragraph should be processed");

    bidi_stream_free(&stream);
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(bidi_stream_multiple_paragraphs) {
    bidi_stream_t stream;
    bidi_stream_config_t config = bidi_stream_config_default();
    bidi_callback_count = 0;

    bidi_stream_init(&stream, &config, bidi_test_callback, &bidi_callback_count);

    // Multiple paragraphs
    const uint32_t text[] = {'A', 0x000A, 'B', 0x000A, 'C'};

    bidi_stream_process(&stream, text, 5);
    bidi_stream_finalize(&stream);

    DECODER_TEST_ASSERT(bidi_callback_count >= 2, "Multiple paragraphs should be processed");

    bidi_stream_free(&stream);
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(bidi_stream_crlf_handling) {
    bidi_stream_t stream;
    bidi_stream_config_t config = bidi_stream_config_default();
    bidi_callback_count = 0;

    bidi_stream_init(&stream, &config, bidi_test_callback, &bidi_callback_count);

    // CR LF sequence
    const uint32_t text[] = {'A', 0x000D, 0x000A, 'B'};  // A\r\nB

    bidi_stream_process(&stream, text, 4);
    bidi_stream_finalize(&stream);

    // CR LF should be treated as single paragraph separator
    DECODER_TEST_ASSERT(bidi_callback_count <= 2, "CR LF should not generate extra paragraphs");

    bidi_stream_free(&stream);
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(bidi_paragraph_separator_detection) {
    DECODER_TEST_ASSERT(is_paragraph_separator(0x000A), "LF is paragraph separator");
    DECODER_TEST_ASSERT(is_paragraph_separator(0x000D), "CR is paragraph separator");
    DECODER_TEST_ASSERT(is_paragraph_separator(0x0085), "NEL is paragraph separator");
    DECODER_TEST_ASSERT(is_paragraph_separator(0x2029), "PS is paragraph separator");
    DECODER_TEST_ASSERT(!is_paragraph_separator('A'), "ASCII is not separator");

    DECODER_TEST_RETURN_PASS();
}

// Main test suite
void register_streaming_api_tests(void) {
    decoder_test_suite_t *suite =
        DECODER_TEST_SUITE_INIT("Streaming API Tests", "Tests for Bidi streaming API");

    // Bidi streaming
    DECODER_TEST_REGISTER(suite, "bidi_stream_init", "Test bidi stream initialization",
                          test_bidi_stream_init);
    DECODER_TEST_REGISTER(suite, "bidi_stream_simple_text", "Test simple text processing",
                          test_bidi_stream_simple_text);
    DECODER_TEST_REGISTER(suite, "bidi_stream_multiple_paragraphs", "Test multiple paragraphs",
                          test_bidi_stream_multiple_paragraphs);
    DECODER_TEST_REGISTER(suite, "bidi_stream_crlf_handling", "Test CR LF handling",
                          test_bidi_stream_crlf_handling);
    DECODER_TEST_REGISTER(suite, "bidi_paragraph_separator_detection",
                          "Test paragraph separator detection",
                          test_bidi_paragraph_separator_detection);

    DECODER_TEST_SUITE_RUN(suite);
}
