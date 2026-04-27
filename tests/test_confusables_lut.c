/**
 * Quick verification that UTS #39 confusable LUT works
 */
#include <stdint.h>
#include <stdio.h>
#include "../src/internal/security.h"
#include "lut_uts39_confusables.h"

int main(void) {
    printf("🧪 UTS #39 Confusable LUT Verification\n");
    printf("=======================================\n\n");

    int passed = 0, total = 0;

    // Test 1: confusable count
    total++;
    size_t count = confusable_entries_count;
    printf("  Confusable entries: %zu\n", count);
    if (count > 6000) {
        printf("  ✅ Count > 6000\n");
        passed++;
    } else {
        printf("  ❌ Count too low\n");
    }

    // Test 2: Cyrillic а (U+0430) → Latin a (U+0061) — classic homoglyph
    total++;
    uint32_t skel = get_skeleton_character(0x0430);
    if (skel == 0x0061) {
        printf("  ✅ Cyrillic а → Latin a (0x%04X)\n", skel);
        passed++;
    } else {
        printf("  ❌ Cyrillic а → 0x%04X (expected 0x0061)\n", skel);
    }

    // Test 3: Greek ο (U+03BF) → Latin o (U+006F)
    total++;
    skel = get_skeleton_character(0x03BF);
    if (skel == 0x006F) {
        printf("  ✅ Greek ο → Latin o (0x%04X)\n", skel);
        passed++;
    } else {
        printf("  ❌ Greek ο → 0x%04X (expected 0x006F)\n", skel);
    }

    // Test 4: Latin 'a' → identity (no confusable mapping for prototypes)
    total++;
    skel = get_skeleton_character(0x0061);
    if (skel == 0x0061) {
        printf("  ✅ Latin a → identity (0x%04X)\n", skel);
        passed++;
    } else {
        printf("  ❌ Latin a → 0x%04X (expected 0x0061)\n", skel);
    }

    // Test 5: contains_confusable_characters — Cyrillic text
    total++;
    uint32_t cyr_text[] = {0x0430, 0x0070, 0x0070, 0x006C, 0x0065};  // "аpple" (with Cyrillic а)
    if (contains_confusable_characters(cyr_text, 5)) {
        printf("  ✅ Detected confusable in 'аpple' (Cyrillic а)\n");
        passed++;
    } else {
        printf("  ❌ Failed to detect confusable in 'аpple'\n");
    }

    // Test 6: contains_confusable_characters — pure ASCII (no confusables)
    total++;
    uint32_t ascii_text[] = {0x0061, 0x0070, 0x0070, 0x006C, 0x0065};  // "apple"
    if (!contains_confusable_characters(ascii_text, 5)) {
        printf("  ✅ No confusable in pure ASCII 'apple'\n");
        passed++;
    } else {
        printf("  ❌ False positive on pure ASCII 'apple'\n");
    }

    // Test 7: Fullwidth Latin A (U+FF21) → often confusable with A
    total++;
    skel = get_skeleton_character(0xFF21);
    if (skel == 0x0041) {
        printf("  ✅ Fullwidth A → Latin A (0x%04X)\n", skel);
        passed++;
    } else {
        printf("  ❌ Fullwidth A → 0x%04X (expected 0x0041)\n", skel);
    }

    // Test 8: has_skeleton_mapping for known confusable
    total++;
    if (has_skeleton_mapping(0x0430)) {
        printf("  ✅ has_skeleton_mapping(Cyrillic а) = true\n");
        passed++;
    } else {
        printf("  ❌ has_skeleton_mapping(Cyrillic а) = false\n");
    }

    // Test 9: has_skeleton_mapping for ASCII (no mapping = identity)
    total++;
    if (!has_skeleton_mapping(0x0041)) {
        printf("  ✅ has_skeleton_mapping(Latin A) = false\n");
        passed++;
    } else {
        printf("  ❌ has_skeleton_mapping(Latin A) = true (unexpected)\n");
    }

    printf("\n📊 %d/%d passed\n", passed, total);
    return (passed == total) ? 0 : 1;
}
