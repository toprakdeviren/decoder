/**
 * @file validation.c
 * @brief UTF-8 validation entry points for the high-level pipeline.
 */

#include "decoder_internal.h"

bool decoder_validate_utf8(const uint8_t *input, size_t input_len,
                           decoder_utf8_validation_t *result) {
    if (!input && input_len > 0) {
        if (result) {
            result->valid = false;
            result->codepoints = 0;
            result->bytes_consumed = 0;
            result->first_error_byte = 0;
            result->error_byte_value = 0;
        }
        return false;
    }

    if (input_len == 0) {
        if (result) {
            result->valid = true;
            result->codepoints = 0;
            result->bytes_consumed = 0;
            result->first_error_byte = SIZE_MAX;
            result->error_byte_value = 0;
        }
        return true;
    }

    if (!result) {
        return decoder_is_valid_utf8(input, input_len);
    }

    size_t pos = 0;
    size_t cp_count = 0;

    while (pos < input_len) {
        uint8_t b = input[pos];
        size_t seq_len = utf8_sequence_length(b);

        if (seq_len == 0) {
            result->valid = false;
            result->codepoints = cp_count;
            result->bytes_consumed = pos;
            result->first_error_byte = pos;
            result->error_byte_value = b;
            return false;
        }

        if (pos + seq_len > input_len) {
            result->valid = false;
            result->codepoints = cp_count;
            result->bytes_consumed = pos;
            result->first_error_byte = pos;
            result->error_byte_value = b;
            return false;
        }

        for (size_t i = 1; i < seq_len; i++) {
            if ((input[pos + i] & 0xC0) != 0x80) {
                result->valid = false;
                result->codepoints = cp_count;
                result->bytes_consumed = pos;
                result->first_error_byte = pos + i;
                result->error_byte_value = input[pos + i];
                return false;
            }
        }

        uint32_t cp = 0;
        switch (seq_len) {
            case 1:
                cp = b;
                break;
            case 2:
                cp = (b & 0x1F) << 6 | (input[pos + 1] & 0x3F);
                break;
            case 3:
                cp = (b & 0x0F) << 12 | (input[pos + 1] & 0x3F) << 6 | (input[pos + 2] & 0x3F);
                break;
            case 4:
                cp = (b & 0x07) << 18 | (input[pos + 1] & 0x3F) << 12 |
                     (input[pos + 2] & 0x3F) << 6 | (input[pos + 3] & 0x3F);
                break;
        }

        if ((seq_len == 2 && cp < 0x80) || (seq_len == 3 && cp < 0x800) ||
            (seq_len == 4 && cp < 0x10000)) {
            result->valid = false;
            result->codepoints = cp_count;
            result->bytes_consumed = pos;
            result->first_error_byte = pos;
            result->error_byte_value = b;
            return false;
        }

        if (cp >= 0xD800 && cp <= 0xDFFF) {
            result->valid = false;
            result->codepoints = cp_count;
            result->bytes_consumed = pos;
            result->first_error_byte = pos;
            result->error_byte_value = b;
            return false;
        }

        if (cp > 0x10FFFF) {
            result->valid = false;
            result->codepoints = cp_count;
            result->bytes_consumed = pos;
            result->first_error_byte = pos;
            result->error_byte_value = b;
            return false;
        }

        pos += seq_len;
        cp_count++;
    }

    result->valid = true;
    result->codepoints = cp_count;
    result->bytes_consumed = pos;
    result->first_error_byte = SIZE_MAX;
    result->error_byte_value = 0;
    return true;
}
