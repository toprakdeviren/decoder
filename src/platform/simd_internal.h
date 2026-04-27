/**
 * Shared internal declarations for the SIMD platform layer.
 */

#ifndef SIMD_INTERNAL_H
#define SIMD_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "simd.h"

// =============================================================================
// Compiler hints: branch prediction + prefetch
// =============================================================================

#if defined(__GNUC__) || defined(__clang__)
#ifndef LIKELY
#define LIKELY(x) __builtin_expect(!!(x), 1)
#endif
#ifndef UNLIKELY
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#endif
#ifndef PREFETCH_R
#define PREFETCH_R(addr) __builtin_prefetch((addr), 0, 1)
#endif
#ifndef PREFETCH_W
#define PREFETCH_W(addr) __builtin_prefetch((addr), 1, 1)
#endif
#else
#ifndef LIKELY
#define LIKELY(x) (x)
#endif
#ifndef UNLIKELY
#define UNLIKELY(x) (x)
#endif
#ifndef PREFETCH_R
#define PREFETCH_R(addr) ((void)0)
#endif
#ifndef PREFETCH_W
#define PREFETCH_W(addr) ((void)0)
#endif
#endif

// =============================================================================
// Platform detection
// =============================================================================

#if defined(__x86_64__) || defined(_M_X64)
#define TARGET_X86_64 1
#define TARGET_ARM64 0
#define TARGET_WASM_SIMD 0
#define TARGET_GENERIC 0
#elif defined(__aarch64__) || defined(_M_ARM64)
#define TARGET_X86_64 0
#define TARGET_ARM64 1
#define TARGET_WASM_SIMD 0
#define TARGET_GENERIC 0
#elif defined(__wasm_simd128__)
#define TARGET_X86_64 0
#define TARGET_ARM64 0
#define TARGET_WASM_SIMD 1
#define TARGET_GENERIC 0
#else
#define TARGET_X86_64 0
#define TARGET_ARM64 0
#define TARGET_WASM_SIMD 0
#define TARGET_GENERIC 1
#endif

// =============================================================================
// SIMD includes and capability detection
// =============================================================================

#if TARGET_X86_64
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#include <emmintrin.h>  // SSE2
#include <immintrin.h>
#elif TARGET_ARM64
#include <arm_neon.h>
#elif TARGET_WASM_SIMD
#include <wasm_simd128.h>
#endif

// =============================================================================
// Shared compress LUT (used by both NEON tbl and SSSE3 pshufb)
// =============================================================================

extern uint8_t g_compress_shuffle_lut[256][8];
void init_compress_shuffle_lut(void);

static inline void simd_store_partial_u64(uint8_t *out, uint64_t packed, size_t count) {
    if (count >= 4) {
        uint32_t lo32 = (uint32_t)packed;
        memcpy(out, &lo32, sizeof(lo32));
        out += 4;
        packed >>= 32;
        count -= 4;
    }
    if (count >= 2) {
        uint16_t lo16 = (uint16_t)packed;
        memcpy(out, &lo16, sizeof(lo16));
        out += 2;
        packed >>= 16;
        count -= 2;
    }
    if (count >= 1) {
        *out = (uint8_t)packed;
        out++;
        packed >>= 8;
        count--;
    }
    if (count >= 1) {
        *out = (uint8_t)packed;
    }
}

// =============================================================================
// Forward declarations: Generic (fallback) implementations
// =============================================================================

bool simd_find_non_ascii_generic(const uint8_t *data, size_t len, size_t *idx);
size_t simd_count_codepoints_utf8_generic(const uint8_t *data, size_t len);
bool simd_utf8_validate_generic(const uint8_t *data, size_t len);
size_t simd_classify_utf8_generic(const uint8_t *data, size_t len, uint64_t *lead_mask,
                                  uint64_t *cont_mask);
size_t simd_compress_ascii_generic(const uint8_t *data, size_t len, uint8_t *out);
bool simd_is_ascii_text_generic(const uint8_t *text, size_t length);
void simd_to_lowercase_ascii_generic(const uint8_t *input, size_t len, uint8_t *output);
void simd_to_uppercase_ascii_generic(const uint8_t *input, size_t len, uint8_t *output);

// =============================================================================
// Forward declarations: NEON implementations
// =============================================================================

#if TARGET_ARM64 && defined(__ARM_NEON)
bool simd_find_non_ascii_neon(const uint8_t *data, size_t len, size_t *idx);
size_t simd_count_codepoints_utf8_neon(const uint8_t *data, size_t len);
bool simd_utf8_validate_neon(const uint8_t *data, size_t len);
size_t simd_classify_utf8_neon(const uint8_t *data, size_t len, uint64_t *lead_mask,
                               uint64_t *cont_mask);
size_t simd_compress_ascii_neon(const uint8_t *data, size_t len, uint8_t *out);
bool simd_is_ascii_text_neon(const uint8_t *text, size_t length);
void simd_to_lowercase_ascii_neon(const uint8_t *input, size_t len, uint8_t *output);
void simd_to_uppercase_ascii_neon(const uint8_t *input, size_t len, uint8_t *output);
#endif

// =============================================================================
// Forward declarations: SSE2 / SSSE3 implementations
// =============================================================================

#if TARGET_X86_64 && defined(__SSE2__)
bool simd_find_non_ascii_sse2(const uint8_t *data, size_t len, size_t *idx);
size_t simd_count_codepoints_utf8_sse2(const uint8_t *data, size_t len);
bool simd_utf8_validate_sse2(const uint8_t *data, size_t len);
size_t simd_classify_utf8_sse2(const uint8_t *data, size_t len, uint64_t *lead_mask,
                               uint64_t *cont_mask);
size_t simd_compress_ascii_sse2(const uint8_t *data, size_t len, uint8_t *out);
bool simd_is_ascii_text_sse2(const uint8_t *text, size_t length);
void simd_to_lowercase_ascii_sse2(const uint8_t *input, size_t len, uint8_t *output);
void simd_to_uppercase_ascii_sse2(const uint8_t *input, size_t len, uint8_t *output);
#if defined(__SSSE3__) || defined(__AVX2__)
size_t simd_compress_ascii_ssse3(const uint8_t *data, size_t len, uint8_t *out);
#endif
#endif

// =============================================================================
// Forward declarations: AVX2 implementations
// =============================================================================

#if TARGET_X86_64 && defined(__AVX2__)
bool simd_find_non_ascii_avx2(const uint8_t *data, size_t len, size_t *idx);
size_t simd_count_codepoints_utf8_avx2(const uint8_t *data, size_t len);
bool simd_utf8_validate_avx2(const uint8_t *data, size_t len);
size_t simd_classify_utf8_avx2(const uint8_t *data, size_t len, uint64_t *lead_mask,
                               uint64_t *cont_mask);
size_t simd_compress_ascii_avx2(const uint8_t *data, size_t len, uint8_t *out);
bool simd_is_ascii_text_avx2(const uint8_t *text, size_t length);
void simd_to_lowercase_ascii_avx2(const uint8_t *input, size_t len, uint8_t *output);
void simd_to_uppercase_ascii_avx2(const uint8_t *input, size_t len, uint8_t *output);
#endif

// =============================================================================
// Forward declarations: WASM SIMD128 implementations
// =============================================================================

#if TARGET_WASM_SIMD
bool simd_find_non_ascii_wasm(const uint8_t *data, size_t len, size_t *idx);
size_t simd_count_codepoints_utf8_wasm(const uint8_t *data, size_t len);
bool simd_utf8_validate_wasm(const uint8_t *data, size_t len);
size_t simd_classify_utf8_wasm(const uint8_t *data, size_t len, uint64_t *lead_mask,
                               uint64_t *cont_mask);
size_t simd_compress_ascii_wasm(const uint8_t *data, size_t len, uint8_t *out);
bool simd_is_ascii_text_wasm(const uint8_t *text, size_t length);
void simd_to_lowercase_ascii_wasm(const uint8_t *input, size_t len, uint8_t *output);
void simd_to_uppercase_ascii_wasm(const uint8_t *input, size_t len, uint8_t *output);
#endif

// =============================================================================
// Binary search helpers (defined in simd_generic.c, used by simd_utils.c)
// =============================================================================

uint32_t binary_search_range(uint32_t cp, const simd_range_t *ranges, size_t count,
                             uint32_t default_value);
uint8_t binary_search_property_range(uint32_t cp, const simd_property_range_t *ranges,
                                     size_t count);

#endif /* SIMD_INTERNAL_H */
