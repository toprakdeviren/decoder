/**
 * Script Unification Test Suite
 * Tests for script overlap resolution and conflict handling
 *
 * Copyright (c) 2025 Ugur Toprakdeviren
 * Licensed under MIT License
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "decoder.h"

// =============================================================================
// Test Utilities
// =============================================================================

#define TEST_ASSERT(condition, message)    \
    do {                                   \
        if (!(condition)) {                \
            printf("FAIL: %s\n", message); \
            return false;                  \
        }                                  \
    } while (0)

#define TEST_PASS(message) printf("PASS: %s\n", message)

// =============================================================================
// Basic Functionality Tests
// =============================================================================

static bool test_unification_init(void) {
    printf("\n=== Testing Script Unification Initialization ===\n");

    decoder_script_unification_t engine;
    bool result = decoder_script_unification_init(&engine, DECODER_SCRIPT_RESOLUTION_STRICT, true);

    TEST_ASSERT(result == true, "Unification engine should initialize successfully");
    TEST_ASSERT(engine.range_count == 0, "Initial range count should be 0");
    TEST_ASSERT(engine.mode == DECODER_SCRIPT_RESOLUTION_STRICT, "Mode should be set correctly");
    TEST_ASSERT(engine.strict_mode == true, "Strict mode should be set correctly");

    decoder_script_unification_cleanup(&engine);
    TEST_PASS("Script unification initialization");
    return true;
}

static bool test_add_ranges(void) {
    printf("\n=== Testing Add Script Ranges ===\n");

    decoder_script_unification_t engine;
    decoder_script_unification_init(&engine, DECODER_SCRIPT_RESOLUTION_STRICT, true);

    // Add some test ranges
    bool result = decoder_script_unification_add_range(
        &engine, 0x0041, 0x005A, "LATIN", DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");
    TEST_ASSERT(result == true, "Should add Latin range successfully");

    result = decoder_script_unification_add_range(&engine, 0x0061, 0x007A, "LATIN",
                                                  DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");
    TEST_ASSERT(result == true, "Should add lowercase Latin range successfully");

    result = decoder_script_unification_add_range(&engine, 0x0030, 0x0039, "COMMON",
                                                  DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");
    TEST_ASSERT(result == true, "Should add Common range successfully");

    TEST_ASSERT(engine.range_count == 3, "Should have 3 ranges");

    decoder_script_unification_cleanup(&engine);
    TEST_PASS("Add script ranges");
    return true;
}

static bool test_overlap_detection(void) {
    printf("\n=== Testing Overlap Detection ===\n");

    decoder_script_unification_t engine;
    decoder_script_unification_init(&engine, DECODER_SCRIPT_RESOLUTION_STRICT, true);

    // Add overlapping ranges (0x0041-0x005A overlaps with 0x0050-0x0060 at 0x0050-0x005A)
    decoder_script_unification_add_range(&engine, 0x0041, 0x005A, "LATIN",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");
    decoder_script_unification_add_range(&engine, 0x0050, 0x0060, "GREEK",
                                         DECODER_SCRIPT_PRIORITY_SECONDARY, false, "Legacy");

    decoder_script_conflict_result_t conflicts[10];
    size_t conflict_count;

    bool result =
        decoder_script_unification_resolve_conflicts(&engine, conflicts, 10, &conflict_count);

    TEST_ASSERT(result == true, "Should resolve conflicts successfully");
    TEST_ASSERT(conflict_count > 0, "Should detect overlaps");

    // Check that Latin has higher priority
    bool found_latin_resolution = false;
    for (size_t i = 0; i < conflict_count; i++) {
        if (strcmp(conflicts[i].resolved_script, "LATIN") == 0) {
            found_latin_resolution = true;
            break;
        }
    }
    TEST_ASSERT(found_latin_resolution == true, "Should resolve to Latin (higher priority)");

    decoder_script_unification_cleanup(&engine);
    TEST_PASS("Overlap detection");
    return true;
}

static bool test_script_lookup(void) {
    printf("\n=== Testing Script Lookup ===\n");

    decoder_script_unification_t engine;
    decoder_script_unification_init(&engine, DECODER_SCRIPT_RESOLUTION_STRICT, true);

    // Add test ranges
    decoder_script_unification_add_range(&engine, 0x0041, 0x005A, "LATIN",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");
    decoder_script_unification_add_range(&engine, 0x0030, 0x0039, "COMMON",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");

    // Resolve conflicts
    decoder_script_conflict_result_t conflicts[10];
    size_t conflict_count;
    decoder_script_unification_resolve_conflicts(&engine, conflicts, 10, &conflict_count);

    // Test lookups
    const char *script = decoder_script_unification_get_script(&engine, 0x0041);
    TEST_ASSERT(script != NULL, "Should find script for 'A'");
    TEST_ASSERT(strcmp(script, "LATIN") == 0, "Should return LATIN for 'A'");

    script = decoder_script_unification_get_script(&engine, 0x0030);
    TEST_ASSERT(script != NULL, "Should find script for '0'");
    TEST_ASSERT(strcmp(script, "COMMON") == 0, "Should return COMMON for '0'");

    script = decoder_script_unification_get_script(&engine, 0x9999);
    TEST_ASSERT(script == NULL, "Should return NULL for unassigned code point");

    decoder_script_unification_cleanup(&engine);
    TEST_PASS("Script lookup");
    return true;
}

static bool test_gap_detection(void) {
    printf("\n=== Testing Gap Detection ===\n");

    decoder_script_unification_t engine;
    decoder_script_unification_init(&engine, DECODER_SCRIPT_RESOLUTION_STRICT, true);

    // Add ranges with gaps
    decoder_script_unification_add_range(&engine, 0x0041, 0x0045, "LATIN",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");
    decoder_script_unification_add_range(&engine, 0x0048, 0x004C, "LATIN",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");

    decoder_script_range_t gaps[10];
    size_t gap_count;

    bool result =
        decoder_script_unification_find_gaps(&engine, 0x0040, 0x0050, gaps, 10, &gap_count);

    TEST_ASSERT(result == true, "Should find gaps successfully");
    TEST_ASSERT(gap_count > 0, "Should detect gaps");

    // Check that gaps are properly identified
    bool found_gap = false;
    for (size_t i = 0; i < gap_count; i++) {
        if (gaps[i].start == 0x0046 && gaps[i].end == 0x0047) {
            found_gap = true;
            break;
        }
    }
    TEST_ASSERT(found_gap == true, "Should detect gap between ranges");

    decoder_script_unification_cleanup(&engine);
    TEST_PASS("Gap detection");
    return true;
}

static bool test_priority_resolution(void) {
    printf("\n=== Testing Priority Resolution ===\n");

    decoder_script_unification_t engine;
    decoder_script_unification_init(&engine, DECODER_SCRIPT_RESOLUTION_STRICT, true);

    // Add ranges with different priorities
    decoder_script_unification_add_range(&engine, 0x0041, 0x005A, "LATIN",
                                         DECODER_SCRIPT_PRIORITY_SECONDARY, false, "Legacy");
    decoder_script_unification_add_range(&engine, 0x0041, 0x005A, "LATIN_PRIMARY",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");

    decoder_script_conflict_result_t conflicts[10];
    size_t conflict_count;

    bool result =
        decoder_script_unification_resolve_conflicts(&engine, conflicts, 10, &conflict_count);

    TEST_ASSERT(result == true, "Should resolve conflicts successfully");

    // Check that primary priority wins
    const char *script = decoder_script_unification_get_script(&engine, 0x0041);
    TEST_ASSERT(script != NULL, "Should find script for 'A'");
    TEST_ASSERT(strcmp(script, "LATIN_PRIMARY") == 0, "Should return primary script");

    decoder_script_unification_cleanup(&engine);
    TEST_PASS("Priority resolution");
    return true;
}

// =============================================================================
// Real-world Scenario Tests
// =============================================================================

static bool test_script_overlap_report_scenario(void) {
    printf("\n=== Testing Script Overlap Report Scenario ===\n");

    decoder_script_unification_t engine;
    decoder_script_unification_init(&engine, DECODER_SCRIPT_RESOLUTION_STRICT, true);

    // Simulate some of the overlaps from the report
    // Range 0700-074F (Syriac)
    decoder_script_unification_add_range(&engine, 0x0700, 0x074F, "SYRIAC",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");
    decoder_script_unification_add_range(&engine, 0x0700, 0x074F, "SYRIAC_LEGACY",
                                         DECODER_SCRIPT_PRIORITY_LEGACY, false, "Legacy");

    // Range 16A0-16FF (Runic)
    decoder_script_unification_add_range(&engine, 0x16A0, 0x16FF, "RUNIC",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");
    decoder_script_unification_add_range(&engine, 0x16A0, 0x16B7, "RUNIC_PART1",
                                         DECODER_SCRIPT_PRIORITY_SECONDARY, false, "Split");
    decoder_script_unification_add_range(&engine, 0x16B8, 0x16FF, "RUNIC_PART2",
                                         DECODER_SCRIPT_PRIORITY_SECONDARY, false, "Split");

    decoder_script_conflict_result_t conflicts[20];
    size_t conflict_count;

    bool result =
        decoder_script_unification_resolve_conflicts(&engine, conflicts, 20, &conflict_count);

    TEST_ASSERT(result == true, "Should resolve conflicts successfully");
    TEST_ASSERT(conflict_count > 0, "Should detect multiple conflicts");

    // Check that primary scripts are preserved
    const char *syriac_script = decoder_script_unification_get_script(&engine, 0x0700);
    TEST_ASSERT(syriac_script != NULL, "Should find Syriac script");
    TEST_ASSERT(strcmp(syriac_script, "SYRIAC") == 0, "Should return primary Syriac");

    const char *runic_script = decoder_script_unification_get_script(&engine, 0x16A0);
    TEST_ASSERT(runic_script != NULL, "Should find Runic script");
    TEST_ASSERT(strcmp(runic_script, "RUNIC") == 0, "Should return primary Runic");

    decoder_script_unification_cleanup(&engine);
    TEST_PASS("Script overlap report scenario");
    return true;
}

// =============================================================================
// LENIENT mode (first-added wins, priority ignored)
// =============================================================================

static bool test_lenient_mode_first_wins(void) {
    printf("\n=== Testing LENIENT mode (first-added wins) ===\n");

    decoder_script_unification_t engine;
    decoder_script_unification_init(&engine, DECODER_SCRIPT_RESOLUTION_LENIENT, false);

    // Add lower-priority range first, then higher-priority covering the same
    // codepoints. STRICT mode would pick PRIMARY; LENIENT must keep the
    // first-added LEGACY label.
    decoder_script_unification_add_range(&engine, 0x0041, 0x005A, "FIRST_ADDED",
                                         DECODER_SCRIPT_PRIORITY_LEGACY, false, "Test");
    decoder_script_unification_add_range(&engine, 0x0041, 0x005A, "PRIMARY_BUT_LATE",
                                         DECODER_SCRIPT_PRIORITY_PRIMARY, true, "UCD");

    const char *script = decoder_script_unification_get_script(&engine, 0x0041);
    TEST_ASSERT(script != NULL, "Should find a script for U+0041");
    TEST_ASSERT(strcmp(script, "FIRST_ADDED") == 0,
                "LENIENT mode keeps the first-added label even when a later "
                "range has higher priority");

    decoder_script_conflict_result_t conflicts[4];
    size_t conflict_count;
    decoder_script_unification_resolve_conflicts(&engine, conflicts, 4, &conflict_count);
    TEST_ASSERT(conflict_count == 1, "Should detect one overlap");
    TEST_ASSERT(strcmp(conflicts[0].resolved_script, "FIRST_ADDED") == 0,
                "Resolved script in LENIENT mode is the first-added entry");

    decoder_script_unification_cleanup(&engine);
    TEST_PASS("LENIENT mode first-added wins");
    return true;
}

// =============================================================================
// Main Test Runner
// =============================================================================

int test_script_unification_main(void) {
    printf("Unicode Script Unification Test Suite\n");
    printf("=====================================\n");

    bool all_passed = true;

    // Run all tests
    all_passed &= test_unification_init();
    all_passed &= test_add_ranges();
    all_passed &= test_overlap_detection();
    all_passed &= test_script_lookup();
    all_passed &= test_gap_detection();
    all_passed &= test_priority_resolution();
    all_passed &= test_script_overlap_report_scenario();
    all_passed &= test_lenient_mode_first_wins();

    printf("\n=====================================\n");
    if (all_passed) {
        printf("✅ All tests PASSED!\n");
        return 0;
    } else {
        printf("❌ Some tests FAILED!\n");
        return 1;
    }
}

int main(void) {
    return test_script_unification_main();
}
