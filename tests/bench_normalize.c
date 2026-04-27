/**
 * @file bench_normalize.c
 * @brief Benchmarks public UTF-8 normalization APIs on stable corpora.
 *
 * Usage:
 *   ./build/bench_normalize
 *   ./build/bench_normalize path/to/input1.txt path/to/input2.txt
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
#define BUILTIN_CORPUS_BYTES (256 * 1024)

typedef struct {
    const char *name;
    uint8_t *data;
    size_t len;
    bool owns_data;
} corpus_t;

typedef struct {
    const char *name;
    const uint8_t *seed;
    size_t seed_len;
    size_t target_len;
} builtin_corpus_def_t;

static double get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

static size_t get_file_size(const char *path) {
    struct stat st;

    if (stat(path, &st) != 0 || st.st_size < 0) {
        return 0;
    }
    return (size_t)st.st_size;
}

static bool load_file_corpus(const char *path, corpus_t *corpus) {
    FILE *file = fopen(path, "rb");
    size_t file_size;
    size_t bytes_read;
    uint8_t *buffer;

    if (!file) {
        perror(path);
        return false;
    }

    file_size = get_file_size(path);
    buffer = (uint8_t *)malloc(file_size ? file_size : 1);
    if (!buffer) {
        fclose(file);
        perror("malloc");
        return false;
    }

    bytes_read = fread(buffer, 1, file_size, file);
    fclose(file);

    if (bytes_read != file_size) {
        free(buffer);
        fprintf(stderr, "Failed to read full corpus: %s\n", path);
        return false;
    }

    corpus->name = path;
    corpus->data = buffer;
    corpus->len = file_size;
    corpus->owns_data = true;
    return true;
}

static bool build_builtin_corpus(const builtin_corpus_def_t *def, corpus_t *corpus) {
    uint8_t *buffer = (uint8_t *)malloc(def->target_len);
    size_t offset = 0;

    if (!buffer) {
        perror("malloc");
        return false;
    }

    while (offset < def->target_len) {
        size_t remaining = def->target_len - offset;
        size_t chunk = (remaining < def->seed_len) ? remaining : def->seed_len;
        memcpy(buffer + offset, def->seed, chunk);
        offset += chunk;
    }

    corpus->name = def->name;
    corpus->data = buffer;
    corpus->len = def->target_len;
    corpus->owns_data = true;
    return true;
}

static void free_corpus(corpus_t *corpus) {
    if (corpus->owns_data) {
        free(corpus->data);
    }

    corpus->name = NULL;
    corpus->data = NULL;
    corpus->len = 0;
    corpus->owns_data = false;
}

static void benchmark_is_normalized(const corpus_t *corpus, decoder_normalization_form_t form,
                                    double *avg_ms, size_t *iterations, bool *last_result) {
    double start_time;
    double elapsed_ms;
    size_t iter = 0;
    bool result = false;

    (void)decoder_text_is_normalized(corpus->data, corpus->len, form);

    start_time = get_time_ms();
    do {
        result = decoder_text_is_normalized(corpus->data, corpus->len, form);
        iter++;
        elapsed_ms = get_time_ms() - start_time;
    } while (elapsed_ms < BENCH_MIN_MS || iter < BENCH_MIN_ITERS);

    *avg_ms = elapsed_ms / (double)iter;
    *iterations = iter;
    *last_result = result;
}

static int benchmark_normalize(const corpus_t *corpus, decoder_normalization_form_t form,
                               uint8_t *output, size_t output_cap, size_t *output_len,
                               double *avg_ms, size_t *iterations) {
    double start_time;
    double elapsed_ms;
    size_t iter = 0;
    int status = decoder_normalize_text(corpus->data, corpus->len, form, output, output_cap,
                                        output_len);

    if (status != DECODER_SUCCESS) {
        return status;
    }

    start_time = get_time_ms();
    do {
        status = decoder_normalize_text(corpus->data, corpus->len, form, output, output_cap,
                                        output_len);
        if (status != DECODER_SUCCESS) {
            return status;
        }

        iter++;
        elapsed_ms = get_time_ms() - start_time;
    } while (elapsed_ms < BENCH_MIN_MS || iter < BENCH_MIN_ITERS);

    *avg_ms = elapsed_ms / (double)iter;
    *iterations = iter;
    return DECODER_SUCCESS;
}

static bool verify_normalized_output(const uint8_t *output, size_t output_len,
                                     decoder_normalization_form_t form, uint8_t *scratch,
                                     size_t scratch_cap) {
    size_t renorm_len = 0;
    int status;

    if (!decoder_text_is_normalized(output, output_len, form)) {
        return false;
    }

    status = decoder_normalize_text(output, output_len, form, scratch, scratch_cap, &renorm_len);
    if (status != DECODER_SUCCESS || renorm_len != output_len) {
        return false;
    }

    return memcmp(output, scratch, output_len) == 0;
}

static int run_corpus_benchmark(const corpus_t *corpus) {
    static const char *form_names[] = {"NFC", "NFD", "NFKC", "NFKD"};
    static const decoder_normalization_form_t forms[] = {
        DECODER_NFC, DECODER_NFD, DECODER_NFKC, DECODER_NFKD};
    decoder_utf8_validation_t validation = {0};
    size_t output_cap = corpus->len * 4 + 64;
    uint8_t *output = (uint8_t *)malloc(output_cap);
    uint8_t *scratch = (uint8_t *)malloc(output_cap);

    if (!output || !scratch) {
        free(output);
        free(scratch);
        perror("malloc");
        return 1;
    }

    if (!decoder_validate_utf8(corpus->data, corpus->len, &validation) || !validation.valid) {
        fprintf(stderr, "Corpus is not valid UTF-8: %s\n", corpus->name);
        free(output);
        free(scratch);
        return 1;
    }

    printf("\n== %s ==\n", corpus->name);
    printf("bytes=%zu codepoints=%zu\n", corpus->len, validation.codepoints);
    printf("%-6s %-8s %-11s %-11s %-12s %-10s %-6s %-8s\n", "form", "gate",
           "gate_ms", "norm_ms", "throughput", "out_bytes", "ratio", "iters");

    for (size_t i = 0; i < 4; i++) {
        double gate_ms = 0.0;
        double norm_ms = 0.0;
        double throughput_mb_s;
        size_t gate_iters = 0;
        size_t norm_iters = 0;
        size_t output_len = 0;
        bool gate_result = false;
        int status;

        benchmark_is_normalized(corpus, forms[i], &gate_ms, &gate_iters, &gate_result);

        status =
            benchmark_normalize(corpus, forms[i], output, output_cap, &output_len, &norm_ms,
                                &norm_iters);
        if (status != DECODER_SUCCESS) {
            printf("%-6s ERROR status=%d\n", form_names[i], status);
            continue;
        }

        if (!verify_normalized_output(output, output_len, forms[i], scratch, output_cap)) {
            printf("%-6s ERROR verification\n", form_names[i]);
            continue;
        }

        throughput_mb_s = ((double)corpus->len / (1024.0 * 1024.0)) / (norm_ms / 1000.0);

        printf("%-6s %-8s %11.3f %11.3f %10.1fMB/s %10zu %6.3f %8zu\n", form_names[i],
               gate_result ? "yes" : "no", gate_ms, norm_ms, throughput_mb_s, output_len,
               corpus->len ? (double)output_len / (double)corpus->len : 0.0, norm_iters);
    }

    free(output);
    free(scratch);
    return 0;
}

int main(int argc, char *argv[]) {
    static const uint8_t ascii_seed[] =
        "The quick brown fox jumps over the lazy dog. Stable ASCII corpus text for Unicode "
        "normalization benchmarking across public UTF-8 APIs.\n";
    static const uint8_t mixed_nfc_seed[] =
        "Turk\xC3\xA7" "e metin, fran\xC3\xA7" "ais r\xC3\xA9sum\xC3\xA9, espa\xC3\xB1ol ni\xC3\xB1o, "
        "caf\xC3\xA9, \xCE\x94\xCE\xBF\xCE\xBA\xCE\xB9\xCE\xBC\xCE\xAE, \xE4\xB8\x96\xE7\x95\x8C, "
        "\xF0\x9F\x98\x80.\n";
    static const uint8_t mixed_nfd_seed[] =
        "Tu\xCC\x88rkc\xCC\xA7" "e metin, cafe\xCC\x81, re\xCC\x81sume\xCC\x81, "
        "nai\xCC\x88ve, coo\xCC\x88perate, A\xCC\x8Angstro\xCC\x88m.\n";
    static const builtin_corpus_def_t builtin_corpora[] = {
        {"builtin/ascii.txt", ascii_seed, sizeof(ascii_seed) - 1, BUILTIN_CORPUS_BYTES},
        {"builtin/mixed_nfc.txt", mixed_nfc_seed, sizeof(mixed_nfc_seed) - 1,
         BUILTIN_CORPUS_BYTES},
        {"builtin/mixed_nfd.txt", mixed_nfd_seed, sizeof(mixed_nfd_seed) - 1,
         BUILTIN_CORPUS_BYTES},
    };
    int exit_code = 0;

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

    for (size_t i = 0; i < sizeof(builtin_corpora) / sizeof(builtin_corpora[0]); i++) {
        corpus_t corpus = {0};

        if (!build_builtin_corpus(&builtin_corpora[i], &corpus)) {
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
