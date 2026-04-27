/**
 * @file bench_pdf_pipeline.c
 * @brief Benchmarks MuPDF text extraction plus Decoder processing on PDFs.
 *
 * Default pipeline:
 *   MuPDF extract -> decoder_validate_utf8 -> write to /dev/null
 *
 * Optional stages:
 *   --normalize        add Decoder NFC normalization
 *   --count-graphemes  add Decoder grapheme counting on extracted UTF-8
 *   --jobs N           process PDFs in parallel
 *
 * Usage:
 *   ./build/bench_pdf_pipeline
 *   ./build/bench_pdf_pipeline benchmark/pdf
 *   ./build/bench_pdf_pipeline benchmark/pdf --normalize --count-graphemes
 *   ./build/bench_pdf_pipeline benchmark/pdf --sink /tmp/all.txt
 */

#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <mupdf/fitz.h>
#include "decoder.h"

#define INITIAL_BUF_SIZE (1024 * 1024)
#define MAX_NORM_EXPAND 4
#define PAGE_SEPARATOR "\n\n"
#define PATH_MAX_LEN 4096
#define DEFAULT_INPUT "benchmark/pdf"
#define DEFAULT_SINK "/dev/null"

typedef struct {
    char path[PATH_MAX_LEN];
    size_t pdf_bytes;
} pdf_item_t;

typedef struct {
    pdf_item_t *items;
    size_t count;
    size_t capacity;
    size_t total_pdf_bytes;
} pdf_list_t;

typedef struct {
    uint8_t *data;
    size_t len;
} page_text_t;

typedef struct {
    page_text_t *items;
    size_t count;
    size_t capacity;
} page_text_list_t;

typedef struct {
    const char *input_path;
    const char *sink_path;
    bool normalize;
    bool count_graphemes;
    bool decoder_only;
    bool verbose;
    size_t progress_every;
    int num_threads;
} options_t;

typedef struct {
    size_t files;
    size_t skipped_files;
    size_t pages;
    size_t input_pdf_bytes;
    size_t extracted_bytes;
    size_t output_bytes;
    size_t codepoints;
    size_t graphemes;
    size_t invalid_pages;
    double extract_ms;
    double validate_ms;
    double normalize_ms;
    double grapheme_ms;
    double write_ms;
    double total_ms;
} stats_t;

typedef struct {
    uint8_t *norm_buf;
    size_t norm_cap;
} work_bufs_t;

typedef struct {
    const pdf_list_t *list;
    const options_t *opts;
    size_t next_index;
    int thread_counter;
    fz_context *base_ctx;
    FILE *sink;
    pthread_mutex_t queue_mutex;
    pthread_mutex_t sink_mutex;
    pthread_mutex_t print_mutex;
    stats_t *thread_stats;
} work_queue_t;

static pthread_mutex_t g_mupdf_locks[FZ_LOCK_MAX];

static void lock_mupdf(void *user, int lock) {
    (void)user;
    pthread_mutex_lock(&g_mupdf_locks[lock]);
}

static void unlock_mupdf(void *user, int lock) {
    (void)user;
    pthread_mutex_unlock(&g_mupdf_locks[lock]);
}

static fz_locks_context g_fz_locks = {
    .user = NULL,
    .lock = lock_mupdf,
    .unlock = unlock_mupdf,
};

static double now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

static void work_bufs_init(work_bufs_t *wb) {
    wb->norm_cap = INITIAL_BUF_SIZE * MAX_NORM_EXPAND;
    wb->norm_buf = (uint8_t *)malloc(wb->norm_cap);
}

static void work_bufs_free(work_bufs_t *wb) {
    free(wb->norm_buf);
    wb->norm_buf = NULL;
    wb->norm_cap = 0;
}

static bool work_bufs_ensure_norm(work_bufs_t *wb, size_t need) {
    if (need <= wb->norm_cap) {
        return true;
    }

    size_t new_cap = wb->norm_cap ? wb->norm_cap : 1024;
    while (new_cap < need) {
        new_cap *= 2;
    }

    uint8_t *new_buf = (uint8_t *)realloc(wb->norm_buf, new_cap);
    if (!new_buf) {
        return false;
    }

    wb->norm_buf = new_buf;
    wb->norm_cap = new_cap;
    return true;
}

static void init_mupdf_locks(void) {
    for (int i = 0; i < FZ_LOCK_MAX; i++) {
        pthread_mutex_init(&g_mupdf_locks[i], NULL);
    }
}

static void destroy_mupdf_locks(void) {
    for (int i = 0; i < FZ_LOCK_MAX; i++) {
        pthread_mutex_destroy(&g_mupdf_locks[i]);
    }
}

static void pdf_list_init(pdf_list_t *list) {
    memset(list, 0, sizeof(*list));
}

static void pdf_list_free(pdf_list_t *list) {
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static void page_text_list_init(page_text_list_t *list) {
    memset(list, 0, sizeof(*list));
}

static void page_text_list_free(page_text_list_t *list) {
    if (list->items) {
        for (size_t i = 0; i < list->count; i++) {
            free(list->items[i].data);
        }
    }
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static pdf_item_t *pdf_list_push(pdf_list_t *list) {
    if (list->count >= list->capacity) {
        size_t new_cap = list->capacity ? list->capacity * 2 : 64;
        pdf_item_t *new_items = (pdf_item_t *)realloc(list->items, new_cap * sizeof(pdf_item_t));
        if (!new_items) {
            return NULL;
        }
        list->items = new_items;
        list->capacity = new_cap;
    }

    return &list->items[list->count++];
}

static page_text_t *page_text_list_push(page_text_list_t *list) {
    if (list->count >= list->capacity) {
        size_t new_cap = list->capacity ? list->capacity * 2 : 1024;
        page_text_t *new_items = (page_text_t *)realloc(list->items, new_cap * sizeof(page_text_t));
        if (!new_items) {
            return NULL;
        }
        list->items = new_items;
        list->capacity = new_cap;
    }

    page_text_t *item = &list->items[list->count++];
    item->data = NULL;
    item->len = 0;
    return item;
}

static bool page_text_list_push_copy(page_text_list_t *list, const unsigned char *raw, size_t len) {
    page_text_t *item = page_text_list_push(list);
    if (!item) {
        return false;
    }

    item->data = (uint8_t *)malloc(len);
    if (!item->data) {
        list->count--;
        return false;
    }

    memcpy(item->data, raw, len);
    item->len = len;
    return true;
}

static bool has_pdf_extension(const char *name) {
    size_t len = strlen(name);
    return len >= 4 && strcasecmp(name + len - 4, ".pdf") == 0;
}

static int collect_pdfs(const char *path, pdf_list_t *list) {
    struct stat st;
    if (stat(path, &st) != 0) {
        fprintf(stderr, "Error: cannot stat '%s': %s\n", path, strerror(errno));
        return 1;
    }

    if (S_ISREG(st.st_mode)) {
        if (!has_pdf_extension(path)) {
            fprintf(stderr, "Error: input is not a PDF: %s\n", path);
            return 1;
        }

        pdf_item_t *item = pdf_list_push(list);
        if (!item) {
            fprintf(stderr, "Error: out of memory while recording inputs\n");
            return 1;
        }

        snprintf(item->path, sizeof(item->path), "%s", path);
        item->pdf_bytes = (size_t)st.st_size;
        list->total_pdf_bytes += item->pdf_bytes;
        return 0;
    }

    if (!S_ISDIR(st.st_mode)) {
        fprintf(stderr, "Error: input is neither a PDF nor a directory: %s\n", path);
        return 1;
    }

    DIR *dir = opendir(path);
    if (!dir) {
        fprintf(stderr, "Error: cannot open directory '%s': %s\n", path, strerror(errno));
        return 1;
    }

    int errors = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        char full_path[PATH_MAX_LEN];
        int n = snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);
        if (n < 0 || (size_t)n >= sizeof(full_path)) {
            continue;
        }

        struct stat child_st;
        if (stat(full_path, &child_st) != 0) {
            continue;
        }

        if (S_ISDIR(child_st.st_mode)) {
            errors += collect_pdfs(full_path, list);
            continue;
        }

        if (!S_ISREG(child_st.st_mode) || !has_pdf_extension(entry->d_name)) {
            continue;
        }

        pdf_item_t *item = pdf_list_push(list);
        if (!item) {
            fprintf(stderr, "Error: out of memory while recording inputs\n");
            closedir(dir);
            return errors + 1;
        }

        snprintf(item->path, sizeof(item->path), "%s", full_path);
        item->pdf_bytes = (size_t)child_st.st_size;
        list->total_pdf_bytes += item->pdf_bytes;
    }

    closedir(dir);
    return errors;
}

static int extract_page_text(fz_context *ctx, fz_document *doc, int page_idx, fz_buffer *buf) {
    fz_stext_page *stext = NULL;
    fz_stext_options opts = {.flags = FZ_STEXT_DEHYPHENATE};
    fz_device *dev = NULL;
    fz_page *page = NULL;
    fz_output *out = NULL;

    fz_var(stext);
    fz_var(dev);
    fz_var(page);
    fz_var(out);

    fz_try(ctx) {
        page = fz_load_page(ctx, doc, page_idx);
        stext = fz_new_stext_page(ctx, fz_bound_page(ctx, page));
        dev = fz_new_stext_device(ctx, stext, &opts);
        fz_run_page(ctx, page, dev, fz_identity, NULL);
        fz_close_device(ctx, dev);
        out = fz_new_output_with_buffer(ctx, buf);
        fz_print_stext_page_as_text(ctx, out, stext);
        fz_close_output(ctx, out);
    }
    fz_always(ctx) {
        fz_drop_output(ctx, out);
        fz_drop_device(ctx, dev);
        fz_drop_stext_page(ctx, stext);
        fz_drop_page(ctx, page);
    }
    fz_catch(ctx) {
        fprintf(stderr, "Warning: failed to extract page %d: %s\n", page_idx + 1,
                fz_caught_message(ctx));
        return -1;
    }

    return 0;
}

static options_t parse_options(int argc, char **argv) {
    options_t opts = {
        .input_path = DEFAULT_INPUT,
        .sink_path = DEFAULT_SINK,
        .normalize = false,
        .count_graphemes = false,
        .decoder_only = false,
        .verbose = false,
        .progress_every = 25,
        .num_threads = 1,
    };

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--normalize") == 0) {
            opts.normalize = true;
        } else if (strcmp(argv[i], "--count-graphemes") == 0) {
            opts.count_graphemes = true;
        } else if (strcmp(argv[i], "--decoder-only") == 0) {
            opts.decoder_only = true;
        } else if (strcmp(argv[i], "--sink") == 0 && i + 1 < argc) {
            opts.sink_path = argv[++i];
        } else if (strcmp(argv[i], "--progress") == 0 && i + 1 < argc) {
            opts.progress_every = (size_t)strtoull(argv[++i], NULL, 10);
        } else if ((strcmp(argv[i], "-j") == 0 || strcmp(argv[i], "--jobs") == 0) &&
                   i + 1 < argc) {
            opts.num_threads = atoi(argv[++i]);
            if (opts.num_threads < 1) {
                opts.num_threads = 1;
            }
            if (opts.num_threads > 64) {
                opts.num_threads = 64;
            }
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            opts.verbose = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            fprintf(stderr,
                    "Usage: %s [input.pdf|input_dir] [--normalize] [--count-graphemes]\n"
                    "          [--decoder-only] [--sink /dev/null|path] [--progress N]\n"
                    "          [--jobs N] [-v]\n",
                    argv[0]);
            exit(0);
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "Error: unknown option '%s'\n", argv[i]);
            exit(1);
        } else {
            opts.input_path = argv[i];
        }
    }

    return opts;
}

static int process_page_buffer(const uint8_t *raw, size_t raw_len, FILE *sink,
                               pthread_mutex_t *sink_mutex, const options_t *opts, stats_t *stats,
                               work_bufs_t *wb) {
    if (raw_len == 0) {
        return 0;
    }

    decoder_utf8_validation_t validation = {0};
    const uint8_t *out_ptr = raw;
    size_t out_len = raw_len;
    double t0 = now_ms();

    bool valid = decoder_validate_utf8(raw, raw_len, &validation);
    stats->validate_ms += now_ms() - t0;
    stats->codepoints += validation.codepoints;

    if (!valid) {
        stats->invalid_pages++;
        return 0;
    }

    if (opts->normalize) {
        size_t need = raw_len * MAX_NORM_EXPAND + 64;
        size_t norm_len = 0;
        if (!work_bufs_ensure_norm(wb, need)) {
            fprintf(stderr, "Error: cannot grow normalization buffer\n");
            return 1;
        }

        t0 = now_ms();
        int status =
            decoder_normalize_text(raw, raw_len, DECODER_NFC, wb->norm_buf, wb->norm_cap,
                                   &norm_len);
        stats->normalize_ms += now_ms() - t0;
        if (status != DECODER_SUCCESS) {
            return 0;
        }

        out_ptr = wb->norm_buf;
        out_len = norm_len;
    }

    if (opts->count_graphemes) {
        t0 = now_ms();
        stats->graphemes += decoder_count_graphemes_utf8(out_ptr, out_len);
        stats->grapheme_ms += now_ms() - t0;
    }

    t0 = now_ms();
    if (sink_mutex) {
        pthread_mutex_lock(sink_mutex);
    }
    if (fwrite(out_ptr, 1, out_len, sink) != out_len) {
        if (sink_mutex) {
            pthread_mutex_unlock(sink_mutex);
        }
        fprintf(stderr, "Error: failed writing sink '%s'\n", opts->sink_path);
        return 1;
    }
    if (fwrite(PAGE_SEPARATOR, 1, strlen(PAGE_SEPARATOR), sink) != strlen(PAGE_SEPARATOR)) {
        if (sink_mutex) {
            pthread_mutex_unlock(sink_mutex);
        }
        fprintf(stderr, "Error: failed writing sink separator '%s'\n", opts->sink_path);
        return 1;
    }
    if (sink_mutex) {
        pthread_mutex_unlock(sink_mutex);
    }
    stats->write_ms += now_ms() - t0;
    stats->output_bytes += out_len + strlen(PAGE_SEPARATOR);
    return 0;
}

static int process_single_pdf(fz_context *ctx, const pdf_item_t *item, FILE *sink,
                              pthread_mutex_t *sink_mutex, const options_t *opts, stats_t *stats,
                              work_bufs_t *wb) {
    fz_document *doc = NULL;
    fz_var(doc);

    fz_try(ctx) {
        doc = fz_open_document(ctx, item->path);
    }
    fz_catch(ctx) {
        fprintf(stderr, "Warning: cannot open '%s': %s\n", item->path, fz_caught_message(ctx));
        stats->skipped_files++;
        return 1;
    }

    int page_count = fz_count_pages(ctx, doc);
    stats->files++;
    stats->pages += (size_t)page_count;
    stats->input_pdf_bytes += item->pdf_bytes;

    for (int page_idx = 0; page_idx < page_count; page_idx++) {
        fz_buffer *buf = fz_new_buffer(ctx, INITIAL_BUF_SIZE);
        double t0 = now_ms();
        int rc = extract_page_text(ctx, doc, page_idx, buf);
        stats->extract_ms += now_ms() - t0;

        if (rc != 0) {
            fz_drop_buffer(ctx, buf);
            continue;
        }

        unsigned char *raw = NULL;
        size_t raw_len = fz_buffer_storage(ctx, buf, &raw);
        stats->extracted_bytes += raw_len;

        if (process_page_buffer(raw, raw_len, sink, sink_mutex, opts, stats, wb) != 0) {
            fz_drop_buffer(ctx, buf);
            fz_drop_document(ctx, doc);
            return 1;
        }

        fz_drop_buffer(ctx, buf);
    }

    fz_drop_document(ctx, doc);
    return 0;
}

static void merge_stats(stats_t *dst, const stats_t *src) {
    dst->files += src->files;
    dst->skipped_files += src->skipped_files;
    dst->pages += src->pages;
    dst->input_pdf_bytes += src->input_pdf_bytes;
    dst->extracted_bytes += src->extracted_bytes;
    dst->output_bytes += src->output_bytes;
    dst->codepoints += src->codepoints;
    dst->graphemes += src->graphemes;
    dst->invalid_pages += src->invalid_pages;
    dst->extract_ms += src->extract_ms;
    dst->validate_ms += src->validate_ms;
    dst->normalize_ms += src->normalize_ms;
    dst->grapheme_ms += src->grapheme_ms;
    dst->write_ms += src->write_ms;
}

static void *worker_thread(void *arg) {
    work_queue_t *queue = (work_queue_t *)arg;
    int thread_index = 0;

    pthread_mutex_lock(&queue->queue_mutex);
    thread_index = queue->thread_counter++;
    pthread_mutex_unlock(&queue->queue_mutex);

    stats_t *my_stats = &queue->thread_stats[thread_index];
    work_bufs_t wb;
    work_bufs_init(&wb);

    fz_context *ctx = fz_clone_context(queue->base_ctx);
    if (!ctx) {
        fprintf(stderr, "Error: cannot clone MuPDF context for thread %d\n", thread_index);
        work_bufs_free(&wb);
        return NULL;
    }

    while (true) {
        size_t idx;

        pthread_mutex_lock(&queue->queue_mutex);
        idx = queue->next_index++;
        pthread_mutex_unlock(&queue->queue_mutex);

        if (idx >= queue->list->count) {
            break;
        }

        if (queue->opts->verbose) {
            pthread_mutex_lock(&queue->print_mutex);
            fprintf(stderr, "[T%d] [%zu/%zu] %s\n", thread_index, idx + 1, queue->list->count,
                    queue->list->items[idx].path);
            pthread_mutex_unlock(&queue->print_mutex);
        } else if (queue->opts->progress_every > 0 &&
                   (((idx + 1) % queue->opts->progress_every) == 0 ||
                    (idx + 1) == queue->list->count)) {
            pthread_mutex_lock(&queue->print_mutex);
            fprintf(stderr, "  progress: %zu/%zu PDFs\n", idx + 1, queue->list->count);
            pthread_mutex_unlock(&queue->print_mutex);
        }

        if (process_single_pdf(ctx, &queue->list->items[idx], queue->sink, &queue->sink_mutex,
                               queue->opts, my_stats, &wb) != 0) {
            break;
        }
    }

    fz_drop_context(ctx);
    work_bufs_free(&wb);
    return NULL;
}

static int preload_single_pdf_texts(fz_context *ctx, const pdf_item_t *item, page_text_list_t *pages,
                                    stats_t *stats) {
    fz_document *doc = NULL;
    fz_var(doc);

    fz_try(ctx) {
        doc = fz_open_document(ctx, item->path);
    }
    fz_catch(ctx) {
        fprintf(stderr, "Warning: cannot open '%s': %s\n", item->path, fz_caught_message(ctx));
        stats->skipped_files++;
        return 1;
    }

    int page_count = fz_count_pages(ctx, doc);
    stats->files++;
    stats->pages += (size_t)page_count;
    stats->input_pdf_bytes += item->pdf_bytes;

    for (int page_idx = 0; page_idx < page_count; page_idx++) {
        fz_buffer *buf = fz_new_buffer(ctx, INITIAL_BUF_SIZE);
        double t0 = now_ms();
        int rc = extract_page_text(ctx, doc, page_idx, buf);
        stats->extract_ms += now_ms() - t0;

        if (rc != 0) {
            fz_drop_buffer(ctx, buf);
            continue;
        }

        unsigned char *raw = NULL;
        size_t raw_len = fz_buffer_storage(ctx, buf, &raw);
        stats->extracted_bytes += raw_len;

        if (raw_len > 0 && !page_text_list_push_copy(pages, raw, raw_len)) {
            fprintf(stderr, "Error: cannot store preloaded page text\n");
            fz_drop_buffer(ctx, buf);
            fz_drop_document(ctx, doc);
            return 1;
        }

        fz_drop_buffer(ctx, buf);
    }

    fz_drop_document(ctx, doc);
    return 0;
}

static int preload_all_pages(fz_context *ctx, const pdf_list_t *list, const options_t *opts,
                             page_text_list_t *pages, stats_t *stats) {
    for (size_t i = 0; i < list->count; i++) {
        if (opts->verbose) {
            fprintf(stderr, "[preload %zu/%zu] %s\n", i + 1, list->count, list->items[i].path);
        } else if (opts->progress_every > 0 &&
                   ((i + 1) == list->count || ((i + 1) % opts->progress_every) == 0)) {
            fprintf(stderr, "  preload: %zu/%zu PDFs\n", i + 1, list->count);
        }

        if (preload_single_pdf_texts(ctx, &list->items[i], pages, stats) != 0) {
            return 1;
        }
    }

    return 0;
}

static int process_preloaded_pages(const page_text_list_t *pages, FILE *sink, const options_t *opts,
                                   stats_t *stats) {
    work_bufs_t wb;
    work_bufs_init(&wb);

    for (size_t i = 0; i < pages->count; i++) {
        if (opts->verbose) {
            fprintf(stderr, "[decoder %zu/%zu] %zu bytes\n", i + 1, pages->count, pages->items[i].len);
        } else if (opts->progress_every > 0 &&
                   ((i + 1) == pages->count || ((i + 1) % opts->progress_every) == 0)) {
            fprintf(stderr, "  decoder: %zu/%zu pages\n", i + 1, pages->count);
        }

        if (process_page_buffer(pages->items[i].data, pages->items[i].len, sink, NULL, opts, stats,
                                &wb) != 0) {
            work_bufs_free(&wb);
            return 1;
        }
    }

    work_bufs_free(&wb);
    return 0;
}

static void print_stats(const stats_t *stats, const options_t *opts) {
    double seconds = stats->total_ms / 1000.0;
    double pdf_mb = stats->input_pdf_bytes / (1024.0 * 1024.0);
    double text_mb = stats->extracted_bytes / (1024.0 * 1024.0);

    printf("\n╔══════════════════════════════════════════════════════════════════╗\n");
    printf("║                MuPDF + Decoder PDF Benchmark                   ║\n");
    printf("╚══════════════════════════════════════════════════════════════════╝\n");
    printf("input:            %s\n", opts->input_path);
    printf("sink:             %s\n", opts->sink_path);
    printf("mode:             %s\n",
           opts->decoder_only ? "decoder-only (MuPDF preload excluded)" : "end-to-end");
    printf("normalize:        %s\n", opts->normalize ? "on (NFC)" : "off");
    printf("count_graphemes:  %s\n", opts->count_graphemes ? "on" : "off");
    printf("threads:          %d\n", opts->num_threads);
    printf("\n");
    printf("files:            %zu\n", stats->files);
    printf("skipped_files:    %zu\n", stats->skipped_files);
    printf("pages:            %zu\n", stats->pages);
    printf("input_pdf_bytes:  %zu (%.2f GiB)\n", stats->input_pdf_bytes,
           stats->input_pdf_bytes / (1024.0 * 1024.0 * 1024.0));
    printf("extracted_bytes:  %zu (%.2f GiB)\n", stats->extracted_bytes,
           stats->extracted_bytes / (1024.0 * 1024.0 * 1024.0));
    printf("output_bytes:     %zu (%.2f GiB)\n", stats->output_bytes,
           stats->output_bytes / (1024.0 * 1024.0 * 1024.0));
    printf("codepoints:       %zu\n", stats->codepoints);
    if (opts->count_graphemes) {
        printf("graphemes:        %zu\n", stats->graphemes);
    }
    printf("invalid_pages:    %zu\n", stats->invalid_pages);
    printf("\n");
    if (opts->decoder_only) {
        printf("preload_extract_ms: %.1f\n", stats->extract_ms);
    } else {
        printf("extract_ms:       %.1f\n", stats->extract_ms);
    }
    printf("validate_ms:      %.1f\n", stats->validate_ms);
    if (opts->normalize) {
        printf("normalize_ms:     %.1f\n", stats->normalize_ms);
    }
    if (opts->count_graphemes) {
        printf("grapheme_ms:      %.1f\n", stats->grapheme_ms);
    }
    printf("write_ms:         %.1f\n", stats->write_ms);
    printf("total_wall_ms:    %.1f\n", stats->total_ms);
    if (opts->num_threads > 1) {
        printf("note:             stage *_ms values are summed worker CPU-time in parallel mode\n");
    }
    printf("\n");
    if (seconds > 0.0) {
        printf("pdf_throughput:   %.1f MB/s\n", pdf_mb / seconds);
        printf("text_throughput:  %.1f MB/s\n", text_mb / seconds);
        printf("codepoint_rate:   %.1f Mcp/s\n", (double)stats->codepoints / 1000000.0 / seconds);
        printf("files_per_sec:    %.2f\n", (double)stats->files / seconds);
        printf("pages_per_sec:    %.2f\n", (double)stats->pages / seconds);
    }
}

int main(int argc, char **argv) {
    options_t opts = parse_options(argc, argv);
    pdf_list_t list;
    page_text_list_t pages;
    stats_t stats = {0};
    work_bufs_t wb;
    double wall_t0 = now_ms();

    pdf_list_init(&list);
    page_text_list_init(&pages);
    if (opts.decoder_only && opts.num_threads != 1) {
        fprintf(stderr, "Note: --decoder-only currently runs single-threaded; ignoring --jobs %d\n",
                opts.num_threads);
        opts.num_threads = 1;
    }
    if (collect_pdfs(opts.input_path, &list) != 0 || list.count == 0) {
        fprintf(stderr, "Error: no PDF inputs found under '%s'\n", opts.input_path);
        pdf_list_free(&list);
        page_text_list_free(&pages);
        return 1;
    }

    FILE *sink = fopen(opts.sink_path, "wb");
    if (!sink) {
        fprintf(stderr, "Error: cannot open sink '%s': %s\n", opts.sink_path, strerror(errno));
        pdf_list_free(&list);
        page_text_list_free(&pages);
        return 1;
    }

    decoder_pipeline_init();
    work_bufs_init(&wb);
    init_mupdf_locks();

    fz_context *ctx = fz_new_context(NULL, &g_fz_locks, FZ_STORE_DEFAULT);
    if (!ctx) {
        fprintf(stderr, "Error: cannot init MuPDF context\n");
        work_bufs_free(&wb);
        decoder_pipeline_cleanup();
        fclose(sink);
        pdf_list_free(&list);
        page_text_list_free(&pages);
        destroy_mupdf_locks();
        return 1;
    }

    fz_register_document_handlers(ctx);

    fprintf(stderr, "Benchmarking %zu PDFs from %s\n", list.count, opts.input_path);
    if (opts.decoder_only) {
        fprintf(stderr, "Preloading MuPDF text into RAM before timed Decoder pass\n");
        if (preload_all_pages(ctx, &list, &opts, &pages, &stats) != 0) {
            fz_drop_context(ctx);
            work_bufs_free(&wb);
            decoder_pipeline_cleanup();
            fclose(sink);
            pdf_list_free(&list);
            page_text_list_free(&pages);
            destroy_mupdf_locks();
            return 1;
        }

        fflush(sink);
        wall_t0 = now_ms();
        if (process_preloaded_pages(&pages, sink, &opts, &stats) != 0) {
            fz_drop_context(ctx);
            work_bufs_free(&wb);
            decoder_pipeline_cleanup();
            fclose(sink);
            pdf_list_free(&list);
            page_text_list_free(&pages);
            destroy_mupdf_locks();
            return 1;
        }
    } else if (opts.num_threads <= 1 || list.count <= 1) {
        for (size_t i = 0; i < list.count; i++) {
            if (opts.verbose) {
                fprintf(stderr, "[%zu/%zu] %s\n", i + 1, list.count, list.items[i].path);
            } else if (opts.progress_every > 0 &&
                       ((i + 1) == list.count || ((i + 1) % opts.progress_every) == 0)) {
                fprintf(stderr, "  progress: %zu/%zu PDFs\n", i + 1, list.count);
            }

            if (process_single_pdf(ctx, &list.items[i], sink, NULL, &opts, &stats, &wb) != 0) {
                break;
            }
        }
    } else {
        int nthreads = opts.num_threads;
        if ((size_t)nthreads > list.count) {
            nthreads = (int)list.count;
        }

        pthread_t *threads = calloc((size_t)nthreads, sizeof(pthread_t));
        stats_t *thread_stats = calloc((size_t)nthreads, sizeof(stats_t));
        work_queue_t queue = {
            .list = &list,
            .opts = &opts,
            .next_index = 0,
            .thread_counter = 0,
            .base_ctx = ctx,
            .sink = sink,
            .queue_mutex = PTHREAD_MUTEX_INITIALIZER,
            .sink_mutex = PTHREAD_MUTEX_INITIALIZER,
            .print_mutex = PTHREAD_MUTEX_INITIALIZER,
            .thread_stats = thread_stats,
        };

        if (!threads || !thread_stats) {
            fprintf(stderr, "Error: cannot allocate thread state\n");
            free(threads);
            free(thread_stats);
            fz_drop_context(ctx);
            work_bufs_free(&wb);
            decoder_pipeline_cleanup();
            fclose(sink);
            pdf_list_free(&list);
            destroy_mupdf_locks();
            return 1;
        }

        fprintf(stderr, "Using %d worker threads\n", nthreads);
        for (int t = 0; t < nthreads; t++) {
            int rc = pthread_create(&threads[t], NULL, worker_thread, &queue);
            if (rc != 0) {
                fprintf(stderr, "Error: cannot start thread %d: %s\n", t, strerror(rc));
                nthreads = t;
                break;
            }
        }

        for (int t = 0; t < nthreads; t++) {
            pthread_join(threads[t], NULL);
        }
        for (int t = 0; t < nthreads; t++) {
            merge_stats(&stats, &thread_stats[t]);
        }

        free(threads);
        free(thread_stats);
    }

    fflush(sink);
    stats.total_ms = now_ms() - wall_t0;
    print_stats(&stats, &opts);

    fz_drop_context(ctx);
    work_bufs_free(&wb);
    decoder_pipeline_cleanup();
    fclose(sink);
    pdf_list_free(&list);
    page_text_list_free(&pages);
    destroy_mupdf_locks();
    return 0;
}
