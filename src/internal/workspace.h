#ifndef DECODER_WORKSPACE_H
#define DECODER_WORKSPACE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t *decode_buf;
    size_t decode_cap;
    uint32_t *process_buf; 
    size_t process_cap;
    uint32_t *scratch_buf; 
    size_t scratch_cap;
} decoder_workspace_t;

#ifdef __cplusplus
extern "C" {
#endif

// Returns the thread-local workspace state for reuse across operations
decoder_workspace_t *decoder_thread_workspace(void);

// Ensure capacities
bool decoder_workspace_ensure_decode(decoder_workspace_t *ws, size_t required);
bool decoder_workspace_ensure_process(decoder_workspace_t *ws, size_t required);
bool decoder_workspace_ensure_scratch(decoder_workspace_t *ws, size_t required);

// Clean up the given workspace manually
void decoder_workspace_cleanup(decoder_workspace_t *ws);

// For explicit thread exit cleanup if needed
void decoder_thread_workspace_cleanup(void);

// Utility macro for decoding in native UTF-8 APIs
// Returns early with an error code if out of memory
#define WORKSPACE_DECODE_UTF8(input, input_len, ws, codepoints_ptr, chars_written_ptr)            \
    do {                                                                                          \
        size_t cp_count = simd_count_codepoints_utf8((const uint8_t *)(input), (input_len));      \
        if (!decoder_workspace_ensure_decode((ws), cp_count > 0 ? cp_count : 1)) {                \
            return DECODER_ERROR_OUT_OF_MEMORY;                                                   \
        }                                                                                         \
        *(codepoints_ptr) = (ws)->decode_buf;                                                     \
        bool __is_allocated = false;                                                              \
        utf_result_t utf_ret = utf8_to_utf32_auto((const char *)(input), (input_len),             \
                                                  (ws)->decode_buf, (ws)->decode_cap,             \
                                                  (codepoints_ptr), (chars_written_ptr), &__is_allocated); \
        if (__is_allocated) {                                                                     \
            free(*(codepoints_ptr));                                                              \
        }                                                                                         \
        if (utf_ret == UTF_INVALID_UTF8)                                                          \
            return DECODER_ERROR_INVALID_UTF8;                                                    \
        if (utf_ret != UTF_OK)                                                                    \
            return DECODER_ERROR_OUT_OF_MEMORY;                                                   \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif // DECODER_WORKSPACE_H
