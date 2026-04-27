/**
 * =============================================================================
 * pdf_normalize — PDF to Normalized UTF-8 Text
 * Copyright (c) 2025 Ugur Toprakdeviren
 *
 * Extracts text from PDF using MuPDF, normalizes it to NFC using Decoder,
 * and writes clean UTF-8 output.
 *
 * Pipeline:
 *   MuPDF (text extraction) → Decoder (validate + NFC normalize) → UTF-8 .txt
 *
 * Supports single files, recursive directory traversal, and parallel processing.
 *
 * Usage:
 *   pdf_normalize input.pdf                          # → stdout
 *   pdf_normalize input.pdf -o output.txt            # → file
 *   pdf_normalize ./pdfs/ -o ./output/               # → directory (recursive)
 *   pdf_normalize ./pdfs/ -o ./output/ -j 8          # → parallel (8 threads)
 *   pdf_normalize input.pdf -f nfkc --sanitize       # → NFKC + LLM sanitize
 *   pdf_normalize input.pdf --pages 1-5              # → specific page range
 *
 * Build:
 *   make pdf-normalize
 * =============================================================================
 */

#include <dirent.h>
#include <errno.h>
#include <ctype.h>
#include <libgen.h>
#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>

/* MuPDF — PDF text extraction */
#include <mupdf/fitz.h>

/* Decoder — Unicode processing (our API, not MuPDF's internal stuff) */
#include <decoder.h>

/* ─── Configuration ──────────────────────────────────────────────────────── */

#define INITIAL_BUF_SIZE (1024 * 1024) /* 1 MB initial buffer          */
#define MAX_NORM_EXPAND 4              /* worst-case NFC expansion ×4  */
#define PAGE_SEPARATOR "\n\n"          /* between pages                */
#define VERSION_STRING "pdf_normalize 1.4.0"
#define PATH_MAX_LEN 4096
#define BATCH_SIZE 4 /* work items dequeued per lock  */

/* ─── Timing ─────────────────────────────────────────────────────────────── */

static double get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

/* ─── Types ──────────────────────────────────────────────────────────────── */

typedef struct {
    const char *input_path;
    const char *output_path;           /* NULL → stdout */
    decoder_normalization_form_t form; /* NFC by default */
    enum {
        OUTPUT_TEXT = 0,
        OUTPUT_MARKDOWN = 1,
    } output_format;
    bool sanitize;                     /* apply LLM sanitization preset */
    bool repair_hyphens;               /* join high-confidence line-wrap hyphen splits */
    bool repair_glyphs;                /* conservative glyph repair on suspicious tokens */
    bool unwrap;                       /* join soft line breaks (paragraph reflow) */
    bool layout_aware;                 /* reorder blocks and suppress decorative tails */
    bool pagination;                   /* emit page separators/headings */
    bool verbose;
    bool show_stats;
    bool recursive;  /* directory mode auto-detected */
    int page_start;  /* 1-indexed, 0 = all */
    int page_end;    /* 1-indexed, 0 = all */
    int num_threads; /* -j N, 0 or 1 = single-threaded */
} options_t;

typedef struct {
    size_t total_files;
    size_t total_pages;
    size_t skipped_files;
    size_t extracted_bytes;
    size_t normalized_bytes;
    size_t codepoints;
    size_t invalid_sequences;
    size_t mupdf_warnings;
    double extract_time_ms;
    double normalize_time_ms;
    double sanitize_time_ms;
    double total_time_ms;
} stats_t;

/**
 * Reusable working buffers for text processing.
 * Allocated once per worker (or once in single-threaded mode) and reused
 * across all pages/files to avoid repeated malloc/free per page.
 */
typedef struct {
    uint8_t *norm; /* normalization output buffer */
    size_t norm_cap;
    uint8_t *san; /* sanitization output buffer  */
    size_t san_cap;
    uint8_t *accum; /* accumulated file output     */
    size_t accum_len;
    size_t accum_cap;
} work_bufs_t;

static void work_bufs_init(work_bufs_t *wb) {
    wb->norm_cap = INITIAL_BUF_SIZE * MAX_NORM_EXPAND;
    wb->norm = malloc(wb->norm_cap);
    wb->san_cap = INITIAL_BUF_SIZE;
    wb->san = malloc(wb->san_cap);
    wb->accum_cap = INITIAL_BUF_SIZE * 2;
    wb->accum_len = 0;
    wb->accum = malloc(wb->accum_cap);
}

static void work_bufs_free(work_bufs_t *wb) {
    free(wb->norm);
    free(wb->san);
    free(wb->accum);
    memset(wb, 0, sizeof(*wb));
}

/** Ensure norm buffer can hold `need` bytes. */
static void work_bufs_ensure_norm(work_bufs_t *wb, size_t need) {
    if (need <= wb->norm_cap)
        return;
    wb->norm_cap = need + need / 2; /* 1.5× growth */
    wb->norm = realloc(wb->norm, wb->norm_cap);
}

/** Ensure sanitization buffer can hold `need` bytes. */
static void work_bufs_ensure_san(work_bufs_t *wb, size_t need) {
    if (need <= wb->san_cap)
        return;
    wb->san_cap = need + need / 2;
    wb->san = realloc(wb->san, wb->san_cap);
}

/** Append data to accumulation buffer, growing as needed. */
static void work_bufs_append(work_bufs_t *wb, const uint8_t *data, size_t len) {
    if (wb->accum_len + len > wb->accum_cap) {
        while (wb->accum_len + len > wb->accum_cap)
            wb->accum_cap *= 2;
        wb->accum = realloc(wb->accum, wb->accum_cap);
    }
    memcpy(wb->accum + wb->accum_len, data, len);
    wb->accum_len += len;
}

static void work_bufs_append_cstr(work_bufs_t *wb, const char *text) {
    work_bufs_append(wb, (const uint8_t *)text, strlen(text));
}

static bool is_horizontal_space_byte(uint8_t ch) {
    return ch == ' ' || ch == '\t' || ch == '\v' || ch == '\f' || ch == '\r';
}

static void fz_append_collapsed_inline_spacing(fz_context *ctx, fz_buffer *dst,
                                               const unsigned char *data, size_t len) {
    bool pending_space = false;
    bool wrote_any = false;

    for (size_t i = 0; i < len; i++) {
        uint8_t ch = data[i];

        if (ch == '\r')
            continue;
        if (ch == '\n') {
            pending_space = false;
            fz_append_byte(ctx, dst, '\n');
            wrote_any = false;
            continue;
        }

        if (is_horizontal_space_byte(ch)) {
            pending_space = wrote_any;
            continue;
        }

        if (pending_space) {
            fz_append_byte(ctx, dst, ' ');
            pending_space = false;
        }

        fz_append_byte(ctx, dst, ch);
        wrote_any = true;
    }
}

static void work_bufs_append_collapsed_inline_spacing(work_bufs_t *wb, const uint8_t *data,
                                                      size_t len) {
    bool pending_space = false;
    bool wrote_any = false;

    for (size_t i = 0; i < len; i++) {
        uint8_t ch = data[i];

        if (ch == '\r')
            continue;
        if (ch == '\n') {
            pending_space = false;
            work_bufs_append(wb, (const uint8_t *)"\n", 1);
            wrote_any = false;
            continue;
        }

        if (is_horizontal_space_byte(ch)) {
            pending_space = wrote_any;
            continue;
        }

        if (pending_space) {
            work_bufs_append(wb, (const uint8_t *)" ", 1);
            pending_space = false;
        }

        work_bufs_append(wb, &ch, 1);
        wrote_any = true;
    }
}

/* ─── MuPDF Threading Locks ──────────────────────────────────────────────── */

/*
 * MuPDF requires a fz_locks_context with FZ_LOCK_MAX mutexes to support
 * fz_clone_context() for multithreading. Without these, clone returns NULL.
 */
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

static void init_mupdf_locks(void) {
    for (int i = 0; i < FZ_LOCK_MAX; i++)
        pthread_mutex_init(&g_mupdf_locks[i], NULL);
}

static void destroy_mupdf_locks(void) {
    for (int i = 0; i < FZ_LOCK_MAX; i++)
        pthread_mutex_destroy(&g_mupdf_locks[i]);
}

/* ─── MuPDF Warning Suppression ──────────────────────────────────────────── */

static bool g_verbose = false;
static size_t g_mupdf_warnings = 0;
static pthread_mutex_t g_warn_mutex = PTHREAD_MUTEX_INITIALIZER;

static void mupdf_warn_cb(void *user, const char *message) {
    (void)user;
    pthread_mutex_lock(&g_warn_mutex);
    g_mupdf_warnings++;
    pthread_mutex_unlock(&g_warn_mutex);
    if (g_verbose) {
        fprintf(stderr, "  [mupdf] %s\n", message);
    }
}

static void mupdf_error_cb(void *user, const char *message) {
    (void)user;
    pthread_mutex_lock(&g_warn_mutex);
    g_mupdf_warnings++;
    pthread_mutex_unlock(&g_warn_mutex);
    if (g_verbose) {
        fprintf(stderr, "  [mupdf error] %s\n", message);
    }
}

/* ─── Usage ──────────────────────────────────────────────────────────────── */

static void print_usage_unwrap(void) {
    fprintf(stderr,
            "\nLine Unwrap (--unwrap):\n"
            "  Joins soft line breaks from PDF column layout into flowing paragraphs.\n"
            "  Preserves paragraph boundaries (double newlines, sentence endings).\n"
            "  Automatically enabled with --sanitize. Disable with --no-unwrap.\n");
}

static void print_usage(const char *prog) {
    fprintf(stderr,
            "%s\n\n"
            "Usage: %s <input.pdf|input_dir> [options]\n\n"
            "Options:\n"
            "  -o, --output <path>   Output file or directory\n"
            "  -f, --form <form>     Normalization form: nfc, nfd, nfkc, nfkd (default: nfc)\n"
            "  --txt                 Save as .txt (default)\n"
            "  --md                  Save as .md\n"
            "  --format <fmt>        Legacy format selector: text or md\n"
            "  -s, --sanitize        Apply LLM sanitization preset (strip control/format chars)\n"
            "  --repair              Enable default text repairs (default)\n"
            "  --no-repair           Disable hyphen + glyph repairs\n"
            "  --repair-hyphens      Enable hyphen repair explicitly\n"
            "  --repair-glyphs       Enable glyph repair explicitly\n"
            "  --no-repair-hyphens   Disable hyphen repair\n"
            "  --no-repair-glyphs    Disable glyph repair\n"
            "  --unwrap              Join soft line breaks into flowing paragraphs\n"
            "  --layout-aware        Enable layout-aware extraction (default)\n"
            "  --no-layout-aware     Disable layout-aware extraction\n"
            "  --pagination          Preserve page boundaries in output\n"
            "  --no-pagination       Do not emit page separators/headings (default)\n"
            "  -p, --pages <range>   Page range, e.g. '1-5' or '3' (default: all)\n"
            "  -j, --jobs <N>        Parallel processing with N threads (directory mode only)\n"
            "  -v, --verbose         Verbose output to stderr\n"
            "  --stats               Print statistics to stderr\n"
            "  -h, --help            Show this help\n"
            "  --version             Show version\n\n"
            "Single file mode:\n"
            "  %s book.pdf --txt              # writes book.txt next to input\n"
            "  %s book.pdf --md               # writes book.md next to input\n"
            "  %s paper.pdf -f nfkc --sanitize -o clean.txt\n\n"
            "Directory mode (recursive, parallel):\n"
            "  %s ./library/ -o ./output/\n"
            "  %s ./library/ -o ./output/ -j 8\n"
            "  Recursively finds all .pdf files and mirrors the directory structure.\n"
            "  e.g. ./library/sub/book.pdf → ./output/sub/book.txt\n\n"
            "Pipeline:\n"
            "  MuPDF (extract) → Decoder validate_utf8 → Decoder normalize_text → UTF-8\n",
            VERSION_STRING, prog, prog, prog, prog, prog, prog);
            
    print_usage_unwrap();
}

/* ─── Option Parsing ─────────────────────────────────────────────────────── */

static decoder_normalization_form_t parse_form(const char *s) {
    if (strcasecmp(s, "nfc") == 0)
        return DECODER_NFC;
    if (strcasecmp(s, "nfd") == 0)
        return DECODER_NFD;
    if (strcasecmp(s, "nfkc") == 0)
        return DECODER_NFKC;
    if (strcasecmp(s, "nfkd") == 0)
        return DECODER_NFKD;
    fprintf(stderr, "Error: unknown normalization form '%s' (use nfc/nfd/nfkc/nfkd)\n", s);
    exit(1);
}

static void append_mode_flag(char *dst, size_t cap, const char *suffix) {
    size_t used = strlen(dst);

    if (used >= cap)
        return;

    (void)snprintf(dst + used, cap - used, "%s", suffix);
}

static void format_processing_flags(const options_t *opts, char *dst, size_t cap) {
    if (cap == 0)
        return;

    dst[0] = '\0';
    if (opts->sanitize)
        append_mode_flag(dst, cap, " + sanitize");
    if (opts->repair_hyphens)
        append_mode_flag(dst, cap, " + repair-hyphens");
    if (opts->repair_glyphs)
        append_mode_flag(dst, cap, " + repair-glyphs");
    if (opts->layout_aware)
        append_mode_flag(dst, cap, " + layout-aware");
    if (opts->pagination)
        append_mode_flag(dst, cap, " + pagination");
    if (opts->unwrap && !opts->sanitize)
        append_mode_flag(dst, cap, " + unwrap");
    if (opts->output_format == OUTPUT_MARKDOWN)
        append_mode_flag(dst, cap, " + md");
}

static int parse_output_format(const char *s) {
    if (strcasecmp(s, "text") == 0 || strcasecmp(s, "txt") == 0)
        return OUTPUT_TEXT;
    if (strcasecmp(s, "md") == 0 || strcasecmp(s, "markdown") == 0)
        return OUTPUT_MARKDOWN;

    fprintf(stderr, "Error: unknown output format '%s' (use text or md)\n", s);
    exit(1);
}

static bool parse_page_range(const char *s, int *start, int *end) {
    char *dash = strchr(s, '-');
    if (dash) {
        *start = atoi(s);
        *end = atoi(dash + 1);
    } else {
        *start = *end = atoi(s);
    }
    return (*start > 0 && *end >= *start);
}

static bool is_directory(const char *path) {
    struct stat st;
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode));
}

static bool has_ebook_extension(const char *name) {
    size_t len = strlen(name);
    if (len < 5)
        return false;
    if (strcasecmp(name + len - 4, ".pdf") == 0)
        return true;
    if (len >= 6 && strcasecmp(name + len - 5, ".epub") == 0)
        return true;
    return false;
}

static options_t parse_options(int argc, char **argv) {
    options_t opts = {
        .input_path = NULL,
        .output_path = NULL,
        .form = DECODER_NFC,
        .output_format = OUTPUT_TEXT,
        .sanitize = false,
        .repair_hyphens = true,
        .repair_glyphs = true,
        .unwrap = false,
        .layout_aware = true,
        .pagination = false,
        .verbose = false,
        .show_stats = false,
        .recursive = false,
        .page_start = 0,
        .page_end = 0,
        .num_threads = 1,
    };

    bool explicit_no_unwrap = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            exit(0);
        }
        if (strcmp(argv[i], "--version") == 0) {
            printf("%s (Decoder %s)\n", VERSION_STRING, DECODER_VERSION_FULL);
            exit(0);
        }
        if ((strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0) && i + 1 < argc) {
            opts.output_path = argv[++i];
        } else if ((strcmp(argv[i], "-f") == 0 || strcmp(argv[i], "--form") == 0) && i + 1 < argc) {
            opts.form = parse_form(argv[++i]);
        } else if (strcmp(argv[i], "--txt") == 0 || strcmp(argv[i], "--text") == 0) {
            opts.output_format = OUTPUT_TEXT;
        } else if (strcmp(argv[i], "--md") == 0 || strcmp(argv[i], "--markdown") == 0) {
            opts.output_format = OUTPUT_MARKDOWN;
        } else if (strcmp(argv[i], "--format") == 0 && i + 1 < argc) {
            opts.output_format = parse_output_format(argv[++i]);
        } else if ((strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--pages") == 0) &&
                   i + 1 < argc) {
            if (!parse_page_range(argv[++i], &opts.page_start, &opts.page_end)) {
                fprintf(stderr, "Error: invalid page range '%s'\n", argv[i]);
                exit(1);
            }
        } else if ((strcmp(argv[i], "-j") == 0 || strcmp(argv[i], "--jobs") == 0) && i + 1 < argc) {
            opts.num_threads = atoi(argv[++i]);
            if (opts.num_threads < 1)
                opts.num_threads = 1;
            if (opts.num_threads > 64)
                opts.num_threads = 64;
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--sanitize") == 0) {
            opts.sanitize = true;
        } else if (strcmp(argv[i], "--repair") == 0) {
            opts.repair_hyphens = true;
            opts.repair_glyphs = true;
        } else if (strcmp(argv[i], "--no-repair") == 0) {
            opts.repair_hyphens = false;
            opts.repair_glyphs = false;
        } else if (strcmp(argv[i], "--repair-hyphens") == 0) {
            opts.repair_hyphens = true;
        } else if (strcmp(argv[i], "--no-repair-hyphens") == 0) {
            opts.repair_hyphens = false;
        } else if (strcmp(argv[i], "--repair-glyphs") == 0) {
            opts.repair_glyphs = true;
        } else if (strcmp(argv[i], "--no-repair-glyphs") == 0) {
            opts.repair_glyphs = false;
        } else if (strcmp(argv[i], "--unwrap") == 0) {
            opts.unwrap = true;
        } else if (strcmp(argv[i], "--layout-aware") == 0) {
            opts.layout_aware = true;
        } else if (strcmp(argv[i], "--no-layout-aware") == 0) {
            opts.layout_aware = false;
        } else if (strcmp(argv[i], "--pagination") == 0) {
            opts.pagination = true;
        } else if (strcmp(argv[i], "--no-pagination") == 0) {
            opts.pagination = false;
        } else if (strcmp(argv[i], "--no-unwrap") == 0) {
            explicit_no_unwrap = true;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            opts.verbose = true;
        } else if (strcmp(argv[i], "--stats") == 0) {
            opts.show_stats = true;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "Error: unknown option '%s'\n", argv[i]);
            print_usage(argv[0]);
            exit(1);
        } else {
            opts.input_path = argv[i];
        }
    }

    if (!opts.input_path) {
        fprintf(stderr, "Error: no input PDF or directory specified\n\n");
        print_usage(argv[0]);
        exit(1);
    }

    opts.recursive = is_directory(opts.input_path);

    /* --sanitize implies --unwrap unless explicitly disabled */
    if (opts.sanitize && !explicit_no_unwrap)
        opts.unwrap = true;

    return opts;
}

/* ─── Filesystem Utilities ───────────────────────────────────────────────── */

static int mkdirp(const char *path) {
    char tmp[PATH_MAX_LEN];
    int n = snprintf(tmp, sizeof(tmp), "%s", path);
    if (n < 0 || (size_t)n >= sizeof(tmp))
        return -1;

    size_t len = strlen(tmp);
    if (len > 0 && tmp[len - 1] == '/')
        tmp[len - 1] = 0;

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
                return -1;
            *p = '/';
        }
    }
    return mkdir(tmp, 0755) == 0 || errno == EEXIST ? 0 : -1;
}

static void build_output_path(char *out, size_t out_cap, const char *output_base,
                              const char *rel_path, const options_t *opts) {
    char rel_copy[PATH_MAX_LEN];
    const char *ext = opts && opts->output_format == OUTPUT_MARKDOWN ? ".md" : ".txt";
    int n = snprintf(rel_copy, sizeof(rel_copy), "%s", rel_path);
    if (n > 0 && (size_t)n < sizeof(rel_copy)) {
        size_t len = (size_t)n;
        if (len >= 5 && strcasecmp(rel_copy + len - 5, ".epub") == 0)
            strcpy(rel_copy + len - 5, ext);
        else if (len >= 4 && strcasecmp(rel_copy + len - 4, ".pdf") == 0)
            strcpy(rel_copy + len - 4, ext);
    }
    snprintf(out, out_cap, "%s/%s", output_base, rel_copy);
}

static void build_single_file_output_path(char *out, size_t out_cap, const char *input_path,
                                          const options_t *opts) {
    const char *ext = opts && opts->output_format == OUTPUT_MARKDOWN ? ".md" : ".txt";
    int n = snprintf(out, out_cap, "%s", input_path);

    if (n < 0 || (size_t)n >= out_cap)
        return;

    size_t len = (size_t)n;
    if (len >= 5 && strcasecmp(out + len - 5, ".epub") == 0)
        strcpy(out + len - 5, ext);
    else if (len >= 4 && strcasecmp(out + len - 4, ".pdf") == 0)
        strcpy(out + len - 4, ext);
    else {
        snprintf(out + len, out_cap - len, "%s", ext);
    }
}

static int ensure_parent_dir(const char *filepath) {
    char tmp[PATH_MAX_LEN];
    snprintf(tmp, sizeof(tmp), "%s", filepath);
    char *last_slash = strrchr(tmp, '/');
    if (last_slash) {
        *last_slash = 0;
        return mkdirp(tmp);
    }
    return 0;
}

/* ─── MuPDF Text Extraction ──────────────────────────────────────────────── */

typedef struct {
    fz_rect bbox;
    float font_size;
    bool bold;
    bool italic;
    fz_buffer *text;
} layout_line_t;

typedef struct {
    layout_line_t *items;
    size_t count;
    size_t capacity;
} layout_line_list_t;

typedef struct {
    fz_rect bbox;
    float width;
    float height;
    size_t line_count;
    bool deferred;
    bool suppressed;
    int sort_group;
    int column_index;
    fz_buffer *text;
    layout_line_list_t lines;
} layout_block_t;

typedef struct {
    layout_block_t *items;
    size_t count;
    size_t capacity;
} layout_block_list_t;

static void layout_block_list_init(layout_block_list_t *list) {
    memset(list, 0, sizeof(*list));
}

static void layout_line_list_init(layout_line_list_t *list) {
    memset(list, 0, sizeof(*list));
}

static void layout_line_list_free(fz_context *ctx, layout_line_list_t *list) {
    if (list->items) {
        for (size_t i = 0; i < list->count; i++) {
            fz_drop_buffer(ctx, list->items[i].text);
        }
    }
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static layout_line_t *layout_line_list_push(layout_line_list_t *list) {
    if (list->count >= list->capacity) {
        size_t new_cap = list->capacity ? list->capacity * 2 : 8;
        layout_line_t *new_items = realloc(list->items, new_cap * sizeof(layout_line_t));
        if (!new_items)
            return NULL;
        list->items = new_items;
        list->capacity = new_cap;
    }

    layout_line_t *item = &list->items[list->count++];
    memset(item, 0, sizeof(*item));
    return item;
}

static void layout_block_list_free(fz_context *ctx, layout_block_list_t *list) {
    if (list->items) {
        for (size_t i = 0; i < list->count; i++) {
            layout_line_list_free(ctx, &list->items[i].lines);
            fz_drop_buffer(ctx, list->items[i].text);
        }
    }
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static layout_block_t *layout_block_list_push(layout_block_list_t *list) {
    if (list->count >= list->capacity) {
        size_t new_cap = list->capacity ? list->capacity * 2 : 16;
        layout_block_t *new_items = realloc(list->items, new_cap * sizeof(layout_block_t));
        if (!new_items)
            return NULL;
        list->items = new_items;
        list->capacity = new_cap;
    }

    layout_block_t *item = &list->items[list->count++];
    memset(item, 0, sizeof(*item));
    layout_line_list_init(&item->lines);
    return item;
}

static int compare_float_asc(const void *a, const void *b) {
    float left = *(const float *)a;
    float right = *(const float *)b;

    if (left < right)
        return -1;
    if (left > right)
        return 1;
    return 0;
}

typedef struct {
    size_t ascii_letters;
    size_t upper;
    size_t lower;
    size_t digits;
    size_t punctuation;
    size_t nonspace;
} layout_text_stats_t;

static bool ascii_contains_ci(const char *haystack, const char *needle) {
    size_t needle_len;

    if (!haystack || !needle)
        return false;

    needle_len = strlen(needle);
    if (needle_len == 0)
        return true;

    for (const char *p = haystack; *p; p++) {
        size_t i;
        for (i = 0; i < needle_len; i++) {
            unsigned char left = (unsigned char)p[i];
            unsigned char right = (unsigned char)needle[i];

            if (left == '\0')
                return false;
            if (left >= 'A' && left <= 'Z')
                left = (unsigned char)(left - 'A' + 'a');
            if (right >= 'A' && right <= 'Z')
                right = (unsigned char)(right - 'A' + 'a');
            if (left != right)
                break;
        }
        if (i == needle_len)
            return true;
    }

    return false;
}

static bool bytes_contains_literal(const unsigned char *raw, size_t len, const char *needle) {
    size_t needle_len;

    if (!raw || !needle)
        return false;

    needle_len = strlen(needle);
    if (needle_len == 0 || len < needle_len)
        return false;

    return memmem(raw, len, needle, needle_len) != NULL;
}

static layout_text_stats_t get_text_stats_from_bytes(const unsigned char *raw, size_t len) {
    layout_text_stats_t stats = {0};

    for (size_t i = 0; i < len; i++) {
        unsigned char ch = raw[i];

        if (!isspace(ch))
            stats.nonspace++;
        if (ch >= 0x80)
            continue;

        if (isalpha(ch)) {
            stats.ascii_letters++;
            if (isupper(ch))
                stats.upper++;
            else if (islower(ch))
                stats.lower++;
            continue;
        }

        if (isdigit(ch)) {
            stats.digits++;
            continue;
        }

        if (ispunct(ch))
            stats.punctuation++;
    }

    return stats;
}

static layout_text_stats_t get_layout_text_stats(fz_context *ctx, const layout_block_t *block) {
    unsigned char *raw = NULL;
    size_t len = fz_buffer_storage(ctx, block->text, &raw);

    return get_text_stats_from_bytes(raw, len);
}

static bool layout_block_is_page_number(fz_context *ctx, const layout_block_t *block) {
    layout_text_stats_t stats = get_layout_text_stats(ctx, block);

    if (stats.ascii_letters != 0)
        return false;
    if (stats.digits == 0 || stats.digits > 4)
        return false;
    if (stats.nonspace == 0 || stats.nonspace > 12)
        return false;

    return stats.digits + stats.punctuation == stats.nonspace;
}

static bool layout_block_is_decorative_branding(fz_context *ctx, const layout_block_t *block) {
    layout_text_stats_t stats = get_layout_text_stats(ctx, block);
    bool all_capsish;
    bool upper_dominant;
    bool footer_stub;
    bool short_block;

    if (stats.nonspace == 0)
        return false;

    all_capsish = stats.upper >= 4 && stats.upper * 5 >= stats.ascii_letters * 4 &&
                  stats.upper + 1 >= stats.lower * 4;
    upper_dominant = stats.upper >= 8 && stats.upper >= stats.lower * 3;
    footer_stub = block->line_count <= 3 && stats.nonspace <= 80 && stats.ascii_letters >= 4 &&
                  (stats.digits > 0 || stats.punctuation >= 2);
    short_block = block->line_count <= 6 && stats.nonspace <= 120;

    if ((all_capsish || upper_dominant) && short_block)
        return true;

    if (footer_stub)
        return true;

    return stats.upper >= 4 && stats.lower <= 1 && stats.nonspace <= 48 && block->line_count <= 3;
}

static bool layout_block_should_suppress(fz_context *ctx, const layout_block_t *block,
                                         fz_rect page_bounds, float body_bottom) {
    float page_height = page_bounds.y1 - page_bounds.y0;
    bool near_bottom = block->bbox.y0 > page_bounds.y1 - page_height * 0.22f;
    bool very_bottom = block->bbox.y0 > page_bounds.y1 - page_height * 0.12f;
    bool near_body_tail = body_bottom > 0.0f && block->bbox.y0 >= body_bottom - 6.0f;

    if ((very_bottom || near_bottom) && layout_block_is_page_number(ctx, block))
        return true;

    if ((near_bottom || near_body_tail) && layout_block_is_decorative_branding(ctx, block))
        return true;

    return false;
}

static int collect_layout_block_text(fz_context *ctx, fz_stext_block *block, fz_buffer *buf,
                                     layout_line_list_t *lines, size_t *line_count_out) {
    size_t line_count = 0;

    for (fz_stext_line *line = block->u.t.first_line; line; line = line->next) {
        bool line_has_text = false;
        layout_line_t *line_item = NULL;

        if (lines) {
            line_item = layout_line_list_push(lines);
            if (!line_item)
                return -1;
            line_item->bbox = line->bbox;
            line_item->text = fz_new_buffer(ctx, 64);
        }

        for (fz_stext_char *ch = line->first_char; ch; ch = ch->next) {
            const char *font_name = ch->font ? fz_font_name(ctx, ch->font) : NULL;

            fz_append_rune(ctx, buf, ch->c);
            if (line_item) {
                fz_append_rune(ctx, line_item->text, ch->c);
                if (ch->size > line_item->font_size)
                    line_item->font_size = ch->size;
                if ((ch->flags & FZ_STEXT_BOLD) != 0 || ascii_contains_ci(font_name, "Bold"))
                    line_item->bold = true;
                if (ascii_contains_ci(font_name, "Italic") || ascii_contains_ci(font_name, "Oblique"))
                    line_item->italic = true;
            }
            line_has_text = true;
        }
        if (line_has_text) {
            fz_append_byte(ctx, buf, '\n');
            line_count++;
            continue;
        }

        if (line_item) {
            fz_drop_buffer(ctx, line_item->text);
            lines->count--;
        }
    }

    if (line_count_out)
        *line_count_out = line_count;
    return 0;
}

static int collect_layout_blocks_recursive(fz_context *ctx, fz_stext_block *block,
                                           layout_block_list_t *blocks, float *max_width) {
    for (; block; block = block->next) {
        if (block->type == FZ_STEXT_BLOCK_TEXT && block->u.t.first_line) {
            layout_block_t *item = layout_block_list_push(blocks);
            if (!item)
                return -1;

            item->bbox = block->bbox;
            item->width = block->bbox.x1 - block->bbox.x0;
            item->height = block->bbox.y1 - block->bbox.y0;
            item->text = fz_new_buffer(ctx, 256);
            if (collect_layout_block_text(ctx, block, item->text, &item->lines,
                                          &item->line_count) != 0) {
                return -1;
            }

            if (item->width > *max_width)
                *max_width = item->width;
            continue;
        }

        if (block->type == FZ_STEXT_BLOCK_STRUCT && block->u.s.down &&
            collect_layout_blocks_recursive(ctx, block->u.s.down->first_block, blocks,
                                            max_width) != 0) {
            return -1;
        }
    }

    return 0;
}

static size_t trim_layout_line_range(const unsigned char *raw, size_t len, size_t *start_out);

static void append_layout_block_output(fz_context *ctx, fz_buffer *dst, layout_block_t *block,
                                       int *last_group) {
    if (*last_group >= 0 && !(*last_group == 1 && block->sort_group == 1)) {
        fz_append_byte(ctx, dst, '\n');
    }

    for (size_t i = 0; i < block->lines.count; i++) {
        unsigned char *raw = NULL;
        size_t len = fz_buffer_storage(ctx, block->lines.items[i].text, &raw);
        size_t start = 0;

        len = trim_layout_line_range(raw, len, &start);
        if (len <= start)
            continue;

        raw += start;
        len -= start;

        fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
        fz_append_byte(ctx, dst, '\n');
    }

    *last_group = block->sort_group;
}

static size_t trim_layout_line_range(const unsigned char *raw, size_t len, size_t *start_out) {
    size_t start = 0;

    while (start < len && isspace(raw[start]))
        start++;
    while (len > start && isspace(raw[len - 1]))
        len--;

    if (start_out)
        *start_out = start;
    return len;
}

static bool layout_line_has_contact_marker(fz_context *ctx, const layout_line_t *line);
static bool layout_line_is_contributor_label(fz_context *ctx, const layout_line_t *line);
static bool layout_line_is_edition(fz_context *ctx, const layout_line_t *line);

static bool layout_line_is_centered(const layout_line_t *line, fz_rect page_bounds) {
    float page_center = (page_bounds.x0 + page_bounds.x1) * 0.5f;
    float line_center = (line->bbox.x0 + line->bbox.x1) * 0.5f;
    float page_width = page_bounds.x1 - page_bounds.x0;

    return fabsf(line_center - page_center) <= fmaxf(16.0f, page_width * 0.14f);
}

static int layout_line_heading_level(fz_context *ctx, const layout_line_t *line, float body_font_size,
                                     fz_rect page_bounds) {
    unsigned char *raw = NULL;
    size_t len = fz_buffer_storage(ctx, line->text, &raw);
    size_t start = 0;
    layout_text_stats_t stats;
    bool centered;
    bool all_capsish;
    bool short_line;
    bool huge;
    bool large;

    len = trim_layout_line_range(raw, len, &start);
    if (len <= start || body_font_size <= 0.0f)
        return 0;
    if (layout_line_is_edition(ctx, line) || layout_line_is_contributor_label(ctx, line) ||
        layout_line_has_contact_marker(ctx, line))
        return 0;

    raw += start;
    len -= start;
    stats = get_text_stats_from_bytes(raw, len);
    centered = layout_line_is_centered(line, page_bounds);
    all_capsish = stats.ascii_letters >= 4 && stats.upper * 5 >= stats.ascii_letters * 4 &&
                  stats.lower <= 1;
    short_line = stats.nonspace > 0 && stats.nonspace <= 80;
    huge = line->font_size >= body_font_size * 1.75f;
    large = line->font_size >= body_font_size * 1.15f;

    if (line->bold && short_line && centered && (huge || all_capsish))
        return 1;
    if (line->bold && short_line && centered && large)
        return 2;

    return 0;
}

static bool layout_line_contains_ci(fz_context *ctx, const layout_line_t *line, const char *needle) {
    unsigned char *raw = NULL;
    size_t len = fz_buffer_storage(ctx, line->text, &raw);
    size_t start = 0;

    len = trim_layout_line_range(raw, len, &start);
    if (len <= start)
        return false;

    return ascii_contains_ci((const char *)raw + start, needle);
}

static bool layout_line_contains_literal(fz_context *ctx, const layout_line_t *line, const char *needle) {
    unsigned char *raw = NULL;
    size_t len = fz_buffer_storage(ctx, line->text, &raw);
    size_t start = 0;

    len = trim_layout_line_range(raw, len, &start);
    if (len <= start)
        return false;

    return bytes_contains_literal(raw + start, len - start, needle);
}

static bool layout_line_has_contact_marker(fz_context *ctx, const layout_line_t *line) {
    return layout_line_contains_ci(ctx, line, "tel:") ||
           layout_line_contains_ci(ctx, line, "fax") ||
           layout_line_contains_ci(ctx, line, "http://") ||
           layout_line_contains_ci(ctx, line, "https://") ||
           layout_line_contains_ci(ctx, line, "www.") ||
           layout_line_contains_ci(ctx, line, "e-mail") ||
           layout_line_contains_ci(ctx, line, "@");
}

static bool layout_line_is_contributor_label(fz_context *ctx, const layout_line_t *line) {
    return layout_line_contains_literal(ctx, line, "Hâzırlayan") ||
           layout_line_contains_literal(ctx, line, "Hazırlayan") ||
           layout_line_contains_ci(ctx, line, "hazırlayan") ||
           layout_line_contains_ci(ctx, line, "hazirlayan") ||
           layout_line_contains_ci(ctx, line, "edited by") ||
           layout_line_contains_ci(ctx, line, "prepared by") ||
           layout_line_contains_ci(ctx, line, "compiled by");
}

static bool layout_line_is_edition(fz_context *ctx, const layout_line_t *line) {
    return layout_line_contains_ci(ctx, line, "bask") ||
           layout_line_contains_ci(ctx, line, "basim") ||
           layout_line_contains_ci(ctx, line, "edition");
}

static bool layout_line_is_person_name(fz_context *ctx, const layout_line_t *line,
                                       fz_rect page_bounds) {
    unsigned char *raw = NULL;
    size_t len = fz_buffer_storage(ctx, line->text, &raw);
    size_t start = 0;
    layout_text_stats_t stats;

    len = trim_layout_line_range(raw, len, &start);
    if (len <= start)
        return false;

    raw += start;
    len -= start;
    stats = get_text_stats_from_bytes(raw, len);

    if (stats.nonspace == 0 || stats.nonspace > 48)
        return false;
    if (stats.digits != 0)
        return false;
    if (layout_line_has_contact_marker(ctx, line))
        return false;
    if (layout_line_is_edition(ctx, line) || layout_line_is_contributor_label(ctx, line))
        return false;
    if (!layout_line_is_centered(line, page_bounds))
        return false;

    return stats.ascii_letters >= 6 && stats.lower >= 2;
}

static bool layout_block_has_contact_markers(fz_context *ctx, const layout_block_t *block) {
    for (size_t i = 0; i < block->lines.count; i++) {
        if (layout_line_has_contact_marker(ctx, &block->lines.items[i]))
            return true;
    }
    return false;
}

static bool layout_block_is_display(fz_context *ctx, const layout_block_t *block, fz_rect page_bounds) {
    size_t short_centered = 0;

    if (block->lines.count == 0 || block->lines.count > 8)
        return false;

    for (size_t i = 0; i < block->lines.count; i++) {
        unsigned char *raw = NULL;
        size_t len = fz_buffer_storage(ctx, block->lines.items[i].text, &raw);
        layout_text_stats_t stats = get_text_stats_from_bytes(raw, len);

        if (stats.nonspace <= 80 && layout_line_is_centered(&block->lines.items[i], page_bounds))
            short_centered++;
    }

    return short_centered * 2 >= block->lines.count;
}

static void append_layout_line_markdown(fz_context *ctx, fz_buffer *dst, const layout_line_t *line,
                                        int heading_level) {
    unsigned char *raw = NULL;
    size_t len = fz_buffer_storage(ctx, line->text, &raw);
    size_t start = 0;

    len = trim_layout_line_range(raw, len, &start);
    if (len <= start)
        return;

    raw += start;
    len -= start;

    if (heading_level > 0) {
        for (int i = 0; i < heading_level; i++)
            fz_append_byte(ctx, dst, '#');
        fz_append_byte(ctx, dst, ' ');
        fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
        fz_append_data(ctx, dst, "\n\n", 2);
        return;
    }

    fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
    fz_append_byte(ctx, dst, '\n');
}

static void append_layout_block_output_markdown(fz_context *ctx, fz_buffer *dst, layout_block_t *block,
                                                float body_font_size, fz_rect page_bounds,
                                                int *last_group) {
    bool display_block;
    bool has_heading = false;
    bool has_semantic = false;
    bool imprint_block;
    bool pending_contributor_label = false;

    if (block->lines.count == 0)
        return;

    if (*last_group >= 0 && !(*last_group == 1 && block->sort_group == 1))
        fz_append_byte(ctx, dst, '\n');

    display_block = layout_block_is_display(ctx, block, page_bounds);
    imprint_block = layout_block_has_contact_markers(ctx, block);

    for (size_t i = 0; i < block->lines.count; i++) {
        const layout_line_t *line = &block->lines.items[i];

        if (layout_line_heading_level(ctx, line, body_font_size, page_bounds) > 0) {
            has_heading = true;
            break;
        }
        if (layout_line_is_contributor_label(ctx, line) ||
            layout_line_is_edition(ctx, line) ||
            layout_line_is_person_name(ctx, line, page_bounds) ||
            imprint_block) {
            has_semantic = true;
        }
    }

    if (has_heading || display_block || has_semantic) {
        for (size_t i = 0; i < block->lines.count; i++) {
            unsigned char *raw = NULL;
            size_t len = fz_buffer_storage(ctx, block->lines.items[i].text, &raw);
            size_t start = 0;
            int heading_level =
                layout_line_heading_level(ctx, &block->lines.items[i], body_font_size, page_bounds);
            len = trim_layout_line_range(raw, len, &start);
            if (len <= start)
                continue;

            raw += start;
            len -= start;

            if (heading_level > 0) {
                append_layout_line_markdown(ctx, dst, &block->lines.items[i], heading_level);
                pending_contributor_label = false;
                continue;
            }

            if (layout_line_is_contributor_label(ctx, &block->lines.items[i])) {
                fz_append_byte(ctx, dst, '*');
                fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
                fz_append_data(ctx, dst, "*\n", 2);
                pending_contributor_label = true;
                continue;
            }

            if (pending_contributor_label &&
                layout_line_is_person_name(ctx, &block->lines.items[i], page_bounds)) {
                fz_append_data(ctx, dst, "**", 2);
                fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
                fz_append_data(ctx, dst, "**\n\n", 4);
                pending_contributor_label = false;
                continue;
            }

            if (layout_line_is_edition(ctx, &block->lines.items[i])) {
                fz_append_data(ctx, dst, "**", 2);
                fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
                fz_append_data(ctx, dst, "**\n\n", 4);
                pending_contributor_label = false;
                continue;
            }

            if (imprint_block && i == 0) {
                fz_append_data(ctx, dst, "### ", 4);
                fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
                fz_append_data(ctx, dst, "\n\n", 2);
                pending_contributor_label = false;
                continue;
            }

            if (!imprint_block && block->lines.count == 1 &&
                layout_line_is_person_name(ctx, &block->lines.items[i], page_bounds)) {
                fz_append_data(ctx, dst, "**", 2);
                fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
                fz_append_data(ctx, dst, "**\n\n", 4);
                pending_contributor_label = false;
                continue;
            }

            fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
            fz_append_byte(ctx, dst, '\n');
            pending_contributor_label = false;
        }
        fz_append_byte(ctx, dst, '\n');
        *last_group = block->sort_group;
        return;
    }

    for (size_t i = 0; i < block->lines.count; i++) {
        unsigned char *raw = NULL;
        size_t len = fz_buffer_storage(ctx, block->lines.items[i].text, &raw);
        size_t start = 0;

        len = trim_layout_line_range(raw, len, &start);
        if (len <= start)
            continue;

        raw += start;
        len -= start;

        if (i > 0)
            fz_append_byte(ctx, dst, ' ');
        fz_append_collapsed_inline_spacing(ctx, dst, raw, len);
    }

    fz_append_data(ctx, dst, "\n\n", 2);
    *last_group = block->sort_group;
}

static float compute_page_body_font_size(const layout_block_list_t *blocks) {
    float *sizes = NULL;
    size_t count = 0;
    size_t capacity = 0;
    float result = 12.0f;

    for (size_t i = 0; i < blocks->count; i++) {
        const layout_block_t *block = &blocks->items[i];

        if (block->suppressed)
            continue;

        for (size_t j = 0; j < block->lines.count; j++) {
            float size = block->lines.items[j].font_size;

            if (size <= 0.0f)
                continue;
            if (count >= capacity) {
                size_t new_cap = capacity ? capacity * 2 : 32;
                float *new_sizes = realloc(sizes, new_cap * sizeof(float));
                if (!new_sizes) {
                    free(sizes);
                    return result;
                }
                sizes = new_sizes;
                capacity = new_cap;
            }
            sizes[count++] = size;
        }
    }

    if (count > 0) {
        qsort(sizes, count, sizeof(float), compare_float_asc);
        result = sizes[count / 2];
    }

    free(sizes);
    return result;
}

static int extract_page_text_layout_aware(fz_context *ctx, fz_document *doc, int page_idx,
                                          fz_buffer *buf, const options_t *opts) {
    fz_stext_page *stext = NULL;
    fz_stext_options stext_opts = {.flags = FZ_STEXT_DEHYPHENATE};
    fz_device *dev = NULL;
    fz_page *page = NULL;
    fz_rect page_bounds;
    layout_block_list_t blocks;
    float *widths = NULL;
    bool *body_candidates = NULL;
    bool *emitted = NULL;
    float max_width = 0.0f;

    layout_block_list_init(&blocks);

    fz_var(stext);
    fz_var(dev);
    fz_var(page);
    fz_var(widths);
    fz_var(body_candidates);
    fz_var(emitted);

    fz_try(ctx) {
        page = fz_load_page(ctx, doc, page_idx);
        page_bounds = fz_bound_page(ctx, page);
        stext = fz_new_stext_page(ctx, page_bounds);
        dev = fz_new_stext_device(ctx, stext, &stext_opts);
        fz_run_page(ctx, page, dev, fz_identity, NULL);
        fz_close_device(ctx, dev);

        if (collect_layout_blocks_recursive(ctx, stext->first_block, &blocks, &max_width) != 0) {
            fz_throw(ctx, FZ_ERROR_SYSTEM, "out of memory while collecting text blocks");
        }

        if (blocks.count > 0) {
            float median_width;
            float cluster_threshold;
            float column_xs[8];
            float column_min_y[8];
            float column_max_y[8];
            size_t column_line_totals[8];
            size_t column_block_totals[8];
            bool column_is_body[8];
            size_t column_total = 0;
            size_t body_column_total = 0;
            float body_top = 1e9f;
            float body_bottom = 0.0f;
            float first_column_x = 1e9f;
            size_t column_order[8];
            int last_group = -1;
            float page_height = page_bounds.y1 - page_bounds.y0;
            float body_font_size = 12.0f;

            widths = malloc(blocks.count * sizeof(float));
            body_candidates = calloc(blocks.count, sizeof(bool));
            if (!widths || !body_candidates)
                fz_throw(ctx, FZ_ERROR_SYSTEM, "out of memory while analyzing text blocks");

            for (size_t i = 0; i < blocks.count; i++) {
                widths[i] = blocks.items[i].width;
            }
            qsort(widths, blocks.count, sizeof(widths[0]), compare_float_asc);
            median_width = widths[blocks.count / 2];
            cluster_threshold = median_width * 0.55f;
            for (size_t i = 0; i < 8; i++) {
                column_min_y[i] = 1e9f;
                column_max_y[i] = 0.0f;
                column_line_totals[i] = 0;
                column_block_totals[i] = 0;
                column_is_body[i] = false;
            }

            for (size_t i = 0; i < blocks.count; i++) {
                layout_block_t *item = &blocks.items[i];
                item->sort_group = 2;
                item->column_index = 0;
                item->deferred = false;
                item->suppressed = false;

                if (item->line_count < 2)
                    continue;
                if (item->width < median_width * 0.75f || item->width > median_width * 1.35f)
                    continue;

                size_t cluster = 0;
                bool assigned = false;
                for (; cluster < column_total; cluster++) {
                    if (fabsf(item->bbox.x0 - column_xs[cluster]) <= cluster_threshold) {
                        assigned = true;
                        break;
                    }
                }
                if (!assigned && column_total < 8) {
                    cluster = column_total++;
                    column_xs[cluster] = item->bbox.x0;
                }
                if (assigned || cluster < column_total) {
                    body_candidates[i] = true;
                    item->column_index = (int)cluster;
                    if (item->bbox.y0 < column_min_y[cluster])
                        column_min_y[cluster] = item->bbox.y0;
                    if (item->bbox.y1 > column_max_y[cluster])
                        column_max_y[cluster] = item->bbox.y1;
                    column_line_totals[cluster] += item->line_count;
                    column_block_totals[cluster]++;
                }
            }

            if (column_total > 0) {
                float earliest_column_top = 1e9f;
                float max_column_span = 0.0f;
                size_t max_column_lines = 0;
                float late_start_threshold = fmaxf(36.0f, page_height * 0.15f);

                for (size_t i = 0; i < column_total; i++) {
                    if (column_block_totals[i] == 0)
                        continue;
                    if (column_min_y[i] < earliest_column_top)
                        earliest_column_top = column_min_y[i];
                    if (column_max_y[i] - column_min_y[i] > max_column_span)
                        max_column_span = column_max_y[i] - column_min_y[i];
                    if (column_line_totals[i] > max_column_lines)
                        max_column_lines = column_line_totals[i];
                }

                for (size_t i = 0; i < column_total; i++) {
                    float column_span = column_max_y[i] - column_min_y[i];
                    bool late_start = column_min_y[i] > earliest_column_top + late_start_threshold;
                    bool light_column = column_line_totals[i] * 4 < max_column_lines * 3;
                    bool sparse_column =
                        column_block_totals[i] <= 2 && column_line_totals[i] * 2 < max_column_lines;
                    bool short_column = column_span * 3 < max_column_span * 2;

                    column_is_body[i] =
                        !(column_total > 1 &&
                          ((late_start && (light_column || sparse_column || short_column)) ||
                           (late_start && short_column)));
                    if (column_is_body[i])
                        body_column_total++;
                }

                if (body_column_total == 0 && column_total > 0) {
                    size_t best_column = 0;
                    for (size_t i = 1; i < column_total; i++) {
                        if (column_line_totals[i] > column_line_totals[best_column]) {
                            best_column = i;
                        }
                    }
                    column_is_body[best_column] = true;
                    body_column_total = 1;
                }
            }

            for (size_t i = 0; i < blocks.count; i++) {
                layout_block_t *item = &blocks.items[i];

                if (!body_candidates[i] || !column_is_body[(size_t)item->column_index]) {
                    body_candidates[i] = false;
                    continue;
                }

                item->sort_group = 1;
                if (item->bbox.y0 < body_top)
                    body_top = item->bbox.y0;
                if (item->bbox.y1 > body_bottom)
                    body_bottom = item->bbox.y1;
                if (item->bbox.x0 < first_column_x)
                    first_column_x = item->bbox.x0;
            }

            for (size_t i = 0; i < blocks.count; i++) {
                layout_block_t *item = &blocks.items[i];
                if (body_candidates[i])
                    continue;

                if (column_total == 0) {
                    item->sort_group = (item->width >= median_width * 1.35f) ? 0 : 1;
                    continue;
                }

                if (item->bbox.y0 > body_bottom + 12.0f ||
                    item->bbox.y0 > page_bounds.y1 - page_height * 0.12f) {
                    item->sort_group = 3;
                    item->deferred = true;
                    continue;
                }

                if (item->bbox.y1 < body_top - 12.0f) {
                    if (item->bbox.x0 <= first_column_x + median_width * 0.5f ||
                        item->width >= median_width * 1.35f) {
                        item->sort_group = 0;
                    } else {
                        item->sort_group = 2;
                        item->deferred = true;
                    }
                    continue;
                }

                if (item->bbox.x0 > first_column_x + median_width * 1.25f ||
                    (item->width < median_width * 0.80f && item->line_count <= 2)) {
                    item->sort_group = 2;
                    item->deferred = true;
                    continue;
                }

                item->sort_group = 2;
            }

            for (size_t i = 0; i < blocks.count; i++) {
                layout_block_t *item = &blocks.items[i];
                bool footer_stub = item->sort_group == 3 && item->line_count <= 4 &&
                                   item->width < median_width * 0.70f;
                bool body_tail_branding = item->sort_group == 1 &&
                                          item->bbox.y0 > body_bottom - 56.0f &&
                                          item->line_count <= 5 &&
                                          item->width < median_width * 0.90f;

                if (!layout_block_should_suppress(ctx, item, page_bounds, body_bottom) &&
                    !footer_stub && !body_tail_branding)
                    continue;

                item->suppressed = true;
                item->deferred = true;
                item->sort_group = 4;
            }

            emitted = calloc(blocks.count, sizeof(bool));
            if (!emitted)
                fz_throw(ctx, FZ_ERROR_SYSTEM, "out of memory while ordering text blocks");

            if (opts && opts->output_format == OUTPUT_MARKDOWN) {
                body_font_size = compute_page_body_font_size(&blocks);
            }

            for (size_t i = 0; i < column_total; i++)
                column_order[i] = i;
            for (size_t i = 0; i < column_total; i++) {
                for (size_t j = i + 1; j < column_total; j++) {
                    if (column_xs[column_order[j]] < column_xs[column_order[i]]) {
                        size_t tmp = column_order[i];
                        column_order[i] = column_order[j];
                        column_order[j] = tmp;
                    }
                }
            }

            if (opts && opts->verbose) {
                fprintf(stderr, "  [layout page %d] %zu text blocks\n", page_idx + 1, blocks.count);
                for (size_t i = 0; i < column_total; i++) {
                    fprintf(stderr,
                            "    column %zu body=%d x=%.1f y=[%.1f, %.1f] span=%.1f lines=%zu blocks=%zu\n",
                            i, column_is_body[i], column_xs[i], column_min_y[i], column_max_y[i],
                            column_max_y[i] - column_min_y[i], column_line_totals[i],
                            column_block_totals[i]);
                }
                for (size_t i = 0; i < blocks.count; i++) {
                    unsigned char *raw = NULL;
                    size_t len = fz_buffer_storage(ctx, blocks.items[i].text, &raw);
                    size_t preview_len = len < 80 ? len : 80;
                    fprintf(stderr,
                            "    block %zu group=%d col=%d bbox=(%.1f %.1f %.1f %.1f) w=%.1f deferred=%d suppressed=%d text=\"%.*s\"\n",
                            i, blocks.items[i].sort_group, blocks.items[i].column_index,
                            blocks.items[i].bbox.x0, blocks.items[i].bbox.y0,
                            blocks.items[i].bbox.x1, blocks.items[i].bbox.y1,
                            blocks.items[i].width, blocks.items[i].deferred,
                            blocks.items[i].suppressed,
                            (int)preview_len, raw ? (const char *)raw : "");
                }
            }

            for (int target_group = 0; target_group <= 3; target_group++) {
                if (target_group == 1 && body_column_total >= 2) {
                    for (size_t col_rank = 0; col_rank < column_total; col_rank++) {
                        size_t target_col = column_order[col_rank];
                        while (true) {
                            ssize_t best = -1;
                            for (size_t i = 0; i < blocks.count; i++) {
                                layout_block_t *item = &blocks.items[i];
                                if (emitted[i] || item->suppressed || item->sort_group != 1 ||
                                    (size_t)item->column_index != target_col)
                                    continue;
                                if (best < 0 || item->bbox.y0 < blocks.items[best].bbox.y0 ||
                                    (item->bbox.y0 == blocks.items[best].bbox.y0 &&
                                     item->bbox.x0 < blocks.items[best].bbox.x0)) {
                                    best = (ssize_t)i;
                                }
                            }
                            if (best < 0)
                                break;
                            if (opts && opts->output_format == OUTPUT_MARKDOWN) {
                                append_layout_block_output_markdown(ctx, buf, &blocks.items[best],
                                                                    body_font_size, page_bounds,
                                                                    &last_group);
                            } else {
                                append_layout_block_output(ctx, buf, &blocks.items[best],
                                                           &last_group);
                            }
                            emitted[best] = true;
                        }
                    }
                    continue;
                }

                while (true) {
                    ssize_t best = -1;
                    for (size_t i = 0; i < blocks.count; i++) {
                        layout_block_t *item = &blocks.items[i];
                        if (emitted[i] || item->suppressed || item->sort_group != target_group)
                            continue;
                        if (best < 0 || item->bbox.y0 < blocks.items[best].bbox.y0 ||
                            (item->bbox.y0 == blocks.items[best].bbox.y0 &&
                             item->bbox.x0 < blocks.items[best].bbox.x0)) {
                            best = (ssize_t)i;
                        }
                    }
                    if (best < 0)
                        break;
                    if (opts && opts->output_format == OUTPUT_MARKDOWN) {
                        append_layout_block_output_markdown(ctx, buf, &blocks.items[best],
                                                            body_font_size, page_bounds,
                                                            &last_group);
                    } else {
                        append_layout_block_output(ctx, buf, &blocks.items[best], &last_group);
                    }
                    emitted[best] = true;
                }
            }
        }
    }
    fz_always(ctx) {
        free(emitted);
        free(body_candidates);
        free(widths);
        layout_block_list_free(ctx, &blocks);
        fz_drop_device(ctx, dev);
        fz_drop_stext_page(ctx, stext);
        fz_drop_page(ctx, page);
    }
    fz_catch(ctx) {
        fprintf(stderr, "  Warning: failed to extract page %d: %s\n", page_idx + 1,
                fz_caught_message(ctx));
        return -1;
    }

    return 0;
}

static int extract_page_text(fz_context *ctx, fz_document *doc, int page_idx, fz_buffer *buf,
                             const options_t *opts) {
    if (opts && opts->layout_aware)
        return extract_page_text_layout_aware(ctx, doc, page_idx, buf, opts);

    fz_stext_page *stext = NULL;
    int stext_flags = FZ_STEXT_DEHYPHENATE;
    fz_stext_options stext_opts = {.flags = stext_flags};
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
        dev = fz_new_stext_device(ctx, stext, &stext_opts);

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
        fprintf(stderr, "  Warning: failed to extract page %d: %s\n", page_idx + 1,
                fz_caught_message(ctx));
        return -1;
    }

    return 0;
}

/* ─── Decoder Processing (zero-alloc hot path) ───────────────────────────── */

static bool is_ascii_letter_byte(uint8_t ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

static bool is_ascii_lower_byte(uint8_t ch) {
    return ch >= 'a' && ch <= 'z';
}

static bool is_ascii_upper_byte(uint8_t ch) {
    return ch >= 'A' && ch <= 'Z';
}

static bool is_soft_wrap_space_byte(uint8_t ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f' || ch == '\v';
}

static bool is_ascii_word_boundary_byte(uint8_t ch) {
    return !is_ascii_letter_byte(ch) && !isdigit(ch);
}

static bool is_wordish_utf8_byte(uint8_t ch) {
    return is_ascii_letter_byte(ch) || isdigit(ch) || ch >= 0x80;
}

static bool trim_cross_page_hyphen_boundary(work_bufs_t *wb, const uint8_t **data_ptr, size_t *len_ptr,
                                            bool allow_join) {
    const uint8_t *data = *data_ptr;
    size_t len = *len_ptr;
    size_t last_nonspace;
    size_t lead = 0;
    size_t fragment_bytes = 0;

    if (!allow_join || !wb || !data || len == 0 || wb->accum_len == 0)
        return false;

    last_nonspace = wb->accum_len;
    while (last_nonspace > 0 && is_soft_wrap_space_byte(wb->accum[last_nonspace - 1]))
        last_nonspace--;
    if (last_nonspace < 2 || wb->accum[last_nonspace - 1] != '-')
        return false;

    while (last_nonspace > fragment_bytes + 1 &&
           is_wordish_utf8_byte(wb->accum[last_nonspace - fragment_bytes - 2])) {
        fragment_bytes++;
    }
    if (fragment_bytes < 3)
        return false;

    while (lead < len && is_soft_wrap_space_byte(data[lead]))
        lead++;
    if (lead >= len || !is_ascii_lower_byte(data[lead]))
        return false;

    wb->accum_len = last_nonspace - 1;
    *data_ptr = data + lead;
    *len_ptr = len - lead;
    return true;
}

static bool ascii_fragment_equals_ci(const uint8_t *src, size_t len, const char *word) {
    size_t word_len = strlen(word);

    if (len != word_len)
        return false;

    for (size_t i = 0; i < len; i++) {
        unsigned char left = src[i];
        unsigned char right = (unsigned char)word[i];

        if (left >= 'A' && left <= 'Z')
            left = (unsigned char)(left - 'A' + 'a');
        if (right >= 'A' && right <= 'Z')
            right = (unsigned char)(right - 'A' + 'a');
        if (left != right)
            return false;
    }

    return true;
}

static bool ascii_fragment_ends_with_ci(const uint8_t *src, size_t len, const char *suffix) {
    size_t suffix_len = strlen(suffix);

    if (len < suffix_len)
        return false;

    return ascii_fragment_equals_ci(src + (len - suffix_len), suffix_len, suffix);
}

static bool looks_like_preserved_compound(const uint8_t *buf, size_t left_start, size_t left_len,
                                          size_t right_start, size_t right_len) {
    static const char *const left_words[] = {
        "all",   "anti", "cross", "down", "ex",   "full", "half", "high", "ill",
        "inter", "long", "low",   "mid",  "non",  "over", "part", "post", "pre",
        "pro",   "self", "semi",  "short","sub",  "super","under","up",   "well",
    };
    static const char *const right_words[] = {
        "based", "born", "class", "driven", "free",   "known", "level",
        "like",  "made", "ready", "related","sized",  "specific",
        "speed", "style","term",  "tested", "wide",   "wise",
    };

    if (left_len == 0 || right_len == 0)
        return false;

    for (size_t i = 0; i < sizeof(left_words) / sizeof(left_words[0]); i++) {
        if (ascii_fragment_equals_ci(buf + left_start, left_len, left_words[i]))
            return true;
    }

    for (size_t i = 0; i < sizeof(right_words) / sizeof(right_words[0]); i++) {
        if (ascii_fragment_equals_ci(buf + right_start, right_len, right_words[i]))
            return true;
    }

    return false;
}

static bool looks_like_middle_dot_hyphen(const uint8_t *buf, size_t left_start, size_t left_len,
                                         size_t right_start, size_t right_len) {
    static const char *const left_prefixes[] = {
        "co",   "de",   "inter", "mid",  "non", "post", "pre",
        "re",   "self", "semi",  "sub",  "super","under","well",
    };
    static const char *const right_suffixes[] = {
        "able", "adjustment", "adjusted", "adjusting", "ed",   "er",   "ers",
        "free", "ing",        "ings",     "ion",       "ions", "ive",  "ized",
        "less", "ly",         "ment",     "ments",     "ness", "related",
        "sion", "term",       "terms",    "wide",      "wise",
    };

    if (left_len == 0 || right_len == 0)
        return false;

    if (looks_like_preserved_compound(buf, left_start, left_len, right_start, right_len))
        return true;

    for (size_t i = 0; i < sizeof(left_prefixes) / sizeof(left_prefixes[0]); i++) {
        if (ascii_fragment_equals_ci(buf + left_start, left_len, left_prefixes[i]))
            return true;
    }

    for (size_t i = 0; i < sizeof(right_suffixes) / sizeof(right_suffixes[0]); i++) {
        if (ascii_fragment_ends_with_ci(buf + right_start, right_len, right_suffixes[i]))
            return true;
    }

    return left_len + right_len >= 12 && left_len >= 3 && right_len >= 4;
}

static size_t repair_hyphenated_line_wraps(uint8_t *buf, size_t len) {
    size_t read = 0;
    size_t write = 0;

    while (read < len) {
        if (buf[read] == '-' && read > 0 && is_ascii_letter_byte(buf[read - 1])) {
            size_t left_start = read;
            size_t right_start;
            size_t right_end;
            size_t left_len;
            size_t right_len;
            size_t scan = read + 1;
            bool saw_newline = false;

            while (left_start > 0 && is_ascii_letter_byte(buf[left_start - 1])) {
                left_start--;
            }

            while (scan < len && is_soft_wrap_space_byte(buf[scan])) {
                if (buf[scan] == '\n' || buf[scan] == '\r')
                    saw_newline = true;
                scan++;
            }

            while (scan < len && buf[scan] == '-') {
                size_t next = scan + 1;
                bool skipped_gap = false;

                while (next < len && is_soft_wrap_space_byte(buf[next])) {
                    if (buf[next] == '\n' || buf[next] == '\r')
                        saw_newline = true;
                    skipped_gap = true;
                    next++;
                }

                if (!skipped_gap)
                    break;
                scan = next;
            }

            if (!saw_newline || scan >= len || !is_ascii_lower_byte(buf[scan])) {
                buf[write++] = buf[read++];
                continue;
            }

            right_start = scan;
            while (scan < len && is_ascii_letter_byte(buf[scan])) {
                scan++;
            }
            right_end = scan;

            left_len = read - left_start;
            right_len = right_end - right_start;

            if (left_len >= 3 && right_len >= 2 &&
                !looks_like_preserved_compound(buf, left_start, left_len, right_start, right_len)) {
                read = right_start;
                continue;
            }
        }

        buf[write++] = buf[read++];
    }

    return write;
}

static size_t repair_conservative_glyphs(uint8_t *buf, size_t len) {
    size_t read = 0;
    size_t write = 0;

    while (read < len) {
        if (buf[read] == '_' && read + 1 < len && is_ascii_lower_byte(buf[read + 1]) &&
            (read == 0 || is_ascii_word_boundary_byte(buf[read - 1]))) {
            read++;
            continue;
        }

        if (buf[read] == '_' && read > 0 && is_ascii_letter_byte(buf[read - 1])) {
            size_t scan = read + 1;

            while (scan < len && is_soft_wrap_space_byte(buf[scan]))
                scan++;
            if (scan < len && is_ascii_upper_byte(buf[scan])) {
                buf[write++] = '.';
                read++;
                continue;
            }
        }

        if (buf[read] == '{' && read + 1 < len && buf[read + 1] == '{') {
            size_t scan = read + 2;

            while (scan < len && buf[scan] == '{')
                scan++;
            if (scan < len && is_ascii_upper_byte(buf[scan])) {
                buf[write++] = '"';
                read = scan;
                continue;
            }
        }

        if (buf[read] == 'I' && (read == 0 || is_ascii_word_boundary_byte(buf[read - 1]))) {
            size_t scan = read + 1;
            bool saw_tilde = false;

            while (scan < len && (buf[scan] == ' ' || buf[scan] == '\t' || buf[scan] == '~')) {
                if (buf[scan] == '~')
                    saw_tilde = true;
                scan++;
            }

            if (saw_tilde && scan < len && buf[scan] == 's') {
                size_t after_s = scan + 1;
                if (after_s < len && is_soft_wrap_space_byte(buf[after_s])) {
                    size_t next = after_s;
                    while (next < len && is_soft_wrap_space_byte(buf[next]))
                        next++;
                    if (next < len && is_ascii_lower_byte(buf[next])) {
                        buf[write++] = 'I';
                        buf[write++] = 't';
                        buf[write++] = 's';
                        read = after_s;
                        continue;
                    }
                }
            }
        }

        if (buf[read] == '\'' && read + 1 < len &&
            (read == 0 || is_soft_wrap_space_byte(buf[read - 1]) || ispunct(buf[read - 1])) &&
            is_soft_wrap_space_byte(buf[read + 1])) {
            size_t scan = read + 1;

            while (scan < len && is_soft_wrap_space_byte(buf[scan]))
                scan++;
            if (scan < len && is_ascii_lower_byte(buf[scan])) {
                read++;
                continue;
            }
        }

        if (buf[read] == 'U' && (read == 0 || is_ascii_word_boundary_byte(buf[read - 1]))) {
            size_t word_start = read + 1;
            size_t scan = word_start;

            if (scan < len && is_ascii_lower_byte(buf[scan])) {
                while (scan < len && is_ascii_lower_byte(buf[scan]))
                    scan++;
                if (scan + 1 < len && buf[scan] == '\'' && buf[scan + 1] == '~' &&
                    (scan + 2 == len || is_ascii_word_boundary_byte(buf[scan + 2]) ||
                     is_soft_wrap_space_byte(buf[scan + 2]))) {
                    buf[write++] = '"';
                    while (word_start < scan)
                        buf[write++] = buf[word_start++];
                    buf[write++] = '"';
                    read = scan + 2;
                    continue;
                }
            }
        }

        if (read + 1 < len && buf[read] == 0xC2 && buf[read + 1] == 0xB7 && read > 0 &&
            read + 2 < len && is_ascii_lower_byte(buf[read - 1]) &&
            is_ascii_lower_byte(buf[read + 2])) {
            size_t left_start = read;
            size_t right_start = read + 2;
            size_t right_end = right_start;
            size_t left_len;
            size_t right_len;

            while (left_start > 0 && is_ascii_letter_byte(buf[left_start - 1])) {
                left_start--;
            }
            while (right_end < len && is_ascii_letter_byte(buf[right_end])) {
                right_end++;
            }

            left_len = read - left_start;
            right_len = right_end - right_start;

            if (looks_like_middle_dot_hyphen(buf, left_start, left_len, right_start, right_len)) {
                buf[write++] = '-';
                read += 2;
                continue;
            }
        }

        if (read + 1 < len && buf[read] == 0xC2 && buf[read + 1] == 0xB7) {
            uint8_t next = read + 2 < len ? buf[read + 2] : 0;

            if (next == 0 || is_soft_wrap_space_byte(next) || ispunct(next)) {
                read += 2;
                continue;
            }
        }

        if (buf[read] == '\'' && read > 0 && read + 1 < len && strchr(",.;:", buf[read + 1]) &&
            is_ascii_letter_byte(buf[read - 1])) {
            size_t token_start = read;
            size_t token_len;
            bool has_open_quote;

            while (token_start > 0 && is_ascii_letter_byte(buf[token_start - 1]))
                token_start--;
            token_len = read - token_start;
            has_open_quote =
                token_start > 0 && (buf[token_start - 1] == '\'' || buf[token_start - 1] == '"');

            if (token_len >= 4 && !has_open_quote && buf[read - 1] != 's') {
                read++;
                continue;
            }
        }

        buf[write++] = buf[read++];
    }

    return write;
}

/**
 * Process extracted UTF-8 text through Decoder using reusable buffers:
 *   1. Validate UTF-8
 *   2. Normalize (NFC/NFD/NFKC/NFKD) into wb->norm
 *   3. Optionally repair line-wrap hyphen splits in wb->norm
 *   4. Optionally repair conservative glyph artifacts in wb->norm
 *   5. Optionally sanitize into wb->san
 *
 * On success, *out_ptr points into wb->norm or wb->san (caller must NOT free).
 * Returns length of processed text, or 0 on error.
 */
static size_t process_text(const uint8_t *raw, size_t raw_len, const options_t *opts,
                           stats_t *stats, work_bufs_t *wb, const uint8_t **out_ptr) {
    /* ── Step 1: UTF-8 Validation ────────────────────────────────────── */
    decoder_utf8_validation_t validation;
    bool valid = decoder_validate_utf8(raw, raw_len, &validation);

    if (opts->verbose)
        fprintf(stderr, "    UTF-8: %s (%zu cp)\n", valid ? "ok" : "FAIL", validation.codepoints);

    stats->codepoints += validation.codepoints;
    if (!valid) {
        stats->invalid_sequences++;
        if (validation.first_error_byte > 0 && validation.first_error_byte != SIZE_MAX)
            raw_len = validation.first_error_byte;
        else
            return 0;
    }

    /* ── Step 2: Normalization → wb->norm ────────────────────────────── */
    size_t need = raw_len * MAX_NORM_EXPAND + 64;
    work_bufs_ensure_norm(wb, need);

    size_t norm_len = 0;
    double t0 = get_time_ms();
    decoder_status_t status =
        decoder_normalize_text(raw, raw_len, opts->form, wb->norm, wb->norm_cap, &norm_len);
    stats->normalize_time_ms += get_time_ms() - t0;

    if (status != DECODER_SUCCESS) {
        fprintf(stderr, "  Normalization error: %s\n", decoder_error_message(status));
        return 0;
    }

    *out_ptr = wb->norm;

    /* ── Step 3: Hyphen repair (optional, in-place on wb->norm) ─────── */
    if (opts->repair_hyphens) {
        norm_len = repair_hyphenated_line_wraps(wb->norm, norm_len);
    }

    /* ── Step 4: Conservative glyph repair (optional) ───────────────── */
    if (opts->repair_glyphs) {
        norm_len = repair_conservative_glyphs(wb->norm, norm_len);
    }

    /* ── Step 5: Sanitization / unwrap → wb->san (optional) ─────────── */
    if (opts->sanitize || (opts->unwrap && opts->output_format != OUTPUT_MARKDOWN)) {
        work_bufs_ensure_san(wb, norm_len + 64);

        decoder_sanitize_options_t san_opts;
        if (opts->sanitize && opts->unwrap) {
            san_opts = decoder_sanitize_preset_pdf();
        } else if (opts->sanitize) {
            san_opts = decoder_sanitize_preset_llm();
        } else {
            san_opts = decoder_sanitize_defaults();
            san_opts.unwrap_lines = true;
            san_opts.normalize_newlines = true;
        }

        size_t san_len = 0;

        double ts0 = get_time_ms();
        status =
            decoder_sanitize_text(wb->norm, norm_len, &san_opts, wb->san, wb->san_cap, &san_len);
        stats->sanitize_time_ms += get_time_ms() - ts0;

        if (status == DECODER_SUCCESS) {
            norm_len = san_len;
            *out_ptr = wb->san;
        } else {
            fprintf(stderr, "  Sanitization error: %s\n", decoder_error_message(status));
        }
    }

    stats->normalized_bytes += norm_len;
    return norm_len;
}

/* ─── Single-File Processing ─────────────────────────────────────────────── */

static const char *path_basename_const(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static size_t display_name_len(const char *name) {
    size_t len = strlen(name);

    if (len >= 5 && strcasecmp(name + len - 5, ".epub") == 0)
        return len - 5;
    if (len >= 4 && strcasecmp(name + len - 4, ".pdf") == 0)
        return len - 4;
    return len;
}

static void resolve_markdown_title(fz_context *ctx, fz_document *doc, const char *pdf_path,
                                   char *title_buf, size_t title_cap) {
    int rc;

    if (!title_buf || title_cap == 0)
        return;

    title_buf[0] = '\0';
    rc = fz_lookup_metadata(ctx, doc, FZ_META_INFO_TITLE, title_buf, title_cap);
    if (rc > 0 && title_buf[0] != '\0') {
        uint8_t normalized[1024];
        size_t normalized_len = 0;

        if (decoder_normalize_text((const uint8_t *)title_buf, strlen(title_buf), DECODER_NFC,
                                   normalized, sizeof(normalized), &normalized_len) == DECODER_SUCCESS &&
            normalized_len < sizeof(normalized)) {
            memcpy(title_buf, normalized, normalized_len);
            title_buf[normalized_len] = '\0';
        }
        return;
    }

    snprintf(title_buf, title_cap, "%s", path_basename_const(pdf_path));
    size_t len = display_name_len(title_buf);
    title_buf[len] = '\0';
}

static void append_markdown_document_prefix(work_bufs_t *wb, const char *title) {
    size_t title_len = strlen(title);

    work_bufs_append_cstr(wb, "# ");
    work_bufs_append(wb, (const uint8_t *)title, title_len);
    work_bufs_append_cstr(wb, "\n\n_Generated by pdf_normalize with Decoder text cleanup._\n\n");
}

static void append_markdown_document_suffix(work_bufs_t *wb) {
    if (wb->accum_len == 0 || wb->accum[wb->accum_len - 1] != '\n')
        work_bufs_append_cstr(wb, "\n");
}

static size_t trim_markdown_line(const uint8_t *data, size_t len, size_t *start_out) {
    size_t start = 0;

    while (start < len && (data[start] == ' ' || data[start] == '\t' || data[start] == '\r'))
        start++;
    while (len > start && (data[len - 1] == ' ' || data[len - 1] == '\t' || data[len - 1] == '\r'))
        len--;

    if (start_out)
        *start_out = start;
    return len;
}

static bool markdown_line_all_capsish(const uint8_t *data, size_t len) {
    layout_text_stats_t stats = get_text_stats_from_bytes(data, len);

    return stats.nonspace > 0 && stats.nonspace <= 80 && stats.ascii_letters >= 4 &&
           stats.upper * 5 >= stats.ascii_letters * 4 && stats.lower <= 1;
}

static bool markdown_line_contains_literal(const uint8_t *data, size_t len, const char *needle) {
    return bytes_contains_literal(data, len, needle);
}

static bool markdown_line_is_contributor_label_text(const uint8_t *line, size_t line_len);
static bool markdown_line_is_person_name_text(const uint8_t *line, size_t line_len);

static bool markdown_line_has_dot_leader(const uint8_t *data, size_t len) {
    size_t total_dots = 0;
    size_t longest_run = 0;
    size_t current_run = 0;

    for (size_t i = 0; i < len; i++) {
        if (data[i] == '.') {
            total_dots++;
            current_run++;
            if (current_run > longest_run)
                longest_run = current_run;
        } else {
            current_run = 0;
        }
    }

    return longest_run >= 5 || total_dots >= 12;
}

static bool markdown_line_has_page_ref_suffix(const uint8_t *data, size_t len) {
    bool saw_digit = false;

    while (len > 0 && (data[len - 1] == ' ' || data[len - 1] == '\t' || data[len - 1] == '\r'))
        len--;
    if (len == 0 || !isdigit(data[len - 1]))
        return false;

    while (len > 0) {
        uint8_t ch = data[len - 1];
        if (isdigit(ch)) {
            saw_digit = true;
            len--;
            continue;
        }
        if (ch == ' ' || ch == '\t' || ch == ',' || ch == ';') {
            len--;
            continue;
        }
        break;
    }

    return saw_digit;
}

static bool markdown_line_is_toc_terminal(const uint8_t *data, size_t len) {
    return markdown_line_has_dot_leader(data, len) && markdown_line_has_page_ref_suffix(data, len);
}

static bool markdown_line_is_toc_fragment_candidate(const uint8_t *data, size_t len) {
    if (len == 0 || len > 220)
        return false;
    if (data[0] == '#')
        return false;
    if (markdown_line_is_contributor_label_text(data, len) ||
        markdown_line_is_person_name_text(data, len))
        return false;
    if (markdown_line_all_capsish(data, len) && !markdown_line_is_toc_terminal(data, len))
        return false;

    return true;
}

static bool markdown_page_is_toc_like(const uint8_t *data, size_t len) {
    size_t pos = 0;
    size_t toc_terminals = 0;

    while (pos < len) {
        size_t line_start = pos;
        size_t line_end = pos;
        size_t trimmed_start = 0;
        size_t trimmed_end;

        while (line_end < len && data[line_end] != '\n')
            line_end++;

        trimmed_end = trim_markdown_line(data + line_start, line_end - line_start, &trimmed_start);
        if (trimmed_end > trimmed_start) {
            const uint8_t *line = data + line_start + trimmed_start;
            size_t line_len = trimmed_end - trimmed_start;

            if (markdown_line_is_toc_terminal(line, line_len))
                toc_terminals++;
        }

        pos = line_end;
        if (pos < len && data[pos] == '\n')
            pos++;
    }

    return toc_terminals >= 4;
}

static bool markdown_line_titleish(const uint8_t *data, size_t len) {
    layout_text_stats_t stats = get_text_stats_from_bytes(data, len);

    if (stats.nonspace == 0 || stats.nonspace > 48)
        return false;
    if (stats.ascii_letters < 4)
        return false;

    return stats.upper >= 1 && stats.lower >= 2;
}

static bool markdown_line_is_contributor_label_text(const uint8_t *line, size_t line_len) {
    if (line_len > 0 && (line[0] == '*' || line[0] == '#'))
        return false;

    return markdown_line_contains_literal(line, line_len, "Hâzırlayan") ||
           markdown_line_contains_literal(line, line_len, "Hazırlayan") ||
           markdown_line_contains_literal(line, line_len, "rlayan") ||
           markdown_line_contains_literal(line, line_len, "prepared by") ||
           markdown_line_contains_literal(line, line_len, "edited by");
}

static bool markdown_line_is_person_name_text(const uint8_t *line, size_t line_len) {
    layout_text_stats_t stats = get_text_stats_from_bytes(line, line_len);

    if (line_len > 0 && (line[0] == '*' || line[0] == '#'))
        return false;
    if (stats.nonspace == 0 || stats.nonspace > 48)
        return false;
    if (stats.digits != 0)
        return false;
    if (markdown_line_contains_literal(line, line_len, "@") ||
        markdown_line_contains_literal(line, line_len, "http") ||
        markdown_line_contains_literal(line, line_len, "Tel:"))
        return false;

    return stats.ascii_letters >= 6 && stats.lower >= 2;
}

static int markdown_line_heading_level(const uint8_t *line, size_t line_len,
                                       const uint8_t *next_line, size_t next_len) {
    if (line_len > 0 && line[0] == '#')
        return 0;
    if (line_len > 0 && line[0] == '*')
        return 0;

    if (markdown_line_titleish(line, line_len) && next_line && next_len > 0 && next_line[0] == '#')
        return 2;

    if (markdown_line_titleish(line, line_len) && next_line && markdown_line_all_capsish(next_line, next_len))
        return 2;

    return 0;
}

static bool markdown_line_matches_document_title(const uint8_t *line, size_t line_len,
                                                 const char *doc_title) {
    size_t title_len;

    if (!doc_title)
        return false;
    if (line_len < 3 || line[0] != '#' || line[1] != ' ')
        return false;

    title_len = strlen(doc_title);
    if (line_len - 2 != title_len)
        return false;

    return memcmp(line + 2, doc_title, title_len) == 0;
}

static void append_markdown_page(work_bufs_t *wb, int page_number, const uint8_t *data,
                                 size_t len, const char *doc_title, bool show_pagination) {
    size_t pos = 0;
    size_t skip_next_nonempty = 0;
    bool toc_like = markdown_page_is_toc_like(data, len);

    if (show_pagination) {
        char heading[64];

        snprintf(heading, sizeof(heading), "## Page %d\n\n", page_number);
        work_bufs_append_cstr(wb, heading);
    }

    while (pos < len) {
        size_t line_start = pos;
        size_t line_end = pos;
        size_t trimmed_start = 0;
        size_t trimmed_end;

        while (line_end < len && data[line_end] != '\n')
            line_end++;

        trimmed_end = trim_markdown_line(data + line_start, line_end - line_start, &trimmed_start);
        if (trimmed_end > trimmed_start) {
            const uint8_t *line = data + line_start + trimmed_start;
            size_t line_len = trimmed_end - trimmed_start;
            const uint8_t *next_line = NULL;
            size_t next_len = 0;
            size_t lookahead = line_end;
            int heading_level;

            while (lookahead < len) {
                size_t next_start;
                size_t next_end = lookahead;
                size_t next_trimmed_start = 0;
                size_t next_trimmed_end;

                if (data[next_end] == '\n')
                    next_end++;
                next_start = next_end;
                while (next_end < len && data[next_end] != '\n')
                    next_end++;

                next_trimmed_end =
                    trim_markdown_line(data + next_start, next_end - next_start, &next_trimmed_start);
                if (next_trimmed_end > next_trimmed_start) {
                    next_line = data + next_start + next_trimmed_start;
                    next_len = next_trimmed_end - next_trimmed_start;
                    break;
                }
                lookahead = next_end;
            }

            if (skip_next_nonempty > 0) {
                skip_next_nonempty--;
            } else if (toc_like && markdown_line_is_toc_fragment_candidate(line, line_len) &&
                       !markdown_line_is_toc_terminal(line, line_len)) {
                const uint8_t *parts[6];
                size_t part_lens[6];
                size_t part_count = 1;
                size_t consumed_nonempty = 0;
                size_t scan = line_end;
                bool found_terminal = false;

                parts[0] = line;
                part_lens[0] = line_len;

                while (scan < len && part_count < sizeof(parts) / sizeof(parts[0])) {
                    size_t probe_start;
                    size_t probe_end = scan;
                    size_t probe_trimmed_start = 0;
                    size_t probe_trimmed_end;
                    const uint8_t *probe_line;
                    size_t probe_len;

                    if (data[probe_end] == '\n')
                        probe_end++;
                    probe_start = probe_end;
                    while (probe_end < len && data[probe_end] != '\n')
                        probe_end++;

                    probe_trimmed_end =
                        trim_markdown_line(data + probe_start, probe_end - probe_start, &probe_trimmed_start);
                    scan = probe_end;

                    if (probe_trimmed_end <= probe_trimmed_start)
                        continue;

                    probe_line = data + probe_start + probe_trimmed_start;
                    probe_len = probe_trimmed_end - probe_trimmed_start;

                    if (!markdown_line_is_toc_fragment_candidate(probe_line, probe_len))
                        break;

                    parts[part_count] = probe_line;
                    part_lens[part_count] = probe_len;
                    part_count++;
                    consumed_nonempty++;

                    if (markdown_line_is_toc_terminal(probe_line, probe_len)) {
                        found_terminal = true;
                        break;
                    }
                }

                if (found_terminal && part_count > 1) {
                    for (size_t i = 0; i < part_count; i++) {
                        if (i > 0)
                            work_bufs_append_cstr(wb, " ");
                        work_bufs_append_collapsed_inline_spacing(wb, parts[i], part_lens[i]);
                    }
                    work_bufs_append_cstr(wb, "\n");
                    skip_next_nonempty = consumed_nonempty;
                } else {
                    work_bufs_append_collapsed_inline_spacing(wb, line, line_len);
                    work_bufs_append_cstr(wb, "\n");
                }
            } else if (markdown_line_is_contributor_label_text(line, line_len) &&
                       next_line && markdown_line_is_person_name_text(next_line, next_len)) {
                work_bufs_append_cstr(wb, "*");
                work_bufs_append_collapsed_inline_spacing(wb, line, line_len);
                work_bufs_append_cstr(wb, "*\n");
                work_bufs_append_cstr(wb, "**");
                work_bufs_append_collapsed_inline_spacing(wb, next_line, next_len);
                work_bufs_append_cstr(wb, "**\n\n");
                skip_next_nonempty = 1;
            } else if (markdown_line_matches_document_title(line, line_len, doc_title)) {
                /* Avoid duplicating the document title inside the page body. */
            } else if ((heading_level = markdown_line_heading_level(line, line_len, next_line, next_len)) > 0) {
                for (int i = 0; i < heading_level; i++)
                    work_bufs_append_cstr(wb, "#");
                work_bufs_append_cstr(wb, " ");
                work_bufs_append_collapsed_inline_spacing(wb, line, line_len);
                work_bufs_append_cstr(wb, "\n\n");
            } else {
                work_bufs_append_collapsed_inline_spacing(wb, line, line_len);
                work_bufs_append_cstr(wb, "\n");
            }
        } else if (wb->accum_len >= 1 && wb->accum[wb->accum_len - 1] != '\n') {
            work_bufs_append_cstr(wb, "\n");
        } else if (wb->accum_len >= 2 && wb->accum[wb->accum_len - 2] != '\n') {
            work_bufs_append_cstr(wb, "\n");
        }

        pos = line_end;
        if (pos < len && data[pos] == '\n')
            pos++;
    }

    if (wb->accum_len == 0 || wb->accum[wb->accum_len - 1] != '\n')
        work_bufs_append_cstr(wb, "\n");
}

static void append_text_page(work_bufs_t *wb, int page_number, const uint8_t *data, size_t len,
                             bool show_pagination) {
    if (show_pagination) {
        char heading[64];

        if (wb->accum_len > 0 && wb->accum[wb->accum_len - 1] != '\n')
            work_bufs_append_cstr(wb, "\n");
        snprintf(heading, sizeof(heading), "[Page %d]\n\n", page_number);
        work_bufs_append_cstr(wb, heading);
    }

    work_bufs_append_collapsed_inline_spacing(wb, data, len);
}

/**
 * Process a single PDF file using reusable buffers.
 * Accumulates all page output in wb->accum, writes to disk in one shot.
 * Returns 0 on success, non-zero on error.
 */
static int process_single_pdf(fz_context *ctx, const char *pdf_path,
                              const char *out_path, /* NULL → stdout */
                              const options_t *opts, stats_t *stats, work_bufs_t *wb) {
    /* Open PDF */
    fz_document *doc = NULL;
    char markdown_title[512];
    fz_var(doc);

    fz_try(ctx) {
        doc = fz_open_document(ctx, pdf_path);
    }
    fz_catch(ctx) {
        fprintf(stderr, "  Error: cannot open '%s': %s\n", pdf_path, fz_caught_message(ctx));
        stats->skipped_files++;
        return 1;
    }

    int page_count = fz_count_pages(ctx, doc);
    stats->total_pages += page_count;

    /* Resolve page range */
    int p_start = (opts->page_start > 0) ? opts->page_start - 1 : 0;
    int p_end = (opts->page_end > 0) ? opts->page_end : page_count;
    if (p_end > page_count)
        p_end = page_count;

    /* Reset accumulation buffer for this file */
    wb->accum_len = 0;

    if (opts->output_format == OUTPUT_MARKDOWN) {
        resolve_markdown_title(ctx, doc, pdf_path, markdown_title, sizeof(markdown_title));
        append_markdown_document_prefix(wb, markdown_title);
    }

    /* Process each page — accumulate in memory */
    for (int i = p_start; i < p_end; i++) {
        fz_buffer *buf = fz_new_buffer(ctx, INITIAL_BUF_SIZE);

        double ext_t0 = get_time_ms();
        int rc = extract_page_text(ctx, doc, i, buf, opts);
        stats->extract_time_ms += get_time_ms() - ext_t0;

        if (rc != 0) {
            fz_drop_buffer(ctx, buf);
            continue;
        }

        unsigned char *raw_data = NULL;
        size_t raw_len = fz_buffer_storage(ctx, buf, &raw_data);
        stats->extracted_bytes += raw_len;

        if (raw_len == 0) {
            fz_drop_buffer(ctx, buf);
            continue;
        }

        /* Process through Decoder (zero-alloc, uses wb buffers) */
        const uint8_t *result = NULL;
        size_t result_len = process_text(raw_data, raw_len, opts, stats, wb, &result);
        fz_drop_buffer(ctx, buf);

        if (result && result_len > 0) {
            const uint8_t *page_data = result;
            size_t page_len = result_len;

            trim_cross_page_hyphen_boundary(wb, &page_data, &page_len,
                                            opts->repair_hyphens && !opts->pagination);

            if (page_len == 0)
                continue;

            if (opts->output_format == OUTPUT_MARKDOWN) {
                append_markdown_page(wb, i + 1, page_data, page_len, markdown_title,
                                     opts->pagination);
            } else {
                append_text_page(wb, i + 1, page_data, page_len, opts->pagination);
                if (opts->pagination && i < p_end - 1)
                    work_bufs_append(wb, (const uint8_t *)PAGE_SEPARATOR, strlen(PAGE_SEPARATOR));
            }
        }
    }

    if (opts->output_format == OUTPUT_MARKDOWN)
        append_markdown_document_suffix(wb);
    else
        work_bufs_append(wb, (const uint8_t *)"\n", 1);

    /* ── Single fwrite: flush entire file in one I/O call ─────────── */
    FILE *out_fp = stdout;
    if (out_path) {
        ensure_parent_dir(out_path);
        out_fp = fopen(out_path, "wb");
        if (!out_fp) {
            fprintf(stderr, "  Error: cannot open '%s' for writing: %s\n", out_path, strerror(errno));
            fz_drop_document(ctx, doc);
            stats->skipped_files++;
            return 1;
        }
    }

    if (wb->accum_len > 0)
        fwrite(wb->accum, 1, wb->accum_len, out_fp);

    if (out_fp != stdout)
        fclose(out_fp);

    fz_drop_document(ctx, doc);
    stats->total_files++;
    return 0;
}

/* ─── Work Queue ─────────────────────────────────────────────────────────── */

typedef struct {
    char pdf_path[PATH_MAX_LEN];
    char out_path[PATH_MAX_LEN];
    char rel_name[PATH_MAX_LEN];
} work_item_t;

typedef struct {
    work_item_t *items;
    size_t count;
    size_t capacity;
} work_list_t;

static void work_list_init(work_list_t *wl, size_t initial_cap) {
    wl->count = 0;
    wl->capacity = initial_cap;
    wl->items = calloc(initial_cap, sizeof(work_item_t));
}

static void work_list_free(work_list_t *wl) {
    free(wl->items);
    wl->items = NULL;
    wl->count = 0;
    wl->capacity = 0;
}

/** Add an item, growing the list dynamically if needed. */
static work_item_t *work_list_push(work_list_t *wl) {
    if (wl->count >= wl->capacity) {
        wl->capacity = wl->capacity ? wl->capacity * 2 : 64;
        wl->items = realloc(wl->items, wl->capacity * sizeof(work_item_t));
    }
    return &wl->items[wl->count++];
}

typedef struct {
    work_list_t *list;
    size_t next; /* next item to dequeue */
    int thread_counter;
    pthread_mutex_t mutex;
    fz_context *base_ctx;
    const options_t *opts;

    stats_t *thread_stats; /* array[num_threads] */
    int num_threads;

    pthread_mutex_t print_mutex;
} work_queue_t;

/**
 * Worker thread: clones MuPDF context, dequeues items in batches to reduce
 * lock contention, processes each PDF with its own reusable buffers.
 */
static void *worker_thread(void *arg) {
    work_queue_t *wq = (work_queue_t *)arg;

    /* Get our thread index */
    pthread_mutex_lock(&wq->mutex);
    int my_idx = wq->thread_counter++;
    pthread_mutex_unlock(&wq->mutex);

    stats_t *my_stats = &wq->thread_stats[my_idx];
    memset(my_stats, 0, sizeof(stats_t));

    /* Clone MuPDF context for this thread */
    fz_context *ctx = fz_clone_context(wq->base_ctx);
    if (!ctx) {
        fprintf(stderr, "Error: cannot clone MuPDF context for thread %d\n", my_idx);
        return NULL;
    }

    /* Per-thread reusable buffers */
    work_bufs_t wb;
    work_bufs_init(&wb);

    /* Process work items in batches to reduce lock contention */
    while (1) {
        size_t batch_start, batch_count;

        pthread_mutex_lock(&wq->mutex);
        batch_start = wq->next;
        if (batch_start >= wq->list->count) {
            pthread_mutex_unlock(&wq->mutex);
            break;
        }
        batch_count = wq->list->count - batch_start;
        if (batch_count > BATCH_SIZE)
            batch_count = BATCH_SIZE;
        wq->next = batch_start + batch_count;
        pthread_mutex_unlock(&wq->mutex);

        for (size_t b = 0; b < batch_count; b++) {
            work_item_t *item = &wq->list->items[batch_start + b];

            pthread_mutex_lock(&wq->print_mutex);
            if (wq->opts->verbose)
                fprintf(stderr, "─ [T%d] %s → %s\n", my_idx, item->rel_name, item->out_path);
            else
                fprintf(stderr, "  %s\n", item->rel_name);
            pthread_mutex_unlock(&wq->print_mutex);

            process_single_pdf(ctx, item->pdf_path, item->out_path, wq->opts, my_stats, &wb);
        }
    }

    work_bufs_free(&wb);
    fz_drop_context(ctx);
    return NULL;
}

/* ─── Recursive Directory Scanning ───────────────────────────────────────── */

/**
 * Recursively collect all PDF files into a dynamic work list.
 * Used by both sequential and parallel modes (unified scan).
 */
static int collect_pdfs(const char *dir_path, const char *base_path, const char *output_base,
                        const options_t *opts, work_list_t *wl) {
    DIR *dir = opendir(dir_path);
    if (!dir) {
        fprintf(stderr, "Error: cannot open directory '%s': %s\n", dir_path, strerror(errno));
        return 1;
    }

    struct dirent *entry;
    int errors = 0;

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        char full_path[PATH_MAX_LEN];
        int n = snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, entry->d_name);
        if (n < 0 || (size_t)n >= sizeof(full_path))
            continue; /* path too long, skip */

        struct stat st;
        if (stat(full_path, &st) != 0)
            continue;

        if (S_ISDIR(st.st_mode)) {
            errors += collect_pdfs(full_path, base_path, output_base, opts, wl);
        } else if (S_ISREG(st.st_mode) && has_ebook_extension(entry->d_name)) {
            const char *rel = full_path + strlen(base_path);
            while (*rel == '/')
                rel++;

            work_item_t *item = work_list_push(wl);
            snprintf(item->pdf_path, PATH_MAX_LEN, "%s", full_path);
            snprintf(item->rel_name, PATH_MAX_LEN, "%s", rel);
            build_output_path(item->out_path, PATH_MAX_LEN, output_base, rel, opts);
            ensure_parent_dir(item->out_path);
        }
    }

    closedir(dir);
    return errors;
}

/* ─── Print Stats ────────────────────────────────────────────────────────── */

static void print_stats(const stats_t *stats, const options_t *opts) {
    if (!opts->show_stats && !opts->verbose)
        return;

    const char *form_names[] = {"NFC", "NFD", "NFKC", "NFKD"};

    fprintf(stderr, "\n");
    fprintf(stderr, "╔══════════════════════════════════════════════╗\n");
    fprintf(stderr, "║            pdf_normalize — Results           ║\n");
    fprintf(stderr, "╠══════════════════════════════════════════════╣\n");

    if (stats->total_files > 1) {
        fprintf(stderr, "║  Files processed:   %-6zu                  ║\n", stats->total_files);
        if (stats->skipped_files > 0)
            fprintf(stderr, "║  Files skipped:     %-6zu ⚠️               ║\n",
                    stats->skipped_files);
    }

    fprintf(stderr, "║  Pages processed:   %-6zu                  ║\n", stats->total_pages);
    fprintf(stderr, "║  Codepoints:        %-10zu              ║\n", stats->codepoints);
    fprintf(stderr, "║  Form:              %-6s                  ║\n", form_names[opts->form]);
    if (opts->num_threads > 1)
        fprintf(stderr, "║  Threads:           %-6d                  ║\n", opts->num_threads);
    fprintf(stderr, "╠══════════════════════════════════════════════╣\n");
    fprintf(stderr, "║  Extracted (raw):   %10zu bytes         ║\n", stats->extracted_bytes);
    fprintf(stderr, "║  Normalized (out):  %10zu bytes         ║\n", stats->normalized_bytes);

    if (stats->invalid_sequences > 0)
        fprintf(stderr, "║  Invalid UTF-8:     %-6zu ⚠️               ║\n",
                stats->invalid_sequences);
    if (stats->mupdf_warnings > 0)
        fprintf(stderr, "║  MuPDF warnings:    %-6zu                  ║\n", stats->mupdf_warnings);

    fprintf(stderr, "╠══════════════════════════════════════════════╣\n");
    fprintf(stderr, "║  ⏱  MuPDF extract:  %8.1f ms              ║\n", stats->extract_time_ms);
    fprintf(stderr, "║  ⏱  Decoder norm:   %8.1f ms              ║\n", stats->normalize_time_ms);
    if (opts->sanitize)
        fprintf(stderr, "║  ⏱  Decoder sanit:  %8.1f ms              ║\n", stats->sanitize_time_ms);
    fprintf(stderr, "║  ⏱  Total (wall):   %8.1f ms              ║\n", stats->total_time_ms);

    if (stats->total_time_ms > 0) {
        double mb_in = stats->extracted_bytes / (1024.0 * 1024.0);
        double secs = stats->total_time_ms / 1000.0;
        fprintf(stderr, "║  Throughput:       %7.1f MB/s              ║\n", mb_in / secs);
    }

    fprintf(stderr, "╚══════════════════════════════════════════════╝\n");
}

/* ─── Merge Stats ────────────────────────────────────────────────────────── */

static void merge_stats(stats_t *dst, const stats_t *src) {
    dst->total_files += src->total_files;
    dst->total_pages += src->total_pages;
    dst->skipped_files += src->skipped_files;
    dst->extracted_bytes += src->extracted_bytes;
    dst->normalized_bytes += src->normalized_bytes;
    dst->codepoints += src->codepoints;
    dst->invalid_sequences += src->invalid_sequences;
    dst->extract_time_ms += src->extract_time_ms;
    dst->normalize_time_ms += src->normalize_time_ms;
    dst->sanitize_time_ms += src->sanitize_time_ms;
}

/* ─── Mode Runners ───────────────────────────────────────────────────────── */

static int run_single_file(fz_context *ctx, const options_t *opts, stats_t *stats) {
    char auto_output_path[PATH_MAX_LEN];
    const char *output_path = opts->output_path;

    if (!output_path) {
        build_single_file_output_path(auto_output_path, sizeof(auto_output_path), opts->input_path, opts);
        output_path = auto_output_path;
    }

    if (opts->verbose) {
        const char *form_names[] = {"NFC", "NFD", "NFKC", "NFKD"};
        char mode_flags[96];

        format_processing_flags(opts, mode_flags, sizeof(mode_flags));
        fprintf(stderr, "Decoder: %s\n", decoder_pipeline_version());
        fprintf(stderr, "Input:   %s\n", opts->input_path);
        fprintf(stderr, "Output:  %s\n", output_path);
        fprintf(stderr, "Form:    %s%s\n", form_names[opts->form], mode_flags);
    }

    work_bufs_t wb;
    work_bufs_init(&wb);
    int rc = process_single_pdf(ctx, opts->input_path, output_path, opts, stats, &wb);
    work_bufs_free(&wb);
    return rc;
}

/**
 * Directory mode: always uses collect_pdfs first (unified scan), then either
 * processes sequentially (j=1) or dispatches to thread pool (j>1).
 */
static int run_directory(fz_context *ctx, const options_t *opts, stats_t *stats) {
    if (!opts->output_path) {
        fprintf(stderr, "Error: directory mode requires -o <output_dir>\n");
        return 1;
    }

    /* Strip trailing slashes */
    char input_base[PATH_MAX_LEN], output_base[PATH_MAX_LEN];
    snprintf(input_base, sizeof(input_base), "%s", opts->input_path);
    snprintf(output_base, sizeof(output_base), "%s", opts->output_path);
    size_t ilen = strlen(input_base), olen = strlen(output_base);
    if (ilen > 1 && input_base[ilen - 1] == '/')
        input_base[ilen - 1] = 0;
    if (olen > 1 && output_base[olen - 1] == '/')
        output_base[olen - 1] = 0;

    mkdirp(output_base);

    const char *form_names[] = {"NFC", "NFD", "NFKC", "NFKD"};
    char mode_flags[96];

    format_processing_flags(opts, mode_flags, sizeof(mode_flags));

    /* ── Unified scan: collect all PDFs into a dynamic list ────────── */
    work_list_t wl;
    work_list_init(&wl, 64);
    collect_pdfs(input_base, input_base, output_base, opts, &wl);

    if (wl.count == 0) {
        fprintf(stderr, "\n⚠️  No PDF files found in '%s'\n", input_base);
        work_list_free(&wl);
        return 0;
    }

    if (opts->num_threads > 1) {
        /* ══ Parallel: dispatch to thread pool ════════════════════ */
        int nthreads = opts->num_threads;
        if ((size_t)nthreads > wl.count)
            nthreads = (int)wl.count;

        fprintf(stderr, "📂 Scanning: %s → %s [%s%s] (%d threads)\n\n", input_base, output_base,
                form_names[opts->form], mode_flags, nthreads);

        stats_t *thread_stats = calloc((size_t)nthreads, sizeof(stats_t));
        work_queue_t wq = {
            .list = &wl,
            .next = 0,
            .thread_counter = 0,
            .mutex = PTHREAD_MUTEX_INITIALIZER,
            .base_ctx = ctx,
            .opts = opts,
            .thread_stats = thread_stats,
            .num_threads = nthreads,
            .print_mutex = PTHREAD_MUTEX_INITIALIZER,
        };

        pthread_t *threads = calloc((size_t)nthreads, sizeof(pthread_t));
        for (int t = 0; t < nthreads; t++) {
            int rc = pthread_create(&threads[t], NULL, worker_thread, &wq);
            if (rc != 0) {
                fprintf(stderr, "Error: cannot start thread %d: %s\n", t, strerror(rc));
                nthreads = t;
                break;
            }
        }

        for (int t = 0; t < nthreads; t++)
            pthread_join(threads[t], NULL);

        for (int t = 0; t < nthreads; t++)
            merge_stats(stats, &thread_stats[t]);

        free(threads);
        free(thread_stats);

        fprintf(stderr, "\n✅ %zu file%s processed (%d threads)\n", stats->total_files,
                stats->total_files > 1 ? "s" : "", nthreads);
    } else {
        /* ══ Sequential: process collected list directly ══════════ */
        fprintf(stderr, "📂 Scanning: %s → %s [%s%s]\n\n", input_base, output_base,
                form_names[opts->form], mode_flags);

        work_bufs_t wb;
        work_bufs_init(&wb);

        for (size_t i = 0; i < wl.count; i++) {
            work_item_t *item = &wl.items[i];
            if (opts->verbose)
                fprintf(stderr, "─ %s → %s\n", item->rel_name, item->out_path);
            else
                fprintf(stderr, "  %s\n", item->rel_name);

            process_single_pdf(ctx, item->pdf_path, item->out_path, opts, stats, &wb);
        }

        work_bufs_free(&wb);

        if (stats->total_files == 0)
            fprintf(stderr, "\n⚠️  No PDF files found in '%s'\n", input_base);
        else
            fprintf(stderr, "\n✅ %zu file%s processed\n", stats->total_files,
                    stats->total_files > 1 ? "s" : "");
    }

    work_list_free(&wl);
    return 0;
}

/* ─── Main ───────────────────────────────────────────────────────────────── */

int main(int argc, char **argv) {
    options_t opts = parse_options(argc, argv);
    stats_t stats = {0};
    double wall_t0 = get_time_ms();

    /* ── Initialize ────────────────────────────────────────────────── */
    decoder_pipeline_init();

    init_mupdf_locks();
    fz_context *ctx = fz_new_context(NULL, &g_fz_locks, FZ_STORE_DEFAULT);
    if (!ctx) {
        fprintf(stderr, "Error: cannot init MuPDF context\n");
        destroy_mupdf_locks();
        decoder_pipeline_cleanup();
        return 1;
    }

    g_verbose = opts.verbose;
    fz_set_warning_callback(ctx, mupdf_warn_cb, NULL);
    fz_set_error_callback(ctx, mupdf_error_cb, NULL);
    fz_register_document_handlers(ctx);

    /* ── Run ───────────────────────────────────────────────────────── */
    int exit_code =
        opts.recursive ? run_directory(ctx, &opts, &stats) : run_single_file(ctx, &opts, &stats);

    /* ── Stats ─────────────────────────────────────────────────────── */
    stats.total_time_ms = get_time_ms() - wall_t0;
    stats.mupdf_warnings = g_mupdf_warnings;
    print_stats(&stats, &opts);

    /* ── Cleanup ───────────────────────────────────────────────────── */
    fz_drop_context(ctx);
    destroy_mupdf_locks();
    decoder_pipeline_cleanup();

    return exit_code;
}
