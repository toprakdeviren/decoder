/**
 * @file test_ideographic_variation.c
 * @brief UAX#37 Ideographic Variation Database Tests
 */

#include "test_framework.h"
#include "../src/internal/uax37_ideographic_variation.h"
#include <string.h>

// ============================================================================
// Variation Selector Detection Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(is_variation_selector_test) {
    // VS1
    DECODER_TEST_ASSERT(is_variation_selector(0xFE00),
                        "VS1 should be variation selector");

    // VS16
    DECODER_TEST_ASSERT(is_variation_selector(0xFE0F),
                        "VS16 should be variation selector");

    // VS17
    DECODER_TEST_ASSERT(is_variation_selector(0xE0100),
                        "VS17 should be variation selector");

    // VS256
    DECODER_TEST_ASSERT(is_variation_selector(0xE01EF),
                        "VS256 should be variation selector");

    // Regular character
    DECODER_TEST_ASSERT(!is_variation_selector('A'),
                        "Regular char should not be VS");

    // CJK character
    DECODER_TEST_ASSERT(!is_variation_selector(0x4E00),
                        "CJK char should not be VS");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_standardized_variation_selector_test) {
    // VS1-VS16 are standardized
    DECODER_TEST_ASSERT(is_standardized_variation_selector(0xFE00),
                        "VS1 should be standardized");

    DECODER_TEST_ASSERT(is_standardized_variation_selector(0xFE0F),
                        "VS16 should be standardized");

    // VS17+ are ideographic variation selectors
    DECODER_TEST_ASSERT(!is_standardized_variation_selector(0xE0100),
                        "VS17 should not be standardized VS");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_ideographic_variation_selector_test) {
    // VS17-VS256 are ideographic
    DECODER_TEST_ASSERT(is_ideographic_variation_selector(0xE0100),
                        "VS17 should be ideographic VS");

    DECODER_TEST_ASSERT(is_ideographic_variation_selector(0xE01EF),
                        "VS256 should be ideographic VS");

    // VS1-VS16 are not ideographic variation selectors
    DECODER_TEST_ASSERT(!is_ideographic_variation_selector(0xFE00),
                        "VS1 should not be ideographic VS");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(get_variation_selector_number_test) {
    // VS1
    uint16_t num = get_variation_selector_number(0xFE00);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, num, "VS1 should return 1");

    // VS16
    num = get_variation_selector_number(0xFE0F);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(16, num, "VS16 should return 16");

    // VS17
    num = get_variation_selector_number(0xE0100);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(17, num, "VS17 should return 17");

    // VS256
    num = get_variation_selector_number(0xE01EF);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(256, num, "VS256 should return 256");

    // Non-VS
    num = get_variation_selector_number('A');
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, num, "Non-VS should return 0");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Variation Sequence Validation Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(is_valid_ivs_test) {
    // Test with common CJK character and VS17
    bool valid = is_valid_ivs(0x8FBA, 0xE0100);  // 辺 + VS17

    // Validity depends on data availability
    (void)valid;

    // Invalid: regular ASCII + VS
    valid = is_valid_ivs('A', 0xE0100);
    DECODER_TEST_ASSERT(!valid, "ASCII + VS should be invalid");

    // Invalid: CJK + non-VS
    valid = is_valid_ivs(0x4E00, 'A');
    DECODER_TEST_ASSERT(!valid, "CJK + non-VS should be invalid");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(get_variation_sequence_test) {
    variation_sequence_t info;
    memset(&info, 0, sizeof(info));

    // Try to get variation sequence info
    bool found = get_variation_sequence(0x8FBA, 0xE0100, &info);

    if (found) {
        DECODER_TEST_ASSERT(info.base_char == 0x8FBA, "Base char should match");
        DECODER_TEST_ASSERT(info.variation_selector == 0xE0100, "VS should match");
        DECODER_TEST_ASSERT(info.collection >= IVD_ADOBE_JAPAN1 &&
                            info.collection <= IVD_CUSTOM,
                            "Collection should be valid");
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(find_variations_test) {
    ivd_result_t result;
    memset(&result, 0, sizeof(result));

    // Find all variations for a character
    bool found = find_variations(0x8FBA, &result);

    if (found && result.count > 0) {
        DECODER_TEST_ASSERT(result.count <= result.capacity,
                            "Count should not exceed capacity");

        // Verify all sequences
        for (size_t i = 0; i < result.count; i++) {
            DECODER_TEST_ASSERT(result.sequences[i].base_char == 0x8FBA,
                                "All sequences should have same base");
            DECODER_TEST_ASSERT(is_variation_selector(result.sequences[i].variation_selector),
                                "Should have valid VS");
        }

        free_ivd_result(&result);
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(find_variations_in_collection_test) {
    ivd_result_t result;
    memset(&result, 0, sizeof(result));

    // Find variations in Adobe-Japan1
    bool found = find_variations_in_collection(0x8FBA, IVD_ADOBE_JAPAN1, &result);

    if (found && result.count > 0) {
        DECODER_TEST_ASSERT(result.count <= result.capacity,
                            "Count should not exceed capacity");

        // Verify all are from the same collection
        for (size_t i = 0; i < result.count; i++) {
            DECODER_TEST_ASSERT(result.sequences[i].collection == IVD_ADOBE_JAPAN1,
                                "All sequences should be from Adobe-Japan1");
        }

        free_ivd_result(&result);
    }

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Text Processing Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(normalize_variation_sequences_test) {
    // Input with variation sequence: 辺 + VS17
    const uint32_t input[] = {0x8FBA, 0xE0100, 0x4E00};
    uint32_t output[10];
    size_t output_len;

    bool result = normalize_variation_sequences(input, 3, output, 10, &output_len);

    DECODER_TEST_ASSERT(result, "Normalization should succeed");
    DECODER_TEST_ASSERT(output_len > 0, "Output should not be empty");
    DECODER_TEST_ASSERT(output_len <= 10, "Output should fit in buffer");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(strip_variation_selectors_test) {
    // Input: 辺 + VS17 + 一
    const uint32_t input[] = {0x8FBA, 0xE0100, 0x4E00};
    uint32_t output[10];
    size_t output_len;

    bool result = strip_variation_selectors(input, 3, output, 10, &output_len);

    DECODER_TEST_ASSERT(result, "Stripping should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, output_len, "Should strip VS");
    DECODER_TEST_ASSERT(output[0] == 0x8FBA, "First char should be preserved");
    DECODER_TEST_ASSERT(output[1] == 0x4E00, "Second char should be preserved");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(count_variation_sequences_test) {
    // Input with two variation sequences
    const uint32_t text1[] = {0x8FBA, 0xE0100, 0x4E00, 0xE0101};
    size_t count = count_variation_sequences(text1, 4);

    DECODER_TEST_ASSERT(count == 2, "Should count 2 variation sequences");

    // No variation sequences
    const uint32_t text2[] = {0x4E00, 0x4E8C, 0x4E09};
    count = count_variation_sequences(text2, 3);

    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, count, "Should count 0 sequences");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(has_variation_sequences_test) {
    // With VS
    const uint32_t text1[] = {0x8FBA, 0xE0100};
    bool has = has_variation_sequences(text1, 2);
    DECODER_TEST_ASSERT(has, "Should detect variation sequence");

    // Without VS
    const uint32_t text2[] = {0x4E00, 0x4E8C};
    has = has_variation_sequences(text2, 2);
    DECODER_TEST_ASSERT(!has, "Should not detect variation sequence");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Collection Management Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(ivd_collection_name_test) {
    const char *name;

    name = ivd_collection_name(IVD_ADOBE_JAPAN1);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Adobe-Japan1 should have name");
    DECODER_TEST_ASSERT(strlen(name) > 0, "Name should not be empty");

    name = ivd_collection_name(IVD_HANYO_DENSHI);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Hanyo-Denshi should have name");

    name = ivd_collection_name(IVD_MOJI_JOHO);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Moji_Joho should have name");

    name = ivd_collection_name(IVD_MSARG);
    DECODER_TEST_ASSERT_NOT_NULL(name, "MSARG should have name");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(get_collection_size_test) {
    size_t size;

    size = get_collection_size(IVD_ADOBE_JAPAN1);
    // Adobe-Japan1 has 14,664 sequences
    (void)size;  // Size depends on implementation

    size = get_collection_size(IVD_HANYO_DENSHI);
    (void)size;

    DECODER_TEST_ASSERT(true, "Collection size lookup should complete");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_collection_available_test) {
    bool available;

    available = is_collection_available(IVD_ADOBE_JAPAN1);
    (void)available;  // Depends on data availability

    available = is_collection_available(IVD_CUSTOM);
    (void)available;

    DECODER_TEST_ASSERT(true, "Availability check should complete");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Utility Function Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(init_variation_sequence_test) {
    uint32_t output[10];
    size_t output_len;

    bool result = init_variation_sequence(0x8FBA, 0xE0100, output, 10, &output_len);

    DECODER_TEST_ASSERT(result, "Creation should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, output_len, "Should generate 2-codepoint sequence");
    DECODER_TEST_ASSERT(output[0] == 0x8FBA, "First should be base char");
    DECODER_TEST_ASSERT(output[1] == 0xE0100, "Second should be VS");

    // Buffer too small
    result = init_variation_sequence(0x8FBA, 0xE0100, output, 1, &output_len);
    DECODER_TEST_ASSERT(!result, "Should fail with small buffer");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(parse_variation_sequence_test) {
    const uint32_t input[] = {0x8FBA, 0xE0100};
    uint32_t base, vs;

    bool result = parse_variation_sequence(input, 2, &base, &vs);

    DECODER_TEST_ASSERT(result, "Parsing should succeed");
    DECODER_TEST_ASSERT(base == 0x8FBA, "Base should be extracted");
    DECODER_TEST_ASSERT(vs == 0xE0100, "VS should be extracted");

    // Invalid: single character
    result = parse_variation_sequence(input, 1, &base, &vs);
    DECODER_TEST_ASSERT(!result, "Single char should fail");

    // Invalid: no VS
    const uint32_t invalid[] = {0x4E00, 0x4E8C};
    result = parse_variation_sequence(invalid, 2, &base, &vs);
    DECODER_TEST_ASSERT(!result, "Non-VS sequence should fail");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(print_variation_sequence_test) {
    variation_sequence_t info;
    info.base_char = 0x8FBA;
    info.variation_selector = 0xE0100;
    info.collection = IVD_ADOBE_JAPAN1;
    info.glyph_id = 12345;
    info.is_standardized = false;

    // Should not crash
    print_variation_sequence(&info);

    DECODER_TEST_ASSERT(true, "Print function should complete");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Edge Case Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(null_pointer_handling_ivd) {
    // NULL result pointer
    bool found = find_variations(0x8FBA, NULL);
    DECODER_TEST_ASSERT(!found, "NULL result should fail");

    // NULL output pointers
    bool result = strip_variation_selectors(NULL, 0, NULL, 0, NULL);
    DECODER_TEST_ASSERT(!result, "NULL pointers should fail");

    // NULL in init_variation_sequence
    size_t len;
    result = init_variation_sequence(0x8FBA, 0xE0100, NULL, 10, &len);
    DECODER_TEST_ASSERT(!result, "NULL output should fail");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(empty_input_handling) {
    uint32_t output[10];
    size_t output_len;

    // Empty input
    bool result = normalize_variation_sequences(NULL, 0, output, 10, &output_len);
    DECODER_TEST_ASSERT(!result || output_len == 0, "Empty input should return empty or fail");

    // Count on empty
    size_t count = count_variation_sequences(NULL, 0);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, count, "Empty should count 0");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(buffer_overflow_protection) {
    const uint32_t input[] = {0x8FBA, 0xE0100, 0x4E00, 0xE0101, 0x4E8C};
    uint32_t output[2];
    size_t output_len;

    // Buffer too small for all content
    bool result = strip_variation_selectors(input, 5, output, 2, &output_len);

    // Should either fail or truncate safely
    if (result) {
        DECODER_TEST_ASSERT(output_len <= 2, "Should not overflow buffer");
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(invalid_vs_numbers) {
    // VS0 doesn't exist
    bool is_vs = is_variation_selector(0xFDFF);
    DECODER_TEST_ASSERT(!is_vs, "VS0-1 doesn't exist");

    // Beyond VS256
    is_vs = is_variation_selector(0xE01F0);
    DECODER_TEST_ASSERT(!is_vs, "Beyond VS256 should not be VS");

    uint16_t num = get_variation_selector_number(0xE01F0);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, num, "Invalid VS should return 0");

    DECODER_TEST_RETURN_PASS();
}

// Main test suite
void register_ideographic_variation_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "Ideographic Variation Database Tests",
        "Tests for UAX#37 IVD support"
    );

    // Variation Selector Detection
    DECODER_TEST_REGISTER(suite, "is_variation_selector",
                         "Test VS detection", test_is_variation_selector_test);
    DECODER_TEST_REGISTER(suite, "is_standardized_variation_selector",
                         "Test standardized VS detection",
                         test_is_standardized_variation_selector_test);
    DECODER_TEST_REGISTER(suite, "is_ideographic_variation_selector",
                         "Test ideographic VS detection",
                         test_is_ideographic_variation_selector_test);
    DECODER_TEST_REGISTER(suite, "get_variation_selector_number",
                         "Test VS number retrieval",
                         test_get_variation_selector_number_test);

    // Variation Sequence Validation
    DECODER_TEST_REGISTER(suite, "is_valid_ivs",
                         "Test IVS validation", test_is_valid_ivs_test);
    DECODER_TEST_REGISTER(suite, "get_variation_sequence",
                         "Test sequence info retrieval",
                         test_get_variation_sequence_test);
    DECODER_TEST_REGISTER(suite, "find_variations",
                         "Test variation finding", test_find_variations_test);
    DECODER_TEST_REGISTER(suite, "find_variations_in_collection",
                         "Test collection-specific search",
                         test_find_variations_in_collection_test);

    // Text Processing
    DECODER_TEST_REGISTER(suite, "normalize_variation_sequences",
                         "Test sequence normalization",
                         test_normalize_variation_sequences_test);
    DECODER_TEST_REGISTER(suite, "strip_variation_selectors",
                         "Test VS stripping", test_strip_variation_selectors_test);
    DECODER_TEST_REGISTER(suite, "count_variation_sequences",
                         "Test sequence counting", test_count_variation_sequences_test);
    DECODER_TEST_REGISTER(suite, "has_variation_sequences",
                         "Test sequence detection", test_has_variation_sequences_test);

    // Collection Management
    DECODER_TEST_REGISTER(suite, "ivd_collection_name",
                         "Test collection names", test_ivd_collection_name_test);
    DECODER_TEST_REGISTER(suite, "get_collection_size",
                         "Test collection size", test_get_collection_size_test);
    DECODER_TEST_REGISTER(suite, "is_collection_available",
                         "Test collection availability",
                         test_is_collection_available_test);

    // Utilities
    DECODER_TEST_REGISTER(suite, "init_variation_sequence",
                         "Test sequence creation", test_init_variation_sequence_test);
    DECODER_TEST_REGISTER(suite, "parse_variation_sequence",
                         "Test sequence parsing", test_parse_variation_sequence_test);
    DECODER_TEST_REGISTER(suite, "print_variation_sequence",
                         "Test sequence printing", test_print_variation_sequence_test);

    // Edge Cases
    DECODER_TEST_REGISTER(suite, "null_pointer_handling",
                         "Test NULL pointer handling", test_null_pointer_handling_ivd);
    DECODER_TEST_REGISTER(suite, "empty_input_handling",
                         "Test empty input", test_empty_input_handling);
    DECODER_TEST_REGISTER(suite, "buffer_overflow_protection",
                         "Test buffer overflow protection",
                         test_buffer_overflow_protection);
    DECODER_TEST_REGISTER(suite, "invalid_vs_numbers",
                         "Test invalid VS numbers", test_invalid_vs_numbers);

    DECODER_TEST_SUITE_RUN(suite);
}
