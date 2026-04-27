#include "secure_string.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// =============================================================================
// Secure String Functions Implementation
// =============================================================================

int decoder_strcpy_s(char *dest, size_t dest_size, const char *src) {
    if (!dest || !src || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    if (dest_size > SIZE_MAX / 2) {
        return DECODER_STRING_ERROR_INVALID_SIZE;
    }

    size_t src_len = strlen(src);
    if (src_len >= dest_size) {
        return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
    }

    memcpy(dest, src, src_len + 1);
    return DECODER_STRING_SUCCESS;
}

int decoder_strcat_s(char *dest, size_t dest_size, const char *src) {
    if (!dest || !src || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    size_t dest_len = strnlen(dest, dest_size);
    size_t src_len = strlen(src);

    if (dest_len + src_len >= dest_size) {
        return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
    }

    memcpy(dest + dest_len, src, src_len + 1);
    return DECODER_STRING_SUCCESS;
}

int decoder_strncpy_s(char *dest, size_t dest_size, const char *src, size_t count) {
    if (!dest || !src || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    if (count >= dest_size) {
        return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
    }

    size_t actual_src_len = strnlen(src, count);
    size_t max_allowed = dest_size - 1;
    size_t copy_len = (actual_src_len < max_allowed) ? actual_src_len : max_allowed;

    memcpy(dest, src, copy_len);
    dest[copy_len] = '\0';

    return (copy_len < count && actual_src_len >= count) ? DECODER_STRING_ERROR_TRUNCATION : DECODER_STRING_SUCCESS;
}

int decoder_strncat_s(char *dest, size_t dest_size, const char *src, size_t count) {
    if (!dest || !src || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    size_t dest_len = strnlen(dest, dest_size);

    // Buffer already full — no room for even one character
    if (dest_len >= dest_size - 1) {
        return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
    }

    size_t available = dest_size - dest_len - 1;
    size_t actual_src_len = strnlen(src, count);
    size_t copy_len = (actual_src_len < available) ? actual_src_len : available;

    memcpy(dest + dest_len, src, copy_len);
    dest[dest_len + copy_len] = '\0';

    return (copy_len < count && actual_src_len >= count) ? DECODER_STRING_ERROR_TRUNCATION : DECODER_STRING_SUCCESS;
}

int decoder_sprintf_s(char *dest, size_t dest_size, const char *format, ...) {
    if (!dest || !format || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    va_list args;
    va_start(args, format);
    int result = decoder_vsnprintf_s(dest, dest_size, dest_size - 1, format, args);
    va_end(args);

    return result;
}

int decoder_snprintf_s(char *dest, size_t dest_size, size_t count, const char *format, ...) {
    if (!dest || !format || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    va_list args;
    va_start(args, format);
    int result = decoder_vsnprintf_s(dest, dest_size, count, format, args);
    va_end(args);

    return result;
}

int decoder_vsprintf_s(char *dest, size_t dest_size, const char *format, va_list args) {
    if (!dest || !format || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    return decoder_vsnprintf_s(dest, dest_size, dest_size - 1, format, args);
}

int decoder_vsnprintf_s(char *dest, size_t dest_size, size_t count, const char *format,
                        va_list args) {
    if (!dest || !format || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    if (count >= dest_size) {
        return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
    }

    int result = vsnprintf(dest, dest_size, format, args);

    if (result < 0) {
        return DECODER_STRING_ERROR_INVALID_PARAMETER;
    }

    if ((size_t)result >= dest_size) {
        return DECODER_STRING_ERROR_TRUNCATION;
    }

    return DECODER_STRING_SUCCESS;
}

size_t decoder_strlen_s(const char *str, size_t max_size) {
    if (!str || max_size == 0) {
        return 0;
    }

    return strnlen(str, max_size);
}

int decoder_strcmp_s(const char *str1, size_t str1_size, const char *str2, size_t str2_size) {
    if (!str1 || !str2 || str1_size == 0 || str2_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    size_t len1 = strnlen(str1, str1_size);
    size_t len2 = strnlen(str2, str2_size);

    if (len1 != len2) {
        return (len1 < len2) ? -1 : 1;
    }

    return memcmp(str1, str2, len1);
}

int decoder_strncmp_s(const char *str1, size_t str1_size, const char *str2, size_t str2_size,
                      size_t count) {
    if (!str1 || !str2 || str1_size == 0 || str2_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    size_t len1 = strnlen(str1, str1_size);
    size_t len2 = strnlen(str2, str2_size);
    size_t compare_len = (count < len1 && count < len2) ? count : (len1 < len2) ? len1 : len2;

    return memcmp(str1, str2, compare_len);
}

char *decoder_strstr_s(const char *str, size_t str_size, const char *substr, size_t substr_size) {
    if (!str || !substr || str_size == 0 || substr_size == 0) {
        return NULL;
    }

    size_t str_len = strnlen(str, str_size);
    size_t substr_len = strnlen(substr, substr_size);

    if (substr_len > str_len) {
        return NULL;
    }

    for (size_t i = 0; i <= str_len - substr_len; i++) {
        if (memcmp(str + i, substr, substr_len) == 0) {
            return (char *)(str + i);
        }
    }

    return NULL;
}

char *decoder_strtok_s(char *str, size_t str_size __attribute__((unused)), const char *delim,
                       char **context) {
    if (!delim || !context) {
        return NULL;
    }

    if (str) {
        *context = str;
    } else if (!*context) {
        return NULL;
    }

    // Skip leading delimiters
    while (**context && strchr(delim, **context)) {
        (*context)++;
    }

    if (!**context) {
        return NULL;
    }

    char *start = *context;

    // Find end of token
    while (**context && !strchr(delim, **context)) {
        (*context)++;
    }

    if (**context) {
        *(*context)++ = '\0';
    }

    return start;
}

int decoder_memcpy_s(void *dest, size_t dest_size, const void *src, size_t count) {
    if (!dest || !src || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    if (count > dest_size) {
        return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
    }

    memcpy(dest, src, count);
    return DECODER_STRING_SUCCESS;
}

int decoder_memmove_s(void *dest, size_t dest_size, const void *src, size_t count) {
    if (!dest || !src || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    if (count > dest_size) {
        return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
    }

    memmove(dest, src, count);
    return DECODER_STRING_SUCCESS;
}

int decoder_memset_s(void *dest, size_t dest_size, int value, size_t count) {
    if (!dest || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    if (count > dest_size) {
        return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
    }

    memset(dest, value, count);
    return DECODER_STRING_SUCCESS;
}

char *decoder_strdup_s(const char *src, size_t max_size) {
    if (!src || max_size == 0) {
        return NULL;
    }

    size_t len = strnlen(src, max_size);
    char *dest = malloc(len + 1);

    if (!dest) {
        return NULL;
    }

    memcpy(dest, src, len);
    dest[len] = '\0';

    return dest;
}

int decoder_strcat_multi_s(char *dest, size_t dest_size, ...) {
    if (!dest || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    va_list args;
    va_start(args, dest_size);

    size_t current_len = strnlen(dest, dest_size);
    const char *src;

    while ((src = va_arg(args, const char *)) != NULL) {
        size_t src_len = strlen(src);

        if (current_len + src_len >= dest_size) {
            va_end(args);
            return DECODER_STRING_ERROR_BUFFER_TOO_SMALL;
        }

        memcpy(dest + current_len, src, src_len);
        current_len += src_len;
    }

    dest[current_len] = '\0';
    va_end(args);

    return DECODER_STRING_SUCCESS;
}

int decoder_strformat_s(char *dest, size_t dest_size, const char *format, ...) {
    if (!dest || !format || dest_size == 0) {
        return DECODER_STRING_ERROR_NULL_POINTER;
    }

    va_list args;
    va_start(args, format);
    int result = decoder_vsnprintf_s(dest, dest_size, dest_size - 1, format, args);
    va_end(args);

    return result;
}

bool decoder_is_valid_string(const char *str, size_t max_size) {
    if (!str || max_size == 0) {
        return false;
    }

    return strnlen(str, max_size) < max_size;
}

bool decoder_is_valid_buffer(const void *ptr, size_t size) {
    return ptr != NULL && size > 0 && size <= SIZE_MAX;
}

bool decoder_is_safe_length(size_t length, size_t max_size) {
    return length < max_size && length <= SIZE_MAX / 2;
}

const char *decoder_string_strerror(decoder_string_error_t error) {
    switch (error) {
        case DECODER_STRING_SUCCESS:
            return "Success";
        case DECODER_STRING_ERROR_NULL_POINTER:
            return "Null pointer error";
        case DECODER_STRING_ERROR_INVALID_SIZE:
            return "Invalid size error";
        case DECODER_STRING_ERROR_BUFFER_TOO_SMALL:
            return "Buffer too small";
        case DECODER_STRING_ERROR_OVERFLOW:
            return "Buffer overflow";
        case DECODER_STRING_ERROR_INVALID_PARAMETER:
            return "Invalid parameter";
        case DECODER_STRING_ERROR_TRUNCATION:
            return "String truncated";
        default:
            return "Unknown error";
    }
}
