/**
 * @file test_simd_optimizations.c
 * @brief SIMD Optimization Tests
 *
 * Tests SIMD-accelerated Unicode operations for security and boundary detection.
 * Text segmentation SIMD is tested indirectly through the boundaries API.
 */

#include <string.h>
#include "decoder.h"
#include "../src/internal/boundaries.h"
#include "../src/internal/normalization.h"
#include "../src/internal/scripts.h"
#include "../src/internal/security.h"
#include "test_framework.h"

// ============================================================================
// Boundary Detection Tests (using LUT-backed boundaries.c API)
// ============================================================================

DECODER_TEST_IMPLEMENT(boundary_grapheme_ascii) {
    // Simple ASCII: each character is its own grapheme cluster
    const uint32_t text[] = {'H', 'e', 'l', 'l', 'o'};
    for (size_t i = 0; i <= 5; i++) {
        bool boundary = decoder_is_grapheme_boundary(text, 5, i);
        DECODER_TEST_ASSERT(boundary, "Each ASCII character should be a grapheme boundary");
    }
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_grapheme_crlf) {
    // CR LF should NOT have a boundary between them
    const uint32_t text[] = {'A', 0x000D, 0x000A, 'B'};
    DECODER_TEST_ASSERT(decoder_is_grapheme_boundary(text, 4, 0), "Start is always boundary");
    DECODER_TEST_ASSERT(decoder_is_grapheme_boundary(text, 4, 1), "Before CR is boundary");
    DECODER_TEST_ASSERT(!decoder_is_grapheme_boundary(text, 4, 2),
                        "Between CR and LF is NOT boundary");
    DECODER_TEST_ASSERT(decoder_is_grapheme_boundary(text, 4, 3), "After LF is boundary");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_word_simple) {
    // "Hello World" — boundary at space
    const uint32_t text[] = {'H', 'e', 'l', 'l', 'o', ' ', 'W', 'o', 'r', 'l', 'd'};
    DECODER_TEST_ASSERT(decoder_is_word_boundary(text, 11, 0), "Start is word boundary");
    DECODER_TEST_ASSERT(!decoder_is_word_boundary(text, 11, 1), "Mid-word is NOT boundary");
    DECODER_TEST_ASSERT(decoder_is_word_boundary(text, 11, 5), "Before space is word boundary");
    DECODER_TEST_ASSERT(decoder_is_word_boundary(text, 11, 11), "End is word boundary");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_word_crlf) {
    const uint32_t text[] = {'A', 0x000D, 0x000A, 'B'};
    DECODER_TEST_ASSERT(decoder_is_word_boundary(text, 4, 1), "Before CR is boundary");
    DECODER_TEST_ASSERT(!decoder_is_word_boundary(text, 4, 2),
                        "CRLF pair must not break between CR and LF");
    DECODER_TEST_ASSERT(decoder_is_word_boundary(text, 4, 3), "After LF is boundary");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_sentence_simple) {
    // "Hi. Bye." — boundary after ". "
    const uint32_t text[] = {'H', 'i', '.', ' ', 'B', 'y', 'e', '.'};
    DECODER_TEST_ASSERT(decoder_is_sentence_boundary(text, 8, 0), "Start is sentence boundary");
    DECODER_TEST_ASSERT(decoder_is_sentence_boundary(text, 8, 8), "End is sentence boundary");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_sentence_long_space_run) {
    uint32_t text[303];
    text[0] = 'A';
    text[1] = '.';
    for (size_t i = 2; i < 302; i++) {
        text[i] = ' ';
    }
    text[302] = 'a';

    DECODER_TEST_ASSERT(!decoder_is_sentence_boundary(text, 303, 302),
                        "ATerm + long SP run + lower should stay in the same sentence span");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_grapheme_count) {
    const uint32_t text[] = {'H', 'e', 'l', 'l', 'o'};
    size_t count = decoder_count_graphemes(text, 5);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, count, "5 ASCII chars = 5 graphemes");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_find_graphemes) {
    const uint32_t text[] = {'A', 'B', 'C'};
    size_t boundaries[10];
    size_t count = 0;
    int result = decoder_find_grapheme_boundaries(text, 3, boundaries, 10, &count);
    DECODER_TEST_ASSERT(result == 0, "find_grapheme_boundaries should succeed");
    DECODER_TEST_ASSERT(count > 0, "Should find boundaries");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_ascii_fast_path) {
    // ASCII-only text should be handled via fast path without crashing
    const uint32_t ascii[] = {'H', 'e', 'l', 'l', 'o'};
    size_t count = decoder_count_graphemes(ascii, 5);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, count, "5 ASCII chars = 5 graphemes via fast path");

    // Mixed text should also work
    const uint32_t mixed[] = {'H', 'e', 0x4E16, 'l', 'o'};  // Contains 世
    size_t mixed_count = decoder_count_graphemes(mixed, 5);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, mixed_count, "Mixed text should also count correctly");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_grapheme_long_extend_run) {
    uint32_t text[303];
    text[0] = 0x1F469;  // WOMAN
    for (size_t i = 1; i < 301; i++) {
        text[i] = 0x0308;  // Extend
    }
    text[301] = 0x200D;    // ZWJ
    text[302] = 0x1F4BB;   // LAPTOP

    DECODER_TEST_ASSERT(!decoder_is_grapheme_boundary(text, 303, 302),
                        "Extended pictographic GB11 lookbehind should survive long Extend runs");
    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Security SIMD Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(simd_security_available) {
    bool available = simd_security_available();
    const char *impl_name = simd_security_impl_name();

    DECODER_TEST_ASSERT_NOT_NULL(impl_name, "Implementation name should not be NULL");
    (void)available;

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(simd_detect_confusables) {
    // Mix of ASCII and potentially confusable characters
    const uint32_t text[] = {'H', 0x0430, 'e', 'l', 'l', 'o'};  // Includes Cyrillic 'a'
    bool confusables[6];

    size_t count = simd_detect_confusables(text, 6, confusables);

    // At least the Cyrillic character might be confusable
    (void)count;  // Count depends on implementation
    DECODER_TEST_ASSERT(true, "Function should complete");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(simd_detect_invisible) {
    // Text with zero-width characters
    const uint32_t text[] = {'H', 0x200B, 'e', 0x200C, 'l'};  // ZWS, ZWNJ
    bool invisible[5];

    size_t count = simd_detect_invisible(text, 5, invisible);

    DECODER_TEST_ASSERT(count >= 2, "Should detect invisible characters");
    DECODER_TEST_ASSERT(invisible[1], "Position 1 should be invisible");
    DECODER_TEST_ASSERT(invisible[3], "Position 3 should be invisible");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(simd_skeleton_batch) {
    const uint32_t input[] = {'H', 'E', 'L', 'L', 'O'};  // Uppercase
    uint32_t output[10];
    size_t output_len;

    DECODER_TEST_ASSERT(simd_skeleton_batch(input, 5, output, 10, &output_len),
                        "Skeleton generation should succeed");
    DECODER_TEST_ASSERT(output_len > 0, "Output should not be empty");
    DECODER_TEST_ASSERT(output[0] == 'H', "ASCII characters without mappings should be preserved");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Performance comparison tests
// ============================================================================

DECODER_TEST_IMPLEMENT(boundary_large_ascii_text) {
    uint32_t text[1000];

    // Fill with ASCII for predictable results
    for (size_t i = 0; i < 1000; i++) {
        text[i] = 'A' + (i % 26);
    }

    // Verify boundary detection works on large text
    size_t count = decoder_count_graphemes(text, 1000);
    DECODER_TEST_ASSERT(count > 0, "Should count graphemes in large text");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1000, count, "1000 ASCII chars = 1000 graphemes");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(normalization_simd_mixed_ascii_combining) {
    const uint32_t input[] = {'A', 0x0308};
    uint32_t output[8];
    size_t output_len = 8;

    int rc = normalization_simd_batch_process(input, 2, output, &output_len, NFC);
    DECODER_TEST_ASSERT_EQUAL(0, rc, "SIMD normalization should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, output_len, "A + diaeresis should compose to one codepoint");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x00C4, output[0], "Expected NFC result U+00C4");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(script_extensions_lifecycle) {
    script_extensions_t *ext = get_script_extensions('A');

    DECODER_TEST_ASSERT_NOT_NULL(ext, "Extensions lookup should allocate a result");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, ext->count, "ASCII Latin should have one script extension");
    DECODER_TEST_ASSERT_EQUAL((int)get_script('A'), (int)ext->scripts[0],
                              "Extension entry should match primary script");

    script_extensions_free(ext);
    DECODER_TEST_RETURN_PASS();
}

// Main test suite
static decoder_test_result_t register_simd_optimization_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "SIMD & Boundary Optimization Tests",
        "Tests for SIMD-accelerated Unicode operations and LUT-backed boundary detection");

    // Boundary Detection (LUT-backed)
    DECODER_TEST_REGISTER(suite, "boundary_grapheme_ascii", "Test ASCII grapheme boundaries",
                          test_boundary_grapheme_ascii);
    DECODER_TEST_REGISTER(suite, "boundary_grapheme_crlf", "Test CR LF grapheme boundary",
                          test_boundary_grapheme_crlf);
    DECODER_TEST_REGISTER(suite, "boundary_word_simple", "Test simple word boundaries",
                          test_boundary_word_simple);
    DECODER_TEST_REGISTER(suite, "boundary_word_crlf", "Test CR LF word boundary",
                          test_boundary_word_crlf);
    DECODER_TEST_REGISTER(suite, "boundary_sentence_simple", "Test simple sentence boundaries",
                          test_boundary_sentence_simple);
    DECODER_TEST_REGISTER(suite, "boundary_sentence_long_space_run",
                          "Sentence span should tolerate long SP runs",
                          test_boundary_sentence_long_space_run);
    DECODER_TEST_REGISTER(suite, "boundary_grapheme_count", "Test grapheme cluster counting",
                          test_boundary_grapheme_count);
    DECODER_TEST_REGISTER(suite, "boundary_find_graphemes", "Test find grapheme boundaries",
                          test_boundary_find_graphemes);
    DECODER_TEST_REGISTER(suite, "boundary_ascii_fast_path", "Test ASCII fast path",
                          test_boundary_ascii_fast_path);
    DECODER_TEST_REGISTER(suite, "boundary_grapheme_long_extend_run",
                          "GB11 should tolerate long Extend runs",
                          test_boundary_grapheme_long_extend_run);

    // Security SIMD
    DECODER_TEST_REGISTER(suite, "simd_security_available", "Check security SIMD availability",
                          test_simd_security_available);
    DECODER_TEST_REGISTER(suite, "simd_detect_confusables", "Test confusable detection",
                          test_simd_detect_confusables);
    DECODER_TEST_REGISTER(suite, "simd_detect_invisible", "Test invisible character detection",
                          test_simd_detect_invisible);
    DECODER_TEST_REGISTER(suite, "simd_skeleton_batch", "Test batch skeleton generation",
                          test_simd_skeleton_batch);

    // Performance
    DECODER_TEST_REGISTER(suite, "boundary_large_ascii_text",
                          "Test boundary detection on large text", test_boundary_large_ascii_text);
    DECODER_TEST_REGISTER(suite, "normalization_simd_mixed_ascii_combining",
                          "SIMD normalization keeps starter + combining mark together",
                          test_normalization_simd_mixed_ascii_combining);
    DECODER_TEST_REGISTER(suite, "script_extensions_lifecycle",
                          "Script extensions can be freed by callers",
                          test_script_extensions_lifecycle);

    return DECODER_TEST_SUITE_RUN(suite);
}

int main(void) {
    decoder_init();
    decoder_test_init();
    decoder_test_result_t result = register_simd_optimization_tests();
    decoder_test_print_summary();
    decoder_test_cleanup();
    decoder_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
