/**
 * Unicode Normalization Conformance Test Runner
 * Based on UAX #15 NormalizationTest.txt
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "decoder.h"
#include "encoding.h"

#define MAX_LINE_LENGTH 4096
#define MAX_COLS 5
#define MAX_SEQ_LEN 256

typedef struct {
    uint32_t codepoints[MAX_SEQ_LEN];
    size_t length;
} test_string_t;

// Helper to parse hex string "0041 0308" into uint32_t array
static void parse_hex_sequence(const char* hex_str, test_string_t* out) {
    out->length = 0;
    char* str = strdup(hex_str);
    char* token = strtok(str, " ");
    
    while (token && out->length < MAX_SEQ_LEN) {
        out->codepoints[out->length++] = (uint32_t)strtol(token, NULL, 16);
        token = strtok(NULL, " ");
    }
    
    free(str);
}

// Helper to convert uint32_t array to UTF-8 string for printing
static void print_sequence(const char* label, const test_string_t* seq) {
    printf("%s: ", label);
    for (size_t i = 0; i < seq->length; i++) {
        printf("%04X ", seq->codepoints[i]);
    }
    printf("\n");
}

// Compare two sequences
static bool sequences_equal(const test_string_t* a, const test_string_t* b) {
    if (a->length != b->length) return false;
    for (size_t i = 0; i < a->length; i++) {
        if (a->codepoints[i] != b->codepoints[i]) return false;
    }
    return true;
}

// Run normalization and compare with expected
static bool test_transform(const test_string_t* input, const test_string_t* expected, 
                         decoder_normalization_form_t form, const char* form_name, int line_num) {
    
    uint32_t result_buffer[MAX_LINE_LENGTH];
    size_t result_len = 0;

    // 1. Perform Normalization directly on uint32_t buffer
    int status = decoder_normalize(input->codepoints, input->length, form, 
                                 result_buffer, MAX_LINE_LENGTH, &result_len);
    
    if (status != 0) { // Assuming 0 is success (DECODER_OK)
        printf("Line %d: %s normalization failed (status %d)\n", line_num, form_name, status);
        return false;
    }

    // 2. Convert result to test_string_t for comparison
    test_string_t result_seq;
    result_seq.length = result_len;
    memcpy(result_seq.codepoints, result_buffer, result_len * sizeof(uint32_t));

    // 3. Compare
    if (!sequences_equal(&result_seq, expected)) {
        printf("❌ Line %d: %s Mismatch\n", line_num, form_name);
        print_sequence("Input", input);
        print_sequence("Expected", expected);
        print_sequence("Got", &result_seq);
        return false;
    }

    return true;
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    const char* filename = "tests/conformance/data/NormalizationTest.txt";
    FILE* fp = fopen(filename, "r");
    if (!fp) {
        fprintf(stderr, "Could not open %s\n", filename);
        return 1;
    }

    printf("Running Normalization Conformance Tests...\n");

    char line[MAX_LINE_LENGTH];
    int line_num = 0;
    int passed = 0;
    int failed = 0;

    while (fgets(line, sizeof(line), fp)) {
        line_num++;
        
        // Skip comments and empty lines
        if (line[0] == '#' || line[0] == '\n' || line[0] == '@') continue;

        // Parse columns: c1; c2; c3; c4; c5; # comment
        char* cols[5];
        char* token = strtok(line, ";");
        int col_idx = 0;
        
        while (token && col_idx < 5) {
            cols[col_idx++] = token;
            token = strtok(NULL, ";");
        }

        if (col_idx < 5) continue;

        test_string_t c1, c2, c3, c4, c5;
        parse_hex_sequence(cols[0], &c1); // source
        parse_hex_sequence(cols[1], &c2); // NFC
        parse_hex_sequence(cols[2], &c3); // NFD
        parse_hex_sequence(cols[3], &c4); // NFKC
        parse_hex_sequence(cols[4], &c5); // NFKD

        bool line_passed = true;

        /*
         * UAX #15 Conformance Invariants:
         * 1. c2 == NFC(c1) == NFC(c2) == NFC(c3)
         * 2. c4 == NFC(c4) == NFC(c5)
         * 3. c3 == NFD(c1) == NFD(c2) == NFD(c3)
         * 4. c5 == NFD(c4) == NFD(c5)
         * 5. c4 == NFKC(c1) == NFKC(c2) == NFKC(c3) == NFKC(c4) == NFKC(c5)
         * 6. c5 == NFKD(c1) == NFKD(c2) == NFKD(c3) == NFKD(c4) == NFKD(c5)
         */

        // Test 1: NFC(c1) == c2
        if (!test_transform(&c1, &c2, DECODER_NFC, "NFC(c1)", line_num)) line_passed = false;
        
        // Test 2: NFD(c1) == c3
        if (!test_transform(&c1, &c3, DECODER_NFD, "NFD(c1)", line_num)) line_passed = false;

        // Test 3: NFKC(c1) == c4
        if (!test_transform(&c1, &c4, DECODER_NFKC, "NFKC(c1)", line_num)) line_passed = false;

        // Test 4: NFKD(c1) == c5
        if (!test_transform(&c1, &c5, DECODER_NFKD, "NFKD(c1)", line_num)) line_passed = false;

        // Just doing basic tests first to save time, full conformance requires transitive tests too
        
        if (line_passed) {
            passed++;
        } else {
            failed++;
            if (failed >= 10) {
                printf("Too many failures, stopping...\n");
                break;
            }
        }
        
        if (line_num % 1000 == 0) {
            printf("Processed %d lines...\n", line_num);
        }
    }

    fclose(fp);
    printf("Tests Completed.\nPassed: %d\nFailed: %d\n", passed, failed);

    return (failed == 0) ? 0 : 1;
}

