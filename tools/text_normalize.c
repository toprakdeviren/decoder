/**
 * text_normalize — Normalize plain text files through Decoder
 *
 * Reads UTF-8 text from file or stdin, normalizes (NFC/NFD/NFKC/NFKD),
 * and writes to file or stdout.
 *
 * Usage:
 *   text_normalize input.txt -o output.txt
 *   text_normalize input.txt -f nfkc -o output.txt
 *   cat file.txt | text_normalize > normalized.txt
 *   text_normalize input.txt  (in-place with no -o = stdout)
 *
 * Build:
 *   make text-normalize
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <decoder.h>

#define VERSION_STRING "text_normalize 1.0.0"
#define MAX_NORM_EXPAND 4
#define READ_CHUNK (1024 * 1024)                     /* 1 MB read chunks */
#define MAX_INPUT_BYTES ((size_t)256 * 1024 * 1024) /* 256 MiB input cap; 4x expand fits in 32-bit size_t */

/* ─── Read entire file/stdin into memory ─────────────────────────────────── */

static uint8_t *read_all(FILE *fp, size_t *out_len) {
    size_t cap = READ_CHUNK;
    size_t len = 0;
    uint8_t *buf = malloc(cap);
    if (!buf)
        return NULL;

    size_t n;
    while ((n = fread(buf + len, 1, cap - len, fp)) > 0) {
        len += n;
        if (len >= cap) {
            cap *= 2;
            uint8_t *tmp = realloc(buf, cap);
            if (!tmp) {
                free(buf);
                return NULL;
            }
            buf = tmp;
        }
    }

    *out_len = len;
    return buf;
}

/* ─── Main ───────────────────────────────────────────────────────────────── */

int main(int argc, char **argv) {
    const char *input_path = NULL;
    const char *output_path = NULL;
    decoder_normalization_form_t form = DECODER_NFC;
    bool sanitize = false;
    bool verbose = false;
    bool strict = false;

    /* Parse args */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            fprintf(stderr,
                    "%s\n\n"
                    "Usage: %s [input.txt] [options]\n\n"
                    "Options:\n"
                    "  -o, --output <path>   Output file (default: stdout)\n"
                    "  -f, --form <form>     nfc, nfd, nfkc, nfkd (default: nfc)\n"
                    "  -s, --sanitize        Apply LLM sanitization preset\n"
                    "      --strict          Reject input with malformed UTF-8\n"
                    "  -v, --verbose         Show stats to stderr\n"
                    "  -h, --help            Show this help\n"
                    "  --version             Show version\n\n"
                    "If no input file is given, reads from stdin.\n",
                    VERSION_STRING, argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "--version") == 0) {
            printf("%s (Decoder %s)\n", VERSION_STRING, DECODER_VERSION_FULL);
            return 0;
        }
        if ((strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0) && i + 1 < argc) {
            output_path = argv[++i];
        } else if ((strcmp(argv[i], "-f") == 0 || strcmp(argv[i], "--form") == 0) && i + 1 < argc) {
            i++;
            if (strcasecmp(argv[i], "nfc") == 0)
                form = DECODER_NFC;
            else if (strcasecmp(argv[i], "nfd") == 0)
                form = DECODER_NFD;
            else if (strcasecmp(argv[i], "nfkc") == 0)
                form = DECODER_NFKC;
            else if (strcasecmp(argv[i], "nfkd") == 0)
                form = DECODER_NFKD;
            else {
                fprintf(stderr, "Error: unknown form '%s'\n", argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--sanitize") == 0) {
            sanitize = true;
        } else if (strcmp(argv[i], "--strict") == 0) {
            strict = true;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            verbose = true;
        } else if (argv[i][0] != '-') {
            input_path = argv[i];
        } else {
            fprintf(stderr, "Error: unknown option '%s'\n", argv[i]);
            return 1;
        }
    }

    /* Init Decoder */
    decoder_pipeline_init();

    /* Read input */
    FILE *in_fp = stdin;
    if (input_path) {
        in_fp = fopen(input_path, "rb");
        if (!in_fp) {
            fprintf(stderr, "Error: cannot open '%s'\n", input_path);
            return 1;
        }
    }

    size_t raw_len = 0;
    uint8_t *raw = read_all(in_fp, &raw_len);
    if (in_fp != stdin)
        fclose(in_fp);

    if (!raw || raw_len == 0) {
        fprintf(stderr, "Error: empty input\n");
        free(raw);
        decoder_pipeline_cleanup();
        return 1;
    }

    if (raw_len > MAX_INPUT_BYTES) {
        fprintf(stderr, "Error: input %zu bytes exceeds %zu-byte cap\n", raw_len,
                MAX_INPUT_BYTES);
        free(raw);
        decoder_pipeline_cleanup();
        return 1;
    }

    /* Validate UTF-8 */
    decoder_utf8_validation_t validation;
    decoder_validate_utf8(raw, raw_len, &validation);

    if (!validation.valid) {
        if (strict) {
            fprintf(stderr,
                    "Error: malformed UTF-8 at byte %zu (0x%02X)\n",
                    validation.first_error_byte, validation.error_byte_value);
            free(raw);
            decoder_pipeline_cleanup();
            return 1;
        }
        if (verbose) {
            fprintf(stderr,
                    "Warning: malformed UTF-8 at byte %zu (0x%02X) — continuing\n",
                    validation.first_error_byte, validation.error_byte_value);
        }
    }

    /* Normalize */
    size_t norm_cap = raw_len * MAX_NORM_EXPAND + 64;
    uint8_t *norm_buf = malloc(norm_cap);
    size_t norm_len = 0;

    decoder_status_t status =
        decoder_normalize_text(raw, raw_len, form, norm_buf, norm_cap, &norm_len);

    if (status != DECODER_SUCCESS) {
        fprintf(stderr, "Error: normalization failed: %s\n", decoder_error_message(status));
        free(raw);
        free(norm_buf);
        decoder_pipeline_cleanup();
        return 1;
    }

    free(raw);

    /* Sanitize (optional) */
    uint8_t *out_buf = norm_buf;
    size_t out_len = norm_len;

    if (sanitize) {
        size_t san_cap = norm_len + 64;
        uint8_t *san_buf = malloc(san_cap);
        decoder_sanitize_options_t san_opts = decoder_sanitize_preset_llm();
        size_t san_len = 0;

        status = decoder_sanitize_text(norm_buf, norm_len, &san_opts, san_buf, san_cap, &san_len);
        if (status == DECODER_SUCCESS) {
            free(norm_buf);
            out_buf = san_buf;
            out_len = san_len;
        } else {
            free(san_buf);
            fprintf(stderr, "Warning: sanitization failed, using normalized output\n");
        }
    }

    /* Write output */
    FILE *out_fp = stdout;
    if (output_path) {
        out_fp = fopen(output_path, "wb");
        if (!out_fp) {
            fprintf(stderr, "Error: cannot open '%s' for writing\n", output_path);
            free(out_buf);
            decoder_pipeline_cleanup();
            return 1;
        }
    }

    fwrite(out_buf, 1, out_len, out_fp);
    if (out_fp != stdout)
        fclose(out_fp);

    if (verbose) {
        const char *form_names[] = {"NFC", "NFD", "NFKC", "NFKD"};
        fprintf(stderr, "  %zu bytes → %zu bytes [%s] (%zu codepoints)\n", raw_len, out_len,
                form_names[form], validation.codepoints);
    }

    free(out_buf);
    decoder_pipeline_cleanup();
    return 0;
}
