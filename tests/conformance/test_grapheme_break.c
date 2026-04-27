/**
 * Unicode Grapheme Cluster Boundary Conformance Test Runner
 * Based on UAX #29 GraphemeBreakTest.txt
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "decoder.h"
#include "segment.h"

#define MAX_LINE_LENGTH 4096
#define MAX_SEQ_LEN 1024

typedef struct {
    uint32_t codepoints[MAX_SEQ_LEN];
    size_t length;
    bool breaks[MAX_SEQ_LEN + 1];  // breaks[i] = true if break after position i-1
} test_string_t;

// Parse test line: "÷ 0020 × 0308 ÷ 0020"
static void parse_test_line(const char* line, test_string_t* out) {
    out->length = 0;
    memset(out->breaks, 0, sizeof(out->breaks));
    
    char* str = strdup(line);
    char* token = strtok(str, " \t");
    bool expect_break = true;  // First position always has break
    
    while (token) {
        if (strcmp(token, "÷") == 0) {
            expect_break = true;
        } else if (strcmp(token, "×") == 0) {
            expect_break = false;
        } else if (token[0] != '#' && token[0] != '\n' && token[0] != '\r') {
            // Hex codepoint
            uint32_t cp = (uint32_t)strtol(token, NULL, 16);
            if (out->length < MAX_SEQ_LEN) {
                out->codepoints[out->length] = cp;
                out->breaks[out->length] = expect_break;
                out->length++;
                expect_break = false;  // Reset for next token
            }
        }
        token = strtok(NULL, " \t");
    }
    
    // Last position always has break
    out->breaks[out->length] = true;
    
    free(str);
}

// Test grapheme boundaries
static bool test_grapheme_boundaries(const test_string_t* test, int line_num) {
    if (test->length == 0) return true;
    
    // Check boundaries at each position
    for (size_t i = 0; i <= test->length; i++) {
        bool expected = test->breaks[i];
        bool actual = decoder_is_grapheme_boundary(test->codepoints, test->length, i);
        
        if (expected != actual) {
            printf("❌ Line %d: Boundary mismatch at position %zu\n", line_num, i);
            printf("   Expected: %s, Got: %s\n", expected ? "break" : "no break", 
                   actual ? "break" : "no break");
            printf("   Text: ");
            for (size_t j = 0; j < test->length; j++) {
                printf("%04X ", test->codepoints[j]);
            }
            printf("\n");
            return false;
        }
    }
    
    return true;
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    const char* filename = "tests/conformance/data/GraphemeBreakTest.txt";
    FILE* fp = fopen(filename, "r");
    if (!fp) {
        fprintf(stderr, "Could not open %s\n", filename);
        return 1;
    }

    printf("Running Grapheme Cluster Boundary Conformance Tests...\n");

    char line[MAX_LINE_LENGTH];
    int line_num = 0;
    int passed = 0;
    int failed = 0;

    while (fgets(line, sizeof(line), fp)) {
        line_num++;
        
        // Skip comments and empty lines
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        
        // Remove comment part
        char* comment = strchr(line, '#');
        if (comment) *comment = '\0';
        
        // Skip if line is empty after removing comment
        if (strspn(line, " \t\n\r") == strlen(line)) continue;
        
        test_string_t test;
        parse_test_line(line, &test);
        
        if (test.length == 0) continue;
        
        if (test_grapheme_boundaries(&test, line_num)) {
            passed++;
        } else {
            failed++;
            if (failed <= 10) {  // Show first 10 failures
                // Already printed in test function
            }
        }
        
        if (line_num % 1000 == 0) {
            printf("Processed %d lines...\n", line_num);
        }
    }

    fclose(fp);

    printf("\nTests Completed.\n");
    printf("Total: %d\n", passed + failed);
    printf("Passed: %d\n", passed);
    printf("Failed: %d\n", failed);

    return failed > 0 ? 1 : 0;
}


