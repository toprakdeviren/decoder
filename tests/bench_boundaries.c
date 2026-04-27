/**
 * @file bench_boundaries.c
 * @brief Benchmarks UTF-32 boundary bulk APIs against scalar per-position checks.
 *
 * The "bulk" path uses the production count/find APIs:
 *   - decoder_count_graphemes / words / sentences
 *   - decoder_find_grapheme_boundaries / word / sentence
 *
 * The "scalar" baseline simulates the older per-position style by walking the
 * string and calling decoder_is_*_boundary at every offset.
 *
 * Usage:
 *   ./build/bench_boundaries
 *   ./build/bench_boundaries path/to/input1.txt ...
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "decoder.h"

#define BENCH_MIN_MS 200.0
#define BENCH_MIN_ITERS 5
#define CORPUS_BYTES (256 * 1024)

typedef struct {
    const char *name;
    uint8_t *utf8;
    size_t utf8_len;
    uint32_t *utf32;
    size_t utf32_len;
    bool owns_utf8;
} corpus_t;

typedef size_t (*count_fn_t)(const uint32_t *text, size_t len);
typedef bool (*boundary_predicate_t)(const uint32_t *text, size_t len, size_t pos);
typedef int (*find_fn_t)(const uint32_t *text, size_t len, size_t *boundaries,
                         size_t boundaries_cap, size_t *boundaries_len);

static double now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

static double throughput_mcp_s(size_t codepoints, double ms) {
    return ((double)codepoints / 1000000.0) / (ms / 1000.0);
}

static size_t get_file_size(const char *path) {
    struct stat st;

    if (stat(path, &st) != 0 || st.st_size < 0) {
        return 0;
    }

    return (size_t)st.st_size;
}

static bool decode_utf8_to_utf32(corpus_t *corpus) {
    size_t utf32_cap = corpus->utf8_len + 1;
    int status;

    corpus->utf32 = (uint32_t *)malloc(utf32_cap * sizeof(uint32_t));
    if (!corpus->utf32) {
        perror("malloc");
        return false;
    }

    status =
        decoder_utf8_to_utf32(corpus->utf8, corpus->utf8_len, corpus->utf32, utf32_cap,
                              &corpus->utf32_len);
    if (status != DECODER_SUCCESS) {
        fprintf(stderr, "Failed to decode UTF-8 corpus to UTF-32: %s (status=%d)\n",
                corpus->name, status);
        free(corpus->utf32);
        corpus->utf32 = NULL;
        corpus->utf32_len = 0;
        return false;
    }

    return true;
}

static bool load_file_corpus(const char *path, corpus_t *corpus) {
    size_t file_size = get_file_size(path);
    size_t bytes_read;
    FILE *file = fopen(path, "rb");

    if (!file) {
        perror(path);
        return false;
    }

    corpus->utf8 = (uint8_t *)malloc(file_size ? file_size : 1);
    if (!corpus->utf8) {
        fclose(file);
        perror("malloc");
        return false;
    }

    bytes_read = fread(corpus->utf8, 1, file_size, file);
    fclose(file);

    if (bytes_read != file_size) {
        fprintf(stderr, "Failed to read full corpus: %s\n", path);
        free(corpus->utf8);
        corpus->utf8 = NULL;
        return false;
    }

    corpus->name = path;
    corpus->utf8_len = file_size;
    corpus->owns_utf8 = true;
    return decode_utf8_to_utf32(corpus);
}

static bool build_corpus(const char *name, const uint8_t *seed, size_t seed_len, size_t target_len,
                         corpus_t *corpus) {
    size_t offset = 0;

    corpus->utf8 = (uint8_t *)malloc(target_len);
    if (!corpus->utf8) {
        perror("malloc");
        return false;
    }

    while (offset < target_len) {
        size_t remaining = target_len - offset;
        size_t chunk = (remaining < seed_len) ? remaining : seed_len;
        memcpy(corpus->utf8 + offset, seed, chunk);
        offset += chunk;
    }

    corpus->name = name;
    corpus->utf8_len = target_len;
    corpus->owns_utf8 = true;
    return decode_utf8_to_utf32(corpus);
}

static void free_corpus(corpus_t *corpus) {
    if (corpus->owns_utf8) {
        free(corpus->utf8);
    }
    free(corpus->utf32);

    memset(corpus, 0, sizeof(*corpus));
}

static size_t scalar_count_boundaries(boundary_predicate_t predicate, const uint32_t *text,
                                      size_t len) {
    size_t boundary_count = 1;

    for (size_t i = 1; i <= len; i++) {
        if (predicate(text, len, i)) {
            boundary_count++;
        }
    }

    return boundary_count - 1;
}

static int scalar_find_boundaries(boundary_predicate_t predicate, const uint32_t *text, size_t len,
                                  size_t *boundaries, size_t boundaries_cap,
                                  size_t *boundaries_len) {
    size_t count = 0;

    if (!predicate || !text || !boundaries || !boundaries_len || boundaries_cap == 0) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    boundaries[count++] = 0;
    for (size_t i = 1; i <= len; i++) {
        if (!predicate(text, len, i)) {
            continue;
        }

        if (count >= boundaries_cap) {
            *boundaries_len = count;
            return DECODER_ERROR_BUFFER_TOO_SMALL;
        }

        boundaries[count++] = i;
    }

    *boundaries_len = count;
    return DECODER_SUCCESS;
}

#define BENCH_LOOP(body)                                    \
    do {                                                    \
        body;                                               \
        double _t0 = now_ms();                              \
        size_t _n = 0;                                      \
        double _elapsed;                                    \
        do {                                                \
            body;                                           \
            _n++;                                           \
            _elapsed = now_ms() - _t0;                      \
        } while (_elapsed < BENCH_MIN_MS || _n < BENCH_MIN_ITERS); \
        *iterations = _n;                                   \
        *avg_ms = _elapsed / (double)_n;                    \
    } while (0)

static size_t benchmark_count(count_fn_t fn, const corpus_t *corpus, double *avg_ms,
                              size_t *iterations) {
    size_t result = 0;
    BENCH_LOOP(result = fn(corpus->utf32, corpus->utf32_len));
    return result;
}

static size_t benchmark_scalar_count(boundary_predicate_t predicate, const corpus_t *corpus,
                                     double *avg_ms, size_t *iterations) {
    size_t result = 0;
    BENCH_LOOP(result = scalar_count_boundaries(predicate, corpus->utf32, corpus->utf32_len));
    return result;
}

static int benchmark_find(find_fn_t fn, const corpus_t *corpus, size_t *boundaries,
                          size_t boundaries_cap, size_t *boundaries_len, double *avg_ms,
                          size_t *iterations) {
    int status = DECODER_SUCCESS;
    BENCH_LOOP(status = fn(corpus->utf32, corpus->utf32_len, boundaries, boundaries_cap,
                           boundaries_len));
    return status;
}

static int benchmark_scalar_find(boundary_predicate_t predicate, const corpus_t *corpus,
                                 size_t *boundaries, size_t boundaries_cap, size_t *boundaries_len,
                                 double *avg_ms, size_t *iterations) {
    int status = DECODER_SUCCESS;
    BENCH_LOOP(status = scalar_find_boundaries(predicate, corpus->utf32, corpus->utf32_len,
                                               boundaries, boundaries_cap, boundaries_len));
    return status;
}

static void print_count_row(const char *name, size_t result, double bulk_ms, size_t bulk_iters,
                            double scalar_ms, size_t scalar_iters, size_t codepoints) {
    double speedup = (bulk_ms > 0.0) ? scalar_ms / bulk_ms : 0.0;

    printf("  %-18s bulk=%8.3f ms (%7.2f Mcp/s, %6zu iters)  "
           "scalar=%8.3f ms (%7.2f Mcp/s, %6zu iters)  x%5.2f  result=%zu\n",
           name, bulk_ms, throughput_mcp_s(codepoints, bulk_ms), bulk_iters, scalar_ms,
           throughput_mcp_s(codepoints, scalar_ms), scalar_iters, speedup, result);
}

static void print_find_row(const char *name, size_t boundaries_len, double bulk_ms,
                           size_t bulk_iters, double scalar_ms, size_t scalar_iters,
                           size_t codepoints) {
    double speedup = (bulk_ms > 0.0) ? scalar_ms / bulk_ms : 0.0;

    printf("  %-18s bulk=%8.3f ms (%7.2f Mcp/s, %6zu iters)  "
           "scalar=%8.3f ms (%7.2f Mcp/s, %6zu iters)  x%5.2f  boundaries=%zu\n",
           name, bulk_ms, throughput_mcp_s(codepoints, bulk_ms), bulk_iters, scalar_ms,
           throughput_mcp_s(codepoints, scalar_ms), scalar_iters, speedup, boundaries_len);
}

static int run_count_case(const char *name, const corpus_t *corpus, count_fn_t bulk_count,
                          boundary_predicate_t predicate) {
    double bulk_ms = 0.0;
    double scalar_ms = 0.0;
    size_t bulk_iters = 0;
    size_t scalar_iters = 0;
    size_t bulk_result;
    size_t scalar_result;

    bulk_result = benchmark_count(bulk_count, corpus, &bulk_ms, &bulk_iters);
    scalar_result = benchmark_scalar_count(predicate, corpus, &scalar_ms, &scalar_iters);

    if (bulk_result != scalar_result) {
        fprintf(stderr, "Count mismatch for %s on %s: bulk=%zu scalar=%zu\n", name, corpus->name,
                bulk_result, scalar_result);
        return 1;
    }

    print_count_row(name, bulk_result, bulk_ms, bulk_iters, scalar_ms, scalar_iters,
                    corpus->utf32_len);
    return 0;
}

static int run_find_case(const char *name, const corpus_t *corpus, find_fn_t bulk_find,
                         boundary_predicate_t predicate, size_t *bulk_boundaries,
                         size_t *scalar_boundaries, size_t boundaries_cap) {
    double bulk_ms = 0.0;
    double scalar_ms = 0.0;
    size_t bulk_iters = 0;
    size_t scalar_iters = 0;
    size_t bulk_len = 0;
    size_t scalar_len = 0;
    int bulk_status;
    int scalar_status;

    bulk_status = benchmark_find(bulk_find, corpus, bulk_boundaries, boundaries_cap, &bulk_len,
                                 &bulk_ms, &bulk_iters);
    scalar_status =
        benchmark_scalar_find(predicate, corpus, scalar_boundaries, boundaries_cap, &scalar_len,
                              &scalar_ms, &scalar_iters);

    if (bulk_status != DECODER_SUCCESS || scalar_status != DECODER_SUCCESS) {
        fprintf(stderr, "Boundary collection failed for %s on %s: bulk=%d scalar=%d\n", name,
                corpus->name, bulk_status, scalar_status);
        return 1;
    }

    if (bulk_len != scalar_len ||
        memcmp(bulk_boundaries, scalar_boundaries, bulk_len * sizeof(size_t)) != 0) {
        fprintf(stderr, "Boundary mismatch for %s on %s\n", name, corpus->name);
        return 1;
    }

    print_find_row(name, bulk_len, bulk_ms, bulk_iters, scalar_ms, scalar_iters, corpus->utf32_len);
    return 0;
}

static int run_corpus_benchmark(const corpus_t *corpus) {
    int exit_code = 0;
    size_t boundaries_cap = corpus->utf32_len + 1;
    size_t *bulk_boundaries = (size_t *)malloc(boundaries_cap * sizeof(size_t));
    size_t *scalar_boundaries = (size_t *)malloc(boundaries_cap * sizeof(size_t));

    if (!bulk_boundaries || !scalar_boundaries) {
        perror("malloc");
        free(bulk_boundaries);
        free(scalar_boundaries);
        return 1;
    }

    printf("\n┌──────────────────────────────────────────────────────────────────────────────┐\n");
    printf("│ Corpus: %-67s│\n", corpus->name);
    printf("│ utf8_bytes=%-10zu utf32_codepoints=%-10zu%37s│\n", corpus->utf8_len,
           corpus->utf32_len, "");
    printf("├──────────────────────────────────────────────────────────────────────────────┤\n");

    exit_code |= run_count_case("grapheme_count", corpus, decoder_count_graphemes,
                                decoder_is_grapheme_boundary);
    exit_code |= run_find_case("grapheme_find", corpus, decoder_find_grapheme_boundaries,
                               decoder_is_grapheme_boundary, bulk_boundaries, scalar_boundaries,
                               boundaries_cap);
    exit_code |= run_count_case("word_count", corpus, decoder_count_words,
                                decoder_is_word_boundary);
    exit_code |= run_find_case("word_find", corpus, decoder_find_word_boundaries,
                               decoder_is_word_boundary, bulk_boundaries, scalar_boundaries,
                               boundaries_cap);
    exit_code |= run_count_case("sentence_count", corpus, decoder_count_sentences,
                                decoder_is_sentence_boundary);
    exit_code |= run_find_case("sentence_find", corpus, decoder_find_sentence_boundaries,
                               decoder_is_sentence_boundary, bulk_boundaries, scalar_boundaries,
                               boundaries_cap);

    printf("└──────────────────────────────────────────────────────────────────────────────┘\n");

    free(bulk_boundaries);
    free(scalar_boundaries);
    return exit_code;
}

int main(int argc, char *argv[]) {
    static const uint8_t ascii_seed[] =
        "The quick brown fox jumps over the lazy dog. "
        "Pack my box with five dozen liquor jugs.\n";
    static const uint8_t mixed_seed[] =
        "Turk\xC3\xA7" "e metin, fran\xC3\xA7" "ais r\xC3\xA9sum\xC3\xA9, "
        "\xCE\x94\xCE\xBF\xCE\xBA\xCE\xB9\xCE\xBC\xCE\xAE, "
        "\xE4\xBB\x8A\xE6\x97\xA5\xE3\x81\xAF\xE4\xB8\x96\xE7\x95\x8C!\n";
    static const uint8_t emoji_seed[] = "👨‍👩‍👧‍👦 🇺🇸 👍🏽 😀\n";
    static const uint8_t combining_seed[] =
        "Cafe\xCC\x81 nai\xCC\x88ve re\xCC\x81sume\xCC\x81 A.                    a "
        "x\xCC\xA7y\xCC\x88z\xCC\x82\n";
    int exit_code = 0;

    printf("╔══════════════════════════════════════════════════════════════════════════════╗\n");
    printf("║        Unicode Engine — Boundary Bulk vs Scalar Benchmark                   ║\n");
    printf("╚══════════════════════════════════════════════════════════════════════════════╝\n");

    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            corpus_t corpus = {0};
            if (!load_file_corpus(argv[i], &corpus)) {
                exit_code = 1;
                continue;
            }
            if (run_corpus_benchmark(&corpus) != 0) {
                exit_code = 1;
            }
            free_corpus(&corpus);
        }
        return exit_code;
    }

    corpus_t corpus = {0};
    if (build_corpus("builtin/ascii", ascii_seed, sizeof(ascii_seed) - 1, CORPUS_BYTES, &corpus)) {
        if (run_corpus_benchmark(&corpus) != 0) {
            exit_code = 1;
        }
        free_corpus(&corpus);
    } else {
        exit_code = 1;
    }

    if (build_corpus("builtin/mixed", mixed_seed, sizeof(mixed_seed) - 1, CORPUS_BYTES, &corpus)) {
        if (run_corpus_benchmark(&corpus) != 0) {
            exit_code = 1;
        }
        free_corpus(&corpus);
    } else {
        exit_code = 1;
    }

    if (build_corpus("builtin/emoji_zwj", emoji_seed, sizeof(emoji_seed) - 1, CORPUS_BYTES,
                     &corpus)) {
        if (run_corpus_benchmark(&corpus) != 0) {
            exit_code = 1;
        }
        free_corpus(&corpus);
    } else {
        exit_code = 1;
    }

    if (build_corpus("builtin/combining_sentence", combining_seed,
                     sizeof(combining_seed) - 1, CORPUS_BYTES, &corpus)) {
        if (run_corpus_benchmark(&corpus) != 0) {
            exit_code = 1;
        }
        free_corpus(&corpus);
    } else {
        exit_code = 1;
    }

    return exit_code;
}
