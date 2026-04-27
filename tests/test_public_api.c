/**
 * =============================================================================
 * Unicode Library — Comprehensive Public API Test
 * Copyright (c) 2025 Ugur Toprakdeviren
 * Licensed under MIT License
 *
 * Tests EVERY function declared in include/unicode.h
 * Organized by header section (§4–§15).
 * =============================================================================
 */

#include <string.h>
#include "decoder.h"
#include "test_framework.h"

static decoder_test_suite_t *suite = NULL;

// ─────────────────────────────────────────────────────────────────────────────
// §4 Initialization
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(init_cleanup) {
    // Already initialized by main, just verify it doesn't crash on re-init
    decoder_init();
    DECODER_TEST_ASSERT(1, "decoder_init re-entrant call should not crash");

    const char *ver = decoder_get_unicode_version();
    DECODER_TEST_ASSERT_NOT_NULL(ver, "decoder_get_unicode_version should return non-NULL");
    DECODER_TEST_ASSERT_EQUAL_STRING("17.0.0", ver, "Should report Unicode 17.0");

    const char *msg = decoder_error_message(DECODER_SUCCESS);
    DECODER_TEST_ASSERT_NOT_NULL(msg, "error_message(SUCCESS) should return non-NULL");

    msg = decoder_error_message(DECODER_ERROR_INVALID_INPUT);
    DECODER_TEST_ASSERT_NOT_NULL(msg, "error_message(INVALID_INPUT) should return non-NULL");

    msg = decoder_error_message(DECODER_ERROR_BUFFER_TOO_SMALL);
    DECODER_TEST_ASSERT_NOT_NULL(msg, "error_message(BUFFER_TOO_SMALL) should return non-NULL");

    msg = decoder_error_message(DECODER_ERROR_INVALID_UTF8);
    DECODER_TEST_ASSERT_NOT_NULL(msg, "error_message(INVALID_UTF8) should return non-NULL");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(compile_time_constants) {
    DECODER_TEST_ASSERT(DECODER_VERSION_MAJOR >= 1, "MAJOR >= 1");
    DECODER_TEST_ASSERT(DECODER_ABI_VERSION >= 1, "ABI >= 1");
    DECODER_TEST_ASSERT(DECODER_FEATURE_SIMD == 1, "SIMD feature flag");
    DECODER_TEST_ASSERT(DECODER_FEATURE_PARALLEL == 1, "PARALLEL feature flag");
    DECODER_TEST_ASSERT(DECODER_VERSION_CHECK(1, 0, 0), "Version check 1.0.0");
    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §6 UTF-8
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(utf8_validation) {
    // Valid ASCII
    const uint8_t ascii[] = "Hello, world!";
    DECODER_TEST_ASSERT(decoder_is_valid_utf8(ascii, 13), "ASCII should be valid UTF-8");

    // Valid multi-byte: "ü" = C3 BC
    const uint8_t utf8_2b[] = {0xC3, 0xBC, 0};
    DECODER_TEST_ASSERT(decoder_is_valid_utf8(utf8_2b, 2), "2-byte UTF-8 should be valid");

    // Valid 3-byte: "€" = E2 82 AC
    const uint8_t utf8_3b[] = {0xE2, 0x82, 0xAC, 0};
    DECODER_TEST_ASSERT(decoder_is_valid_utf8(utf8_3b, 3), "3-byte UTF-8 should be valid");

    // Valid 4-byte: U+1F600 = F0 9F 98 80
    const uint8_t utf8_4b[] = {0xF0, 0x9F, 0x98, 0x80, 0};
    DECODER_TEST_ASSERT(decoder_is_valid_utf8(utf8_4b, 4), "4-byte UTF-8 should be valid");

    // Invalid: lone continuation byte
    const uint8_t bad1[] = {0x80};
    DECODER_TEST_ASSERT(!decoder_is_valid_utf8(bad1, 1), "Lone continuation should be invalid");

    // Invalid: overlong 2-byte
    const uint8_t bad2[] = {0xC0, 0x80};
    DECODER_TEST_ASSERT(!decoder_is_valid_utf8(bad2, 2), "Overlong 2-byte should be invalid");

    // Invalid: truncated 3-byte
    const uint8_t bad3[] = {0xE2, 0x82};
    DECODER_TEST_ASSERT(!decoder_is_valid_utf8(bad3, 2), "Truncated 3-byte should be invalid");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_length_counting) {
    // "Héllo" = H(1) é(2) l(1) l(1) o(1) = 6 bytes, 5 codepoints
    const uint8_t hello[] = {0x48, 0xC3, 0xA9, 0x6C, 0x6C, 0x6F};
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, decoder_utf8_length(hello, 6), "Héllo = 5 codepoints");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, decoder_utf8_char_count(hello, 6), "char_count = 5");

    // Pure ASCII
    const uint8_t ascii[] = "ABCDE";
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, decoder_utf8_length(ascii, 5), "ASCII 5 = 5 codepoints");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_utf32_roundtrip) {
    // "Merhaba" in UTF-8
    const uint8_t src[] = "Merhaba";
    uint32_t u32[16];
    size_t written = 0;

    int rc = decoder_utf8_to_utf32(src, 7, u32, 16, &written);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf8→utf32 should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(7, written, "7 codepoints written");
    DECODER_TEST_ASSERT_EQUAL_UINT32('M', u32[0], "First codepoint = M");

    // Round-trip back
    uint8_t dst[32];
    size_t bw = 0;
    rc = decoder_utf32_to_utf8(u32, written, dst, 32, &bw);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf32→utf8 should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(7, bw, "7 bytes written back");
    DECODER_TEST_ASSERT(memcmp(src, dst, 7) == 0, "Round-trip should match");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_utf16_roundtrip) {
    const uint8_t src[] = "Test";
    uint16_t u16[16];
    size_t written = 0;

    int rc = decoder_utf8_to_utf16(src, 4, u16, 16, &written);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf8→utf16 should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(4, written, "4 UTF-16 units");

    uint8_t dst[16];
    size_t bw = 0;
    rc = decoder_utf16_to_utf8(u16, written, dst, 16, &bw);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf16→utf8 should succeed");
    DECODER_TEST_ASSERT(memcmp(src, dst, 4) == 0, "Round-trip should match");

    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §7–§8 UTF-16 / UTF-32 Validation
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(utf16_validation) {
    const uint16_t valid[] = {'H', 'i', '!'};
    DECODER_TEST_ASSERT(decoder_is_valid_utf16(valid, 3), "Simple UTF-16 should be valid");

    // Surrogate pair for U+1F600: D83D DE00
    const uint16_t surr[] = {0xD83D, 0xDE00};
    DECODER_TEST_ASSERT(decoder_is_valid_utf16(surr, 2), "Surrogate pair should be valid");

    // Lone high surrogate
    const uint16_t bad[] = {0xD800};
    DECODER_TEST_ASSERT(!decoder_is_valid_utf16(bad, 1), "Lone surrogate should be invalid");

    // utf16→utf32 roundtrip
    uint32_t u32[8];
    size_t w = 0;
    int rc = decoder_utf16_to_utf32(surr, 2, u32, 8, &w);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf16→utf32 should succeed");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x1F600, u32[0], "Should decode to U+1F600");

    uint16_t back[8];
    size_t w2 = 0;
    rc = decoder_utf32_to_utf16(u32, w, back, 8, &w2);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf32→utf16 should succeed");
    DECODER_TEST_ASSERT(memcmp(surr, back, 4) == 0, "Round-trip should match");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf32_validation) {
    const uint32_t valid[] = {0x0041, 0x00FC, 0x1F600};
    const uint32_t surrogate[] = {0xD800};
    const uint32_t out_of_range[] = {0x110000};

    DECODER_TEST_ASSERT(decoder_is_valid_utf32(valid, 3), "Valid UTF-32 scalar sequence");
    DECODER_TEST_ASSERT(!decoder_is_valid_utf32(surrogate, 1),
                        "Surrogates should be rejected in UTF-32");
    DECODER_TEST_ASSERT(!decoder_is_valid_utf32(out_of_range, 1),
                        "Out-of-range scalars should be rejected in UTF-32");

    DECODER_TEST_ASSERT(decoder_is_valid(0x0041), "A is valid codepoint");
    DECODER_TEST_ASSERT(decoder_is_valid(0x00FC), "ü is valid codepoint");
    DECODER_TEST_ASSERT(decoder_is_valid(0x1F600), "😀 is valid codepoint");

    // Surrogates are invalid in UTF-32
    DECODER_TEST_ASSERT(decoder_is_surrogate(0xD800), "U+D800 is surrogate");
    DECODER_TEST_ASSERT(!decoder_is_valid(0x110000), "U+110000 is out of range");

    uint8_t tight[1];
    size_t bytes_written = 99;
    int rc = decoder_utf32_to_utf8((uint32_t[]){'A', 0x20AC}, 2, tight, sizeof(tight),
                                   &bytes_written);
    DECODER_TEST_ASSERT(rc == DECODER_ERROR_BUFFER_TOO_SMALL,
                        "utf32→utf8 should stop cleanly on a small buffer");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, bytes_written,
                                     "utf32→utf8 should report the usable prefix length");
    DECODER_TEST_ASSERT_EQUAL_UINT32('A', tight[0], "First scalar should remain written");

    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §9 Character Properties (UAX #44)
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(basic_properties) {
    DECODER_TEST_ASSERT(decoder_is_valid(0x0041), "U+0041 valid");
    DECODER_TEST_ASSERT(!decoder_is_valid(0x110000), "U+110000 invalid");
    DECODER_TEST_ASSERT(decoder_is_assigned(0x0041), "U+0041 assigned");
    DECODER_TEST_ASSERT(!decoder_is_private_use(0x0041), "U+0041 not private use");
    DECODER_TEST_ASSERT(decoder_is_private_use(0xE000), "U+E000 is private use");
    DECODER_TEST_ASSERT(decoder_is_surrogate(0xD800), "U+D800 is surrogate");
    DECODER_TEST_ASSERT(!decoder_is_surrogate(0x0041), "U+0041 is not surrogate");
    DECODER_TEST_ASSERT(decoder_is_noncharacter(0xFFFE), "U+FFFE is noncharacter");
    DECODER_TEST_ASSERT(!decoder_is_noncharacter(0x0041), "U+0041 is not noncharacter");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(category_properties) {
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_CATEGORY_UPPERCASE_LETTER,
                                     decoder_get_category(0x0041), "A = Lu");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_CATEGORY_LOWERCASE_LETTER,
                                     decoder_get_category(0x0061), "a = Ll");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_CATEGORY_DECIMAL_NUMBER, decoder_get_category(0x0030),
                                     "0 = Nd");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_CATEGORY_SPACE_SEPARATOR, decoder_get_category(0x0020),
                                     "space = Zs");

    DECODER_TEST_ASSERT(decoder_is_letter(0x0041), "A is letter");
    DECODER_TEST_ASSERT(decoder_is_uppercase(0x0041), "A is uppercase");
    DECODER_TEST_ASSERT(decoder_is_lowercase(0x0061), "a is lowercase");
    DECODER_TEST_ASSERT(decoder_is_digit(0x0030), "0 is digit");
    DECODER_TEST_ASSERT(decoder_is_number(0x0030), "0 is number");
    DECODER_TEST_ASSERT(decoder_is_punctuation(0x002E), ". is punctuation");
    DECODER_TEST_ASSERT(decoder_is_symbol(0x002B), "+ is symbol");
    DECODER_TEST_ASSERT(decoder_is_separator(0x0020), "space is separator");
    DECODER_TEST_ASSERT(decoder_is_control(0x000A), "LF is control");
    DECODER_TEST_ASSERT(decoder_is_format(0x200B), "ZWSP is format");
    DECODER_TEST_ASSERT(decoder_is_whitespace(0x0020), "space is whitespace");
    DECODER_TEST_ASSERT(decoder_is_space(0x0020), "space is space");
    DECODER_TEST_ASSERT(decoder_is_alphanumeric(0x0041), "A is alphanumeric");
    DECODER_TEST_ASSERT(decoder_is_alphanumeric(0x0030), "0 is alphanumeric");
    DECODER_TEST_ASSERT(decoder_is_alphabetic(0x0041), "A is alphabetic");
    DECODER_TEST_ASSERT(!decoder_is_alphabetic(0x0030), "0 is not alphabetic");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(numeric_properties) {
    DECODER_TEST_ASSERT(decoder_is_numeric(0x0030), "0 is numeric");
    DECODER_TEST_ASSERT_EQUAL(0, decoder_get_digit_value(0x0030), "digit 0 = 0");
    DECODER_TEST_ASSERT_EQUAL(9, decoder_get_digit_value(0x0039), "digit 9 = 9");
    double val = decoder_get_numeric_value(0x0031);
    DECODER_TEST_ASSERT(val >= 0.99 && val <= 1.01, "numeric value of '1' ≈ 1.0");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(name_properties) {
    char buf[128];

    // Explicit names from UnicodeData.txt.
    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS,
                              decoder_get_name(0x0041, buf, sizeof(buf)), "get_name(A)");
    DECODER_TEST_ASSERT(strcmp(buf, "LATIN CAPITAL LETTER A") == 0,
                        "U+0041 -> LATIN CAPITAL LETTER A");
    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS,
                              decoder_get_name(0x20AC, buf, sizeof(buf)), "get_name(EURO)");
    DECODER_TEST_ASSERT(strcmp(buf, "EURO SIGN") == 0, "U+20AC -> EURO SIGN");

    // Algorithmic names.
    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS,
                              decoder_get_name(0x4E00, buf, sizeof(buf)), "get_name(CJK)");
    DECODER_TEST_ASSERT(strcmp(buf, "CJK UNIFIED IDEOGRAPH-4E00") == 0,
                        "U+4E00 -> CJK UNIFIED IDEOGRAPH-4E00");
    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS,
                              decoder_get_name(0xAC00, buf, sizeof(buf)), "get_name(Hangul)");
    DECODER_TEST_ASSERT(strcmp(buf, "HANGUL SYLLABLE GA") == 0,
                        "U+AC00 -> HANGUL SYLLABLE GA");
    DECODER_TEST_ASSERT_EQUAL(DECODER_SUCCESS,
                              decoder_get_name(0x17000, buf, sizeof(buf)), "get_name(Tangut)");
    DECODER_TEST_ASSERT(strcmp(buf, "TANGUT IDEOGRAPH-17000") == 0,
                        "U+17000 -> TANGUT IDEOGRAPH-17000");

    // Unassigned code point.
    DECODER_TEST_ASSERT_EQUAL(DECODER_ERROR_NOT_FOUND,
                              decoder_get_name(0x0378, buf, sizeof(buf)),
                              "unassigned U+0378 -> NOT_FOUND");

    // Buffer too small.
    char tiny[4];
    DECODER_TEST_ASSERT_EQUAL(DECODER_ERROR_BUFFER_TOO_SMALL,
                              decoder_get_name(0x20AC, tiny, sizeof(tiny)),
                              "EURO SIGN does not fit in 4 bytes");

    // from_name: explicit, algorithmic, alias, miss.
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0041,
                                     decoder_from_name("LATIN CAPITAL LETTER A"), "from explicit");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0041,
                                     decoder_from_name("latin capital letter a"),
                                     "from explicit (case-insensitive)");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x4E00,
                                     decoder_from_name("CJK UNIFIED IDEOGRAPH-4E00"),
                                     "from algorithmic");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x000A,
                                     decoder_from_name("LF"), "from alias (abbreviation)");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x000A,
                                     decoder_from_name("LINE FEED"),
                                     "from alias (control)");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFu,
                                     decoder_from_name("not a real unicode name"),
                                     "miss -> 0xFFFFFFFF");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(age_properties) {
    // Distinct versions for distinct code points (catches "always 1.1" placeholder).
    const char *age_a = decoder_get_age(0x0041);
    const char *age_euro = decoder_get_age(0x20AC);
    const char *age_grin = decoder_get_age(0x1F600);
    DECODER_TEST_ASSERT_NOT_NULL(age_a, "Age of A should not be NULL");
    DECODER_TEST_ASSERT(strcmp(age_a, "1.1") == 0, "A is in 1.1");
    DECODER_TEST_ASSERT_NOT_NULL(age_euro, "Age of EURO SIGN should not be NULL");
    DECODER_TEST_ASSERT(strcmp(age_euro, "2.1") == 0, "EURO SIGN is in 2.1");
    DECODER_TEST_ASSERT_NOT_NULL(age_grin, "Age of GRINNING FACE should not be NULL");
    DECODER_TEST_ASSERT(strcmp(age_grin, "6.1") == 0, "GRINNING FACE is in 6.1");

    // Truly unassigned code point: U+0378 reserved gap in Greek.
    DECODER_TEST_ASSERT(decoder_get_age(0x0378) == NULL,
                        "Unassigned U+0378 should report NULL age");

    // Ordered version comparison.
    DECODER_TEST_ASSERT(decoder_is_in_version(0x0041, 1, 1), "A in 1.1");
    DECODER_TEST_ASSERT(decoder_is_in_version(0x0041, 17, 0), "A in 17.0");
    DECODER_TEST_ASSERT(!decoder_is_in_version(0x20AC, 2, 0), "EURO SIGN not in 2.0");
    DECODER_TEST_ASSERT(decoder_is_in_version(0x20AC, 2, 1), "EURO SIGN in 2.1");
    DECODER_TEST_ASSERT(!decoder_is_in_version(0x1F600, 6, 0), "GRINNING FACE not in 6.0");
    DECODER_TEST_ASSERT(!decoder_is_in_version(0x0378, 17, 0),
                        "Unassigned cp not in any version");
    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §10 Case Mapping (UAX #21)
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(simple_case_mapping) {
    DECODER_TEST_ASSERT_EQUAL_UINT32('A', decoder_to_upper('a'), "upper(a) = A");
    DECODER_TEST_ASSERT_EQUAL_UINT32('a', decoder_to_lower('A'), "lower(A) = a");
    DECODER_TEST_ASSERT_EQUAL_UINT32('A', decoder_to_title('a'), "title(a) = A");
    DECODER_TEST_ASSERT_EQUAL_UINT32('a', decoder_case_fold('A'), "fold(A) = a");
    // Non-cased character unchanged
    DECODER_TEST_ASSERT_EQUAL_UINT32('1', decoder_to_upper('1'), "upper(1) = 1");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(full_case_mapping) {
    uint32_t out[8];
    size_t n;

    n = decoder_to_upper_full('a', out, 8);
    DECODER_TEST_ASSERT(n >= 1, "full upper(a) should produce >= 1 char");
    DECODER_TEST_ASSERT_EQUAL_UINT32('A', out[0], "full upper(a) = A");

    n = decoder_to_lower_full('A', out, 8);
    DECODER_TEST_ASSERT(n >= 1, "full lower(A) should produce >= 1 char");
    DECODER_TEST_ASSERT_EQUAL_UINT32('a', out[0], "full lower(A) = a");

    n = decoder_to_title_full('a', out, 8);
    DECODER_TEST_ASSERT(n >= 1, "full title(a) should produce >= 1 char");

    n = decoder_case_fold_full('A', out, 8);
    DECODER_TEST_ASSERT(n >= 1, "full fold(A) should produce >= 1 char");

    n = decoder_to_upper_full(0x00DF, out, 1);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, n, "full upper(ß) should report insufficient capacity");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(string_case_mapping) {
    const uint32_t src[] = {'H', 'e', 'l', 'l', 'o'};
    const uint32_t expected_upper[] = {'H', 'E', 'L', 'L', 'O'};
    const uint32_t expected_lower[] = {'h', 'e', 'l', 'l', 'o'};
    const uint32_t ascii_fast_src[] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k',
                                       'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v',
                                       'w', 'x', 'y', 'z', '0', '1', '2', '3', '4', '5'};
    const uint32_t ascii_fast_expected[] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K',
                                            'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V',
                                            'W', 'X', 'Y', 'Z', '0', '1', '2', '3', '4', '5'};
    uint32_t dst[16];
    uint32_t ascii_fast_dst[32];
    size_t dlen = 0;

    int rc = decoder_string_to_upper(src, 5, dst, 16, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "string_to_upper should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, dlen, "Uppercase length should stay stable");
    DECODER_TEST_ASSERT(memcmp(dst, expected_upper, sizeof(expected_upper)) == 0,
                        "ASCII uppercase should match expected output");

    rc = decoder_string_to_lower(src, 5, dst, 16, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "string_to_lower should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, dlen, "Lowercase length should stay stable");
    DECODER_TEST_ASSERT(memcmp(dst, expected_lower, sizeof(expected_lower)) == 0,
                        "ASCII lowercase should match expected output");

    rc = decoder_string_to_lower((uint32_t[]){0x039F, 0x03A3}, 2, dst, 16, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "Greek lowercase should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, dlen, "Greek lowercase length should stay stable");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x03BF, dst[0], "ΟΣ should lowercase to ος");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x03C2, dst[1], "Final sigma should become ς");

    rc = decoder_string_to_upper(ascii_fast_src, 32, ascii_fast_dst, 32, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "ASCII fast-path uppercase should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(32, dlen, "Fast-path uppercase length should stay stable");
    DECODER_TEST_ASSERT(
        memcmp(ascii_fast_dst, ascii_fast_expected, sizeof(ascii_fast_expected)) == 0,
        "ASCII fast-path uppercase should preserve byte-for-byte expectations");

    rc = decoder_string_to_title(src, 5, dst, 16, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "string_to_title should succeed");

    rc = decoder_string_case_fold(src, 5, dst, 16, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "string_case_fold should succeed");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(locale_case_mapping) {
    decoder_locale_t locale = {
        .language = "tr", .country = NULL, .variant = NULL, .encoding = NULL};
    const uint32_t src[] = {'I'};
    uint32_t dst[8];
    size_t dlen = 0;

    int rc = decoder_string_to_lower_locale(src, 1, &locale, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "locale lower should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, dlen, "locale lower should preserve scalar count here");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0131, dst[0], "Turkish lower(I) should be dotless i");

    rc = decoder_string_to_upper_locale((uint32_t[]){0x0069}, 1, &locale, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "locale upper should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, dlen, "Turkish upper(i) should preserve scalar count");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0130, dst[0], "Turkish upper(i) should be dotted I");

    rc = decoder_string_to_upper_locale((uint32_t[]){0x00DF}, 1, &locale, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "locale upper should preserve full mappings");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, dlen, "Turkish upper(ß) should still expand");
    DECODER_TEST_ASSERT_EQUAL_UINT32('S', dst[0], "Turkish upper(ß) first scalar should be S");
    DECODER_TEST_ASSERT_EQUAL_UINT32('S', dst[1], "Turkish upper(ß) second scalar should be S");

    rc = decoder_string_case_fold_locale(src, 1, &locale, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "locale fold should succeed");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0131, dst[0], "Turkish fold(I) should be dotless i");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(utf8_case_mapping) {
    const uint8_t src[] = "Hello, ascii SIMD lane test 0123456789 abcdefghijklmnopqrstuvwxyz";
    const uint8_t expected_upper[] =
        "HELLO, ASCII SIMD LANE TEST 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const uint8_t expected_lower[] =
        "hello, ascii simd lane test 0123456789 abcdefghijklmnopqrstuvwxyz";
    uint8_t dst[96];
    size_t dlen = 0;
    size_t src_len = sizeof(src) - 1;

    int rc = decoder_utf8_to_upper(src, src_len, dst, sizeof(dst), &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf8_to_upper should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected_upper) - 1, dlen,
                                     "UTF-8 uppercase length should stay stable for ASCII");
    DECODER_TEST_ASSERT(memcmp(dst, expected_upper, sizeof(expected_upper) - 1) == 0,
                        "UTF-8 uppercase output should match expected ASCII transform");

    rc = decoder_utf8_to_lower(src, src_len, dst, sizeof(dst), &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf8_to_lower should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected_lower) - 1, dlen,
                                     "UTF-8 lowercase length should stay stable for ASCII");
    DECODER_TEST_ASSERT(memcmp(dst, expected_lower, sizeof(expected_lower) - 1) == 0,
                        "UTF-8 lowercase output should match expected ASCII transform");

    rc = decoder_utf8_case_fold(src, src_len, dst, sizeof(dst), &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf8_case_fold should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(sizeof(expected_lower) - 1, dlen,
                                     "UTF-8 casefold length should stay stable for ASCII");
    DECODER_TEST_ASSERT(memcmp(dst, expected_lower, sizeof(expected_lower) - 1) == 0,
                        "UTF-8 casefold output should match lowercase for ASCII");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(case_properties) {
    DECODER_TEST_ASSERT(decoder_is_cased('A'), "A is cased");
    DECODER_TEST_ASSERT(decoder_is_cased('a'), "a is cased");
    DECODER_TEST_ASSERT(!decoder_is_cased('0'), "0 is not cased");
    // U+0027 (APOSTROPHE) case-ignorable status depends on implementation
    (void)decoder_is_case_ignorable(0x0027);

    const uint32_t s1[] = {'A', 'B', 'C'};
    const uint32_t s2[] = {'a', 'b', 'c'};
    int cmp = decoder_case_compare(s1, 3, s2, 3);
    DECODER_TEST_ASSERT(cmp == 0, "ABC case-compare abc should be 0");
    DECODER_TEST_ASSERT(decoder_case_equal(s1, 3, s2, 3), "ABC case-equal abc should be true");

    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §11 Normalization (UAX #15)
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(normalization_nfc) {
    // é can be U+00E9 (precomposed) or U+0065 U+0301 (decomposed)
    const uint32_t decomposed[] = {0x0065, 0x0301};  // e + combining acute
    uint32_t dst[8];
    size_t dlen = 0;

    int rc = decoder_normalize(decomposed, 2, DECODER_NFC, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "NFC normalize should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, dlen, "NFC should compose to 1 char");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x00E9, dst[0], "Should compose to U+00E9");

    DECODER_TEST_ASSERT(decoder_is_normalized(dst, dlen, DECODER_NFC), "Result should be NFC");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(normalization_nfd) {
    const uint32_t composed[] = {0x00E9};  // é precomposed
    uint32_t dst[8];
    size_t dlen = 0;

    int rc = decoder_normalize(composed, 1, DECODER_NFD, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "NFD normalize should succeed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, dlen, "NFD should decompose to 2 chars");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0065, dst[0], "Base char = e");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0301, dst[1], "Combining accent");

    dlen = 1;
    rc = decoder_normalize(composed, 1, DECODER_NFD, dst, 1, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_ERROR_BUFFER_TOO_SMALL,
                        "NFD normalize should report small buffers");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, dlen, "NFD should report required output length");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(normalization_compat) {
    uint32_t dst[8];
    size_t dlen = 0;

    int rc = decoder_normalize((uint32_t[]){0x00E9}, 1, DECODER_NFKC, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "NFKC should succeed");

    rc = decoder_normalize((uint32_t[]){0x00E9}, 1, DECODER_NFKD, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "NFKD should succeed");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(normalization_queries) {
    decoder_quick_check_t qc = decoder_quick_check((uint32_t[]){'A', 'B'}, 2, DECODER_NFC);
    DECODER_TEST_ASSERT(qc == DECODER_YES, "ASCII should be QC=YES for NFC");

    const uint32_t s1[] = {0x00E9};          // é
    const uint32_t s2[] = {0x0065, 0x0301};  // e + ◌́
    int cmp = decoder_normalize_compare(s1, 1, s2, 2, DECODER_NFC);
    DECODER_TEST_ASSERT(cmp == 0, "NFC-compare: é == e+◌́");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(normalization_utf8) {
    const uint8_t src[] = {0xC3, 0xA9};  // é in UTF-8
    uint8_t dst[16];
    size_t dlen = 0;

    int rc = decoder_normalize_utf8(src, 2, DECODER_NFD, dst, 16, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "utf8 NFD should succeed");
    DECODER_TEST_ASSERT(dlen > 2, "NFD should expand");

    const uint8_t nfc_ascii[] = "ABC";
    DECODER_TEST_ASSERT(decoder_is_normalized_utf8(nfc_ascii, 3, DECODER_NFC),
                        "ASCII is NFC-normalized UTF-8");

    int original_threads = decoder_parallel_get_threads();
    const size_t repeat_count = 180000;
    const size_t input_len = repeat_count * 3;
    const size_t output_cap = repeat_count * 4;
    uint8_t *large_input = (uint8_t *)malloc(input_len);
    uint8_t *large_output = (uint8_t *)malloc(output_cap);
    size_t large_output_len = 0;

    DECODER_TEST_ASSERT_NOT_NULL(large_input, "large UTF-8 normalization input allocation");
    DECODER_TEST_ASSERT_NOT_NULL(large_output, "large UTF-8 normalization output allocation");

    if (large_input && large_output) {
        for (size_t i = 0; i < repeat_count; i++) {
            size_t offset = i * 3;
            large_input[offset] = 0x65;
            large_input[offset + 1] = 0xCC;
            large_input[offset + 2] = 0x81;
        }

        decoder_parallel_set_threads(4);
        rc = decoder_normalize_utf8(large_input, input_len, DECODER_NFC, large_output, output_cap,
                                    &large_output_len);
        DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "large utf8 NFC should succeed");
        DECODER_TEST_ASSERT_EQUAL_SIZE_T(repeat_count * 2, large_output_len,
                                         "large utf8 NFC should compose every pair");
        for (size_t i = 0; i < large_output_len; i += 2) {
            DECODER_TEST_ASSERT_EQUAL_UINT32(0xC3, large_output[i], "large utf8 NFC byte 0");
            DECODER_TEST_ASSERT_EQUAL_UINT32(0xA9, large_output[i + 1], "large utf8 NFC byte 1");
        }
    }

    decoder_parallel_set_threads(original_threads);
    free(large_input);
    free(large_output);

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(emoji_sequences) {
    const uint32_t seq[] = {0x1F468, 0x1F3FD, 0x200D, 0x2695, 0xFE0F};
    decoder_emoji_sequence_info_t info;

    int rc = decoder_next_emoji_sequence(seq, 5, 0, &info);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "ZWJ emoji sequence should parse");
    DECODER_TEST_ASSERT(info.type == DECODER_EMOJI_SEQ_ZWJ, "Sequence should be classified as ZWJ");
    DECODER_TEST_ASSERT(info.has_zwj, "ZWJ flag should be set");
    DECODER_TEST_ASSERT(info.has_variation_selector, "Variation selector should be consumed");
    DECODER_TEST_ASSERT(info.skin_tone == DECODER_SKIN_TONE_MEDIUM,
                        "Skin tone modifier should be preserved");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, info.length, "Whole sequence should be consumed");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, decoder_count_emoji(seq, 5),
                                     "ZWJ emoji sequence should count as one emoji");
    DECODER_TEST_ASSERT(decoder_next_emoji_sequence(seq, 5, 0, NULL) ==
                            DECODER_ERROR_INVALID_INPUT,
                        "emoji sequence parsing should reject NULL output");
    DECODER_TEST_ASSERT(!decoder_is_valid_flag_sequence(NULL, 2),
                        "NULL flag sequence input should be rejected");
    DECODER_TEST_ASSERT(!decoder_is_keycap_sequence(NULL, 2),
                        "NULL keycap sequence input should be rejected");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(combining_and_composition) {
    DECODER_TEST_ASSERT(decoder_is_combining(0x0301), "acute accent is combining");
    DECODER_TEST_ASSERT(decoder_is_combining(0x0903), "spacing marks count as combining");
    DECODER_TEST_ASSERT(!decoder_is_combining(0x0041), "A is not combining");

    uint8_t ccc = decoder_get_combining_class(0x0301);
    DECODER_TEST_ASSERT(ccc > 0, "acute accent should have non-zero CCC");
    DECODER_TEST_ASSERT(decoder_get_combining_class(0x0041) == 0, "CCC of A = 0");

    DECODER_TEST_ASSERT(decoder_can_compose(0x0065, 0x0301), "e + ◌́ can compose");
    DECODER_TEST_ASSERT(!decoder_can_compose(0x0308, 0x0301),
                        "composition exclusions should not be recomposed");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x00E9, decoder_compose(0x0065, 0x0301), "e + ◌́ = é");

    uint32_t out[8];
    size_t n = decoder_decompose(0x00E9, out, 8);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, n, "é decomposes to 2 chars");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0065, out[0], "é decomposition[0] = e");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0301, out[1], "é decomposition[1] = acute");

    n = decoder_decompose(0x0041, out, 8);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, n, "A has no canonical decomposition");

    n = decoder_decompose(0x00E9, out, 1);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, n, "too-small canonical decomposition buffer returns 0");

    n = decoder_decompose_compat(0xFB01, out, 8);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, n, "ﬁ compatibility decomposition returns 2 chars");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0066, out[0], "ﬁ decomposition[0] = f");
    DECODER_TEST_ASSERT_EQUAL_UINT32(0x0069, out[1], "ﬁ decomposition[1] = i");

    n = decoder_decompose_compat(0xFB01, out, 1);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, n,
                                     "too-small compatibility decomposition buffer returns 0");

    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §12 Script & Block (UAX #24)
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(script_detection) {
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_SCRIPT_LATIN, decoder_get_script(0x0041), "A = Latin");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_SCRIPT_ARABIC, decoder_get_script(0x0627),
                                     "U+0627 = Arabic");
    DECODER_TEST_ASSERT_EQUAL_UINT32(DECODER_SCRIPT_HAN, decoder_get_script(0x4E00),
                                     "U+4E00 = Han");

    const char *name = decoder_get_script_name(DECODER_SCRIPT_LATIN);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Latin script name should not be NULL");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(block_detection) {
    const char *block = decoder_get_block_name(0x0041);
    DECODER_TEST_ASSERT_NOT_NULL(block, "Block name of A should not be NULL");

    decoder_block_t b = decoder_get_block(0x0041);
    DECODER_TEST_ASSERT(b != DECODER_BLOCK_NO_BLOCK, "A should resolve to a concrete block");
    DECODER_TEST_ASSERT(decoder_is_in_block(0x0041, b), "A should be in its own block");

    uint32_t start = 0, end = 0;
    int rc = decoder_get_block_range(b, &start, &end);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "get_block_range should succeed");
    DECODER_TEST_ASSERT(0x0041 >= start && 0x0041 <= end, "A in block range");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(script_analysis) {
    const uint32_t text[] = {'H', 'e', 'l', 'l', 'o'};
    decoder_script_analysis_t analysis = {0};
    int rc = decoder_analyze_scripts(text, 5, &analysis);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "analyze_scripts should succeed");
    DECODER_TEST_ASSERT(analysis.count > 0, "Should find at least 1 script");
    decoder_script_analysis_free(&analysis);

    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §13 Segmentation (UAX #29)
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(grapheme_segmentation) {
    const uint32_t text[] = {'A', 'B', 'C'};
    // Exercise grapheme APIs — count may differ based on implementation
    size_t gc = decoder_count_graphemes(text, 3);
    DECODER_TEST_ASSERT(gc >= 1, "Should count at least 1 grapheme");
    size_t ng = decoder_next_grapheme(text, 3, 0);
    DECODER_TEST_ASSERT(ng > 0 && ng <= 3, "next_grapheme should advance");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, decoder_prev_grapheme(text, 3, 3),
                                     "prev_grapheme should return the previous boundary");
    (void)decoder_is_grapheme_boundary(text, 3, 1);

    size_t boundaries[8];
    size_t blen = 0;
    int rc = decoder_find_grapheme_boundaries(text, 3, boundaries, 8, &blen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "find_grapheme_boundaries should succeed");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(boundary_find_buffer_too_small) {
    const uint32_t text[] = {'A', 'B', 'C'};
    size_t boundaries[2] = {0};
    size_t blen = 0;

    int rc = decoder_find_grapheme_boundaries(text, 3, boundaries, 2, &blen);
    DECODER_TEST_ASSERT(rc == DECODER_ERROR_BUFFER_TOO_SMALL,
                        "find_grapheme_boundaries should report a small buffer");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(2, blen, "Should report the stored prefix length");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, boundaries[0], "First stored boundary should be 0");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, boundaries[1], "Second stored boundary should be 1");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(word_segmentation) {
    const uint32_t text[] = {'H', 'i', ' ', 'y', 'o'};
    size_t wc = decoder_count_words(text, 5);
    DECODER_TEST_ASSERT(wc >= 2, "Should find >= 2 word segments");

    size_t next = decoder_next_word(text, 5, 0);
    DECODER_TEST_ASSERT(next > 0 && next <= 5, "next_word should advance");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(3, decoder_prev_word(text, 5, 5),
                                     "prev_word should return the previous boundary");

    DECODER_TEST_ASSERT(decoder_is_word_boundary(text, 5, 0), "Position 0 is word boundary");

    size_t boundaries[8];
    size_t blen = 0;
    int rc = decoder_find_word_boundaries(text, 5, boundaries, 8, &blen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "find_word_boundaries should succeed");
    DECODER_TEST_ASSERT(blen >= 2, "Should return at least start and end boundaries");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(sentence_segmentation) {
    const uint32_t text[] = {'H', 'i', '.', ' ', 'B', 'y', 'e', '.'};
    size_t sc = decoder_count_sentences(text, 8);
    DECODER_TEST_ASSERT(sc >= 1, "Should find >= 1 sentence");

    size_t next = decoder_next_sentence(text, 8, 0);
    DECODER_TEST_ASSERT(next > 0 && next <= 8, "next_sentence should advance");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(4, decoder_prev_sentence(text, 8, 8),
                                     "prev_sentence should return the previous boundary");

    DECODER_TEST_ASSERT(decoder_is_sentence_boundary(text, 8, 0), "Position 0 is boundary");

    size_t boundaries[8];
    size_t blen = 0;
    int rc = decoder_find_sentence_boundaries(text, 8, boundaries, 8, &blen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "find_sentence_boundaries should succeed");
    DECODER_TEST_ASSERT(blen >= 2, "Should return at least start and end boundaries");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(grapheme_iterator) {
    const uint32_t text[] = {'A', 'B', 'C'};
    decoder_grapheme_iter_t it;
    decoder_grapheme_iter_init(&it, text, 3);

    decoder_segment_t seg;
    size_t count = 0;
    while (decoder_grapheme_iter_next(&it, &seg)) {
        count++;
        DECODER_TEST_ASSERT(seg.end > seg.start, "Segment should have nonzero span");
    }
    DECODER_TEST_ASSERT(count >= 1, "Iterator should yield segments");

    decoder_grapheme_iter_reset(&it);
    DECODER_TEST_ASSERT(decoder_grapheme_iter_next(&it, &seg), "After reset, should yield again");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(word_iterator) {
    const uint32_t text[] = {'H', 'i', ' ', 'y', 'o'};
    decoder_word_iter_t it;
    decoder_word_iter_init(&it, text, 5);

    decoder_segment_t seg;
    size_t count = 0;
    while (decoder_word_iter_next(&it, &seg))
        count++;
    DECODER_TEST_ASSERT(count >= 2, "Word iterator should yield >= 2 segments");

    decoder_word_iter_reset(&it);
    DECODER_TEST_ASSERT(decoder_word_iter_next(&it, &seg), "After reset, should yield again");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(sentence_iterator) {
    const uint32_t text[] = {'H', 'i', '.', ' ', 'B', 'y', 'e', '.'};
    decoder_sentence_iter_t it;
    decoder_sentence_iter_init(&it, text, 8);

    decoder_segment_t seg;
    size_t count = 0;
    while (decoder_sentence_iter_next(&it, &seg))
        count++;
    DECODER_TEST_ASSERT(count >= 1, "Sentence iterator should yield >= 1 segments");

    decoder_sentence_iter_reset(&it);
    DECODER_TEST_ASSERT(decoder_sentence_iter_next(&it, &seg), "After reset, yields again");

    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §14 Security (UTS #39)
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(identifier_properties) {
    DECODER_TEST_ASSERT(decoder_is_identifier_start('A'), "A is id_start");
    DECODER_TEST_ASSERT(!decoder_is_identifier_start('0'), "0 is not id_start");
    DECODER_TEST_ASSERT(decoder_is_identifier_continue('0'), "0 is id_continue");
    DECODER_TEST_ASSERT(decoder_is_identifier_continue('A'), "A is id_continue");

    const uint32_t valid_id[] = {'f', 'o', 'o', '1'};
    DECODER_TEST_ASSERT(decoder_is_valid_identifier(valid_id, 4), "foo1 is valid identifier");

    const uint32_t bad_id[] = {'0', 'f'};
    DECODER_TEST_ASSERT(!decoder_is_valid_identifier(bad_id, 2), "0f is not valid identifier");

    DECODER_TEST_ASSERT(decoder_is_pattern_syntax('+'), "+ is pattern syntax");
    DECODER_TEST_ASSERT(!decoder_is_pattern_syntax('A'), "A is not pattern syntax");
    // Pattern whitespace: U+0020 (space)
    DECODER_TEST_ASSERT(!decoder_is_pattern_whitespace('A'), "A is not pattern whitespace");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(confusables) {
    // Latin A vs Cyrillic А (U+0410) — classic confusable pair
    DECODER_TEST_ASSERT(decoder_is_confusable(0x0041, 0x0410), "Latin A ~ Cyrillic А");

    decoder_confusable_type_t ct = decoder_get_confusable_type(0x0041, 0x0410);
    DECODER_TEST_ASSERT(ct != DECODER_CONFUSABLE_NONE, "Should be some confusable type");

    const uint32_t s1[] = {'A'};
    const uint32_t s2[] = {0x0410};
    int rc = decoder_check_confusables(s1, 1, s2, 1);
    DECODER_TEST_ASSERT(rc != 0, "Strings with confusables should be detected");

    decoder_security_options_t opts = {.check_single_script_confusables = true,
                                       .check_mixed_script_confusables = true,
                                       .strict_mode = false};
    rc = decoder_check_confusables_with_options(s1, 1, s2, 1, &opts);
    DECODER_TEST_ASSERT(rc != 0, "check_confusables_with_options should detect");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(skeleton) {
    const uint32_t src[] = {0x0410};  // Cyrillic A
    uint32_t dst[16];
    size_t dlen = 0;
    int rc = decoder_get_skeleton(src, 1, dst, 16, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "get_skeleton should succeed");
    DECODER_TEST_ASSERT(dlen >= 1, "Skeleton should have >= 1 char");

    const uint32_t src2[] = {0x0410, 0x0430};
    uint32_t tiny[1];
    size_t tiny_len = 0;
    rc = decoder_get_skeleton(src2, 2, tiny, 1, &tiny_len);
    DECODER_TEST_ASSERT(rc == DECODER_ERROR_BUFFER_TOO_SMALL,
                        "get_skeleton should report insufficient output capacity");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(spoofing_detection) {
    const uint32_t safe[] = {'H', 'e', 'l', 'l', 'o'};
    // Pure Latin should not be suspicious
    bool susp = decoder_is_suspicious(safe, 5);
    // Just exercise the API — result depends on implementation
    (void)susp;

    bool spoof = decoder_is_spoofable(safe, 5);
    (void)spoof;

    bool high = decoder_is_highly_spoofable(safe, 5);
    (void)high;

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(restricted_identifiers) {
    // Exercise restricted identifier APIs — semantics differ from standard ID
    (void)decoder_is_restricted_identifier_start('A');
    (void)decoder_is_restricted_identifier_continue('0');

    const uint32_t safe[] = {'f', 'o', 'o'};
    bool has_restricted = decoder_has_restricted_characters(safe, 3);
    DECODER_TEST_ASSERT(!has_restricted, "Pure ASCII should not have restricted chars");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(well_formed_sanitize) {
    const uint32_t valid[] = {'H', 'i', '!'};
    DECODER_TEST_ASSERT(decoder_is_well_formed(valid, 3), "Hi! should be well-formed");

    const uint32_t bad[] = {'H', 0xD800, '!'};  // Contains surrogate
    DECODER_TEST_ASSERT(!decoder_is_well_formed(bad, 3), "Surrogate should not be well-formed");

    uint32_t dst[8];
    size_t dlen = 0, errs = 0;
    int rc = decoder_sanitize(bad, 3, dst, 8, &dlen, &errs);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "sanitize should succeed");
    DECODER_TEST_ASSERT(errs > 0, "Should have removed errors");

    const uint32_t safe[] = {'O', 'K'};
    uint32_t tiny[1] = {0};
    size_t tiny_len = 0;
    rc = decoder_sanitize(safe, 2, tiny, 1, &tiny_len, NULL);
    DECODER_TEST_ASSERT(rc == DECODER_ERROR_BUFFER_TOO_SMALL,
                        "sanitize should report insufficient output capacity");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, tiny_len, "sanitize should report written prefix length");
    DECODER_TEST_ASSERT_EQUAL_UINT32('O', tiny[0], "sanitize should preserve the written prefix");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(homoglyphs) {
    decoder_homoglyph_result_t result = {0};
    int rc = decoder_find_homoglyphs(0x0041, &result);  // Latin A
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "find_homoglyphs should succeed");
    // May or may not find homoglyphs depending on data
    decoder_homoglyph_result_free(&result);

    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// §15 Parallel Processing
// ─────────────────────────────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(parallel_api) {
    int original = decoder_parallel_get_threads();
    DECODER_TEST_ASSERT(original > 0, "Default threads > 0");

    decoder_parallel_set_threads(4);
    DECODER_TEST_ASSERT_EQUAL(4, decoder_parallel_get_threads(), "Threads should be 4");

    const uint32_t src[] = {'H', 'e', 'l', 'l', 'o'};
    uint32_t dst[8];

    decoder_parallel_to_upper(src, 5, dst);
    DECODER_TEST_ASSERT_EQUAL_UINT32('H', dst[0], "parallel upper H");
    DECODER_TEST_ASSERT_EQUAL_UINT32('E', dst[1], "parallel upper e→E");

    decoder_parallel_to_lower(src, 5, dst);
    DECODER_TEST_ASSERT_EQUAL_UINT32('h', dst[0], "parallel lower H→h");

    size_t dlen = 0;
    int rc = decoder_parallel_normalize_nfc(src, 5, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "parallel NFC should succeed");

    rc = decoder_parallel_normalize_nfd(src, 5, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "parallel NFD should succeed");

    rc = decoder_parallel_get_skeleton(src, 5, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "parallel skeleton should succeed");

    dlen = 99;
    rc = decoder_parallel_normalize_nfc(src, 0, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "parallel NFC should accept empty input");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, dlen, "parallel NFC empty output length");

    dlen = 99;
    rc = decoder_parallel_get_skeleton(src, 0, dst, 8, &dlen);
    DECODER_TEST_ASSERT(rc == DECODER_SUCCESS, "parallel skeleton should accept empty input");
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, dlen, "parallel skeleton empty output length");

    // Restore original thread count
    decoder_parallel_set_threads(original);

    DECODER_TEST_RETURN_PASS();
}

static void parallel_for_worker(size_t start, size_t end, void *ctx) {
    int *counter = (int *)ctx;
    for (size_t i = start; i < end; i++) {
        (*counter)++;
    }
}

DECODER_TEST_IMPLEMENT(parallel_for) {
    int counter = 0;
    decoder_parallel_for(10, parallel_for_worker, &counter);
    // Just verify it doesn't crash
    DECODER_TEST_RETURN_PASS();
}

// ─────────────────────────────────────────────────────────────────────────────
// Main: Register all tests
// ─────────────────────────────────────────────────────────────────────────────

static void register_all(void) {
    suite = DECODER_TEST_SUITE_INIT("Public API Coverage",
                                      "Tests every function in unicode.h §4–§15");

    // §4 Init
    DECODER_TEST_REGISTER(suite, "init_cleanup", "§4 Init/cleanup/version/error",
                          test_init_cleanup);
    DECODER_TEST_REGISTER(suite, "compile_time_constants", "§4 Compile-time constants",
                          test_compile_time_constants);

    // §6 UTF-8
    DECODER_TEST_REGISTER(suite, "utf8_validation", "§6 UTF-8 validation", test_utf8_validation);
    DECODER_TEST_REGISTER(suite, "utf8_length_counting", "§6 UTF-8 length/char_count",
                          test_utf8_length_counting);
    DECODER_TEST_REGISTER(suite, "utf8_utf32_roundtrip", "§6 UTF-8 ↔ UTF-32",
                          test_utf8_utf32_roundtrip);
    DECODER_TEST_REGISTER(suite, "utf8_utf16_roundtrip", "§6 UTF-8 ↔ UTF-16",
                          test_utf8_utf16_roundtrip);

    // §7–§8 UTF-16/32
    DECODER_TEST_REGISTER(suite, "utf16_validation", "§7 UTF-16 validation + roundtrip",
                          test_utf16_validation);
    DECODER_TEST_REGISTER(suite, "utf32_validation", "§8 UTF-32 validation", test_utf32_validation);

    // §9 Properties
    DECODER_TEST_REGISTER(suite, "basic_properties", "§9 is_valid/assigned/surrogate/...",
                          test_basic_properties);
    DECODER_TEST_REGISTER(suite, "category_properties", "§9 Category + type predicates",
                          test_category_properties);
    DECODER_TEST_REGISTER(suite, "numeric_properties", "§9 Numeric value/digit",
                          test_numeric_properties);
    DECODER_TEST_REGISTER(suite, "name_properties", "§9 get_name/from_name", test_name_properties);
    DECODER_TEST_REGISTER(suite, "age_properties", "§9 Age/version", test_age_properties);

    // §10 Case Mapping
    DECODER_TEST_REGISTER(suite, "simple_case_mapping", "§10 Simple 1:1 case",
                          test_simple_case_mapping);
    DECODER_TEST_REGISTER(suite, "full_case_mapping", "§10 Full 1:many case",
                          test_full_case_mapping);
    DECODER_TEST_REGISTER(suite, "string_case_mapping", "§10 String case ops",
                          test_string_case_mapping);
    DECODER_TEST_REGISTER(suite, "locale_case_mapping", "§10 Locale-sensitive case",
                          test_locale_case_mapping);
    DECODER_TEST_REGISTER(suite, "utf8_case_mapping", "§10 UTF-8 native case",
                          test_utf8_case_mapping);
    DECODER_TEST_REGISTER(suite, "case_properties", "§10 is_cased/case_compare",
                          test_case_properties);

    // §11 Normalization
    DECODER_TEST_REGISTER(suite, "normalization_nfc", "§11 NFC", test_normalization_nfc);
    DECODER_TEST_REGISTER(suite, "normalization_nfd", "§11 NFD", test_normalization_nfd);
    DECODER_TEST_REGISTER(suite, "normalization_compat", "§11 NFKC/NFKD",
                          test_normalization_compat);
    DECODER_TEST_REGISTER(suite, "normalization_queries", "§11 quick_check/compare",
                          test_normalization_queries);
    DECODER_TEST_REGISTER(suite, "normalization_utf8", "§11 UTF-8 native normalization",
                          test_normalization_utf8);
    DECODER_TEST_REGISTER(suite, "combining_composition", "§11 Combining/compose/decompose",
                          test_combining_and_composition);
    DECODER_TEST_REGISTER(suite, "emoji_sequences", "Emoji sequence parsing", test_emoji_sequences);

    // §12 Script & Block
    DECODER_TEST_REGISTER(suite, "script_detection", "§12 Script detection", test_script_detection);
    DECODER_TEST_REGISTER(suite, "block_detection", "§12 Block detection", test_block_detection);
    DECODER_TEST_REGISTER(suite, "script_analysis", "§12 Script analysis", test_script_analysis);

    // §13 Segmentation
    DECODER_TEST_REGISTER(suite, "grapheme_segmentation", "§13 Grapheme stateless",
                          test_grapheme_segmentation);
    DECODER_TEST_REGISTER(suite, "boundary_find_buffer_too_small", "§13 Boundary buffer handling",
                          test_boundary_find_buffer_too_small);
    DECODER_TEST_REGISTER(suite, "word_segmentation", "§13 Word stateless", test_word_segmentation);
    DECODER_TEST_REGISTER(suite, "sentence_segmentation", "§13 Sentence stateless",
                          test_sentence_segmentation);
    DECODER_TEST_REGISTER(suite, "grapheme_iterator", "§13 Grapheme iterator",
                          test_grapheme_iterator);
    DECODER_TEST_REGISTER(suite, "word_iterator", "§13 Word iterator", test_word_iterator);
    DECODER_TEST_REGISTER(suite, "sentence_iterator", "§13 Sentence iterator",
                          test_sentence_iterator);

    // §14 Security
    DECODER_TEST_REGISTER(suite, "identifier_properties", "§14 Identifier predicates",
                          test_identifier_properties);
    DECODER_TEST_REGISTER(suite, "confusables", "§14 Confusable detection", test_confusables);
    DECODER_TEST_REGISTER(suite, "skeleton", "§14 Skeleton mapping", test_skeleton);
    DECODER_TEST_REGISTER(suite, "spoofing_detection", "§14 Spoofing checks",
                          test_spoofing_detection);
    DECODER_TEST_REGISTER(suite, "restricted_identifiers", "§14 Restricted identifiers",
                          test_restricted_identifiers);
    DECODER_TEST_REGISTER(suite, "well_formed_sanitize", "§14 Well-formed/sanitize",
                          test_well_formed_sanitize);
    DECODER_TEST_REGISTER(suite, "homoglyphs", "§14 Homoglyph lookup", test_homoglyphs);

    // §15 Parallel
    DECODER_TEST_REGISTER(suite, "parallel_api", "§15 Parallel case/normalize/skeleton",
                          test_parallel_api);
    DECODER_TEST_REGISTER(suite, "parallel_for", "§15 parallel_for smoke test", test_parallel_for);
}

int main(void) {
    decoder_init();
    decoder_test_init();
    register_all();
    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();
    decoder_cleanup();
    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
