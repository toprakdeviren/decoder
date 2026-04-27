#ifndef TYPES_LEGACY_H
#define TYPES_LEGACY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Legacy Encoding Types
// =============================================================================

// Legacy encoding enumeration
typedef enum {
    // ISO-8859 series
    LEGACY_ISO_8859_1,   // Latin-1 (Western European)
    LEGACY_ISO_8859_2,   // Latin-2 (Central European)
    LEGACY_ISO_8859_3,   // Latin-3 (South European)
    LEGACY_ISO_8859_4,   // Latin-4 (North European)
    LEGACY_ISO_8859_5,   // Cyrillic
    LEGACY_ISO_8859_6,   // Arabic
    LEGACY_ISO_8859_7,   // Greek
    LEGACY_ISO_8859_8,   // Hebrew
    LEGACY_ISO_8859_9,   // Latin-5 (Turkish)
    LEGACY_ISO_8859_10,  // Latin-6 (Nordic)
    LEGACY_ISO_8859_11,  // Thai
    LEGACY_ISO_8859_13,  // Latin-7 (Baltic Rim)
    LEGACY_ISO_8859_14,  // Latin-8 (Celtic)
    LEGACY_ISO_8859_15,  // Latin-9 (Western European)
    LEGACY_ISO_8859_16,  // Latin-10 (South-Eastern European)

    // Windows-125x series
    LEGACY_WINDOWS_1250,  // Central European
    LEGACY_WINDOWS_1251,  // Cyrillic
    LEGACY_WINDOWS_1252,  // Western European
    LEGACY_WINDOWS_1253,  // Greek
    LEGACY_WINDOWS_1254,  // Turkish
    LEGACY_WINDOWS_1255,  // Hebrew
    LEGACY_WINDOWS_1256,  // Arabic
    LEGACY_WINDOWS_1257,  // Baltic
    LEGACY_WINDOWS_1258,  // Vietnamese

    // East Asian encodings
    LEGACY_SHIFT_JIS,  // Japanese
    LEGACY_EUC_JP,     // Japanese
    LEGACY_GB18030,    // Chinese
    LEGACY_BIG5,       // Traditional Chinese
    LEGACY_EUC_KR,     // Korean

    // Other legacy encodings
    LEGACY_ASCII,
    LEGACY_KOI8_R,     // Russian
    LEGACY_KOI8_U,     // Ukrainian
    LEGACY_MAC_ROMAN,  // Mac Roman
    LEGACY_IBM_437,    // DOS

    LEGACY_COUNT
} legacy_encoding_t;

// Conversion Result Types
typedef enum {
    LEGACY_SUCCESS = 0,
    LEGACY_INVALID_INPUT,
    LEGACY_INVALID_ENCODING,
    LEGACY_INVALID_BYTE_SEQUENCE,
    LEGACY_OUTPUT_BUFFER_TOO_SMALL,
    LEGACY_INCOMPLETE_SEQUENCE,
    LEGACY_UNMAPPABLE_CHARACTER
} legacy_result_t;

// Conversion Options
typedef struct {
    bool strict_mode;             // Strict conformance mode
    bool replace_invalid;         // Replace invalid sequences with U+FFFD
    uint32_t replacement_char;    // Replacement character (default: U+FFFD)
    bool preserve_control_chars;  // Preserve control characters
} legacy_options_t;

#ifdef __cplusplus
}
#endif

#endif /* TYPES_LEGACY_H */
