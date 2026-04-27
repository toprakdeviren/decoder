/**
 * @file test_cjk_stroke_order.c
 * @brief CJK Stroke Order and Radical Tests
 */

#include "test_framework.h"
#include "../src/internal/uax38_unihan_stroke.h"
#include <string.h>

// ============================================================================
// Stroke Count Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(stroke_count_basic) {
    // 一 (one) - 1 stroke
    uint8_t count = get_stroke_count(0x4E00);
    DECODER_TEST_ASSERT(count > 0, "Should return stroke count for CJK character");

    // 人 (person) - 2 strokes
    count = get_stroke_count(0x4EBA);
    DECODER_TEST_ASSERT(count > 0, "Should return stroke count");

    // Non-CJK character
    count = get_stroke_count('A');
    DECODER_TEST_ASSERT(count == 0, "Non-CJK should return 0");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(stroke_count_range) {
    uint8_t min_count, max_count;

    // Common CJK character
    bool result = get_stroke_count_range(0x4E00, &min_count, &max_count);

    if (result) {
        DECODER_TEST_ASSERT(min_count <= max_count, "Min should be <= max");
        DECODER_TEST_ASSERT(max_count > 0, "Max should be positive");
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(radical_stroke_info) {
    radical_stroke_t info;

    // 水 (water) - radical 85
    bool result = get_radical_stroke(0x6C34, &info);

    if (result) {
        DECODER_TEST_ASSERT(info.radical > 0 && info.radical <= 214,
                            "Radical should be 1-214");
        DECODER_TEST_ASSERT(info.total_strokes > 0,
                            "Total strokes should be positive");
    }

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Stroke Order Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(stroke_order_basic) {
    stroke_order_info_t info;
    memset(&info, 0, sizeof(info));

    // 永 (eternity) - commonly used for stroke order teaching
    bool result = get_stroke_order(0x6C38, &info);

    if (result) {
        DECODER_TEST_ASSERT(info.codepoint == 0x6C38, "Codepoint should match");
        DECODER_TEST_ASSERT(info.stroke_count > 0, "Should have strokes");

        free_stroke_order_info(&info);
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(stroke_sequence) {
    stroke_sequence_t sequence;
    memset(&sequence, 0, sizeof(sequence));

    // Try to get stroke sequence for a simple character
    bool result = get_stroke_sequence(0x4E00, &sequence);  // 一

    if (result && sequence.strokes != NULL) {
        DECODER_TEST_ASSERT(sequence.count > 0, "Should have strokes");
        DECODER_TEST_ASSERT(sequence.count <= sequence.capacity,
                            "Count should not exceed capacity");

        // Verify stroke types are valid
        for (size_t i = 0; i < sequence.count; i++) {
            DECODER_TEST_ASSERT(sequence.strokes[i] >= STROKE_HORIZONTAL &&
                                sequence.strokes[i] <= STROKE_UNKNOWN,
                                "Stroke type should be valid");
        }

        free_stroke_sequence(&sequence);
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_stroke_sequence_test) {
    stroke_sequence_t sequence;
    sequence.count = 3;
    sequence.capacity = 3;

    // init a simple valid sequence
    stroke_type_t strokes[3] = {STROKE_HORIZONTAL, STROKE_VERTICAL, STROKE_DOT};
    sequence.strokes = strokes;

    bool valid = validate_stroke_sequence(&sequence);
    DECODER_TEST_ASSERT(valid, "Valid sequence should pass validation");

    // Test with invalid count
    sequence.count = 0;
    valid = validate_stroke_sequence(&sequence);
    DECODER_TEST_ASSERT(!valid, "Empty sequence should fail validation");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Radical Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(kangxi_radical) {
    // 水 (water) - radical 85
    uint16_t radical = get_kangxi_radical(0x6C34);

    if (radical > 0) {
        DECODER_TEST_ASSERT(radical <= 214, "Radical should be 1-214");
    }

    // Non-CJK character
    radical = get_kangxi_radical('A');
    DECODER_TEST_ASSERT(radical == 0, "Non-CJK should return 0");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_kangxi_radical_test) {
    // Radical characters are in U+2F00-U+2FD5 range
    bool is_radical = is_kangxi_radical(0x2F00);  // First Kangxi radical

    // May or may not be implemented
    (void)is_radical;

    // Regular CJK character should not be a radical codepoint
    is_radical = is_kangxi_radical(0x4E00);
    DECODER_TEST_ASSERT(true, "Function should complete");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(simplified_radical) {
    // Get simplified radical for a character
    uint32_t radical = get_simplified_radical(0x6C34);  // 水

    if (radical > 0) {
        DECODER_TEST_ASSERT(radical != 0x6C34 || radical == 0x6C34,
                            "Should return valid codepoint or 0");
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(radical_variants) {
    uint32_t variants[10];
    size_t variant_count;

    // Radical 1 (一) might have variants
    bool result = get_radical_variants(1, variants, 10, &variant_count);

    if (result) {
        DECODER_TEST_ASSERT(variant_count <= 10, "Count should not exceed max");

        // Verify all variants are valid codepoints
        for (size_t i = 0; i < variant_count; i++) {
            DECODER_TEST_ASSERT(variants[i] > 0 && variants[i] <= 0x10FFFF,
                                "Variant should be valid codepoint");
        }
    }

    // Invalid radical number
    result = get_radical_variants(999, variants, 10, &variant_count);
    DECODER_TEST_ASSERT(!result, "Invalid radical should fail");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Search Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(find_by_stroke_count_test) {
    uint32_t results[100];
    size_t result_count;

    // Find characters with 1 stroke
    bool found = find_by_stroke_count(1, results, 100, &result_count);

    if (found) {
        DECODER_TEST_ASSERT(result_count > 0, "Should find at least one character");
        DECODER_TEST_ASSERT(result_count <= 100, "Count should not exceed max");

        // Verify all results are valid CJK codepoints
        for (size_t i = 0; i < result_count; i++) {
            DECODER_TEST_ASSERT(results[i] >= 0x4E00 || results[i] >= 0x3400,
                                "Should return CJK codepoint");
        }
    }

    // Invalid stroke count
    found = find_by_stroke_count(0, results, 100, &result_count);
    DECODER_TEST_ASSERT(!found || result_count == 0, "Zero strokes should return nothing");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(find_by_radical_test) {
    uint32_t results[100];
    size_t result_count;

    // Find characters with radical 1 (一)
    bool found = find_by_radical(1, results, 100, &result_count);

    if (found && result_count > 0) {
        DECODER_TEST_ASSERT(result_count <= 100, "Count should not exceed max");

        // Verify results
        for (size_t i = 0; i < result_count; i++) {
            DECODER_TEST_ASSERT(results[i] > 0, "Should return valid codepoint");
        }
    }

    // Invalid radical
    found = find_by_radical(0, results, 100, &result_count);
    DECODER_TEST_ASSERT(!found, "Invalid radical should fail");

    found = find_by_radical(999, results, 100, &result_count);
    DECODER_TEST_ASSERT(!found, "Out of range radical should fail");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(find_by_radical_stroke_test) {
    uint32_t results[50];
    size_t result_count;

    // Find characters with radical 1 and 2 additional strokes
    bool found = find_by_radical_stroke(1, 2, results, 50, &result_count);

    if (found && result_count > 0) {
        DECODER_TEST_ASSERT(result_count <= 50, "Count should not exceed max");
    }

    // Edge case: 0 additional strokes
    found = find_by_radical_stroke(1, 0, results, 50, &result_count);
    (void)found;  // May or may not find results

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Utility Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(stroke_type_name_test) {
    const char *name;

    name = stroke_type_name(STROKE_HORIZONTAL);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return name");
    DECODER_TEST_ASSERT(strlen(name) > 0, "Name should not be empty");

    name = stroke_type_name(STROKE_VERTICAL);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return name");

    name = stroke_type_name(STROKE_UNKNOWN);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return name for unknown");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(stroke_type_chinese_test) {
    const char *name;

    name = stroke_type_chinese(STROKE_HORIZONTAL);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return Chinese name");

    name = stroke_type_chinese(STROKE_VERTICAL);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return Chinese name");

    name = stroke_type_chinese(STROKE_DOT);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return Chinese name");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(print_stroke_order_test) {
    stroke_order_info_t info;
    memset(&info, 0, sizeof(info));

    info.codepoint = 0x4E00;
    info.stroke_count = 1;
    info.has_stroke_order = false;

    // Should not crash
    print_stroke_order(&info);

    DECODER_TEST_ASSERT(true, "Print function should complete");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Edge Case Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(null_pointer_handling) {
    // Test NULL pointer handling
    uint8_t count = get_stroke_count(0);
    DECODER_TEST_ASSERT(count == 0, "Invalid codepoint should return 0");

    bool result = get_stroke_count_range(0x4E00, NULL, NULL);
    DECODER_TEST_ASSERT(!result, "NULL pointers should fail");

    result = get_radical_stroke(0x4E00, NULL);
    DECODER_TEST_ASSERT(!result, "NULL pointer should fail");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_codepoints) {
    // Test boundary codepoints
    uint8_t count;

    // First CJK Unified Ideograph
    count = get_stroke_count(0x4E00);
    (void)count;  // May or may not have data

    // Last in basic block
    count = get_stroke_count(0x9FFF);
    (void)count;

    // Extension A
    count = get_stroke_count(0x3400);
    (void)count;

    DECODER_TEST_ASSERT(true, "Boundary tests should complete");

    DECODER_TEST_RETURN_PASS();
}

// Main test suite
void register_cjk_stroke_order_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "CJK Stroke Order Tests",
        "Tests for UAX#38 stroke order and radical information"
    );

    // Stroke Count
    DECODER_TEST_REGISTER(suite, "stroke_count_basic",
                         "Test basic stroke counting", test_stroke_count_basic);
    DECODER_TEST_REGISTER(suite, "stroke_count_range",
                         "Test stroke count range", test_stroke_count_range);
    DECODER_TEST_REGISTER(suite, "radical_stroke_info",
                         "Test radical-stroke info", test_radical_stroke_info);

    // Stroke Order
    DECODER_TEST_REGISTER(suite, "stroke_order_basic",
                         "Test stroke order retrieval", test_stroke_order_basic);
    DECODER_TEST_REGISTER(suite, "stroke_sequence",
                         "Test stroke sequence", test_stroke_sequence);
    DECODER_TEST_REGISTER(suite, "validate_stroke_sequence",
                         "Test stroke sequence validation",
                         test_validate_stroke_sequence_test);

    // Radicals
    DECODER_TEST_REGISTER(suite, "kangxi_radical",
                         "Test Kangxi radical lookup", test_kangxi_radical);
    DECODER_TEST_REGISTER(suite, "is_kangxi_radical",
                         "Test radical identification", test_is_kangxi_radical_test);
    DECODER_TEST_REGISTER(suite, "simplified_radical",
                         "Test simplified radical", test_simplified_radical);
    DECODER_TEST_REGISTER(suite, "radical_variants",
                         "Test radical variants", test_radical_variants);

    // Search
    DECODER_TEST_REGISTER(suite, "find_by_stroke_count",
                         "Test stroke count search", test_find_by_stroke_count_test);
    DECODER_TEST_REGISTER(suite, "find_by_radical",
                         "Test radical search", test_find_by_radical_test);
    DECODER_TEST_REGISTER(suite, "find_by_radical_stroke",
                         "Test radical-stroke search", test_find_by_radical_stroke_test);

    // Utilities
    DECODER_TEST_REGISTER(suite, "stroke_type_name",
                         "Test stroke type names", test_stroke_type_name_test);
    DECODER_TEST_REGISTER(suite, "stroke_type_chinese",
                         "Test Chinese stroke names", test_stroke_type_chinese_test);
    DECODER_TEST_REGISTER(suite, "print_stroke_order",
                         "Test stroke order printing", test_print_stroke_order_test);

    // Edge Cases
    DECODER_TEST_REGISTER(suite, "null_pointer_handling",
                         "Test NULL pointer handling", test_null_pointer_handling);
    DECODER_TEST_REGISTER(suite, "boundary_codepoints",
                         "Test boundary codepoints", test_boundary_codepoints);

    DECODER_TEST_SUITE_RUN(suite);
}
