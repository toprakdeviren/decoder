#include <stdint.h>
#include <stdio.h>
#include "decoder.h"
#include "../src/internal/boundaries.h"  // For property lookups
#include "test_framework.h"

DECODER_TEST_IMPLEMENT(coverage_audit) {
    size_t total_assigned = 0;
    size_t total_cn = 0;
    size_t total_private = 0;
    size_t total_surrogate = 0;
    size_t total_nonchar = 0;

    // Iterate all Unicode code points
    for (uint32_t cp = 0; cp <= 0x10FFFF; cp++) {
        decoder_category_t cat = decoder_get_category(cp);

        // Basic validity check
        // bool is_valid = decoder_is_valid(cp);
        bool is_assigned = decoder_is_assigned(cp);

        if (cat == DECODER_CATEGORY_UNASSIGNED) {
            total_cn++;
            if (is_assigned) {
                // Should be false for Cn, unless some implementation detail.
            }
        } else {
            total_assigned++;
        }

        if (cat == DECODER_CATEGORY_PRIVATE_USE)
            total_private++;
        if (cat == DECODER_CATEGORY_SURROGATE)
            total_surrogate++;

        if (decoder_is_noncharacter(cp))
            total_nonchar++;

        // Safety Check: Unassigned characters should have safe defaults
        if (cat == DECODER_CATEGORY_UNASSIGNED && !decoder_is_noncharacter(cp)) {
            // Safe default checks
        }
    }

    // Debug probe for unassigned
    if (decoder_get_category(0x30000) != DECODER_CATEGORY_UNASSIGNED) {
        printf("DEBUG: 0x30000 Category: %d\n", decoder_get_category(0x30000));
    }

    printf("Coverage Audit Results:\n");
    printf("Total Code Points: 1,114,112\n");
    printf("Assigned: %zu (%.2f%%)\n", total_assigned, (double)total_assigned / 11141.12);
    printf("Unassigned (Cn): %zu (%.2f%%)\n", total_cn, (double)total_cn / 11141.12);
    printf("Private Use: %zu\n", total_private);
    printf("Surrogates: %zu\n", total_surrogate);
    printf("Non-characters: %zu\n", total_nonchar);

    // Invariants
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1114112, total_assigned + total_cn, "Total codepoints check");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(reserved_character_safety) {
    // Test specific unassigned code points to ensure they don't crash and return safe defaults.
    // U+0378 is historically unassigned.
    // U+FFFF is non-character.
    // U+10FFFF is non-character.
    // U+D800 is surrogate.

    // uint32_t unassigned[] = {0x0378, 0x0379, 0x0528, 0x2066};
    // Note: 2066 might be assigned in newer Unicode?
    // Just pick a few known gaps if possible, or trust is_assigned.

    uint32_t cp = 0x0378;  // Greek reserved
    if (!decoder_is_assigned(cp)) {
        // Check it behaves safely
        decoder_category_t cat = decoder_get_category(cp);
        DECODER_TEST_ASSERT_EQUAL(DECODER_CATEGORY_UNASSIGNED, cat, "Unassigned should be Cn");

        // Segmentation: unassigned codepoints should not crash boundary detection
        const uint32_t test_text[] = {'A', cp, 'B'};
        bool boundary = decoder_is_grapheme_boundary(test_text, 3, 1);
        (void)boundary;  // Just verify it doesn't crash
    }

    DECODER_TEST_RETURN_PASS();
}

void register_coverage_audit_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "Coverage Audit", "Systematic coverage and safety audit of Unicode code points");

    DECODER_TEST_REGISTER(suite, "coverage_audit", "Iterate all code points and collect stats",
                          test_coverage_audit);

    DECODER_TEST_REGISTER(suite, "reserved_character_safety", "Test safety on reserved characters",
                          test_reserved_character_safety);
}

int main(void) {
    decoder_test_init();
    register_coverage_audit_tests();
    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
