/**
 * @file test_indic_scripts.c
 * @brief Indic-script coverage via the unified UAX #44 property API.
 *
 * Verifies that decoder_get_script() and the Indic syllabic/positional
 * category lookups behave correctly for a representative sample of Indic
 * (and Indic-adjacent) scripts. Replaces the earlier per-script
 * `<script>_*` helpers with the public properties API.
 *
 * Notes on script coverage:
 *   - Scripts whose ranges appear in IndicSyllabicCategory.txt expose a
 *     non-default category (Consonant / Vowel_Independent / Virama / ...).
 *   - Scripts that are *not* tracked by Indic_Syllabic_Category (e.g.
 *     Wancho, Lisu, Pau Cin Hau) report DECODER_INDIC_SYLLABIC_OTHER.
 *     The tests for those scripts only assert the script-detection part.
 */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "decoder.h"

static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define EXPECT(condition, message)                                          \
    do {                                                                    \
        tests_run++;                                                        \
        if (condition) {                                                    \
            tests_passed++;                                                 \
            printf("PASS: %s\n", message);                                  \
        } else {                                                            \
            tests_failed++;                                                 \
            printf("FAIL: %s\n", message);                                  \
        }                                                                   \
    } while (0)

#define SECTION(label) printf("\n=== %s ===\n", label)

// Asserts that all code points in `cps` resolve to `expected_script`.
static void check_block_membership(const uint32_t *cps, size_t n,
                                   decoder_script_t expected_script,
                                   const char *script_label) {
    for (size_t i = 0; i < n; i++) {
        char msg[128];
        snprintf(msg, sizeof(msg), "%s: U+%04X has script %d", script_label, cps[i],
                 (int)expected_script);
        EXPECT(decoder_get_script(cps[i]) == expected_script, msg);
    }
}

// Asserts a code point's syllabic category and (optionally) script name.
static void check_syllabic(uint32_t cp, decoder_indic_syllabic_category_t expected,
                            const char *what) {
    decoder_indic_syllabic_category_t got = decoder_get_indic_syllabic_category(cp);
    char msg[160];
    snprintf(msg, sizeof(msg), "U+%04X %s syllabic == %s (got %s)", cp, what,
             decoder_get_indic_syllabic_category_name(expected),
             decoder_get_indic_syllabic_category_name(got));
    EXPECT(got == expected, msg);
}

static void check_positional(uint32_t cp, decoder_indic_positional_category_t expected,
                              const char *what) {
    decoder_indic_positional_category_t got = decoder_get_indic_positional_category(cp);
    char msg[160];
    snprintf(msg, sizeof(msg), "U+%04X %s positional == %s (got %s)", cp, what,
             decoder_get_indic_positional_category_name(expected),
             decoder_get_indic_positional_category_name(got));
    EXPECT(got == expected, msg);
}

// =============================================================================
// Indic scripts with full IndicSyllabicCategory coverage
// =============================================================================

static void test_brahmi_script(void) {
    SECTION("Brahmi (UCD: Indic)");
    const uint32_t brahmi_cps[] = {0x11005, 0x11013, 0x11000, 0x11052};
    check_block_membership(brahmi_cps, 4, DECODER_SCRIPT_BRAHMI, "Brahmi");

    check_syllabic(0x11005, DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT, "BRAHMI LETTER A");
    check_syllabic(0x11013, DECODER_INDIC_SYLLABIC_CONSONANT, "BRAHMI LETTER KA");
    check_syllabic(0x11000, DECODER_INDIC_SYLLABIC_BINDU, "BRAHMI SIGN CANDRABINDU");
    check_syllabic(0x11052, DECODER_INDIC_SYLLABIC_BRAHMI_JOINING_NUMBER, "BRAHMI NUMBER ONE");
    check_syllabic(0x11046, DECODER_INDIC_SYLLABIC_VIRAMA, "BRAHMI VIRAMA");

    EXPECT(strcmp(decoder_get_script_name(DECODER_SCRIPT_BRAHMI), "Brahmi") == 0,
           "Brahmi script name");

    // Latin should not satisfy any Indic category.
    check_syllabic(0x0041, DECODER_INDIC_SYLLABIC_OTHER, "LATIN A (control)");
}

static void test_kharoshthi_script(void) {
    SECTION("Kharoshthi (UCD: Indic)");
    // KHAROSHTHI LETTER A is classified as Consonant (acts as inherent-vowel base).
    check_syllabic(0x10A00, DECODER_INDIC_SYLLABIC_CONSONANT, "KHAROSHTHI LETTER A");
    check_syllabic(0x10A10, DECODER_INDIC_SYLLABIC_CONSONANT, "KHAROSHTHI LETTER KA");
    EXPECT(decoder_get_script(0x10A00) == DECODER_SCRIPT_KHAROSHTHI, "U+10A00 is Kharoshthi");
}

static void test_siddham_script(void) {
    SECTION("Siddham (UCD: Indic)");
    check_syllabic(0x11580, DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT, "SIDDHAM LETTER A");
    check_syllabic(0x1158E, DECODER_INDIC_SYLLABIC_CONSONANT, "SIDDHAM LETTER KA");
    EXPECT(decoder_get_script(0x11580) == DECODER_SCRIPT_SIDDHAM, "U+11580 is Siddham");
}

static void test_modi_script(void) {
    SECTION("Modi (UCD: Indic)");
    check_syllabic(0x11600, DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT, "MODI LETTER A");
    check_syllabic(0x1160E, DECODER_INDIC_SYLLABIC_CONSONANT, "MODI LETTER KA");
    EXPECT(decoder_get_script(0x11600) == DECODER_SCRIPT_MODI, "U+11600 is Modi");
}

static void test_takri_script(void) {
    SECTION("Takri (UCD: Indic)");
    check_syllabic(0x11680, DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT, "TAKRI LETTER A");
    check_syllabic(0x1168A, DECODER_INDIC_SYLLABIC_CONSONANT, "TAKRI LETTER KA");
    EXPECT(decoder_get_script(0x11680) == DECODER_SCRIPT_TAKRI, "U+11680 is Takri");
}

static void test_ahom_script(void) {
    SECTION("Ahom (UCD: Indic)");
    check_syllabic(0x11700, DECODER_INDIC_SYLLABIC_CONSONANT, "AHOM LETTER KA");
    check_syllabic(0x11722, DECODER_INDIC_SYLLABIC_VOWEL_DEPENDENT, "AHOM VOWEL SIGN A");
    EXPECT(decoder_get_script(0x11700) == DECODER_SCRIPT_AHOM, "U+11700 is Ahom");
}

static void test_zanabazar_square_script(void) {
    SECTION("Zanabazar Square (UCD: Indic)");
    // UCD treats ZANABAZAR SQUARE LETTER A as Consonant (inherent-vowel base).
    check_syllabic(0x11A00, DECODER_INDIC_SYLLABIC_CONSONANT,
                   "ZANABAZAR SQUARE LETTER A");
    check_syllabic(0x11A0B, DECODER_INDIC_SYLLABIC_CONSONANT,
                   "ZANABAZAR SQUARE LETTER KA");
    EXPECT(decoder_get_script(0x11A00) == DECODER_SCRIPT_ZANABAZAR_SQUARE,
           "U+11A00 is Zanabazar Square");
}

static void test_soyombo_script(void) {
    SECTION("Soyombo (UCD: Indic)");
    check_syllabic(0x11A50, DECODER_INDIC_SYLLABIC_CONSONANT, "SOYOMBO LETTER A");
    check_syllabic(0x11A5C, DECODER_INDIC_SYLLABIC_CONSONANT, "SOYOMBO LETTER KA");
    EXPECT(decoder_get_script(0x11A50) == DECODER_SCRIPT_SOYOMBO, "U+11A50 is Soyombo");
}

static void test_bhaiksuki_script(void) {
    SECTION("Bhaiksuki (UCD: Indic)");
    check_syllabic(0x11C00, DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT, "BHAIKSUKI LETTER A");
    check_syllabic(0x11C0E, DECODER_INDIC_SYLLABIC_CONSONANT, "BHAIKSUKI LETTER KA");
    EXPECT(decoder_get_script(0x11C00) == DECODER_SCRIPT_BHAIKSUKI, "U+11C00 is Bhaiksuki");
}

static void test_marchen_script(void) {
    SECTION("Marchen (UCD: Indic)");
    check_syllabic(0x11C72, DECODER_INDIC_SYLLABIC_CONSONANT, "MARCHEN LETTER KA");
    check_syllabic(0x11CB5, DECODER_INDIC_SYLLABIC_BINDU, "MARCHEN SIGN ANUSVARA");
    EXPECT(decoder_get_script(0x11C72) == DECODER_SCRIPT_MARCHEN, "U+11C72 is Marchen");
}

static void test_masaram_gondi_script(void) {
    SECTION("Masaram Gondi (UCD: Indic)");
    check_syllabic(0x11D00, DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT,
                   "MASARAM GONDI LETTER A");
    check_syllabic(0x11D0C, DECODER_INDIC_SYLLABIC_CONSONANT,
                   "MASARAM GONDI LETTER KA");
    EXPECT(decoder_get_script(0x11D00) == DECODER_SCRIPT_MASARAM_GONDI,
           "U+11D00 is Masaram Gondi");
}

static void test_gunjala_gondi_script(void) {
    SECTION("Gunjala Gondi (UCD: Indic)");
    check_syllabic(0x11D60, DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT,
                   "GUNJALA GONDI LETTER A");
    check_syllabic(0x11D6C, DECODER_INDIC_SYLLABIC_CONSONANT,
                   "GUNJALA GONDI LETTER KA");
    EXPECT(decoder_get_script(0x11D60) == DECODER_SCRIPT_GUNJALA_GONDI,
           "U+11D60 is Gunjala Gondi");
}

static void test_dogra_script(void) {
    SECTION("Dogra (UCD: Indic)");
    check_syllabic(0x11800, DECODER_INDIC_SYLLABIC_VOWEL_INDEPENDENT, "DOGRA LETTER A");
    check_syllabic(0x1180A, DECODER_INDIC_SYLLABIC_CONSONANT, "DOGRA LETTER KA");
    EXPECT(decoder_get_script(0x11800) == DECODER_SCRIPT_DOGRA, "U+11800 is Dogra");
}

static void test_makasar_script(void) {
    SECTION("Makasar (UCD: Indic)");
    check_syllabic(0x11EE0, DECODER_INDIC_SYLLABIC_CONSONANT, "MAKASAR LETTER KA");
    EXPECT(decoder_get_script(0x11EE0) == DECODER_SCRIPT_MAKASAR, "U+11EE0 is Makasar");
}

// =============================================================================
// Devanagari positional checks (illustrates Indic_Positional_Category)
// =============================================================================

static void test_devanagari_positional(void) {
    SECTION("Devanagari positional categories");
    check_positional(0x0915, DECODER_INDIC_POSITIONAL_NA, "DEVA LETTER KA (no positional)");
    check_positional(0x093F, DECODER_INDIC_POSITIONAL_LEFT,
                     "DEVA VOWEL SIGN I (renders left)");
    check_positional(0x0941, DECODER_INDIC_POSITIONAL_BOTTOM,
                     "DEVA VOWEL SIGN U (renders bottom)");
    check_positional(0x0947, DECODER_INDIC_POSITIONAL_TOP,
                     "DEVA VOWEL SIGN E (renders top)");
    check_positional(0x094B, DECODER_INDIC_POSITIONAL_RIGHT,
                     "DEVA VOWEL SIGN O (renders right)");
}

// =============================================================================
// Scripts not covered by IndicSyllabicCategory.txt (block detection only)
// =============================================================================

static void test_warang_citi_script(void) {
    SECTION("Warang Citi (no UCD Indic data — block detection only)");
    EXPECT(decoder_get_script(0x118A0) == DECODER_SCRIPT_WARANG_CITI,
           "U+118A0 is Warang Citi");
    check_syllabic(0x118A0, DECODER_INDIC_SYLLABIC_OTHER,
                   "Warang Citi has no Indic syllabic data");
}

static void test_pau_cin_hau_script(void) {
    SECTION("Pau Cin Hau (no UCD Indic data — block detection only)");
    EXPECT(decoder_get_script(0x11AC0) == DECODER_SCRIPT_PAU_CIN_HAU,
           "U+11AC0 is Pau Cin Hau");
    check_syllabic(0x11AC0, DECODER_INDIC_SYLLABIC_OTHER,
                   "Pau Cin Hau has no Indic syllabic data");
}

static void test_wancho_script(void) {
    SECTION("Wancho (no UCD Indic data — block detection only)");
    EXPECT(decoder_get_script(0x1E2C0) == DECODER_SCRIPT_WANCHO, "U+1E2C0 is Wancho");
    check_syllabic(0x1E2C0, DECODER_INDIC_SYLLABIC_OTHER,
                   "Wancho has no Indic syllabic data");
}

static void test_lisu_script(void) {
    SECTION("Lisu (East Asian, not Indic)");
    EXPECT(decoder_get_script(0xA4D0) == DECODER_SCRIPT_LISU, "U+A4D0 is Lisu");
    check_syllabic(0xA4D0, DECODER_INDIC_SYLLABIC_OTHER, "Lisu has no Indic syllabic data");
}

// =============================================================================
// Sanity: text-level checks
// =============================================================================

static bool all_in_script(const uint32_t *text, size_t n, decoder_script_t script) {
    for (size_t i = 0; i < n; i++) {
        if (decoder_get_script(text[i]) != script) return false;
    }
    return true;
}

static void test_text_membership(void) {
    SECTION("Text-level script membership");

    const uint32_t brahmi_text[] = {0x11005, 0x11013, 0x11052};
    EXPECT(all_in_script(brahmi_text, 3, DECODER_SCRIPT_BRAHMI),
           "All-Brahmi text is fully Brahmi");

    const uint32_t mixed_text[] = {0x11005, 0x0041, 0x11013};
    EXPECT(!all_in_script(mixed_text, 3, DECODER_SCRIPT_BRAHMI),
           "Mixed Brahmi+Latin is not fully Brahmi");
}

// =============================================================================
// Runner
// =============================================================================

int test_indic_scripts_main(void) {
    decoder_init();

    printf("Indic Scripts Test Suite (unified UAX #44 API)\n");
    printf("==============================================\n");

    test_brahmi_script();
    test_kharoshthi_script();
    test_siddham_script();
    test_modi_script();
    test_takri_script();
    test_ahom_script();
    test_zanabazar_square_script();
    test_soyombo_script();
    test_bhaiksuki_script();
    test_marchen_script();
    test_masaram_gondi_script();
    test_gunjala_gondi_script();
    test_dogra_script();
    test_makasar_script();

    test_devanagari_positional();

    test_warang_citi_script();
    test_pau_cin_hau_script();
    test_wancho_script();
    test_lisu_script();

    test_text_membership();

    printf("\n=== Summary ===\n");
    printf("Tests run:    %d\n", tests_run);
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    decoder_cleanup();
    return tests_failed == 0 ? 0 : 1;
}

int main(void) {
    return test_indic_scripts_main();
}
