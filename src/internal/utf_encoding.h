/**
 * Internal UTF conversion and validation helpers shared by the public wrappers.
 */

#ifndef UTF_ENCODING_H
#define UTF_ENCODING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UTF_OK = 0,               /**< Success */
    UTF_INVALID_INPUT = -1,   /**< Invalid input parameters */
    UTF_BUFFER_OVERFLOW = -2, /**< Output buffer too small */
    UTF_INVALID_UTF8 = -3,    /**< Invalid UTF-8 sequence */
    UTF_INVALID_UTF16 = -4,   /**< Invalid UTF-16 sequence */
    UTF_INVALID_UTF32 = -5    /**< Invalid UTF-32 sequence */
} utf_result_t;

utf_result_t utf8_to_utf32(const char *utf8, size_t utf8_len, uint32_t *utf32, size_t utf32_cap,
                           size_t *utf32_len);

utf_result_t utf8_to_utf32_auto(const char *utf8, size_t utf8_len, uint32_t *stack_buf,
                                size_t stack_cap, uint32_t **utf32_out, size_t *utf32_len,
                                bool *is_allocated);

utf_result_t utf32_to_utf8(const uint32_t *utf32, size_t utf32_len, char *utf8, size_t utf8_cap,
                           size_t *utf8_len);
utf_result_t utf8_to_utf16(const char *utf8, size_t utf8_len, uint16_t *utf16, size_t utf16_cap,
                           size_t *utf16_len);

utf_result_t utf16_to_utf8(const uint16_t *utf16, size_t utf16_len, char *utf8, size_t utf8_cap,
                           size_t *utf8_len);

utf_result_t utf16_to_utf32(const uint16_t *utf16, size_t utf16_len, uint32_t *utf32,
                            size_t utf32_cap, size_t *utf32_len);

utf_result_t utf32_to_utf16(const uint32_t *utf32, size_t utf32_len, uint16_t *utf16,
                            size_t utf16_cap, size_t *utf16_len);
bool is_valid_utf8(const char *utf8, size_t len);
bool is_valid_utf16(const uint16_t *utf16, size_t len);
bool is_valid_utf32(const uint32_t *utf32, size_t len);

utf_result_t utf8_decode(const char *input, size_t input_len, uint32_t *cp);
size_t utf8_encode(uint32_t cp, char *output, size_t output_cap);

#ifdef __cplusplus
}
#endif

#endif /* UTF_ENCODING_H */
