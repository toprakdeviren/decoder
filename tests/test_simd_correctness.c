/**
 * @file test_simd_correctness.c
 * @brief Correctness tests for SIMD HAL functions
 *
 * Validates the critical fixes identified in the SIMD audit:
 * - simd_find_non_ascii: must detect high-bit bytes, not NULL bytes
 * - simd_count_codepoints_utf8: must count non-continuation bytes, not non-NULL bytes
 * - simd_utf8_validate: must reject overlong encodings and surrogates
 * - simd_compress_ascii: must extract only ASCII bytes
 * - simd_is_ascii_text: must detect non-ASCII bytes
 * - simd_classify_utf8: must correctly classify lead/continuation bytes
 * - simd_bulk_range_lookup: must produce correct results with binary search
 */

#include <stdlib.h>
#include <string.h>
#include "../src/platform/simd.h"
#include "test_framework.h"

// =============================================================================
// Test: simd_find_non_ascii — must find high-bit bytes, not NULL bytes
// =============================================================================

DECODER_TEST_IMPLEMENT(find_non_ascii_pure_ascii) {
    // All ASCII — should return false
    const uint8_t data[] = "Hello, World! 0123456789 ABCDEFGHIJ";
    size_t idx = 999;
    bool found = simd_find_non_ascii(data, strlen((const char *)data), &idx);
    DECODER_TEST_ASSERT(!found, "Pure ASCII should not contain non-ASCII");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(find_non_ascii_with_nulls) {
    // ASCII with embedded NULLs — NULLs are ASCII (0x00), should NOT be flagged
    uint8_t data[] = {'H', 'e', 0x00, 'l', 'o', 0x00, '!'};
    size_t idx = 999;
    bool found = simd_find_non_ascii(data, 7, &idx);
    DECODER_TEST_ASSERT(!found,
                        "NULL bytes are valid ASCII (0x00) and should not be flagged as non-ASCII");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(find_non_ascii_utf8) {
    // "Hello" followed by UTF-8 encoded ü (0xC3 0xBC)
    const uint8_t data[] = {'H', 'e', 'l', 'l', 'o', 0xC3, 0xBC};
    size_t idx = 999;
    bool found = simd_find_non_ascii(data, 7, &idx);
    DECODER_TEST_ASSERT(found, "Should find non-ASCII byte");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, idx, "First non-ASCII byte should be at index 5");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(find_non_ascii_first_byte) {
    // Non-ASCII as the very first byte
    const uint8_t data[] = {0x80, 'A', 'B', 'C'};
    size_t idx = 999;
    bool found = simd_find_non_ascii(data, 4, &idx);
    DECODER_TEST_ASSERT(found, "Should find non-ASCII at position 0");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, idx, "First non-ASCII should be index 0");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(find_non_ascii_large_buffer) {
    // 64 ASCII bytes followed by one non-ASCII byte (exercises SIMD path)
    uint8_t data[80];
    memset(data, 'A', 64);
    data[64] = 0xC3;  // Start of ü
    data[65] = 0xBC;  // Continuation byte
    memset(data + 66, 'B', 14);
    size_t idx = 999;
    bool found = simd_find_non_ascii(data, 80, &idx);
    DECODER_TEST_ASSERT(found, "Should find non-ASCII after 64 ASCII bytes");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(64, idx, "First non-ASCII should be at index 64");
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Test: simd_count_codepoints_utf8 — must count codepoints, not bytes
// =============================================================================

DECODER_TEST_IMPLEMENT(count_codepoints_ascii) {
    const uint8_t data[] = "Hello";
    size_t count = simd_count_codepoints_utf8(data, 5);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, count, "5 ASCII bytes = 5 codepoints");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(count_codepoints_2byte) {
    // "üö" = 4 bytes, 2 codepoints
    const uint8_t data[] = {0xC3, 0xBC, 0xC3, 0xB6};
    size_t count = simd_count_codepoints_utf8(data, 4);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, count, "2 two-byte sequences = 2 codepoints");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(count_codepoints_3byte) {
    // "世界" = 6 bytes, 2 codepoints (0xE4 0xB8 0x96, 0xE7 0x95 0x8C)
    const uint8_t data[] = {0xE4, 0xB8, 0x96, 0xE7, 0x95, 0x8C};
    size_t count = simd_count_codepoints_utf8(data, 6);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, count, "2 three-byte sequences = 2 codepoints");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(count_codepoints_4byte) {
    // U+1F600 (😀) = 4 bytes, 1 codepoint (0xF0 0x9F 0x98 0x80)
    const uint8_t data[] = {0xF0, 0x9F, 0x98, 0x80};
    size_t count = simd_count_codepoints_utf8(data, 4);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, count, "1 four-byte sequence = 1 codepoint");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(count_codepoints_mixed) {
    // "Hëllo 世界!" = H(1) ë(2) l(1) l(1) o(1) SP(1) 世(3) 界(3) !(1) = 9 codepoints, 14 bytes
    const uint8_t data[] = {'H',  0xC3, 0xAB, 'l',  'l',  'o',  ' ',
                            0xE4, 0xB8, 0x96, 0xE7, 0x95, 0x8C, '!'};
    size_t count = simd_count_codepoints_utf8(data, 14);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(9, count, "Mixed ASCII/2-byte/3-byte = 9 codepoints");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(count_codepoints_large) {
    // 32 ASCII bytes + "üöä" (6 bytes for 3 codepoints) = 35 codepoints total
    uint8_t data[38];
    memset(data, 'X', 32);
    data[32] = 0xC3;
    data[33] = 0xBC;  // ü
    data[34] = 0xC3;
    data[35] = 0xB6;  // ö
    data[36] = 0xC3;
    data[37] = 0xA4;  // ä
    size_t count = simd_count_codepoints_utf8(data, 38);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(35, count, "32 ASCII + 3 two-byte = 35 codepoints");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(count_codepoints_with_nulls) {
    // NULLs are valid codepoints (U+0000), should be counted
    uint8_t data[] = {'A', 0x00, 'B', 0x00, 'C'};
    size_t count = simd_count_codepoints_utf8(data, 5);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, count,
                                     "NULL bytes are valid ASCII codepoints and should be counted");
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Test: simd_utf8_validate — must catch invalid sequences
// =============================================================================

DECODER_TEST_IMPLEMENT(validate_ascii) {
    const uint8_t data[] = "Hello, World!";
    DECODER_TEST_ASSERT(simd_utf8_validate(data, strlen((const char *)data)),
                        "Pure ASCII should be valid UTF-8");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_valid_multibyte) {
    // "Héllo 世界 😀" — valid UTF-8 with 2, 3, and 4 byte sequences
    const uint8_t data[] = {'H',  0xC3, 0xA9, 'l',  'l', 'o',  ' ',  0xE4, 0xB8,
                            0x96, 0xE7, 0x95, 0x8C, ' ', 0xF0, 0x9F, 0x98, 0x80};
    DECODER_TEST_ASSERT(simd_utf8_validate(data, 18), "Valid multi-byte UTF-8 should validate");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_overlong_2byte) {
    // Overlong encoding of U+0000: 0xC0 0x80 (should use 1 byte: 0x00)
    const uint8_t data[] = {0xC0, 0x80};
    DECODER_TEST_ASSERT(!simd_utf8_validate(data, 2),
                        "Overlong 2-byte encoding should be rejected");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_surrogate) {
    // U+D800 encoded as UTF-8: 0xED 0xA0 0x80 — surrogates are invalid in UTF-8
    const uint8_t data[] = {0xED, 0xA0, 0x80};
    DECODER_TEST_ASSERT(!simd_utf8_validate(data, 3),
                        "UTF-8 encoded surrogates should be rejected");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_truncated) {
    // 3-byte sequence with missing continuation byte
    const uint8_t data[] = {0xE4, 0xB8};
    DECODER_TEST_ASSERT(!simd_utf8_validate(data, 2), "Truncated sequence should be rejected");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_bare_continuation) {
    // Bare continuation byte (0x80-0xBF) without lead byte
    const uint8_t data[] = {'A', 0x80, 'B'};
    DECODER_TEST_ASSERT(!simd_utf8_validate(data, 3), "Bare continuation byte should be rejected");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_boundary_split_euro) {
    uint8_t data[34];
    memset(data, 'A', 31);
    data[31] = 0xE2;
    data[32] = 0x82;
    data[33] = 0xAC;
    DECODER_TEST_ASSERT(simd_utf8_validate(data, sizeof(data)),
                        "Valid UTF-8 split across a SIMD/tail boundary should validate");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_boundary_split_e0) {
    uint8_t data[34];
    memset(data, 'B', 31);
    data[31] = 0xE0;
    data[32] = 0xA0;
    data[33] = 0x80;
    DECODER_TEST_ASSERT(simd_utf8_validate(data, sizeof(data)),
                        "Boundary E0 sequence should not be rejected by synthetic lookahead");
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Test: simd_compress_ascii
// =============================================================================

DECODER_TEST_IMPLEMENT(compress_ascii_pure) {
    const uint8_t data[] = "Hello";
    uint8_t out[10];
    size_t n = simd_compress_ascii(data, 5, out);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, n, "All ASCII should be kept");
    DECODER_TEST_ASSERT(memcmp(out, data, 5) == 0, "Output should match input for pure ASCII");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(compress_ascii_mixed) {
    // "Hüllo" in UTF-8: H(0x48) ü(0xC3 0xBC) l(0x6C) l(0x6C) o(0x6F)
    const uint8_t data[] = {0x48, 0xC3, 0xBC, 0x6C, 0x6C, 0x6F};
    uint8_t out[10];
    size_t n = simd_compress_ascii(data, 6, out);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(4, n, "Should extract 4 ASCII bytes from mixed input");
    const uint8_t expected[] = {0x48, 0x6C, 0x6C, 0x6F};  // "Hllo"
    DECODER_TEST_ASSERT(memcmp(out, expected, 4) == 0, "Should extract H, l, l, o");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(compress_ascii_does_not_clobber_tail) {
    uint8_t data[32];
    uint8_t out[32];

    memset(data, 0xC3, sizeof(data));
    data[0] = 'Z';
    memset(out, 0xAA, sizeof(out));

    size_t n = simd_compress_ascii(data, sizeof(data), out);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, n, "Only one ASCII byte should be emitted");
    DECODER_TEST_ASSERT(out[0] == 'Z', "First output byte should be preserved");
    for (size_t i = 1; i < sizeof(out); i++) {
        DECODER_TEST_ASSERT(out[i] == 0xAA,
                            "Bytes beyond the returned output length must remain untouched");
    }
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Test: simd_is_ascii_text
// =============================================================================

DECODER_TEST_IMPLEMENT(is_ascii_pure) {
    const uint8_t data[] = "All ASCII text here 12345 !@#$%";
    DECODER_TEST_ASSERT(simd_is_ascii_text(data, strlen((const char *)data)),
                        "Pure ASCII text should be detected");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_ascii_with_highbit) {
    const uint8_t data[] = {'A', 'B', 0x80, 'C'};
    DECODER_TEST_ASSERT(!simd_is_ascii_text(data, 4), "High-bit byte should make text non-ASCII");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_ascii_empty) {
    DECODER_TEST_ASSERT(simd_is_ascii_text(NULL, 0), "Empty/null text should be considered ASCII");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_ascii_utf32_rejects_high_bit_values) {
    const uint32_t data[] = {'A', 0x80000000u, 'B', 0};
    DECODER_TEST_ASSERT(!simd_is_ascii_avx2(data, 4),
                        "High-bit uint32_t values must not be misclassified as ASCII");
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Test: simd_classify_utf8
// =============================================================================

DECODER_TEST_IMPLEMENT(classify_utf8_basic) {
    // "Hé" = H(lead) é(0xC3=lead, 0xA9=cont)
    const uint8_t data[] = {'H', 0xC3, 0xA9};
    uint64_t lead_mask = 0, cont_mask = 0;
    size_t processed = simd_classify_utf8(data, 3, &lead_mask, &cont_mask);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(3, processed, "Should process all 3 bytes");
    // Bit 0 = H (lead), Bit 1 = 0xC3 (lead), Bit 2 = 0xA9 (cont)
    DECODER_TEST_ASSERT((lead_mask & (1ULL << 0)) != 0, "H should be classified as lead");
    DECODER_TEST_ASSERT((lead_mask & (1ULL << 1)) != 0, "0xC3 should be classified as lead");
    DECODER_TEST_ASSERT((cont_mask & (1ULL << 2)) != 0,
                        "0xA9 should be classified as continuation");
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Test: simd_bulk_range_lookup — verify O(N*logM) binary search is correct
// =============================================================================

DECODER_TEST_IMPLEMENT(bulk_range_lookup_basic) {
    // Sorted range table (binary search requires sorted by start)
    simd_range_t sorted_ranges[] = {
        {0x0030, 0x0039, 3},  // 0-9 → digit
        {0x0041, 0x005A, 1},  // A-Z → uppercase
        {0x0061, 0x007A, 2},  // a-z → lowercase
    };

    uint32_t input[] = {'A', 'a', '0', ' '};  // uppercase, lowercase, digit, other
    uint32_t output[4] = {0};

    simd_bulk_range_lookup(input, output, 4, sorted_ranges, 3, 99);

    DECODER_TEST_ASSERT(output[0] == 1, "'A' should map to 1 (uppercase)");
    DECODER_TEST_ASSERT(output[1] == 2, "'a' should map to 2 (lowercase)");
    DECODER_TEST_ASSERT(output[2] == 3, "'0' should map to 3 (digit)");
    DECODER_TEST_ASSERT(output[3] == 99, "' ' should map to default (99)");
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Test: Case conversion
// =============================================================================

DECODER_TEST_IMPLEMENT(to_lowercase_ascii_test) {
    const uint8_t input[] = "Hello WORLD 123!";
    uint8_t output[20];
    simd_to_lowercase_ascii(input, 16, output);
    output[16] = '\0';
    DECODER_TEST_ASSERT(strcmp((const char *)output, "hello world 123!") == 0,
                        "Should convert uppercase to lowercase");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(to_uppercase_ascii_test) {
    const uint8_t input[] = "Hello world 123!";
    uint8_t output[20];
    simd_to_uppercase_ascii(input, 16, output);
    output[16] = '\0';
    DECODER_TEST_ASSERT(strcmp((const char *)output, "HELLO WORLD 123!") == 0,
                        "Should convert lowercase to uppercase");
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Test: Public contract edge cases
// =============================================================================

DECODER_TEST_IMPLEMENT(api_null_and_empty_contracts) {
    uint64_t lead_mask = UINT64_MAX;
    uint64_t cont_mask = UINT64_MAX;
    uint8_t out[4] = {0xAA, 0xBB, 0xCC, 0xDD};

    DECODER_TEST_ASSERT(!simd_find_non_ascii(NULL, 0, NULL),
                        "NULL + empty should report no non-ASCII bytes");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, simd_count_codepoints_utf8(NULL, 0),
                                     "NULL + empty should count as zero codepoints");
    DECODER_TEST_ASSERT(simd_utf8_validate(NULL, 0),
                        "NULL + empty should be treated as valid UTF-8");
    DECODER_TEST_ASSERT(!simd_utf8_validate(NULL, 1),
                        "NULL + non-empty length should be rejected");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, simd_classify_utf8(NULL, 0, &lead_mask, &cont_mask),
                                     "NULL + empty classify should process zero bytes");
    DECODER_TEST_ASSERT(lead_mask == 0 && cont_mask == 0,
                        "Classify should zero masks on empty/null input");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, simd_compress_ascii(NULL, 4, out),
                                     "NULL input should not write compressed output");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(aligned_alloc_contract) {
    void *ptr32 = simd_aligned_alloc(13, 32);
    DECODER_TEST_ASSERT(ptr32 != NULL, "Aligned allocation should handle non-multiple sizes");
    DECODER_TEST_ASSERT(simd_is_aligned(ptr32, 32), "Allocation should satisfy requested alignment");
    DECODER_TEST_ASSERT(!simd_is_aligned(ptr32, 0), "Zero alignment checks should fail safely");
    simd_aligned_free(ptr32);

    void *ptr_small = simd_aligned_alloc(7, 1);
    DECODER_TEST_ASSERT(ptr_small != NULL, "Small alignments should be promoted safely");
    DECODER_TEST_ASSERT(simd_is_aligned(ptr_small, sizeof(void *)),
                        "Promoted alignment should satisfy pointer alignment");
    simd_aligned_free(ptr_small);

    DECODER_TEST_ASSERT(simd_aligned_alloc(16, 3) == NULL,
                        "Non power-of-two alignments should be rejected");
    DECODER_TEST_ASSERT(!simd_is_aligned(NULL, 16), "NULL pointers should not be reported aligned");
    DECODER_TEST_RETURN_PASS();
}

// =============================================================================
// Registration & Main
// =============================================================================

static decoder_test_result_t register_simd_correctness_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "SIMD Correctness Tests", "Validates critical correctness fixes from SIMD audit");

    // find_non_ascii
    DECODER_TEST_REGISTER(suite, "find_non_ascii_pure_ascii", "No false positives on ASCII",
                          test_find_non_ascii_pure_ascii);
    DECODER_TEST_REGISTER(suite, "find_non_ascii_with_nulls", "NULL bytes are ASCII, not non-ASCII",
                          test_find_non_ascii_with_nulls);
    DECODER_TEST_REGISTER(suite, "find_non_ascii_utf8", "Detects high-bit bytes in UTF-8",
                          test_find_non_ascii_utf8);
    DECODER_TEST_REGISTER(suite, "find_non_ascii_first_byte", "Detects non-ASCII at index 0",
                          test_find_non_ascii_first_byte);
    DECODER_TEST_REGISTER(suite, "find_non_ascii_large", "SIMD path with 64+ byte buffer",
                          test_find_non_ascii_large_buffer);

    // count_codepoints
    DECODER_TEST_REGISTER(suite, "count_codepoints_ascii", "ASCII: bytes == codepoints",
                          test_count_codepoints_ascii);
    DECODER_TEST_REGISTER(suite, "count_codepoints_2byte", "2-byte UTF-8 sequences",
                          test_count_codepoints_2byte);
    DECODER_TEST_REGISTER(suite, "count_codepoints_3byte", "3-byte UTF-8 sequences",
                          test_count_codepoints_3byte);
    DECODER_TEST_REGISTER(suite, "count_codepoints_4byte", "4-byte UTF-8 sequences",
                          test_count_codepoints_4byte);
    DECODER_TEST_REGISTER(suite, "count_codepoints_mixed", "Mixed ASCII + multi-byte",
                          test_count_codepoints_mixed);
    DECODER_TEST_REGISTER(suite, "count_codepoints_large", "Large buffer with SIMD path",
                          test_count_codepoints_large);
    DECODER_TEST_REGISTER(suite, "count_codepoints_with_nulls", "NULL bytes are valid codepoints",
                          test_count_codepoints_with_nulls);

    // validate
    DECODER_TEST_REGISTER(suite, "validate_ascii", "Valid ASCII", test_validate_ascii);
    DECODER_TEST_REGISTER(suite, "validate_valid_multibyte", "Valid multi-byte",
                          test_validate_valid_multibyte);
    DECODER_TEST_REGISTER(suite, "validate_overlong_2byte", "Reject overlong",
                          test_validate_overlong_2byte);
    DECODER_TEST_REGISTER(suite, "validate_surrogate", "Reject surrogates",
                          test_validate_surrogate);
    DECODER_TEST_REGISTER(suite, "validate_truncated", "Reject truncated", test_validate_truncated);
    DECODER_TEST_REGISTER(suite, "validate_bare_continuation", "Reject bare continuation",
                          test_validate_bare_continuation);
    DECODER_TEST_REGISTER(suite, "validate_boundary_split_euro",
                          "Accept SIMD/tail boundary continuation",
                          test_validate_boundary_split_euro);
    DECODER_TEST_REGISTER(suite, "validate_boundary_split_e0",
                          "Accept boundary E0 sequence without synthetic zero",
                          test_validate_boundary_split_e0);

    // compress, is_ascii, classify
    DECODER_TEST_REGISTER(suite, "compress_ascii_pure", "Compress pure ASCII",
                          test_compress_ascii_pure);
    DECODER_TEST_REGISTER(suite, "compress_ascii_mixed", "Compress mixed input",
                          test_compress_ascii_mixed);
    DECODER_TEST_REGISTER(suite, "compress_ascii_tail", "Do not clobber bytes past output",
                          test_compress_ascii_does_not_clobber_tail);
    DECODER_TEST_REGISTER(suite, "is_ascii_pure", "Detect pure ASCII", test_is_ascii_pure);
    DECODER_TEST_REGISTER(suite, "is_ascii_with_highbit", "Detect high-bit byte",
                          test_is_ascii_with_highbit);
    DECODER_TEST_REGISTER(suite, "is_ascii_empty", "Empty/null is ASCII", test_is_ascii_empty);
    DECODER_TEST_REGISTER(suite, "is_ascii_utf32_high_bit", "Reject non-ASCII UTF-32 values",
                          test_is_ascii_utf32_rejects_high_bit_values);
    DECODER_TEST_REGISTER(suite, "classify_utf8_basic", "Classify lead/continuation",
                          test_classify_utf8_basic);

    // lookup and case conversion
    DECODER_TEST_REGISTER(suite, "bulk_range_lookup", "Binary search lookup",
                          test_bulk_range_lookup_basic);
    DECODER_TEST_REGISTER(suite, "to_lowercase", "ASCII lowercase conversion",
                          test_to_lowercase_ascii_test);
    DECODER_TEST_REGISTER(suite, "to_uppercase", "ASCII uppercase conversion",
                          test_to_uppercase_ascii_test);
    DECODER_TEST_REGISTER(suite, "api_null_and_empty_contracts",
                          "NULL/empty SIMD entrypoints are well-defined",
                          test_api_null_and_empty_contracts);
    DECODER_TEST_REGISTER(suite, "aligned_alloc_contract",
                          "Aligned allocation accepts arbitrary sizes safely",
                          test_aligned_alloc_contract);

    return DECODER_TEST_SUITE_RUN(suite);
}

int main(void) {
    decoder_test_init();
    simd_init();

    decoder_test_result_t result = register_simd_correctness_tests();

    printf("\n📊 CPU: %s\n", simd_get_cpu_info());
    printf("🔧 SIMD Available: %s\n\n", simd_is_available() ? "yes" : "no");

    decoder_test_print_summary();
    decoder_test_cleanup();
    simd_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
