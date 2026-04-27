/**
 * Test Suite for African Scripts
 * Tests N'Ko, Tifinagh, Adlam, and Bamum scripts
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "decoder.h"
#include "script.h"

// Test result tracking
static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define TEST_ASSERT(condition, message) \
    do {                                \
        tests_run++;                    \
        if (condition) {                \
            tests_passed++;             \
            printf("✓ %s\n", message);  \
        } else {                        \
            tests_failed++;             \
            printf("✗ %s\n", message);  \
        }                               \
    } while (0)

// Test N'Ko script
static void test_nko_script(void) {
    printf("\n=== Testing N'Ko Script ===\n");

    // Test N'Ko basic range
    uint32_t nko_chars[] = {0x07C0, 0x07C1, 0x07C2, 0x07FF};
    for (int i = 0; i < 4; i++) {
        decoder_script_t script = decoder_get_script(nko_chars[i]);
        TEST_ASSERT(script == DECODER_SCRIPT_NKO,
                    "N'Ko character U+07C0+ should be identified as N'Ko");
    }

    // Test N'Ko properties: U+07C0 is NKO DIGIT ZERO (Nd), not a letter — use the
    // first NKO LETTER for alphabetic checks.
    uint32_t nko_letter = 0x07CA;  // NKO LETTER A
    TEST_ASSERT(decoder_is_alphabetic(nko_letter), "N'Ko letters should be alphabetic");

    // Test N'Ko script name (UCD short name is "Nko").
    const char *script_name = decoder_get_script_name(decoder_get_script(0x07C0));
    TEST_ASSERT(strcmp(script_name, "Nko") == 0, "N'Ko script should have UCD name");
}

// Test Tifinagh script
static void test_tifinagh_script(void) {
    printf("\n=== Testing Tifinagh Script ===\n");

    // Test Tifinagh basic range
    uint32_t tifinagh_chars[] = {0x2D30, 0x2D31, 0x2D32, 0x2D7F};
    for (int i = 0; i < 4; i++) {
        decoder_script_t script = decoder_get_script(tifinagh_chars[i]);
        TEST_ASSERT(script == DECODER_SCRIPT_TIFINAGH,
                    "Tifinagh character U+2D30+ should be identified as Tifinagh");
    }

    // Test Tifinagh properties
    uint32_t tifinagh_char = 0x2D30;  // First Tifinagh character
    TEST_ASSERT(decoder_is_alphabetic(tifinagh_char), "Tifinagh characters should be alphabetic");

    // Test Tifinagh script name
    const char *script_name = decoder_get_script_name(decoder_get_script(tifinagh_char));
    TEST_ASSERT(strcmp(script_name, "Tifinagh") == 0, "Tifinagh script should have correct name");
}

// Test Adlam script
static void test_adlam_script(void) {
    printf("\n=== Testing Adlam Script ===\n");

    // Test Adlam basic range
    uint32_t adlam_chars[] = {0x1E900, 0x1E901, 0x1E902, 0x1E95F};
    for (int i = 0; i < 4; i++) {
        decoder_script_t script = decoder_get_script(adlam_chars[i]);
        TEST_ASSERT(script == DECODER_SCRIPT_ADLAM,
                    "Adlam character U+1E900+ should be identified as Adlam");
    }

    // Test Adlam properties
    uint32_t adlam_char = 0x1E900;  // First Adlam character
    TEST_ASSERT(decoder_is_alphabetic(adlam_char), "Adlam characters should be alphabetic");

    // Test Adlam script name
    const char *script_name = decoder_get_script_name(decoder_get_script(adlam_char));
    TEST_ASSERT(strcmp(script_name, "Adlam") == 0, "Adlam script should have correct name");
}

// Test Bamum script
static void test_bamum_script(void) {
    printf("\n=== Testing Bamum Script ===\n");

    // Test Bamum basic range. UCD assigns Bamum script through U+A6F7;
    // U+A6F8..U+A6FF in the block are reserved.
    uint32_t bamum_chars[] = {0xA6A0, 0xA6A1, 0xA6A2, 0xA6F7};
    for (int i = 0; i < 4; i++) {
        decoder_script_t script = decoder_get_script(bamum_chars[i]);
        TEST_ASSERT(script == DECODER_SCRIPT_BAMUM,
                    "Bamum character should be identified as Bamum");
    }

    // Test Bamum properties
    uint32_t bamum_char = 0xA6A0;  // First Bamum character
    TEST_ASSERT(decoder_is_alphabetic(bamum_char), "Bamum characters should be alphabetic");

    // Test Bamum script name
    const char *script_name = decoder_get_script_name(decoder_get_script(bamum_char));
    TEST_ASSERT(strcmp(script_name, "Bamum") == 0, "Bamum script should have correct name");
}

// Test script family classification
static void test_african_script_families(void) {
    printf("\n=== Testing African Script Families ===\n");

    // Test N'Ko family
    const char *nko_family = decoder_get_script_family_name(0x07C0);
    TEST_ASSERT(strcmp(nko_family, "African") == 0, "N'Ko should be classified as African family");

    // Test Tifinagh family
    const char *tifinagh_family = decoder_get_script_family_name(0x2D30);
    TEST_ASSERT(strcmp(tifinagh_family, "African") == 0,
                "Tifinagh should be classified as African family");

    // Test Adlam family
    const char *adlam_family = decoder_get_script_family_name(0x1E900);
    TEST_ASSERT(strcmp(adlam_family, "African") == 0,
                "Adlam should be classified as African family");

    // Test Bamum family
    const char *bamum_family = decoder_get_script_family_name(0xA6A0);
    TEST_ASSERT(strcmp(bamum_family, "African") == 0,
                "Bamum should be classified as African family");
}

// Test script properties
static void test_african_script_properties(void) {
    printf("\n=== Testing African Script Properties ===\n");

    // Test N'Ko properties (RTL, Alphabetic, Joining)
    uint32_t nko_char = 0x07C0;
    decoder_script_t script = decoder_get_script(nko_char);
    TEST_ASSERT(script == DECODER_SCRIPT_NKO, "N'Ko script identification");

    // Test Tifinagh properties (Alphabetic)
    uint32_t tifinagh_char = 0x2D30;
    script = decoder_get_script(tifinagh_char);
    TEST_ASSERT(script == DECODER_SCRIPT_TIFINAGH, "Tifinagh script identification");

    // Test Adlam properties (RTL, Alphabetic)
    uint32_t adlam_char = 0x1E900;
    script = decoder_get_script(adlam_char);
    TEST_ASSERT(script == DECODER_SCRIPT_ADLAM, "Adlam script identification");

    // Test Bamum properties (Alphabetic, Syllabic)
    uint32_t bamum_char = 0xA6A0;
    script = decoder_get_script(bamum_char);
    TEST_ASSERT(script == DECODER_SCRIPT_BAMUM, "Bamum script identification");
}

// Test edge cases
static void test_african_script_edge_cases(void) {
    printf("\n=== Testing African Script Edge Cases ===\n");

    // Test characters just before N'Ko range
    uint32_t before_nko = 0x07BF;
    decoder_script_t script = decoder_get_script(before_nko);
    TEST_ASSERT(script != DECODER_SCRIPT_NKO, "Character before N'Ko range should not be N'Ko");

    // Test characters just after N'Ko range
    uint32_t after_nko = 0x0800;
    script = decoder_get_script(after_nko);
    TEST_ASSERT(script != DECODER_SCRIPT_NKO, "Character after N'Ko range should not be N'Ko");

    // Test characters just before Tifinagh range
    uint32_t before_tifinagh = 0x2D2F;
    script = decoder_get_script(before_tifinagh);
    TEST_ASSERT(script != DECODER_SCRIPT_TIFINAGH,
                "Character before Tifinagh range should not be Tifinagh");

    // Test characters just after Tifinagh range
    uint32_t after_tifinagh = 0x2D80;
    script = decoder_get_script(after_tifinagh);
    TEST_ASSERT(script != DECODER_SCRIPT_TIFINAGH,
                "Character after Tifinagh range should not be Tifinagh");
}

// Test script range boundaries
static void test_african_script_boundaries(void) {
    printf("\n=== Testing African Script Boundaries ===\n");

    // Test N'Ko boundaries
    TEST_ASSERT(decoder_get_script(0x07C0) == DECODER_SCRIPT_NKO, "N'Ko start boundary");
    TEST_ASSERT(decoder_get_script(0x07FF) == DECODER_SCRIPT_NKO, "N'Ko end boundary");

    // Test Tifinagh boundaries
    TEST_ASSERT(decoder_get_script(0x2D30) == DECODER_SCRIPT_TIFINAGH, "Tifinagh start boundary");
    TEST_ASSERT(decoder_get_script(0x2D7F) == DECODER_SCRIPT_TIFINAGH, "Tifinagh end boundary");

    // Test Adlam boundaries
    TEST_ASSERT(decoder_get_script(0x1E900) == DECODER_SCRIPT_ADLAM, "Adlam start boundary");
    TEST_ASSERT(decoder_get_script(0x1E95F) == DECODER_SCRIPT_ADLAM, "Adlam end boundary");

    // Test Bamum boundaries. Last assigned Bamum cp in the BMP is U+A6F7;
    // U+A6F8..U+A6FF are reserved by UCD.
    TEST_ASSERT(decoder_get_script(0xA6A0) == DECODER_SCRIPT_BAMUM, "Bamum start boundary");
    TEST_ASSERT(decoder_get_script(0xA6F7) == DECODER_SCRIPT_BAMUM, "Bamum end boundary");
}

int test_african_scripts_main(void) {
    printf("African Scripts Test Suite\n");
    printf("==========================\n");

    // Run all tests
    test_nko_script();
    test_tifinagh_script();
    test_adlam_script();
    test_bamum_script();
    test_african_script_families();
    test_african_script_properties();
    test_african_script_edge_cases();
    test_african_script_boundaries();

    // Print summary
    printf("\n=== Test Summary ===\n");
    printf("Tests run: %d\n", tests_run);
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    if (tests_failed == 0) {
        printf("All tests passed! ✓\n");
        return 0;
    } else {
        printf("Some tests failed! ✗\n");
        return 1;
    }
}

int main(void) {
    return test_african_scripts_main();
}
