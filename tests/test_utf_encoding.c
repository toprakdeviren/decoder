/**
 * @file test_utf_encoding.c
 * @brief Boundary-case coverage for UTF-8 / UTF-16 / UTF-32 conversion APIs.
 *
 * Stresses the validation paths that test_public_api.c only touches lightly:
 *   - RFC 3629 overlong sequences in UTF-8
 *   - lone or mismatched UTF-16 surrogates
 *   - UTF-8 byte sequences encoding surrogates (D800..DFFF)
 *   - truncated tail bytes
 *   - code points above U+10FFFF
 *   - ASCII fast path correctness vs. the full decoder
 *   - buffer-too-small reporting
 *   - empty / NULL handling
 *   - round-trip UTF-8 <-> UTF-32 <-> UTF-16 across the four UTF-8
 *     length tiers (1/2/3/4-byte forms).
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

// =============================================================================
// Validation
// =============================================================================

static void test_utf8_validation(void) {
    SECTION("UTF-8 validation");

    // Well-formed.
    EXPECT(decoder_is_valid_utf8((const uint8_t *)"hello", 5), "ASCII is valid");
    EXPECT(decoder_is_valid_utf8((const uint8_t *)"", 0), "empty is valid");
    EXPECT(decoder_is_valid_utf8((const uint8_t *)"\xC3\xA9", 2), "U+00E9 (é, 2-byte)");
    EXPECT(decoder_is_valid_utf8((const uint8_t *)"\xE2\x82\xAC", 3), "U+20AC (€, 3-byte)");
    EXPECT(decoder_is_valid_utf8((const uint8_t *)"\xF0\x9F\x98\x80", 4),
           "U+1F600 (😀, 4-byte)");
    EXPECT(decoder_is_valid_utf8((const uint8_t *)"\xF4\x8F\xBF\xBF", 4),
           "U+10FFFF (boundary)");

    // RFC 3629 overlong forms — must be rejected.
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xC0\x80", 2),
           "overlong NUL (C0 80)");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xC1\xBF", 2),
           "overlong U+007F (C1 BF)");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xE0\x80\xBF", 3),
           "overlong 3-byte (E0 80 BF)");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xF0\x80\x80\xBF", 4),
           "overlong 4-byte (F0 80 80 BF)");

    // Surrogates encoded in UTF-8 — must be rejected.
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xED\xA0\x80", 3),
           "U+D800 high surrogate");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xED\xBF\xBF", 3),
           "U+DFFF low surrogate");

    // Code points above U+10FFFF — must be rejected.
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xF4\x90\x80\x80", 4),
           "U+110000 (above cap)");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xF7\xBF\xBF\xBF", 4),
           "5-byte form (out of range)");

    // Truncated tails — must be rejected.
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xC3", 1),
           "2-byte head with no tail");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xE2\x82", 2),
           "3-byte sequence missing last byte");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xF0\x9F\x98", 3),
           "4-byte sequence missing last byte");

    // Stray continuation bytes.
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\x80", 1),
           "lone continuation byte");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xBF", 1),
           "lone continuation 0xBF");

    // Invalid first bytes.
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xFE", 1), "0xFE invalid lead");
    EXPECT(!decoder_is_valid_utf8((const uint8_t *)"\xFF", 1), "0xFF invalid lead");
}

static void test_utf16_validation(void) {
    SECTION("UTF-16 validation");

    const uint16_t bmp[] = {'h', 'i'};
    EXPECT(decoder_is_valid_utf16(bmp, 2), "BMP-only is valid");

    const uint16_t empty[] = {0};
    EXPECT(decoder_is_valid_utf16(empty, 0), "empty is valid");

    // Valid surrogate pair encoding U+1F600.
    const uint16_t pair[] = {0xD83D, 0xDE00};
    EXPECT(decoder_is_valid_utf16(pair, 2), "well-formed surrogate pair");

    // Lone high surrogate.
    const uint16_t lone_high[] = {0xD83D, 0x0041};
    EXPECT(!decoder_is_valid_utf16(lone_high, 2), "lone high surrogate");

    // Lone low surrogate.
    const uint16_t lone_low[] = {0xDC00, 0x0041};
    EXPECT(!decoder_is_valid_utf16(lone_low, 2), "lone low surrogate");

    // High at end with no low following.
    const uint16_t trailing_high[] = {'a', 0xD83D};
    EXPECT(!decoder_is_valid_utf16(trailing_high, 2), "trailing high surrogate");

    // Two highs in a row.
    const uint16_t double_high[] = {0xD83D, 0xD83D};
    EXPECT(!decoder_is_valid_utf16(double_high, 2), "consecutive high surrogates");
}

static void test_utf32_validation(void) {
    SECTION("UTF-32 validation");

    const uint32_t ok[] = {0x0041, 0x20AC, 0x1F600};
    EXPECT(decoder_is_valid_utf32(ok, 3), "BMP + supplementary code points");

    const uint32_t boundary[] = {0x10FFFF};
    EXPECT(decoder_is_valid_utf32(boundary, 1), "U+10FFFF (max)");

    const uint32_t too_big[] = {0x110000};
    EXPECT(!decoder_is_valid_utf32(too_big, 1), "U+110000 (above cap)");

    const uint32_t high_surrogate[] = {0xD800};
    EXPECT(!decoder_is_valid_utf32(high_surrogate, 1), "high surrogate as scalar");

    const uint32_t low_surrogate[] = {0xDFFF};
    EXPECT(!decoder_is_valid_utf32(low_surrogate, 1), "low surrogate as scalar");
}

// =============================================================================
// Round-trip across length tiers
// =============================================================================

static void test_utf8_utf32_roundtrip(void) {
    SECTION("UTF-8 <-> UTF-32 round-trip");

    // 1, 2, 3, 4-byte forms.
    const uint8_t src[] = "A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80";  // 'A' 'é' '€' '😀'
    const size_t src_len = sizeof(src) - 1;

    uint32_t cps[16];
    size_t n;
    EXPECT(decoder_utf8_to_utf32(src, src_len, cps, 16, &n) == DECODER_SUCCESS,
           "decode 4-tier sample");
    EXPECT(n == 4, "decoded 4 code points");
    EXPECT(cps[0] == 0x0041, "cp[0] == U+0041");
    EXPECT(cps[1] == 0x00E9, "cp[1] == U+00E9");
    EXPECT(cps[2] == 0x20AC, "cp[2] == U+20AC");
    EXPECT(cps[3] == 0x1F600, "cp[3] == U+1F600");

    uint8_t out[16];
    size_t bytes;
    EXPECT(decoder_utf32_to_utf8(cps, n, out, sizeof(out), &bytes) == DECODER_SUCCESS,
           "re-encode to UTF-8");
    EXPECT(bytes == src_len, "round-trip byte length matches");
    EXPECT(memcmp(src, out, src_len) == 0, "round-trip bytes match");
}

static void test_utf8_utf16_roundtrip(void) {
    SECTION("UTF-8 <-> UTF-16 round-trip (incl. surrogate pair)");

    // 'A' '€' '😀' — covers BMP and supplementary.
    const uint8_t src[] = "A\xE2\x82\xAC\xF0\x9F\x98\x80";
    const size_t src_len = sizeof(src) - 1;

    uint16_t units[16];
    size_t units_n;
    EXPECT(decoder_utf8_to_utf16(src, src_len, units, 16, &units_n) == DECODER_SUCCESS,
           "decode UTF-8 to UTF-16");
    // 'A' (1 unit) + '€' (1 unit) + '😀' (2 units / surrogate pair) = 4 units.
    EXPECT(units_n == 4, "produced 4 UTF-16 code units");
    EXPECT(units[0] == 0x0041, "unit[0] == 'A'");
    EXPECT(units[1] == 0x20AC, "unit[1] == '€'");
    EXPECT(units[2] == 0xD83D && units[3] == 0xDE00, "U+1F600 as surrogate pair");

    uint8_t back[16];
    size_t bytes;
    EXPECT(decoder_utf16_to_utf8(units, units_n, back, sizeof(back), &bytes) == DECODER_SUCCESS,
           "re-encode UTF-16 to UTF-8");
    EXPECT(bytes == src_len, "round-trip byte length matches");
    EXPECT(memcmp(src, back, src_len) == 0, "round-trip bytes match");
}

static void test_utf16_utf32_roundtrip(void) {
    SECTION("UTF-16 <-> UTF-32 round-trip");

    const uint16_t units[] = {'A', 0x20AC, 0xD83D, 0xDE00};
    uint32_t cps[8];
    size_t n;
    EXPECT(decoder_utf16_to_utf32(units, 4, cps, 8, &n) == DECODER_SUCCESS,
           "decode UTF-16 to UTF-32");
    EXPECT(n == 3, "produced 3 code points");
    EXPECT(cps[2] == 0x1F600, "surrogate pair -> U+1F600");

    uint16_t back[8];
    size_t units_n;
    EXPECT(decoder_utf32_to_utf16(cps, n, back, 8, &units_n) == DECODER_SUCCESS,
           "re-encode to UTF-16");
    EXPECT(units_n == 4, "produced 4 UTF-16 units");
    EXPECT(memcmp(units, back, 4 * sizeof(uint16_t)) == 0, "units match");
}

// =============================================================================
// Boundary conversion behaviour
// =============================================================================

static void test_conversion_rejects_invalid_utf8(void) {
    SECTION("Conversion rejects invalid UTF-8");

    uint32_t cps[8];
    size_t n;

    // Overlong NUL.
    EXPECT(decoder_utf8_to_utf32((const uint8_t *)"\xC0\x80", 2, cps, 8, &n) != DECODER_SUCCESS,
           "overlong NUL rejected");

    // Surrogate encoded in UTF-8.
    EXPECT(decoder_utf8_to_utf32((const uint8_t *)"\xED\xA0\x80", 3, cps, 8, &n) != DECODER_SUCCESS,
           "surrogate in UTF-8 rejected");

    // Truncated 4-byte sequence.
    EXPECT(decoder_utf8_to_utf32((const uint8_t *)"\xF0\x9F\x98", 3, cps, 8, &n) != DECODER_SUCCESS,
           "truncated 4-byte rejected");
}

static void test_conversion_rejects_lone_surrogate(void) {
    SECTION("UTF-32 -> UTF-8 rejects surrogates and out-of-range");

    uint8_t out[8];
    size_t bytes;

    const uint32_t high_surrogate[] = {0xD800};
    EXPECT(decoder_utf32_to_utf8(high_surrogate, 1, out, sizeof(out), &bytes) != DECODER_SUCCESS,
           "U+D800 rejected");

    const uint32_t out_of_range[] = {0x110000};
    EXPECT(decoder_utf32_to_utf8(out_of_range, 1, out, sizeof(out), &bytes) != DECODER_SUCCESS,
           "U+110000 rejected");
}

static void test_buffer_too_small(void) {
    SECTION("Buffer-too-small reporting");

    // U+1F600 needs 4 UTF-8 bytes; give only 2.
    const uint32_t cp[] = {0x1F600};
    uint8_t tiny[2];
    size_t bytes;
    int rc = decoder_utf32_to_utf8(cp, 1, tiny, sizeof(tiny), &bytes);
    EXPECT(rc != DECODER_SUCCESS, "rejects when output buffer cannot fit");
}

// =============================================================================
// Length helpers
// =============================================================================

static void test_length_helpers(void) {
    SECTION("Length helpers");

    const uint8_t mixed[] = "A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80";
    size_t bytes = sizeof(mixed) - 1;

    EXPECT(decoder_utf8_char_count(mixed, bytes) == 4, "char_count counts code points");
    // decoder_utf8_length is documented as an alias for char_count.
    EXPECT(decoder_utf8_length(mixed, bytes) == 4, "decoder_utf8_length returns code points");

    const uint8_t ascii[] = "hello";
    EXPECT(decoder_utf8_char_count(ascii, 5) == 5, "ASCII fast path counts each byte");
}

// =============================================================================
// Empty / NULL handling
// =============================================================================

static void test_empty_inputs(void) {
    SECTION("Empty / NULL handling");

    uint32_t cps[4];
    size_t n;

    EXPECT(decoder_utf8_to_utf32((const uint8_t *)"", 0, cps, 4, &n) == DECODER_SUCCESS,
           "empty UTF-8 -> UTF-32 succeeds");
    EXPECT(n == 0, "produced 0 code points");

    uint8_t out[4];
    size_t bytes;
    EXPECT(decoder_utf32_to_utf8(NULL, 0, out, 4, &bytes) == DECODER_SUCCESS ||
               decoder_utf32_to_utf8(NULL, 0, out, 4, &bytes) == DECODER_ERROR_INVALID_INPUT,
           "NULL+0 either succeeds with 0 or returns INVALID_INPUT (consistent)");
}

// =============================================================================
// Runner
// =============================================================================

int main(void) {
    decoder_init();

    printf("UTF Encoding Boundary Test Suite\n");
    printf("================================\n");

    test_utf8_validation();
    test_utf16_validation();
    test_utf32_validation();
    test_utf8_utf32_roundtrip();
    test_utf8_utf16_roundtrip();
    test_utf16_utf32_roundtrip();
    test_conversion_rejects_invalid_utf8();
    test_conversion_rejects_lone_surrogate();
    test_buffer_too_small();
    test_length_helpers();
    test_empty_inputs();

    printf("\n=== Summary ===\n");
    printf("Tests run:    %d\n", tests_run);
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    decoder_cleanup();
    return tests_failed == 0 ? 0 : 1;
}
