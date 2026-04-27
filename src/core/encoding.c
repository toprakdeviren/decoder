#include "internal/utf_encoding.h"
#include "internal_api.h"

// =============================================================================
// UTF Encoding/Decoding
// =============================================================================

bool decoder_is_valid_utf8(const uint8_t *s, size_t len) {
    if (!s)
        return false;
    return is_valid_utf8((const char *)s, len);
}

size_t decoder_utf8_length(const uint8_t *str, size_t byte_len) {
    return decoder_utf8_char_count(str, byte_len);
}

int decoder_utf8_to_utf32(const uint8_t *src, size_t src_len, uint32_t *dst, size_t dst_capacity,
                          size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    utf_result_t result = utf8_to_utf32((const char *)src, src_len, dst, dst_capacity, dst_len);
    return utf_result_to_decoder_status(result);
}

int decoder_utf32_to_utf8(const uint32_t *src, size_t src_len, uint8_t *dst, size_t dst_capacity,
                          size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    utf_result_t result = utf32_to_utf8(src, src_len, (char *)dst, dst_capacity, dst_len);
    return utf_result_to_decoder_status(result);
}

bool decoder_is_valid_utf16(const uint16_t *s, size_t len) {
    if (!s)
        return false;
    return is_valid_utf16(s, len);
}

bool decoder_is_valid_utf32(const uint32_t *s, size_t len) {
    if (!s)
        return false;
    return is_valid_utf32(s, len);
}

int decoder_utf16_to_utf32(const uint16_t *src, size_t src_len, uint32_t *dst, size_t dst_capacity,
                           size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    utf_result_t result = utf16_to_utf32(src, src_len, dst, dst_capacity, dst_len);
    return utf_result_to_decoder_status(result);
}

int decoder_utf32_to_utf16(const uint32_t *src, size_t src_len, uint16_t *dst, size_t dst_capacity,
                           size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    utf_result_t result = utf32_to_utf16(src, src_len, dst, dst_capacity, dst_len);
    return utf_result_to_decoder_status(result);
}

int decoder_utf8_to_utf16(const uint8_t *src, size_t src_len, uint16_t *dst, size_t dst_capacity,
                          size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    utf_result_t result = utf8_to_utf16((const char *)src, src_len, dst, dst_capacity, dst_len);
    return utf_result_to_decoder_status(result);
}

int decoder_utf16_to_utf8(const uint16_t *src, size_t src_len, uint8_t *dst, size_t dst_capacity,
                          size_t *dst_len) {
    if (!src || !dst || !dst_len)
        return DECODER_ERROR_INVALID_INPUT;

    utf_result_t result = utf16_to_utf8(src, src_len, (char *)dst, dst_capacity, dst_len);
    return utf_result_to_decoder_status(result);
}
