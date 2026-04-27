#include "internal_api.h"

// Lifecycle state and thread-local error handling.

#ifdef _WIN32
#include <windows.h>
typedef CRITICAL_SECTION decoder_mutex_t;
#define DECODER_MUTEX_LOCK(mutex) EnterCriticalSection(&(mutex))
#define DECODER_MUTEX_UNLOCK(mutex) LeaveCriticalSection(&(mutex))
#else
#include <pthread.h>
typedef pthread_mutex_t decoder_mutex_t;
#define DECODER_MUTEX_LOCK(mutex) pthread_mutex_lock(&(mutex))
#define DECODER_MUTEX_UNLOCK(mutex) pthread_mutex_unlock(&(mutex))
#endif

#ifdef _WIN32
static decoder_mutex_t g_decoder_mutex;
static INIT_ONCE g_decoder_mutex_once = INIT_ONCE_STATIC_INIT;
static bool g_mutex_initialized = false;

static BOOL CALLBACK decoder_mutex_init_once(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;
    InitializeCriticalSection(&g_decoder_mutex);
    g_mutex_initialized = true;
    return TRUE;
}
#else
static decoder_mutex_t g_decoder_mutex = PTHREAD_MUTEX_INITIALIZER;
#endif

#ifdef _WIN32
static void decoder_mutex_init(void) {
    InitOnceExecuteOnce(&g_decoder_mutex_once, decoder_mutex_init_once, NULL, NULL);
}
#endif

static void decoder_mutex_lock(void) {
#ifdef _WIN32
    if (!g_mutex_initialized) {
        decoder_mutex_init();
    }
#endif
    DECODER_MUTEX_LOCK(g_decoder_mutex);
}

static void decoder_mutex_unlock(void) {
#ifdef _WIN32
    if (g_mutex_initialized) {
        DECODER_MUTEX_UNLOCK(g_decoder_mutex);
    }
#else
    DECODER_MUTEX_UNLOCK(g_decoder_mutex);
#endif
}

static void decoder_mutex_cleanup(void) {
    /*
     * Keep the process-global mutex alive for the lifetime of the process.
     * This avoids teardown races and keeps repeated init/cleanup cycles simple.
     */
}

#if defined(__STDC_NO_THREADS__)
#if defined(_MSC_VER)
#define DECODER_THREAD_LOCAL __declspec(thread)
#elif defined(__GNUC__) || defined(__clang__)
#define DECODER_THREAD_LOCAL __thread
#else
#define DECODER_THREAD_LOCAL
#warning "Thread-local storage not supported on this platform, error handling won't be thread-safe"
#endif
#else
#include <threads.h>
#define DECODER_THREAD_LOCAL _Thread_local
#endif

static DECODER_THREAD_LOCAL struct {
    decoder_status_t last_error;
    char error_message[256];
} g_error_state = {DECODER_SUCCESS, ""};

const char *decoder_error_message(decoder_status_t status) {
    switch (status) {
        case DECODER_SUCCESS:
            return "Success";
        case DECODER_ERROR_INVALID_INPUT:
            return "Invalid input";
        case DECODER_ERROR_BUFFER_TOO_SMALL:
            return "Buffer too small";
        case DECODER_ERROR_INVALID_UTF8:
            return "Invalid UTF-8";
        case DECODER_ERROR_INVALID_UTF16:
            return "Invalid UTF-16";
        case DECODER_ERROR_INVALID_CODEPOINT:
            return "Invalid codepoint";
        case DECODER_ERROR_OUT_OF_MEMORY:
            return "Out of memory";
        case DECODER_ERROR_NOT_IMPLEMENTED:
            return "Not implemented";
        case DECODER_ERROR_IO:
            return "I/O error";
        case DECODER_ERROR_INVALID_ARGUMENT:
            return "Invalid argument";
        case DECODER_ERROR_OVERFLOW:
            return "Overflow";
        default:
            return "Unknown error";
    }
}

static void _decoder_clear_error(void) {
    g_error_state.last_error = DECODER_SUCCESS;
    g_error_state.error_message[0] = '\0';
}

static struct {
    bool initialized;
} g_lib_state = {.initialized = false};

void decoder_init(void) {
    decoder_mutex_lock();

    if (g_lib_state.initialized) {
        decoder_mutex_unlock();
        return;
    }

    _decoder_clear_error();

    g_lib_state.initialized = true;

    decoder_mutex_unlock();
}

void decoder_cleanup(void) {
    decoder_mutex_lock();

    if (!g_lib_state.initialized) {
        decoder_mutex_unlock();
        return;
    }

    _decoder_clear_error();
    decoder_parallel_internal_cleanup();

    g_lib_state.initialized = false;

    decoder_mutex_unlock();
    decoder_mutex_cleanup();
}
