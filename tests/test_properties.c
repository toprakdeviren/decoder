/**
 * =============================================================================
 * Unicode Properties Module Tests
 * Copyright (c) 2025 Ugur Toprakdeviren
 * Licensed under MIT License
 *
 * Tests for Unicode character properties functionality
 * =============================================================================
 */

#include "decoder.h"
#include "test_framework.h"

// Test suite for properties module
static decoder_test_suite_t *properties_suite = NULL;

// Test implementations
DECODER_TEST_IMPLEMENT(decoder_is_noncharacter_basic) {
    // Test known non-characters
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0xFDD0), "U+FDD0 should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0xFDD1), "U+FDD1 should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0xFDEF), "U+FDEF should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0xFFFE), "U+FFFE should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0xFFFF), "U+FFFF should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0x10FFFE), "U+10FFFE should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0x10FFFF), "U+10FFFF should be non-character");

    // Test normal characters (should not be non-characters)
    DECODER_TEST_ASSERT(!decoder_is_noncharacter(0x0041), "U+0041 (A) should not be non-character");
    DECODER_TEST_ASSERT(!decoder_is_noncharacter(0x0061), "U+0061 (a) should not be non-character");
    DECODER_TEST_ASSERT(!decoder_is_noncharacter(0x0040), "U+0040 (@) should not be non-character");
    DECODER_TEST_ASSERT(!decoder_is_noncharacter(0x0030), "U+0030 (0) should not be non-character");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(decoder_is_noncharacter_plane_endings) {
    // Test plane endings (should be non-characters)
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0x1FFFE), "U+1FFFE should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0x1FFFF), "U+1FFFF should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0x2FFFE), "U+2FFFE should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0x2FFFF), "U+2FFFF should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0x3FFFE), "U+3FFFE should be non-character");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0x3FFFF), "U+3FFFF should be non-character");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(decoder_general_category_basic) {
    // Test basic general categories
    decoder_category_t category;

    category = decoder_get_category(0x0041);  // 'A'
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_CATEGORY_UPPERCASE_LETTER, category,
                                     "U+0041 should be uppercase letter");

    category = decoder_get_category(0x0061);  // 'a'
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_CATEGORY_LOWERCASE_LETTER, category,
                                     "U+0061 should be lowercase letter");

    category = decoder_get_category(0x0030);  // '0'
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_CATEGORY_DECIMAL_NUMBER, category,
                                     "U+0030 should be decimal number");

    category = decoder_get_category(0x0020);  // ' '
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_CATEGORY_SPACE_SEPARATOR, category,
                                     "U+0020 should be space separator");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(decoder_character_properties_basic) {
    // Test basic character properties using individual functions
    DECODER_TEST_ASSERT(decoder_is_valid(0x0041), "U+0041 should be valid");
    DECODER_TEST_ASSERT(decoder_is_assigned(0x0041), "U+0041 should be assigned");
    DECODER_TEST_ASSERT(!decoder_is_noncharacter(0x0041), "U+0041 should not be non-character");
    DECODER_TEST_ASSERT(decoder_is_letter(0x0041), "U+0041 should be letter");
    DECODER_TEST_ASSERT(decoder_is_uppercase(0x0041), "U+0041 should be uppercase");

    // Test non-character properties
    DECODER_TEST_ASSERT(decoder_is_valid(0xFFFE), "U+FFFE should be valid");
    DECODER_TEST_ASSERT(!decoder_is_assigned(0xFFFE), "U+FFFE should not be assigned");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0xFFFE), "U+FFFE should be non-character");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(decoder_property_validation) {
    // Test basic property functions
    DECODER_TEST_ASSERT(decoder_is_letter(0x0041), "U+0041 should be letter");
    DECODER_TEST_ASSERT(!decoder_is_letter(0x0030), "U+0030 should not be letter");

    DECODER_TEST_ASSERT(decoder_is_digit(0x0030), "U+0030 should be digit");
    DECODER_TEST_ASSERT(!decoder_is_digit(0x0041), "U+0041 should not be digit");

    DECODER_TEST_ASSERT(decoder_is_whitespace(0x0020), "U+0020 should be whitespace");
    DECODER_TEST_ASSERT(!decoder_is_whitespace(0x0041), "U+0041 should not be whitespace");

    DECODER_TEST_ASSERT(decoder_is_punctuation(0x002E), "U+002E should be punctuation");
    DECODER_TEST_ASSERT(!decoder_is_punctuation(0x0041), "U+0041 should not be punctuation");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(decoder_version_info) {
    const char *decoder_version = decoder_get_unicode_version();

    DECODER_TEST_ASSERT_NOT_NULL(decoder_version, "Unicode version should not be null");
    DECODER_TEST_ASSERT_EQUAL_STRING("17.0.0", decoder_version, "Unicode version should be 17.0.0");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(decoder_constants_defined) {
    // Test that our constants are properly defined
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_VERSION_MAJOR, 1, "DECODER_VERSION_MAJOR should be 1");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_VERSION_MINOR, 1, "DECODER_VERSION_MINOR should be 1");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_VERSION_PATCH, 0, "DECODER_VERSION_PATCH should be 0");
    DECODER_TEST_ASSERT_EQUAL_STRING(DECODER_VERSION_STRING, "1.1.0",
                                     "DECODER_VERSION_STRING should be 1.1.0");
    DECODER_TEST_ASSERT_EQUAL_STRING(DECODER_STANDARD_VERSION, "17.0.0",
                                     "DECODER_STANDARD_VERSION should be 17.0.0");

    DECODER_TEST_RETURN_PASS();
}

// Test suite setup
static void setup_properties_test_suite(void) {
    properties_suite =
        DECODER_TEST_SUITE_INIT("Properties", "Unicode character properties tests");

    DECODER_TEST_REGISTER(properties_suite, "decoder_is_noncharacter_basic",
                          "Basic non-character detection tests",
                          test_decoder_is_noncharacter_basic);

    DECODER_TEST_REGISTER(properties_suite, "decoder_is_noncharacter_plane_endings",
                          "Plane ending non-character tests",
                          test_decoder_is_noncharacter_plane_endings);

    DECODER_TEST_REGISTER(properties_suite, "decoder_general_category_basic",
                          "Basic general category tests", test_decoder_general_category_basic);

    DECODER_TEST_REGISTER(properties_suite, "decoder_character_properties_basic",
                          "Basic character properties tests",
                          test_decoder_character_properties_basic);

    DECODER_TEST_REGISTER(properties_suite, "decoder_property_validation",
                          "Property validation tests", test_decoder_property_validation);

    DECODER_TEST_REGISTER(properties_suite, "decoder_version_info", "Version information tests",
                          test_decoder_version_info);

    DECODER_TEST_REGISTER(properties_suite, "decoder_constants_defined",
                          "Constant definition tests", test_decoder_constants_defined);
}

// Main test runner
int main(void) {
    decoder_test_init();

    // Setup test suites
    setup_properties_test_suite();

    // Run all tests
    decoder_test_result_t result = decoder_test_suite_run_all();

    // Print summary
    decoder_test_print_summary();

    // Cleanup
    decoder_test_cleanup();

    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
