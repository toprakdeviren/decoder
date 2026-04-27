/**
 * =============================================================================
 * Unicode Stateful Iterator API Tests
 * Copyright (c) 2025 Ugur Toprakdeviren
 * Licensed under MIT License
 *
 * Tests for grapheme/word/sentence iterators (UAX #29 stateful)
 * =============================================================================
 */

#include "decoder.h"
#include "test_framework.h"

static decoder_test_suite_t *iter_suite = NULL;

// ─── Grapheme Iterator Tests ─────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(grapheme_iter_ascii) {
    // "Hello" → 5 grapheme clusters (each char is its own cluster)
    uint32_t text[] = {'H', 'e', 'l', 'l', 'o'};
    size_t len = 5;

    decoder_grapheme_iter_t it;
    decoder_grapheme_iter_init(&it, text, len);

    decoder_segment_t seg;
    size_t count = 0;

    while (decoder_grapheme_iter_next(&it, &seg)) {
        DECODER_TEST_ASSERT(seg.start == count, "Grapheme start mismatch");
        DECODER_TEST_ASSERT(seg.end == count + 1, "Grapheme end mismatch");
        count++;
    }

    DECODER_TEST_ASSERT_EQUAL_SIZE_T(5, count, "ASCII: 5 grapheme clusters");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(grapheme_iter_crlf) {
    // CR LF should be a single cluster (GB3)
    uint32_t text[] = {'a', 0x000D, 0x000A, 'b'};
    size_t len = 4;

    decoder_grapheme_iter_t it;
    decoder_grapheme_iter_init(&it, text, len);

    decoder_segment_t seg;
    size_t count = 0;
    size_t expected_starts[] = {0, 1, 3};
    size_t expected_ends[] = {1, 3, 4};

    while (decoder_grapheme_iter_next(&it, &seg)) {
        if (count < 3) {
            DECODER_TEST_ASSERT(seg.start == expected_starts[count], "CRLF seg start");
            DECODER_TEST_ASSERT(seg.end == expected_ends[count], "CRLF seg end");
        }
        count++;
    }

    DECODER_TEST_ASSERT_EQUAL_SIZE_T(3, count, "CRLF: 3 grapheme clusters (a, CR+LF, b)");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(grapheme_iter_emoji_flag) {
    // Two Regional Indicators = one flag = one grapheme cluster
    uint32_t text[] = {0x1F1FA, 0x1F1F8};  // 🇺🇸
    size_t len = 2;

    decoder_grapheme_iter_t it;
    decoder_grapheme_iter_init(&it, text, len);

    decoder_segment_t seg;
    size_t count = 0;

    while (decoder_grapheme_iter_next(&it, &seg)) {
        count++;
    }

    DECODER_TEST_ASSERT_EQUAL_SIZE_T(1, count, "Flag emoji: 1 grapheme cluster");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(grapheme_iter_reset) {
    uint32_t text[] = {'a', 'b', 'c'};
    size_t len = 3;

    decoder_grapheme_iter_t it;
    decoder_grapheme_iter_init(&it, text, len);

    decoder_segment_t seg;
    size_t count1 = 0, count2 = 0;

    while (decoder_grapheme_iter_next(&it, &seg))
        count1++;
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(3, count1, "First pass: 3 clusters");

    // After exhaustion, next should return false
    DECODER_TEST_ASSERT(!decoder_grapheme_iter_next(&it, &seg), "Exhausted returns false");

    // Reset and re-iterate
    decoder_grapheme_iter_reset(&it);
    while (decoder_grapheme_iter_next(&it, &seg))
        count2++;
    DECODER_TEST_ASSERT_EQUAL_SIZE_T(3, count2, "After reset: 3 clusters again");

    DECODER_TEST_RETURN_PASS();
}

// ─── Word Iterator Tests ────────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(word_iter_simple) {
    // "Hello World" → word segments
    uint32_t text[] = {'H', 'e', 'l', 'l', 'o', ' ', 'W', 'o', 'r', 'l', 'd'};
    size_t len = 11;

    decoder_word_iter_t it;
    decoder_word_iter_init(&it, text, len);

    decoder_segment_t seg;
    size_t count = 0;

    while (decoder_word_iter_next(&it, &seg)) {
        count++;
    }

    DECODER_TEST_ASSERT(count >= 2, "Word iteration produces segments");
    DECODER_TEST_RETURN_PASS();
}

// ─── Sentence Iterator Tests ────────────────────────────────────────────────

DECODER_TEST_IMPLEMENT(sentence_iter_simple) {
    // "Hello. World." → sentence segments
    uint32_t text[] = {'H', 'e', 'l', 'l', 'o', '.', ' ', 'W', 'o', 'r', 'l', 'd', '.'};
    size_t len = 13;

    decoder_sentence_iter_t it;
    decoder_sentence_iter_init(&it, text, len);

    decoder_segment_t seg;
    size_t count = 0;

    while (decoder_sentence_iter_next(&it, &seg)) {
        count++;
    }

    DECODER_TEST_ASSERT(count >= 1, "Sentence iteration produces segments");
    DECODER_TEST_RETURN_PASS();
}

// ─── Iterator vs Stateless Consistency ──────────────────────────────────────

DECODER_TEST_IMPLEMENT(grapheme_iter_consistency) {
    // Verify that iterator produces same count as decoder_count_graphemes
    uint32_t text[] = {'H', 'e', 'l', 'l', 'o', ' ', 0x00E9, 0x0301, '!'};
    size_t len = 9;

    // Stateless count
    size_t stateless_count = decoder_count_graphemes(text, len);

    // Iterator count
    decoder_grapheme_iter_t it;
    decoder_grapheme_iter_init(&it, text, len);
    decoder_segment_t seg;
    size_t iter_count = 0;
    while (decoder_grapheme_iter_next(&it, &seg)) {
        iter_count++;
    }

    DECODER_TEST_ASSERT_EQUAL_SIZE_T(stateless_count, iter_count,
                                     "Iterator == stateless grapheme count");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(grapheme_iter_coverage) {
    // Verify that all segments cover the entire text without gaps
    uint32_t text[] = {'a', 0x0300, 'b', 0x200D, 0x2764, 0xFE0F, 'c'};
    size_t len = 7;

    decoder_grapheme_iter_t it;
    decoder_grapheme_iter_init(&it, text, len);

    decoder_segment_t seg;
    size_t expected_start = 0;
    size_t last_end = 0;

    while (decoder_grapheme_iter_next(&it, &seg)) {
        DECODER_TEST_ASSERT(seg.start == expected_start, "Segment contiguous (no gap)");
        DECODER_TEST_ASSERT(seg.end > seg.start, "Segment non-empty");
        expected_start = seg.end;
        last_end = seg.end;
    }

    DECODER_TEST_ASSERT_EQUAL_SIZE_T(len, last_end, "Segments cover entire text");
    DECODER_TEST_RETURN_PASS();
}

DECODER_TEST_IMPLEMENT(empty_text) {
    decoder_grapheme_iter_t git;
    decoder_grapheme_iter_init(&git, NULL, 0);
    decoder_segment_t seg;
    DECODER_TEST_ASSERT(!decoder_grapheme_iter_next(&git, &seg),
                        "Empty grapheme iter returns false");

    decoder_word_iter_t wit;
    decoder_word_iter_init(&wit, NULL, 0);
    DECODER_TEST_ASSERT(!decoder_word_iter_next(&wit, &seg), "Empty word iter returns false");

    decoder_sentence_iter_t sit;
    decoder_sentence_iter_init(&sit, NULL, 0);
    DECODER_TEST_ASSERT(!decoder_sentence_iter_next(&sit, &seg),
                        "Empty sentence iter returns false");

    DECODER_TEST_RETURN_PASS();
}

// ─── Suite Setup ────────────────────────────────────────────────────────────

static void setup_iterator_test_suite(void) {
    iter_suite =
        DECODER_TEST_SUITE_INIT("Stateful Iterator API", "UAX #29 stateful iterator tests");

    DECODER_TEST_REGISTER(iter_suite, "grapheme_iter_ascii", "ASCII grapheme iteration",
                          test_grapheme_iter_ascii);
    DECODER_TEST_REGISTER(iter_suite, "grapheme_iter_crlf", "CR+LF grapheme clustering",
                          test_grapheme_iter_crlf);
    DECODER_TEST_REGISTER(iter_suite, "grapheme_iter_emoji_flag", "Flag emoji as single cluster",
                          test_grapheme_iter_emoji_flag);
    DECODER_TEST_REGISTER(iter_suite, "grapheme_iter_reset", "Reset and re-iterate",
                          test_grapheme_iter_reset);
    DECODER_TEST_REGISTER(iter_suite, "word_iter_simple", "Basic word iteration",
                          test_word_iter_simple);
    DECODER_TEST_REGISTER(iter_suite, "sentence_iter_simple", "Basic sentence iteration",
                          test_sentence_iter_simple);
    DECODER_TEST_REGISTER(iter_suite, "grapheme_iter_consistency", "Iterator vs stateless count",
                          test_grapheme_iter_consistency);
    DECODER_TEST_REGISTER(iter_suite, "grapheme_iter_coverage", "All segments cover text",
                          test_grapheme_iter_coverage);
    DECODER_TEST_REGISTER(iter_suite, "empty_text", "Empty/null input handling", test_empty_text);
}

int main(void) {
    decoder_test_init();

    setup_iterator_test_suite();

    decoder_test_result_t result = decoder_test_suite_run_all();
    decoder_test_print_summary();
    decoder_test_cleanup();

    return (result == DECODER_TEST_PASS) ? 0 : 1;
}
