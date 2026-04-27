#include <stdint.h>
#include <stdio.h>
#include "decoder.h"

int main() {
    printf("Unicode Library Header Test\n");
    printf("===========================\n");

    // Test version macros
    printf("Version: %s\n", DECODER_VERSION_STRING);
    printf("Unicode Standard: %s\n", DECODER_STANDARD_VERSION);

    // Test basic types
    printf("\nTesting types:\n");
    printf("sizeof(decoder_status_t): %zu\n", sizeof(decoder_status_t));
    printf("sizeof(decoder_category_t): %zu\n", sizeof(decoder_category_t));
    printf("sizeof(decoder_script_t): %zu\n", sizeof(decoder_script_t));

    // Test status codes
    printf("\nStatus codes:\n");
    printf("DECODER_SUCCESS: %d\n", DECODER_SUCCESS);
    printf("DECODER_ERROR_INVALID_INPUT: %d\n", DECODER_ERROR_INVALID_INPUT);

    // Test normalization forms
    printf("\nNormalization forms:\n");
    printf("DECODER_NFC: %d\n", DECODER_NFC);
    printf("DECODER_NFD: %d\n", DECODER_NFD);
    printf("DECODER_NFKC: %d\n", DECODER_NFKC);
    printf("DECODER_NFKD: %d\n", DECODER_NFKD);

    printf("\nHeader test completed successfully!\n");
    return 0;
}
