/**
 * @file test_kitap.c
 * @brief Test Unicode library with real-world Turkish text (kitap.txt)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "decoder.h"

#define MAX_LINE_LENGTH 5000
#define MAX_FILE_SIZE (10 * 1024 * 1024) // 10MB

static size_t get_file_size(const char *filename) {
    struct stat st;
    if (stat(filename, &st) != 0) {
        return 0;
    }
    return st.st_size;
}

static char *read_file_content(const char *filename, size_t *size) {
    FILE *file = fopen(filename, "rb");
    if (!file) {
        perror("fopen");
        return NULL;
    }

    *size = get_file_size(filename);
    if (*size == 0 || *size > MAX_FILE_SIZE) {
        fclose(file);
        return NULL;
    }

    char *content = malloc(*size + 1);
    if (!content) {
        fclose(file);
        return NULL;
    }

    size_t read = fread(content, 1, *size, file);
    fclose(file);

    if (read != *size) {
        free(content);
        return NULL;
    }

    content[*size] = '\0';
    return content;
}

// Forward declaration
int test_kitap_main(int argc, char *argv[]);

int test_kitap_main(int argc, char *argv[]) {
    printf("Unicode File Test Benchmark\n");
    printf("===========================\n\n");

    clock_t start_time = clock();
    clock_t file_read_time, analysis_time, end_time;

    const char *filename = NULL;

    // Check command line arguments first
    if (argc > 1) {
        filename = argv[1];
    } else {
        // Try multiple possible paths for kitap.txt as fallback
        const char *possible_paths[] = {
            "data/kitap.txt",
            "../data/kitap.txt",
            "../../data/kitap.txt",
            NULL
        };
        
        FILE *test_file = NULL;
        for (int i = 0; possible_paths[i] != NULL; i++) {
            test_file = fopen(possible_paths[i], "rb");
            if (test_file) {
                filename = possible_paths[i];
                fclose(test_file);
                break;
            }
        }
    }
    
    if (!filename) {
        printf("❌ Could not find file. Usage: %s [filename]\n", argv[0]);
        printf("   Fallback 'kitap.txt' also not found in expected locations.\n");
        return 1;
    }

    printf("📂 Testing with file: %s\n", filename);
    size_t file_size;
    char *content = read_file_content(filename, &file_size);

    if (!content) {
        printf("❌ Failed to read file: %s\n", filename);
        return 1;
    }

    file_read_time = clock();
    double file_read_ms = ((double)(file_read_time - start_time) / CLOCKS_PER_SEC) * 1000.0;
    
    printf("✅ File loaded successfully\n");
    printf("   File size: %zu bytes\n", file_size);
    printf("   File read time: %.3f ms\n", file_read_ms);

    // Test UTF-8 validation
    printf("\n📝 Testing UTF-8 validation...\n");
    // Note: decoder_utf8_validate function may not be available yet
    printf("   UTF-8 validation: (function not yet implemented)\n");

    // Count characters
    printf("\n📊 Character Statistics:\n");
    size_t total_chars = 0;
    size_t total_lines = 0;
    size_t turkish_chars = 0;
    size_t arabic_chars = 0;
    size_t latin_chars = 0;

    for (size_t i = 0; i < file_size; i++) {
        unsigned char c = (unsigned char)content[i];
        
        // Count lines
        if (c == '\n') {
            total_lines++;
        }

        // Count Turkish characters (approximate)
        if ((c >= 0xC4 && c <= 0xC6) || // Ä, Å, Æ
            (c >= 0xC7 && c <= 0xCF) || // Ç, È, É, Ê, Ë
            (c >= 0xD0 && c <= 0xD6) || // Ð, Ñ, Ò, Ó, Ô, Õ, Ö
            (c >= 0xD8 && c <= 0xDC) || // Ø, Ù, Ú, Û, Ü
            (c >= 0xDD && c <= 0xDF) || // Ý, Þ, ß
            (c >= 0xE0 && c <= 0xE6) || // à, á, â, ã, ä, å, æ
            (c >= 0xE7 && c <= 0xEF) || // ç, è, é, ê, ë
            (c >= 0xF0 && c <= 0xF6) || // ð, ñ, ò, ó, ô, õ, ö
            (c >= 0xF8 && c <= 0xFC) || // ø, ù, ú, û, ü
            (c >= 0xFD && c <= 0xFF)) {  // ý, þ, ÿ
            turkish_chars++;
        }

        // Count UTF-8 characters (approximate - count start bytes)
        if ((c & 0x80) == 0) {
            // ASCII
            total_chars++;
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                latin_chars++;
            }
        } else if ((c & 0xE0) == 0xC0) {
            // 2-byte UTF-8
            total_chars++;
        } else if ((c & 0xF0) == 0xE0) {
            // 3-byte UTF-8
            total_chars++;
            // Check for Arabic range (U+0600-U+06FF)
            if (i + 2 < file_size) {
                unsigned char c1 = (unsigned char)content[i];
                unsigned char c2 = (unsigned char)content[i+1];
                if (c1 == 0xE0 && 
                    c2 >= 0x98 && c2 <= 0x9F) {
                    arabic_chars++;
                }
            }
        } else if ((c & 0xF8) == 0xF0) {
            // 4-byte UTF-8
            total_chars++;
        }
    }

    printf("   Total lines: %zu\n", total_lines);
    printf("   Total characters (approx): %zu\n", total_chars);
    printf("   Latin characters: %zu\n", latin_chars);
    printf("   Turkish characters (approx): %zu\n", turkish_chars);
    printf("   Arabic characters (approx): %zu\n", arabic_chars);

    // Test first few lines
    printf("\n📖 First 5 lines:\n");
    int line_count = 0;
    for (size_t i = 0; i < file_size && line_count < 5; i++) {
        if (content[i] == '\n') {
            line_count++;
            if (line_count <= 5) {
                printf("   Line %d: ", line_count);
                // Print up to 80 characters
                size_t start = (line_count == 1) ? 0 : i + 1;
                size_t end = start + 80;
                if (end > file_size) end = file_size;
                for (size_t j = start; j < end && content[j] != '\n'; j++) {
                    putchar(content[j]);
                }
                printf("\n");
            }
        }
    }

    analysis_time = clock();
    double analysis_ms = ((double)(analysis_time - file_read_time) / CLOCKS_PER_SEC) * 1000.0;

    // Test Unicode functions if available
    printf("\n🔍 Testing Unicode Functions:\n");
    
    // Test character properties on first Turkish character
    printf("   Testing character properties...\n");
    // Note: These functions may not be available yet
    printf("   (Unicode property functions not yet fully implemented)\n");

    end_time = clock();
    double total_ms = ((double)(end_time - start_time) / CLOCKS_PER_SEC) * 1000.0;
    double decoder_test_ms = ((double)(end_time - analysis_time) / CLOCKS_PER_SEC) * 1000.0;

    printf("\n⏱️  Performance Summary:\n");
    printf("   File read:        %.3f ms\n", file_read_ms);
    printf("   Analysis:         %.3f ms\n", analysis_ms);
    printf("   Unicode tests:    %.3f ms\n", decoder_test_ms);
    printf("   Total time:       %.3f ms (%.3f seconds)\n", total_ms, total_ms / 1000.0);
    printf("   Throughput:       %.2f MB/s\n", (file_size / (1024.0 * 1024.0)) / (total_ms / 1000.0));

    free(content);
    printf("\n✅ Test completed successfully!\n");
    return 0;
}

#ifdef STANDALONE_TEST
int main(int argc, char *argv[]) {
    return test_kitap_main(argc, argv);
}
#endif

