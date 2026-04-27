/**
 * @file bench_utf8_api.c
 * @brief Benchmarks all public UTF-8 APIs on stable corpora.
 *
 * Covers:
 *   - Case mapping   (decoder_utf8_to_upper, decoder_utf8_to_lower, decoder_utf8_case_fold)
 *   - Segmentation   (decoder_count_graphemes, decoder_count_words, decoder_count_sentences)
 *   - Validation      (decoder_validate_utf8)
 *   - Property lookup (decoder_get_category, decoder_get_script — bulk)
 *
 * Usage:
 *   ./build/bench_utf8_api
 *   ./build/bench_utf8_api path/to/input1.txt ...
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "decoder.h"

/* ────────── tunables ────────── */
#define BENCH_MIN_MS      200.0
#define BENCH_MIN_ITERS   5
#define CORPUS_BYTES      (256 * 1024)

/* ────────── helpers ────────── */
typedef struct {
    const char *name;
    uint8_t    *data;
    size_t      len;
    bool        owns;
} corpus_t;

static double now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

static bool load_file(const char *path, corpus_t *c) {
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0) { perror(path); return false; }
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return false; }
    uint8_t *buf = malloc((size_t)st.st_size);
    if (!buf) { fclose(f); return false; }
    size_t n = fread(buf, 1, (size_t)st.st_size, f);
    fclose(f);
    if (n != (size_t)st.st_size) { free(buf); return false; }
    c->name = path; c->data = buf; c->len = n; c->owns = true;
    return true;
}

static bool build_corpus(const char *name, const uint8_t *seed, size_t slen,
                          size_t target, corpus_t *c) {
    target = (target / slen) * slen;
    uint8_t *buf = malloc(target);
    if (!buf) return false;
    for (size_t off = 0; off < target; ) {
        memcpy(buf + off, seed, slen);
        off += slen;
    }
    c->name = name; c->data = buf; c->len = target; c->owns = true;
    return true;
}

static void free_corpus(corpus_t *c) {
    if (c->owns) free(c->data);
    *c = (corpus_t){0};
}

/* ────────── benchmark harness macros ────────── */
#define BENCH_LOOP(body)                                    \
    do {                                                    \
        body; /* warmup */                                  \
        double _t0 = now_ms();                              \
        size_t _n = 0;                                      \
        double _e;                                          \
        do { body; _n++; _e = now_ms() - _t0;              \
        } while (_e < BENCH_MIN_MS || _n < BENCH_MIN_ITERS);\
        *iters = _n; *avg_ms = _e / (double)_n;            \
    } while (0)

/* ────────── individual benchmarks ────────── */

/* --- Case mapping --- */
static int bench_utf8_to_upper(const corpus_t *c, uint8_t *out, size_t cap,
                                double *avg_ms, size_t *iters) {
    size_t dlen;
    int rc;
    BENCH_LOOP(rc = decoder_utf8_to_upper(c->data, c->len, out, cap, &dlen));
    return rc;
}

static int bench_utf8_to_lower(const corpus_t *c, uint8_t *out, size_t cap,
                                double *avg_ms, size_t *iters) {
    size_t dlen;
    int rc;
    BENCH_LOOP(rc = decoder_utf8_to_lower(c->data, c->len, out, cap, &dlen));
    return rc;
}

static int bench_utf8_case_fold(const corpus_t *c, uint8_t *out, size_t cap,
                                 double *avg_ms, size_t *iters) {
    size_t dlen;
    int rc;
    BENCH_LOOP(rc = decoder_utf8_case_fold(c->data, c->len, out, cap, &dlen));
    return rc;
}

/* --- Segmentation --- */
static void bench_count_graphemes_utf8(const corpus_t *c, size_t *count_out,
                                   double *avg_ms, size_t *iters) {
    size_t cnt;
    BENCH_LOOP(cnt = decoder_count_graphemes_utf8(c->data, c->len));
    *count_out = cnt;
}

/* --- Length --- */
static void bench_utf8_length(const corpus_t *c, size_t *count_out,
                                   double *avg_ms, size_t *iters) {
    size_t cnt;
    BENCH_LOOP(cnt = decoder_utf8_length(c->data, c->len));
    *count_out = cnt;
}

/* --- Validation --- */
static void bench_validate_utf8(const corpus_t *c, double *avg_ms, size_t *iters) {
    decoder_utf8_validation_t v;
    BENCH_LOOP(decoder_validate_utf8(c->data, c->len, &v));
}

/* ────────── report helpers ────────── */
static double throughput_mb(size_t bytes, double ms) {
    return ((double)bytes / (1024.0 * 1024.0)) / (ms / 1000.0);
}

static void print_row(const char *api, double ms, size_t iters,
                       size_t bytes, const char *extra) {
    printf("  %-28s %9.3f ms  %8.1f MB/s  %6zu iters  %s\n",
           api, ms, throughput_mb(bytes, ms), iters, extra ? extra : "");
}

/* ────────── run one corpus ────────── */
static int run_bench(const corpus_t *c) {
    size_t cap = c->len * 4 + 64;
    uint8_t *out = malloc(cap);
    if (!out) { perror("malloc"); return 1; }

    /* validate first */
    decoder_utf8_validation_t v = {0};
    decoder_validate_utf8(c->data, c->len, &v);
    if (!v.valid) {
        fprintf(stderr, "Corpus not valid UTF-8: %s\n", c->name);
        free(out); return 1;
    }

    printf("\n┌──────────────────────────────────────────────────────────────┐\n");
    printf("│  Corpus: %-50s│\n", c->name);
    printf("│  bytes=%zu  codepoints=%zu%-*s│\n",
           c->len, v.codepoints, (int)(50 - 20), "");
    printf("├──────────────────────────────────────────────────────────────┤\n");

    double ms; size_t it; char buf[128]; int rc;

    /* Validation */
    bench_validate_utf8(c, &ms, &it);
    print_row("validate_utf8", ms, it, c->len, NULL);

    /* Case mapping */
    rc = bench_utf8_to_upper(c, out, cap, &ms, &it);
    snprintf(buf, sizeof buf, "rc=%d", rc);
    print_row("utf8_to_upper", ms, it, c->len, buf);

    rc = bench_utf8_to_lower(c, out, cap, &ms, &it);
    snprintf(buf, sizeof buf, "rc=%d", rc);
    print_row("utf8_to_lower", ms, it, c->len, buf);

    rc = bench_utf8_case_fold(c, out, cap, &ms, &it);
    snprintf(buf, sizeof buf, "rc=%d", rc);
    print_row("utf8_case_fold", ms, it, c->len, buf);

    /* Length */
    size_t cnt;
    bench_utf8_length(c, &cnt, &ms, &it);
    snprintf(buf, sizeof buf, "length=%zu", cnt);
    print_row("utf8_length", ms, it, c->len, buf);

    /* Segmentation */
    bench_count_graphemes_utf8(c, &cnt, &ms, &it);
    snprintf(buf, sizeof buf, "graphemes=%zu", cnt);
    print_row("count_graphemes_utf8", ms, it, c->len, buf);

    printf("└──────────────────────────────────────────────────────────────┘\n");

    free(out);
    return 0;
}

/* ────────── main ────────── */
int main(int argc, char *argv[]) {

    /* Built-in corpora */
    static const uint8_t ascii_seed[] =
        "The quick brown fox jumps over the lazy dog. "
        "Pack my box with five dozen liquor jugs.\n";
    static const uint8_t mixed_seed[] =
        "Turk\xC3\xA7" "e metin, fran\xC3\xA7" "ais r\xC3\xA9sum\xC3\xA9, "
        "caf\xC3\xA9, \xCE\x94\xCE\xBF\xCE\xBA\xCE\xB9\xCE\xBC\xCE\xAE, "
        "\xE4\xB8\x96\xE7\x95\x8C, \xF0\x9F\x98\x80.\n";
    static const uint8_t cjk_seed[] =
        "\xE4\xBB\x8A\xE6\x97\xA5\xE3\x81\xAF\xE4\xB8\x96\xE7\x95\x8C"
        "\xEF\xBC\x81\xE7\xA7\x81\xE3\x81\xAF\xE5\xAD\xA6\xE7\x94\x9F"
        "\xE3\x81\xA7\xE3\x81\x99\xE3\x80\x82"; /* 今日は世界！私は学生です。 */

    int exit_code = 0;

    printf("╔══════════════════════════════════════════════════════════════╗\n");
    printf("║         Unicode Engine — Public UTF-8 API Benchmark        ║\n");
    printf("╚══════════════════════════════════════════════════════════════╝\n");

    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            corpus_t c = {0};
            if (!load_file(argv[i], &c)) { exit_code = 1; continue; }
            if (run_bench(&c) != 0) exit_code = 1;
            free_corpus(&c);
        }
        return exit_code;
    }

    corpus_t c = {0};
    if (build_corpus("builtin/ascii", ascii_seed, sizeof(ascii_seed)-1, CORPUS_BYTES, &c)) {
        if (run_bench(&c) != 0) exit_code = 1;
        free_corpus(&c);
    }
    if (build_corpus("builtin/mixed_scripts", mixed_seed, sizeof(mixed_seed)-1, CORPUS_BYTES, &c)) {
        if (run_bench(&c) != 0) exit_code = 1;
        free_corpus(&c);
    }
    if (build_corpus("builtin/cjk", cjk_seed, sizeof(cjk_seed)-1, CORPUS_BYTES, &c)) {
        if (run_bench(&c) != 0) exit_code = 1;
        free_corpus(&c);
    }

    return exit_code;
}
