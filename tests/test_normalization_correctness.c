/**
 * Diagnostic: Normalization correctness tests
 * Focus: Combining round-trip + ASCII quick_check
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <decoder.h>
#include "normalization.h"

static void dump_cps(const char *label, const uint32_t *buf, size_t len) {
    printf("  %s (%zu): ", label, len);
    for (size_t i = 0; i < len && i < 32; i++)
        printf("U+%04X ", buf[i]);
    if (len > 32)
        printf("...");
    printf("\n");
}

int main(void) {
    decoder_init();

    printf("╔══════════════════════════════════════════╗\n");
    printf("║  Normalization Correctness Diagnostic    ║\n");
    printf("╚══════════════════════════════════════════╝\n\n");

    int issues = 0;
    int passed = 0;

    // ========================================================
    // TEST 1: ASCII quick_check should be YES
    // ========================================================
    printf("━━━ Test 1: ASCII quick_check ━━━\n");
    {
        uint32_t ascii[] = {'H', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd'};
        size_t len = sizeof(ascii) / sizeof(ascii[0]);

        quick_check_t nfc_qc = quick_check(NFC, ascii, len);
        quick_check_t nfd_qc = quick_check(NFD, ascii, len);

        const char *names[] = {"YES", "NO", "MAYBE"};
        printf("  NFC quick_check = %s %s\n", names[nfc_qc], nfc_qc == QC_YES_ALT ? "✅" : "❌");
        printf("  NFD quick_check = %s %s\n", names[nfd_qc], nfd_qc == QC_YES_ALT ? "✅" : "❌");
        if (nfc_qc == QC_YES_ALT)
            passed++;
        else
            issues++;
        if (nfd_qc == QC_YES_ALT)
            passed++;
        else
            issues++;

        bool is_norm = is_normalized(NFC, ascii, len);
        printf("  is_normalized(NFC) = %s %s\n", is_norm ? "true" : "false", is_norm ? "✅" : "❌");
        if (is_norm)
            passed++;
        else
            issues++;
    }

    // ========================================================
    // TEST 2: Precomposed round-trip (NFC → NFD → NFC = original)
    // ========================================================
    printf("\n━━━ Test 2: Precomposed round-trip ━━━\n");
    {
        struct {
            const char *name;
            uint32_t input[4];
            size_t len;
        } cases[] = {
            {"Ä (U+00C4)", {0x00C4}, 1}, {"é (U+00E9)", {0x00E9}, 1}, {"ü (U+00FC)", {0x00FC}, 1},
            {"ñ (U+00F1)", {0x00F1}, 1}, {"ö (U+00F6)", {0x00F6}, 1}, {"ç (U+00E7)", {0x00E7}, 1},
            {"İ (U+0130)", {0x0130}, 1},
        };

        for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
            uint32_t nfd[16], nfc[16];
            size_t nfd_len = 0, nfc_len = 0;

            normalize(NFD, cases[c].input, cases[c].len, nfd, 16, &nfd_len);
            normalize(NFC, nfd, nfd_len, nfc, 16, &nfc_len);

            bool match = (nfc_len == cases[c].len) &&
                         memcmp(nfc, cases[c].input, cases[c].len * sizeof(uint32_t)) == 0;

            printf("  %s: %s", cases[c].name, match ? "✅" : "❌");
            if (!match) {
                issues++;
                printf("\n");
                dump_cps("    NFD", nfd, nfd_len);
                dump_cps("    NFC", nfc, nfc_len);
            } else {
                passed++;
                printf("\n");
            }
        }
    }

    // ========================================================
    // TEST 3: Decomposed → NFC composition
    // ========================================================
    printf("\n━━━ Test 3: Decomposed → NFC composition ━━━\n");
    {
        struct {
            const char *name;
            uint32_t input[4];
            size_t input_len;
            uint32_t expected[4];
            size_t expected_len;
        } cases[] = {
            {"e+acute → é", {0x0065, 0x0301}, 2, {0x00E9}, 1},
            {"A+diaeresis → Ä", {0x0041, 0x0308}, 2, {0x00C4}, 1},
            {"o+tilde → õ", {0x006F, 0x0303}, 2, {0x00F5}, 1},
            {"c+cedilla → ç", {0x0063, 0x0327}, 2, {0x00E7}, 1},
            {"n+tilde → ñ", {0x006E, 0x0303}, 2, {0x00F1}, 1},
        };

        for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
            uint32_t nfc[16];
            size_t nfc_len = 0;

            normalize(NFC, cases[c].input, cases[c].input_len, nfc, 16, &nfc_len);

            bool match =
                (nfc_len == cases[c].expected_len) &&
                memcmp(nfc, cases[c].expected, cases[c].expected_len * sizeof(uint32_t)) == 0;

            printf("  %s: %s", cases[c].name, match ? "✅" : "❌");
            if (!match) {
                issues++;
                printf(" (got: ");
                for (size_t i = 0; i < nfc_len; i++)
                    printf("U+%04X ", nfc[i]);
                printf(")\n");
            } else {
                passed++;
                printf("\n");
            }
        }
    }

    // ========================================================
    // TEST 4: CCC ordering verification
    // ========================================================
    printf("\n━━━ Test 4: CCC ordering ━━━\n");
    {
        // E + grave(230) + cedilla(202) → canonical order → E + cedilla(202) + grave(230)
        uint32_t input[] = {0x0045, 0x0300, 0x0327};
        uint32_t nfd[16];
        size_t nfd_len = 0;

        normalize(NFD, input, 3, nfd, 16, &nfd_len);

        bool ordered = (nfd_len == 3 && nfd[0] == 0x0045 && nfd[1] == 0x0327 && nfd[2] == 0x0300);
        printf("  E+grave+cedilla → E+cedilla+grave: %s\n", ordered ? "✅" : "❌");
        if (ordered)
            passed++;
        else
            issues++;
        if (!ordered)
            dump_cps("    got", nfd, nfd_len);

        // After NFC: E+cedilla → Ȩ (U+0228), grave stays
        uint32_t nfc[16];
        size_t nfc_len = 0;
        normalize(NFC, nfd, nfd_len, nfc, 16, &nfc_len);
        bool composed = (nfc_len == 2 && nfc[0] == 0x0228 && nfc[1] == 0x0300);
        printf("  → NFC: Ȩ+grave (U+0228 U+0300): %s\n", composed ? "✅" : "❌");
        if (composed)
            passed++;
        else
            issues++;
        if (!composed)
            dump_cps("    got", nfc, nfc_len);
    }

    // ========================================================
    // TEST 5: CCC values for combining marks
    // ========================================================
    printf("\n━━━ Test 5: CCC values ━━━\n");
    {
        struct {
            uint32_t cp;
            uint8_t expected_ccc;
            const char *name;
        } marks[] = {
            {0x0300, 230, "grave"},     {0x0301, 230, "acute"},   {0x0308, 230, "diaeresis"},
            {0x0323, 220, "dot below"}, {0x0327, 202, "cedilla"},
        };
        for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); i++) {
            uint8_t ccc = get_ccc(marks[i].cp);
            bool ok = (ccc == marks[i].expected_ccc);
            printf("  U+%04X (%s) CCC=%u %s\n", marks[i].cp, marks[i].name, ccc, ok ? "✅" : "❌");
            if (ok)
                passed++;
            else
                issues++;
        }
    }

    // ========================================================
    // TEST 6: Composition lookups
    // ========================================================
    printf("\n━━━ Test 6: Composition lookups ━━━\n");
    {
        struct {
            uint32_t first;
            uint32_t second;
            uint32_t expected;
            const char *name;
        } cases[] = {
            {0x0065, 0x0301, 0x00E9, "e+acute → é"},
            {0x0041, 0x0308, 0x00C4, "A+diaeresis → Ä"},
            {0x006F, 0x0303, 0x00F5, "o+tilde → õ"},
            {0x0063, 0x0327, 0x00E7, "c+cedilla → ç"},
        };
        for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            uint32_t comp = find_composition(cases[i].first, cases[i].second);
            bool ok = (comp == cases[i].expected);
            printf("  %s: U+%04X %s\n", cases[i].name, comp, ok ? "✅" : "❌");
            if (ok)
                passed++;
            else
                issues++;
        }
    }

    // ========================================================
    // TEST 7: kitap.txt NFC round-trip (if available)
    // ========================================================
    printf("\n━━━ Test 7: Turkish text round-trip ━━━\n");
    {
        // "Türkçe" in decomposed form
        uint32_t input[] = {0x0054, 0x00FC, 0x0072, 0x006B, 0x00E7, 0x0065};
        size_t len = 6;
        uint32_t nfd[32], nfc[32];
        size_t nfd_len = 0, nfc_len = 0;

        normalize(NFD, input, len, nfd, 32, &nfd_len);
        normalize(NFC, nfd, nfd_len, nfc, 32, &nfc_len);

        bool match = (nfc_len == len) && memcmp(nfc, input, len * sizeof(uint32_t)) == 0;
        printf("  'Türkçe' round-trip: %s\n", match ? "✅" : "❌");
        if (match)
            passed++;
        else {
            issues++;
            dump_cps("    input", input, len);
            dump_cps("    NFD  ", nfd, nfd_len);
            dump_cps("    NFC  ", nfc, nfc_len);
        }
    }

    printf("\n━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n");
    printf("✅ Passed: %d\n", passed);
    printf("❌ Failed: %d\n", issues);
    printf("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n");

    decoder_cleanup();
    return issues > 0 ? 1 : 0;
}
