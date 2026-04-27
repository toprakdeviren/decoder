/**
 * Runtime dispatch and shared helpers for the SIMD platform layer.
 */

#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif
#include "simd_internal.h"
#include "utils/secure_string.h"

// =============================================================================
// Global state (thread-safe initialization)
// =============================================================================

static atomic_bool g_simd_initialized = ATOMIC_VAR_INIT(false);
static atomic_bool g_simd_available = ATOMIC_VAR_INIT(false);
static char g_cpu_info[256] = "uninitialized";

#ifdef _WIN32
static SRWLOCK g_simd_mutex = SRWLOCK_INIT;

static void simd_lock(void) {
    AcquireSRWLockExclusive(&g_simd_mutex);
}

static void simd_unlock(void) {
    ReleaseSRWLockExclusive(&g_simd_mutex);
}
#else
static pthread_mutex_t g_simd_mutex = PTHREAD_MUTEX_INITIALIZER;

static void simd_lock(void) {
    pthread_mutex_lock(&g_simd_mutex);
}

static void simd_unlock(void) {
    pthread_mutex_unlock(&g_simd_mutex);
}
#endif

// Function pointers for runtime dispatch
typedef bool (*simd_find_non_ascii_fn)(const uint8_t *, size_t, size_t *);
typedef size_t (*simd_count_codepoints_utf8_fn)(const uint8_t *, size_t);
typedef bool (*simd_utf8_validate_fn)(const uint8_t *, size_t);
typedef size_t (*simd_classify_utf8_fn)(const uint8_t *, size_t, uint64_t *, uint64_t *);
typedef size_t (*simd_compress_ascii_fn)(const uint8_t *, size_t, uint8_t *);
typedef bool (*simd_is_ascii_text_fn)(const uint8_t *, size_t);
typedef void (*simd_ascii_case_fn)(const uint8_t *, size_t, uint8_t *);

static atomic_uintptr_t simd_find_non_ascii_impl = ATOMIC_VAR_INIT((uintptr_t)NULL);
static atomic_uintptr_t simd_count_codepoints_utf8_impl = ATOMIC_VAR_INIT((uintptr_t)NULL);
static atomic_uintptr_t simd_utf8_validate_impl = ATOMIC_VAR_INIT((uintptr_t)NULL);
static atomic_uintptr_t simd_classify_utf8_impl = ATOMIC_VAR_INIT((uintptr_t)NULL);
static atomic_uintptr_t simd_compress_ascii_impl = ATOMIC_VAR_INIT((uintptr_t)NULL);
static atomic_uintptr_t simd_is_ascii_text_impl = ATOMIC_VAR_INIT((uintptr_t)NULL);
static atomic_uintptr_t simd_to_lowercase_ascii_impl = ATOMIC_VAR_INIT((uintptr_t)NULL);
static atomic_uintptr_t simd_to_uppercase_ascii_impl = ATOMIC_VAR_INIT((uintptr_t)NULL);

static inline void simd_store_impl(atomic_uintptr_t *slot, uintptr_t value) {
    atomic_store_explicit(slot, value, memory_order_relaxed);
}

static inline uintptr_t simd_load_impl(const atomic_uintptr_t *slot) {
    return atomic_load_explicit(slot, memory_order_relaxed);
}

static bool simd_is_power_of_two(size_t value) {
    return value != 0 && (value & (value - 1)) == 0;
}

static size_t simd_effective_alignment(size_t alignment) {
    return alignment < sizeof(void *) ? sizeof(void *) : alignment;
}

// =============================================================================
// Public API: Initialization (thread-safe)
// =============================================================================

/**
 * Internal init function called via mutex-guarded double-checked locking.
 * Detects CPU capabilities and sets function pointers.
 */
static void simd_init_internal(void) {
    // Single source of truth: detect CPU capabilities once
    cpu_features_t features = simd_detect_cpu_features();

    // Initialize the pshufb/tbl compression LUT (shared by all SIMD paths)
    init_compress_shuffle_lut();

#if TARGET_X86_64
    // SSE2 baseline: wire all 8 functions
    if (features.has_sse2) {
        simd_store_impl(&simd_find_non_ascii_impl, (uintptr_t)simd_find_non_ascii_sse2);
        simd_store_impl(&simd_count_codepoints_utf8_impl,
                        (uintptr_t)simd_count_codepoints_utf8_sse2);
        simd_store_impl(&simd_utf8_validate_impl, (uintptr_t)simd_utf8_validate_sse2);
        simd_store_impl(&simd_classify_utf8_impl, (uintptr_t)simd_classify_utf8_sse2);
        simd_store_impl(&simd_compress_ascii_impl, (uintptr_t)simd_compress_ascii_sse2);
        simd_store_impl(&simd_is_ascii_text_impl, (uintptr_t)simd_is_ascii_text_sse2);
        simd_store_impl(&simd_to_lowercase_ascii_impl, (uintptr_t)simd_to_lowercase_ascii_sse2);
        simd_store_impl(&simd_to_uppercase_ascii_impl, (uintptr_t)simd_to_uppercase_ascii_sse2);
        decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "x86_64 with SSE2");
    }

    // SSSE3 selective upgrade: only compress_ascii benefits from pshufb
    // Note: SSSE3 runtime detection uses has_popcnt as proxy (SSE4.1 ⊃ SSSE3 on all real CPUs)
    // The compile-time guard ensures the intrinsics are available.
#if defined(__SSSE3__) || defined(__AVX2__)
    if (features.has_popcnt) {  // SSSE3 always present if POPCNT is
        simd_store_impl(&simd_compress_ascii_impl, (uintptr_t)simd_compress_ascii_ssse3);
        decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "x86_64 with SSSE3");
    }
#endif

    // AVX2 override: upgrade ALL 8 functions to 256-bit
#if defined(__AVX2__)
    if (features.has_avx2) {
        simd_store_impl(&simd_find_non_ascii_impl, (uintptr_t)simd_find_non_ascii_avx2);
        simd_store_impl(&simd_count_codepoints_utf8_impl,
                        (uintptr_t)simd_count_codepoints_utf8_avx2);
        simd_store_impl(&simd_utf8_validate_impl, (uintptr_t)simd_utf8_validate_avx2);
        simd_store_impl(&simd_classify_utf8_impl, (uintptr_t)simd_classify_utf8_avx2);
        simd_store_impl(&simd_compress_ascii_impl, (uintptr_t)simd_compress_ascii_avx2);
        simd_store_impl(&simd_is_ascii_text_impl, (uintptr_t)simd_is_ascii_text_avx2);
        simd_store_impl(&simd_to_lowercase_ascii_impl, (uintptr_t)simd_to_lowercase_ascii_avx2);
        simd_store_impl(&simd_to_uppercase_ascii_impl, (uintptr_t)simd_to_uppercase_ascii_avx2);
        decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "x86_64 with AVX2");
    }
#endif

    if (!simd_load_impl(&simd_find_non_ascii_impl)) {
        decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "x86_64 generic");
    }
#elif TARGET_ARM64
    if (features.has_neon) {
        simd_store_impl(&simd_find_non_ascii_impl, (uintptr_t)simd_find_non_ascii_neon);
        simd_store_impl(&simd_count_codepoints_utf8_impl,
                        (uintptr_t)simd_count_codepoints_utf8_neon);
        simd_store_impl(&simd_utf8_validate_impl, (uintptr_t)simd_utf8_validate_neon);
        simd_store_impl(&simd_classify_utf8_impl, (uintptr_t)simd_classify_utf8_neon);
        simd_store_impl(&simd_compress_ascii_impl, (uintptr_t)simd_compress_ascii_neon);
        simd_store_impl(&simd_is_ascii_text_impl, (uintptr_t)simd_is_ascii_text_neon);
        simd_store_impl(&simd_to_lowercase_ascii_impl, (uintptr_t)simd_to_lowercase_ascii_neon);
        simd_store_impl(&simd_to_uppercase_ascii_impl, (uintptr_t)simd_to_uppercase_ascii_neon);
        decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "ARM64 with NEON");
    } else {
        decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "ARM64 generic");
    }
#elif TARGET_WASM_SIMD
    // WASM SIMD128: statically known at compile time, no runtime detection needed
    simd_store_impl(&simd_find_non_ascii_impl, (uintptr_t)simd_find_non_ascii_wasm);
    simd_store_impl(&simd_count_codepoints_utf8_impl, (uintptr_t)simd_count_codepoints_utf8_wasm);
    simd_store_impl(&simd_utf8_validate_impl, (uintptr_t)simd_utf8_validate_wasm);
    simd_store_impl(&simd_classify_utf8_impl, (uintptr_t)simd_classify_utf8_wasm);
    simd_store_impl(&simd_compress_ascii_impl, (uintptr_t)simd_compress_ascii_wasm);
    simd_store_impl(&simd_is_ascii_text_impl, (uintptr_t)simd_is_ascii_text_wasm);
    simd_store_impl(&simd_to_lowercase_ascii_impl, (uintptr_t)simd_to_lowercase_ascii_wasm);
    simd_store_impl(&simd_to_uppercase_ascii_impl, (uintptr_t)simd_to_uppercase_ascii_wasm);
    decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "WASM SIMD128");
#else
    (void)features;
    decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "generic");
#endif

    // Set fallback implementations for anything not assigned above
    if (!simd_load_impl(&simd_find_non_ascii_impl))
        simd_store_impl(&simd_find_non_ascii_impl, (uintptr_t)simd_find_non_ascii_generic);
    if (!simd_load_impl(&simd_count_codepoints_utf8_impl))
        simd_store_impl(&simd_count_codepoints_utf8_impl,
                        (uintptr_t)simd_count_codepoints_utf8_generic);
    if (!simd_load_impl(&simd_utf8_validate_impl))
        simd_store_impl(&simd_utf8_validate_impl, (uintptr_t)simd_utf8_validate_generic);
    if (!simd_load_impl(&simd_classify_utf8_impl))
        simd_store_impl(&simd_classify_utf8_impl, (uintptr_t)simd_classify_utf8_generic);
    if (!simd_load_impl(&simd_compress_ascii_impl))
        simd_store_impl(&simd_compress_ascii_impl, (uintptr_t)simd_compress_ascii_generic);
    if (!simd_load_impl(&simd_is_ascii_text_impl))
        simd_store_impl(&simd_is_ascii_text_impl, (uintptr_t)simd_is_ascii_text_generic);
    if (!simd_load_impl(&simd_to_lowercase_ascii_impl))
        simd_store_impl(&simd_to_lowercase_ascii_impl,
                        (uintptr_t)simd_to_lowercase_ascii_generic);
    if (!simd_load_impl(&simd_to_uppercase_ascii_impl))
        simd_store_impl(&simd_to_uppercase_ascii_impl,
                        (uintptr_t)simd_to_uppercase_ascii_generic);

    atomic_store_explicit(&g_simd_available, true, memory_order_release);
    atomic_store_explicit(&g_simd_initialized, true, memory_order_release);
}

#if defined(__GNUC__) || defined(__clang__)
#define SIMD_AUTO_INIT __attribute__((constructor))
#else
#define SIMD_AUTO_INIT
#endif

// Auto-init is available on compilers that support constructor attributes.
// On other toolchains the public API still works, but callers should invoke
// simd_init() before querying backend metadata.
SIMD_AUTO_INIT static void simd_auto_init(void) {
    simd_init_internal();
}

void simd_init(void) {
    // Double-checked locking for explicit re-init after simd_cleanup().
    if (LIKELY(atomic_load_explicit(&g_simd_initialized, memory_order_acquire)))
        return;

    simd_lock();
    if (!atomic_load_explicit(&g_simd_initialized, memory_order_acquire)) {
        simd_init_internal();
    }
    simd_unlock();
}

void simd_cleanup(void) {
    simd_lock();
    atomic_store_explicit(&g_simd_available, false, memory_order_release);
    atomic_store_explicit(&g_simd_initialized, false, memory_order_release);
    decoder_strcpy_s(g_cpu_info, sizeof(g_cpu_info), "uninitialized");

    simd_unlock();
}

bool simd_is_available(void) {
    return atomic_load_explicit(&g_simd_available, memory_order_acquire);
}

const char *simd_get_cpu_info(void) {
    return g_cpu_info;
}

// =============================================================================
// Public API: Dispatched functions
// =============================================================================

bool simd_find_non_ascii(const uint8_t *data, size_t len, size_t *idx) {
    if (!data || !idx || len == 0)
        return false;
    simd_find_non_ascii_fn impl =
        (simd_find_non_ascii_fn)simd_load_impl(&simd_find_non_ascii_impl);
    if (UNLIKELY(!atomic_load_explicit(&g_simd_initialized, memory_order_acquire) || !impl)) {
        return simd_find_non_ascii_generic(data, len, idx);
    }
    return impl(data, len, idx);
}

size_t simd_count_codepoints_utf8(const uint8_t *data, size_t len) {
    if (!data || len == 0)
        return 0;
    simd_count_codepoints_utf8_fn impl =
        (simd_count_codepoints_utf8_fn)simd_load_impl(&simd_count_codepoints_utf8_impl);
    if (UNLIKELY(!atomic_load_explicit(&g_simd_initialized, memory_order_acquire) || !impl)) {
        return simd_count_codepoints_utf8_generic(data, len);
    }
    return impl(data, len);
}

bool simd_utf8_validate(const uint8_t *data, size_t len) {
    if (!data)
        return len == 0;
    if (len == 0)
        return true;
    simd_utf8_validate_fn impl = (simd_utf8_validate_fn)simd_load_impl(&simd_utf8_validate_impl);
    if (UNLIKELY(!atomic_load_explicit(&g_simd_initialized, memory_order_acquire) || !impl)) {
        return simd_utf8_validate_generic(data, len);
    }
    return impl(data, len);
}

size_t simd_classify_utf8(const uint8_t *data, size_t len, uint64_t *lead_mask,
                          uint64_t *cont_mask) {
    if (lead_mask)
        *lead_mask = 0;
    if (cont_mask)
        *cont_mask = 0;
    if (!data || !lead_mask || !cont_mask || len == 0)
        return 0;
    simd_classify_utf8_fn impl =
        (simd_classify_utf8_fn)simd_load_impl(&simd_classify_utf8_impl);
    if (UNLIKELY(!atomic_load_explicit(&g_simd_initialized, memory_order_acquire) || !impl)) {
        return simd_classify_utf8_generic(data, len, lead_mask, cont_mask);
    }
    return impl(data, len, lead_mask, cont_mask);
}

size_t simd_compress_ascii(const uint8_t *data, size_t len, uint8_t *out) {
    if (!data || !out || len == 0)
        return 0;
    simd_compress_ascii_fn impl =
        (simd_compress_ascii_fn)simd_load_impl(&simd_compress_ascii_impl);
    if (UNLIKELY(!atomic_load_explicit(&g_simd_initialized, memory_order_acquire) || !impl)) {
        return simd_compress_ascii_generic(data, len, out);
    }
    return impl(data, len, out);
}

bool simd_is_ascii_text(const uint8_t *text, size_t length) {
    if (!text || length == 0)
        return true;
    simd_is_ascii_text_fn impl = (simd_is_ascii_text_fn)simd_load_impl(&simd_is_ascii_text_impl);
    if (UNLIKELY(!atomic_load_explicit(&g_simd_initialized, memory_order_acquire) || !impl)) {
        return simd_is_ascii_text_generic(text, length);
    }
    return impl(text, length);
}

void simd_to_lowercase_ascii(const uint8_t *input, size_t len, uint8_t *output) {
    if (!input || !output || len == 0)
        return;
    simd_ascii_case_fn impl = (simd_ascii_case_fn)simd_load_impl(&simd_to_lowercase_ascii_impl);
    if (UNLIKELY(!atomic_load_explicit(&g_simd_initialized, memory_order_acquire) || !impl)) {
        simd_to_lowercase_ascii_generic(input, len, output);
        return;
    }
    impl(input, len, output);
}

void simd_to_uppercase_ascii(const uint8_t *input, size_t len, uint8_t *output) {
    if (!input || !output || len == 0)
        return;
    simd_ascii_case_fn impl = (simd_ascii_case_fn)simd_load_impl(&simd_to_uppercase_ascii_impl);
    if (UNLIKELY(!atomic_load_explicit(&g_simd_initialized, memory_order_acquire) || !impl)) {
        simd_to_uppercase_ascii_generic(input, len, output);
        return;
    }
    impl(input, len, output);
}

void simd_optimize_for_cpu(void) {
    simd_init();  // Re-initialize with current CPU state
}

// =============================================================================
// Memory Management
// =============================================================================

void *simd_aligned_alloc(size_t size, size_t alignment) {
    if (size == 0 || !simd_is_power_of_two(alignment))
        return NULL;

    alignment = simd_effective_alignment(alignment);
    if (SIZE_MAX - size < alignment - 1 + sizeof(void *))
        return NULL;

    size_t total_size = size + alignment - 1 + sizeof(void *);
    uint8_t *base = (uint8_t *)malloc(total_size);
    if (!base)
        return NULL;

    uintptr_t aligned_addr =
        ((uintptr_t)(base + sizeof(void *) + alignment - 1)) & ~((uintptr_t)alignment - 1);
    void *aligned_ptr = (void *)aligned_addr;
    ((void **)aligned_ptr)[-1] = base;
    return aligned_ptr;
}

void simd_aligned_free(void *ptr) {
    if (!ptr)
        return;
    free(((void **)ptr)[-1]);
}

bool simd_is_aligned(const void *ptr, size_t alignment) {
    if (!ptr || alignment == 0)
        return false;
    return ((uintptr_t)ptr % alignment) == 0;
}
