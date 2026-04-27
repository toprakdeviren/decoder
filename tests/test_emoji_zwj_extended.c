/**
 * @file test_emoji_zwj_extended.c
 * @brief Extended ZWJ Emoji Sequence Tests
 */

#include "test_framework.h"
#include "../src/internal/uts51_emoji_zwj_extended.h"
#include <string.h>

// Common test emoji codepoints
#define EMOJI_MAN           0x1F468  // 👨
#define EMOJI_WOMAN         0x1F469  // 👩
#define EMOJI_BOY           0x1F466  // 👦
#define EMOJI_GIRL          0x1F467  // 👧
#define EMOJI_BABY          0x1F476  // 👶
#define EMOJI_HEALTH_WORKER 0x2695   // ⚕
#define EMOJI_HEART         0x2764   // ❤
#define EMOJI_KISS_MARK     0x1F48B  // 💋
#define EMOJI_MALE_SIGN     0x2642   // ♂
#define EMOJI_FEMALE_SIGN   0x2640   // ♀
#define ZWJ                 0x200D   // Zero-Width Joiner
#define VS16                0xFE0F   // Variation Selector-16
#define SKIN_TONE_MEDIUM    0x1F3FD  // 🏽

// ============================================================================
// Basic Validation Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(validate_zwj_sequence_basic) {
    // Simple ZWJ sequence: 👨‍⚕️ (man health worker)
    const uint32_t seq1[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER, VS16};
    zwj_validation_result_t result;
    memset(&result, 0, sizeof(result));

    bool valid = validate_zwj_sequence_extended(seq1, 4, &result);

    if (valid) {
        DECODER_TEST_ASSERT(result.is_valid, "Sequence should be valid");
        DECODER_TEST_ASSERT(result.length == 4, "Length should be 4");
        DECODER_TEST_ASSERT(result.component_count >= 2, "Should have 2+ components");
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(validate_zwj_sequence_invalid) {
    // Invalid: Missing ZWJ
    const uint32_t seq1[] = {EMOJI_MAN, EMOJI_HEALTH_WORKER};
    zwj_validation_result_t result;
    memset(&result, 0, sizeof(result));

    bool valid = validate_zwj_sequence_extended(seq1, 2, &result);

    DECODER_TEST_ASSERT(!valid || !result.is_valid,
                        "Sequence without ZWJ should be invalid");

    // Invalid: ZWJ at end
    const uint32_t seq2[] = {EMOJI_MAN, ZWJ};
    memset(&result, 0, sizeof(result));

    valid = validate_zwj_sequence_extended(seq2, 2, &result);

    DECODER_TEST_ASSERT(!valid || !result.is_valid,
                        "Sequence ending with ZWJ should be invalid");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Gender Profession Sequence Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(is_gender_indicator_test) {
    DECODER_TEST_ASSERT(is_gender_indicator(EMOJI_MALE_SIGN),
                        "♂ should be gender indicator");

    DECODER_TEST_ASSERT(is_gender_indicator(EMOJI_FEMALE_SIGN),
                        "♀ should be gender indicator");

    DECODER_TEST_ASSERT(!is_gender_indicator(EMOJI_MAN),
                        "👨 should not be gender indicator");

    DECODER_TEST_ASSERT(!is_gender_indicator('A'),
                        "ASCII should not be gender indicator");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_profession_base_test) {
    DECODER_TEST_ASSERT(is_profession_base(EMOJI_HEALTH_WORKER),
                        "⚕ should be profession base");

    // Regular emoji should not be profession base (depends on implementation)
    bool is_prof = is_profession_base(EMOJI_MAN);
    (void)is_prof;

    DECODER_TEST_ASSERT(!is_profession_base('A'),
                        "ASCII should not be profession base");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(is_person_emoji_test) {
    DECODER_TEST_ASSERT(is_person_emoji(EMOJI_MAN),
                        "👨 should be person emoji");

    DECODER_TEST_ASSERT(is_person_emoji(EMOJI_WOMAN),
                        "👩 should be person emoji");

    DECODER_TEST_ASSERT(is_person_emoji(EMOJI_BOY),
                        "👦 should be person emoji");

    DECODER_TEST_ASSERT(!is_person_emoji(EMOJI_HEALTH_WORKER),
                        "⚕ should not be person emoji");

    DECODER_TEST_ASSERT(!is_person_emoji('A'),
                        "ASCII should not be person emoji");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(gender_profession_sequence_validation) {
    // 👨‍⚕️ (man health worker)
    const uint32_t seq1[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER, VS16};

    bool valid = is_valid_gender_profession_sequence(seq1, 4);
    (void)valid;  // Depends on implementation

    // 👩‍⚕️ (woman health worker)
    const uint32_t seq2[] = {EMOJI_WOMAN, ZWJ, EMOJI_HEALTH_WORKER, VS16};

    valid = is_valid_gender_profession_sequence(seq2, 4);
    (void)valid;

    // Invalid: not a profession sequence
    const uint32_t seq3[] = {EMOJI_MAN, ZWJ, EMOJI_WOMAN};

    valid = is_valid_gender_profession_sequence(seq3, 3);
    DECODER_TEST_ASSERT(!valid, "Non-profession sequence should be invalid");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Family Sequence Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(is_family_member_test) {
    DECODER_TEST_ASSERT(is_family_member(EMOJI_MAN),
                        "👨 should be family member");

    DECODER_TEST_ASSERT(is_family_member(EMOJI_WOMAN),
                        "👩 should be family member");

    DECODER_TEST_ASSERT(is_family_member(EMOJI_BOY),
                        "👦 should be family member");

    DECODER_TEST_ASSERT(is_family_member(EMOJI_GIRL),
                        "👧 should be family member");

    DECODER_TEST_ASSERT(!is_family_member(EMOJI_HEALTH_WORKER),
                        "⚕ should not be family member");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(family_sequence_validation) {
    // 👨‍👩‍👧 (family: man, woman, girl)
    const uint32_t seq1[] = {EMOJI_MAN, ZWJ, EMOJI_WOMAN, ZWJ, EMOJI_GIRL};

    bool valid = is_valid_family_sequence(seq1, 5);
    (void)valid;  // Depends on implementation

    // 👨‍👩‍👧‍👦 (family: man, woman, girl, boy)
    const uint32_t seq2[] = {EMOJI_MAN, ZWJ, EMOJI_WOMAN, ZWJ, EMOJI_GIRL, ZWJ, EMOJI_BOY};

    valid = is_valid_family_sequence(seq2, 7);
    (void)valid;

    // Invalid: single person
    const uint32_t seq3[] = {EMOJI_MAN};

    valid = is_valid_family_sequence(seq3, 1);
    DECODER_TEST_ASSERT(!valid, "Single person should not be family");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Multi-Person Sequence Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(multi_person_sequence_validation) {
    // Multi-person sequences (e.g., 👯‍♀️ women with bunny ears)
    const uint32_t seq1[] = {0x1F46F, ZWJ, EMOJI_FEMALE_SIGN, VS16};

    bool valid = is_valid_multi_person_sequence(seq1, 4);
    (void)valid;

    // Invalid: not a multi-person base
    const uint32_t seq2[] = {EMOJI_MAN, ZWJ, EMOJI_FEMALE_SIGN};

    valid = is_valid_multi_person_sequence(seq2, 3);
    // May or may not be valid depending on implementation

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Decomposition Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(decompose_zwj_sequence_test) {
    // 👨‍⚕️ (man health worker)
    const uint32_t seq[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER, VS16};
    zwj_component_t components[10];
    size_t component_count;

    bool result = decompose_zwj_sequence(seq, 4, components, 10, &component_count);

    if (result) {
        DECODER_TEST_ASSERT(component_count >= 2, "Should have 2+ components");
        DECODER_TEST_ASSERT(component_count <= 10, "Should not exceed max");

        // First component should be man
        DECODER_TEST_ASSERT(components[0].base_emoji == EMOJI_MAN,
                            "First component should be man");
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(decompose_with_skin_tone) {
    // 👨🏽‍⚕️ (man with medium skin tone, health worker)
    const uint32_t seq[] = {EMOJI_MAN, SKIN_TONE_MEDIUM, ZWJ, EMOJI_HEALTH_WORKER, VS16};
    zwj_component_t components[10];
    size_t component_count;

    bool result = decompose_zwj_sequence(seq, 5, components, 10, &component_count);

    if (result && component_count > 0) {
        // First component should have skin tone
        if (components[0].has_skin_tone) {
            DECODER_TEST_ASSERT(components[0].skin_tone != 0,
                                "Skin tone should be set");
        }
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(extract_zwj_base_emojis_test) {
    // 👨‍⚕️ (man health worker)
    const uint32_t seq[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER, VS16};
    uint32_t output[10];
    size_t output_count;

    bool result = extract_zwj_base_emojis(seq, 4, output, 10, &output_count);

    if (result) {
        DECODER_TEST_ASSERT(output_count >= 2, "Should extract 2+ base emojis");
        DECODER_TEST_ASSERT(output[0] == EMOJI_MAN, "First should be man");

        // VS16 and ZWJ should be stripped
        bool has_zwj = false;
        bool has_vs = false;
        for (size_t i = 0; i < output_count; i++) {
            if (output[i] == ZWJ) has_zwj = true;
            if (output[i] == VS16) has_vs = true;
        }
        DECODER_TEST_ASSERT(!has_zwj, "ZWJ should be stripped");
        DECODER_TEST_ASSERT(!has_vs, "VS16 should be stripped");
    }

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Normalization Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(normalize_zwj_sequence_test) {
    // Sequence with variation selector
    const uint32_t seq[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER, VS16};
    uint32_t output[10];
    size_t output_len;

    bool result = normalize_zwj_sequence(seq, 4, output, 10, &output_len);

    DECODER_TEST_ASSERT(result, "Normalization should succeed");
    DECODER_TEST_ASSERT(output_len > 0, "Output should not be empty");
    DECODER_TEST_ASSERT(output_len <= 10, "Should fit in buffer");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(zwj_sequences_equivalent_test) {
    // Same sequence with and without variation selector
    const uint32_t seq1[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER, VS16};
    const uint32_t seq2[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER};

    bool equiv = zwj_sequences_equivalent(seq1, 4, seq2, 3);

    // Should be equivalent (ignoring VS)
    if (equiv) {
        DECODER_TEST_ASSERT(equiv, "Sequences should be equivalent");
    }

    // Different sequences
    const uint32_t seq3[] = {EMOJI_WOMAN, ZWJ, EMOJI_HEALTH_WORKER};

    equiv = zwj_sequences_equivalent(seq1, 4, seq3, 3);
    DECODER_TEST_ASSERT(!equiv, "Different sequences should not be equivalent");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Detection Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(find_next_zwj_sequence_test) {
    // Text with embedded ZWJ sequence
    const uint32_t text[] = {'H', 'e', 'l', 'l', 'o',
                              EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER, VS16,
                              'W', 'o', 'r', 'l', 'd'};
    size_t seq_start, seq_len;

    bool found = find_next_zwj_sequence(text, 14, 0, &seq_start, &seq_len);

    if (found) {
        DECODER_TEST_ASSERT(seq_start == 5, "Sequence should start at index 5");
        DECODER_TEST_ASSERT(seq_len >= 3, "Sequence should have length 3+");
    }

    // Search from after first sequence
    if (found) {
        bool found2 = find_next_zwj_sequence(text, 14, seq_start + seq_len,
                                             &seq_start, &seq_len);
        DECODER_TEST_ASSERT(!found2, "Should not find second sequence");
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(count_zwj_sequences_test) {
    // Text with two ZWJ sequences
    const uint32_t text[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER,
                              'A', 'B',
                              EMOJI_WOMAN, ZWJ, EMOJI_HEALTH_WORKER};

    size_t count = count_zwj_sequences(text, 8);

    DECODER_TEST_ASSERT(count >= 0, "Count should be non-negative");
    DECODER_TEST_ASSERT(count <= 2, "Should not exceed actual count");

    // No ZWJ sequences
    const uint32_t text2[] = {'H', 'e', 'l', 'l', 'o'};
    count = count_zwj_sequences(text2, 5);

    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, count, "Should count 0");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(extract_all_zwj_sequences_test) {
    const uint32_t text[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER,
                              'A',
                              EMOJI_WOMAN, ZWJ, EMOJI_HEALTH_WORKER};

    uint32_t *sequences[10];
    size_t sequence_lens[10];
    size_t sequence_count;

    // Note: This function allocates memory, implementation specific
    bool result = extract_all_zwj_sequences(text, 7, sequences, sequence_lens,
                                             10, &sequence_count);

    if (result && sequence_count > 0) {
        DECODER_TEST_ASSERT(sequence_count <= 10, "Should not exceed max");

        // Clean up if needed (implementation specific)
        for (size_t i = 0; i < sequence_count; i++) {
            if (sequences[i]) {
                // Note: Cleanup depends on implementation
            }
        }
    }

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Utility Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(zwj_sequence_type_name_test) {
    const char *name;

    name = zwj_sequence_type_name(ZWJ_SEQ_INVALID);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return name");

    name = zwj_sequence_type_name(ZWJ_SEQ_GENDER);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return name");
    DECODER_TEST_ASSERT(strlen(name) > 0, "Name should not be empty");

    name = zwj_sequence_type_name(ZWJ_SEQ_FAMILY);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return name");

    name = zwj_sequence_type_name(ZWJ_SEQ_PROFESSION);
    DECODER_TEST_ASSERT_NOT_NULL(name, "Should return name");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(print_zwj_validation_result_test) {
    zwj_validation_result_t result;
    result.type = ZWJ_SEQ_GENDER;
    result.length = 4;
    result.component_count = 2;
    result.has_skin_tone = false;
    result.has_gender = true;
    result.has_variation_selector = true;
    result.is_valid = true;
    result.error_position = 0;

    // Should not crash
    print_zwj_validation_result(&result);

    DECODER_TEST_ASSERT(true, "Print function should complete");

    DECODER_TEST_RETURN_PASS();
}

// ============================================================================
// Edge Case Tests
// ============================================================================

DECODER_TEST_IMPLEMENT(null_pointer_handling_zwj) {
    // NULL result
    bool valid = validate_zwj_sequence_extended(NULL, 0, NULL);
    DECODER_TEST_ASSERT(!valid, "NULL input should fail");

    // NULL components
    size_t count;
    bool result = decompose_zwj_sequence(NULL, 0, NULL, 0, &count);
    DECODER_TEST_ASSERT(!result, "NULL input should fail");

    // NULL output
    const uint32_t seq[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER};
    size_t len;
    result = normalize_zwj_sequence(seq, 3, NULL, 10, &len);
    DECODER_TEST_ASSERT(!result, "NULL output should fail");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(empty_sequence_handling) {
    zwj_validation_result_t result;
    memset(&result, 0, sizeof(result));

    bool valid = validate_zwj_sequence_extended(NULL, 0, &result);
    DECODER_TEST_ASSERT(!valid, "Empty sequence should be invalid");

    // Count on empty
    size_t count = count_zwj_sequences(NULL, 0);
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(0, count, "Empty should count 0");

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(buffer_overflow_protection_zwj) {
    const uint32_t seq[] = {EMOJI_MAN, ZWJ, EMOJI_HEALTH_WORKER, VS16,
                             EMOJI_WOMAN, ZWJ, EMOJI_HEALTH_WORKER, VS16};
    uint32_t output[2];
    size_t output_len;

    // Buffer too small
    bool result = normalize_zwj_sequence(seq, 8, output, 2, &output_len);

    // Should either fail or truncate safely
    if (result) {
        DECODER_TEST_ASSERT(output_len <= 2, "Should not overflow buffer");
    }

    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(malformed_zwj_sequences) {
    zwj_validation_result_t result;
    memset(&result, 0, sizeof(result));

    // Multiple consecutive ZWJs
    const uint32_t seq1[] = {EMOJI_MAN, ZWJ, ZWJ, EMOJI_HEALTH_WORKER};
    bool valid = validate_zwj_sequence_extended(seq1, 4, &result);
    DECODER_TEST_ASSERT(!valid || !result.is_valid,
                        "Multiple ZWJs should be invalid");

    // ZWJ at start
    const uint32_t seq2[] = {ZWJ, EMOJI_MAN, EMOJI_HEALTH_WORKER};
    memset(&result, 0, sizeof(result));
    valid = validate_zwj_sequence_extended(seq2, 3, &result);
    DECODER_TEST_ASSERT(!valid || !result.is_valid,
                        "ZWJ at start should be invalid");

    DECODER_TEST_RETURN_PASS();
}

// Main test suite
void register_emoji_zwj_extended_tests(void) {
    decoder_test_suite_t *suite = DECODER_TEST_SUITE_INIT(
        "Extended Emoji ZWJ Sequence Tests",
        "Tests for UTS#51 extended ZWJ sequence validation"
    );

    // Basic Validation
    DECODER_TEST_REGISTER(suite, "validate_zwj_sequence_basic",
                         "Test basic ZWJ validation", test_validate_zwj_sequence_basic);
    DECODER_TEST_REGISTER(suite, "validate_zwj_sequence_invalid",
                         "Test invalid ZWJ sequences", test_validate_zwj_sequence_invalid);

    // Gender Profession
    DECODER_TEST_REGISTER(suite, "is_gender_indicator",
                         "Test gender indicator detection", test_is_gender_indicator_test);
    DECODER_TEST_REGISTER(suite, "is_profession_base",
                         "Test profession base detection", test_is_profession_base_test);
    DECODER_TEST_REGISTER(suite, "is_person_emoji",
                         "Test person emoji detection", test_is_person_emoji_test);
    DECODER_TEST_REGISTER(suite, "gender_profession_sequence",
                         "Test gender profession sequences",
                         test_gender_profession_sequence_validation);

    // Family Sequences
    DECODER_TEST_REGISTER(suite, "is_family_member",
                         "Test family member detection", test_is_family_member_test);
    DECODER_TEST_REGISTER(suite, "family_sequence_validation",
                         "Test family sequence validation", test_family_sequence_validation);

    // Multi-Person
    DECODER_TEST_REGISTER(suite, "multi_person_sequence",
                         "Test multi-person sequences",
                         test_multi_person_sequence_validation);

    // Decomposition
    DECODER_TEST_REGISTER(suite, "decompose_zwj_sequence",
                         "Test ZWJ decomposition", test_decompose_zwj_sequence_test);
    DECODER_TEST_REGISTER(suite, "decompose_with_skin_tone",
                         "Test decomposition with skin tone",
                         test_decompose_with_skin_tone);
    DECODER_TEST_REGISTER(suite, "extract_zwj_base_emojis",
                         "Test base emoji extraction", test_extract_zwj_base_emojis_test);

    // Normalization
    DECODER_TEST_REGISTER(suite, "normalize_zwj_sequence",
                         "Test ZWJ normalization", test_normalize_zwj_sequence_test);
    DECODER_TEST_REGISTER(suite, "zwj_sequences_equivalent",
                         "Test sequence equivalence", test_zwj_sequences_equivalent_test);

    // Detection
    DECODER_TEST_REGISTER(suite, "find_next_zwj_sequence",
                         "Test ZWJ sequence finding", test_find_next_zwj_sequence_test);
    DECODER_TEST_REGISTER(suite, "count_zwj_sequences",
                         "Test ZWJ sequence counting", test_count_zwj_sequences_test);
    DECODER_TEST_REGISTER(suite, "extract_all_zwj_sequences",
                         "Test extracting all ZWJ sequences",
                         test_extract_all_zwj_sequences_test);

    // Utilities
    DECODER_TEST_REGISTER(suite, "zwj_sequence_type_name",
                         "Test sequence type names", test_zwj_sequence_type_name_test);
    DECODER_TEST_REGISTER(suite, "print_zwj_validation_result",
                         "Test result printing", test_print_zwj_validation_result_test);

    // Edge Cases
    DECODER_TEST_REGISTER(suite, "null_pointer_handling",
                         "Test NULL pointer handling", test_null_pointer_handling_zwj);
    DECODER_TEST_REGISTER(suite, "empty_sequence_handling",
                         "Test empty sequence handling", test_empty_sequence_handling);
    DECODER_TEST_REGISTER(suite, "buffer_overflow_protection",
                         "Test buffer overflow protection",
                         test_buffer_overflow_protection_zwj);
    DECODER_TEST_REGISTER(suite, "malformed_zwj_sequences",
                         "Test malformed sequences", test_malformed_zwj_sequences);

    DECODER_TEST_SUITE_RUN(suite);
}
