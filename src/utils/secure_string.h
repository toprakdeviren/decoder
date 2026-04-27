#ifndef SECURE_STRING_H
#define SECURE_STRING_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Secure String Functions
// Copyright (c) 2025 Ugur Toprakdeviren
// Licensed under MIT License
//
// Safe alternatives to standard C string functions that prevent buffer overflows
// =============================================================================

// Safe string copy with bounds checking
int decoder_strcpy_s(char *dest, size_t dest_size, const char *src);

// Safe string concatenation with bounds checking
int decoder_strcat_s(char *dest, size_t dest_size, const char *src);

// Safe string copy with length limit
int decoder_strncpy_s(char *dest, size_t dest_size, const char *src, size_t count);

// Safe string concatenation with length limit
int decoder_strncat_s(char *dest, size_t dest_size, const char *src, size_t count);

// Safe sprintf with bounds checking
int decoder_sprintf_s(char *dest, size_t dest_size, const char *format, ...);

// Safe snprintf with bounds checking
int decoder_snprintf_s(char *dest, size_t dest_size, size_t count, const char *format, ...);

// Safe vsprintf with bounds checking
int decoder_vsprintf_s(char *dest, size_t dest_size, const char *format, va_list args);

// Safe vsnprintf with bounds checking
int decoder_vsnprintf_s(char *dest, size_t dest_size, size_t count, const char *format,
                        va_list args);

// Safe string length with bounds checking
size_t decoder_strlen_s(const char *str, size_t max_size);

// Safe string comparison with bounds checking
int decoder_strcmp_s(const char *str1, size_t str1_size, const char *str2, size_t str2_size);

// Safe string comparison with length limit
int decoder_strncmp_s(const char *str1, size_t str1_size, const char *str2, size_t str2_size,
                      size_t count);

// Safe string search with bounds checking
char *decoder_strstr_s(const char *str, size_t str_size, const char *substr, size_t substr_size);

// Safe string tokenization with bounds checking
char *decoder_strtok_s(char *str, size_t str_size, const char *delim, char **context);

// Safe memory copy with bounds checking
int decoder_memcpy_s(void *dest, size_t dest_size, const void *src, size_t count);

// Safe memory move with bounds checking
int decoder_memmove_s(void *dest, size_t dest_size, const void *src, size_t count);

// Safe memory set with bounds checking
int decoder_memset_s(void *dest, size_t dest_size, int value, size_t count);

// Safe string duplication
char *decoder_strdup_s(const char *src, size_t max_size);

// Safe string concatenation with multiple sources
int decoder_strcat_multi_s(char *dest, size_t dest_size, ...);

// Safe string formatting with multiple sources
int decoder_strformat_s(char *dest, size_t dest_size, const char *format, ...);

// Input validation helpers
bool decoder_is_valid_string(const char *str, size_t max_size);
bool decoder_is_valid_buffer(const void *ptr, size_t size);
bool decoder_is_safe_length(size_t length, size_t max_size);

// Error handling
typedef enum {
    DECODER_STRING_SUCCESS = 0,
    DECODER_STRING_ERROR_NULL_POINTER = -1,
    DECODER_STRING_ERROR_INVALID_SIZE = -2,
    DECODER_STRING_ERROR_BUFFER_TOO_SMALL = -3,
    DECODER_STRING_ERROR_OVERFLOW = -4,
    DECODER_STRING_ERROR_INVALID_PARAMETER = -5,
    DECODER_STRING_ERROR_TRUNCATION = -6
} decoder_string_error_t;

const char *decoder_string_strerror(decoder_string_error_t error);

// Macros for common operations
#define DECODER_STRCPY(dest, src) decoder_strcpy_s(dest, sizeof(dest), src)
#define DECODER_STRCAT(dest, src) decoder_strcat_s(dest, sizeof(dest), src)
#define DECODER_STRNCPY(dest, src, count) decoder_strncpy_s(dest, sizeof(dest), src, count)
#define DECODER_STRNCAT(dest, src, count) decoder_strncat_s(dest, sizeof(dest), src, count)
#define DECODER_SPRINTF(dest, format, ...) \
    decoder_sprintf_s(dest, sizeof(dest), format, __VA_ARGS__)
#define DECODER_SNPRINTF(dest, count, format, ...) \
    decoder_snprintf_s(dest, sizeof(dest), count, format, __VA_ARGS__)

#ifdef __cplusplus
}
#endif

#endif /* SECURE_STRING_H */
