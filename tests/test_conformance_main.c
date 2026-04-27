/**
 * @file test_conformance_main.c
 * @brief Standalone conformance test runner
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "test_conformance.h"

// Forward declaration
extern int test_kitap_main(void);

int main(int argc, char *argv[]) {
    // Check if kitap test is requested FIRST, before any other output
    if (argc > 1 && strcmp(argv[1], "kitap") == 0) {
        return test_kitap_main();
    }

    printf("Unicode Library - Conformance Test Suite\n");
    printf("=========================================\n\n");

    conformance_stats_t stats = {0};
    conformance_result_t result;

    if (argc > 1) {
        // Run specific test suite
        printf("Running test suite: %s\n\n", argv[1]);
        result = run_conformance_test_suite(argv[1], &stats);
    } else {
        // Run all conformance tests
        printf("Running all conformance tests...\n\n");
        result = run_all_conformance_tests(&stats);
    }

    printf("\n");
    print_conformance_results(&stats);

    return (result == CONFORMANCE_PASS) ? 0 : 1;
}
