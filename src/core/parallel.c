/**
 * Parallel wrappers for case mapping, normalization, and skeleton generation.
 */

#include "parallel.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#include <sys/sysctl.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

#include "case.h"
#include "security.h"
#include "normalization.h"

#define DECODER_PARALLEL_MAX_THREADS 256
#define DECODER_PARALLEL_MAX_CHUNKS (DECODER_PARALLEL_MAX_THREADS * 2)

static int g_num_threads = 0;  // 0 = auto-detect

static int detect_cpu_count(void) {
#ifdef __APPLE__
    int count = 0;
    size_t len = sizeof(count);
    if (sysctlbyname("hw.logicalcpu", &count, &len, NULL, 0) == 0 && count > 0) {
        return count;
    }
    return 4;  // fallback
#elif defined(__linux__)
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return (n > 0) ? (int)n : 4;
#else
    return 4;
#endif
}

static int get_thread_count(void) {
    if (g_num_threads > 0)
        return g_num_threads;
    int n = detect_cpu_count();
    g_num_threads = n;
    return n;
}

void decoder_parallel_set_threads(int num_threads) {
    if (num_threads >= 1 && num_threads <= 256) {
        g_num_threads = num_threads;
    } else if (num_threads == 0) {
        g_num_threads = 0;  // Reset to auto-detect
    }
}

int decoder_parallel_get_threads(void) {
    return get_thread_count();
}

typedef struct {
    size_t start;
    size_t end;
    void (*worker)(size_t start, size_t end, void *ctx);
    void *ctx;
} thread_work_t;

typedef struct {
    int slot;
} parallel_worker_desc_t;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t work_ready;
    pthread_cond_t work_done;
    pthread_t threads[DECODER_PARALLEL_MAX_THREADS - 1];
    parallel_worker_desc_t worker_desc[DECODER_PARALLEL_MAX_THREADS - 1];
    thread_work_t works[DECODER_PARALLEL_MAX_THREADS];
    int worker_count;
    int active_workers;
    unsigned long long generation;
    bool initialized;
    bool shutdown;
    bool atexit_registered;
} parallel_thread_pool_t;

static parallel_thread_pool_t g_thread_pool = {0};
static pthread_mutex_t g_parallel_dispatch_mutex = PTHREAD_MUTEX_INITIALIZER;

static void *thread_pool_worker_main(void *arg) {
    parallel_worker_desc_t *desc = (parallel_worker_desc_t *)arg;
    unsigned long long seen_generation = 0;

    for (;;) {
        pthread_mutex_lock(&g_thread_pool.mutex);
        while (!g_thread_pool.shutdown && g_thread_pool.generation == seen_generation) {
            pthread_cond_wait(&g_thread_pool.work_ready, &g_thread_pool.mutex);
        }

        if (g_thread_pool.shutdown) {
            pthread_mutex_unlock(&g_thread_pool.mutex);
            decoder_thread_workspace_cleanup();
            return NULL;
        }

        seen_generation = g_thread_pool.generation;
        thread_work_t work = g_thread_pool.works[desc->slot];
        pthread_mutex_unlock(&g_thread_pool.mutex);

        if (work.worker && work.end > work.start) {
            work.worker(work.start, work.end, work.ctx);
        }

        pthread_mutex_lock(&g_thread_pool.mutex);
        g_thread_pool.active_workers--;
        if (g_thread_pool.active_workers == 0) {
            pthread_cond_signal(&g_thread_pool.work_done);
        }
        pthread_mutex_unlock(&g_thread_pool.mutex);
    }
}

static bool ensure_parallel_pool_registered(void) {
    return true;
}

static void destroy_parallel_pool(void) {
    if (!g_thread_pool.initialized)
        return;

    pthread_mutex_lock(&g_thread_pool.mutex);
    g_thread_pool.shutdown = true;
    g_thread_pool.generation++;
    pthread_cond_broadcast(&g_thread_pool.work_ready);
    pthread_mutex_unlock(&g_thread_pool.mutex);

    for (int i = 0; i < g_thread_pool.worker_count; i++) {
        pthread_join(g_thread_pool.threads[i], NULL);
    }

    pthread_mutex_destroy(&g_thread_pool.mutex);
    pthread_cond_destroy(&g_thread_pool.work_ready);
    pthread_cond_destroy(&g_thread_pool.work_done);
    memset(&g_thread_pool, 0, sizeof(g_thread_pool));
}

static bool ensure_parallel_pool(int worker_count) {
    if (worker_count <= 0)
        return true;

    if (g_thread_pool.initialized && g_thread_pool.worker_count == worker_count)
        return true;

    destroy_parallel_pool();

    if (!ensure_parallel_pool_registered())
        return false;

    if (pthread_mutex_init(&g_thread_pool.mutex, NULL) != 0)
        return false;
    if (pthread_cond_init(&g_thread_pool.work_ready, NULL) != 0) {
        pthread_mutex_destroy(&g_thread_pool.mutex);
        return false;
    }
    if (pthread_cond_init(&g_thread_pool.work_done, NULL) != 0) {
        pthread_cond_destroy(&g_thread_pool.work_ready);
        pthread_mutex_destroy(&g_thread_pool.mutex);
        return false;
    }

    g_thread_pool.worker_count = worker_count;
    g_thread_pool.initialized = true;
    g_thread_pool.shutdown = false;
    g_thread_pool.active_workers = 0;
    g_thread_pool.generation = 0;

    for (int i = 0; i < worker_count; i++) {
        g_thread_pool.worker_desc[i].slot = i + 1;
        if (pthread_create(&g_thread_pool.threads[i], NULL, thread_pool_worker_main,
                           &g_thread_pool.worker_desc[i]) != 0) {
            g_thread_pool.worker_count = i;
            destroy_parallel_pool();
            return false;
        }
    }

    return true;
}

void decoder_parallel_internal_cleanup(void) {
    pthread_mutex_lock(&g_parallel_dispatch_mutex);
    destroy_parallel_pool();
    pthread_mutex_unlock(&g_parallel_dispatch_mutex);
}

void decoder_parallel_for(size_t count, void (*worker)(size_t start, size_t end, void *ctx),
                          void *ctx) {
    if (count == 0 || !worker)
        return;

    int nthreads = get_thread_count();

    if (count < 1024 || nthreads <= 1) {
        worker(0, count, ctx);
        return;
    }

    if ((size_t)nthreads > count)
        nthreads = (int)count;

    if (pthread_mutex_trylock(&g_parallel_dispatch_mutex) != 0) {
        worker(0, count, ctx);
        return;
    }

    if (!ensure_parallel_pool(nthreads - 1)) {
        pthread_mutex_unlock(&g_parallel_dispatch_mutex);
        worker(0, count, ctx);
        return;
    }

    size_t chunk = count / (size_t)nthreads;
    size_t remainder = count % (size_t)nthreads;
    size_t offset = 0;
    for (int i = 0; i < nthreads; i++) {
        g_thread_pool.works[i].start = offset;
        g_thread_pool.works[i].end = offset + chunk + (i < (int)remainder ? 1 : 0);
        g_thread_pool.works[i].worker = worker;
        g_thread_pool.works[i].ctx = ctx;
        offset = g_thread_pool.works[i].end;
    }

    pthread_mutex_lock(&g_thread_pool.mutex);
    g_thread_pool.active_workers = nthreads - 1;
    g_thread_pool.generation++;
    pthread_cond_broadcast(&g_thread_pool.work_ready);
    pthread_mutex_unlock(&g_thread_pool.mutex);

    if (g_thread_pool.works[0].end > g_thread_pool.works[0].start) {
        worker(g_thread_pool.works[0].start, g_thread_pool.works[0].end, ctx);
    }

    pthread_mutex_lock(&g_thread_pool.mutex);
    while (g_thread_pool.active_workers > 0) {
        pthread_cond_wait(&g_thread_pool.work_done, &g_thread_pool.mutex);
    }
    pthread_mutex_unlock(&g_thread_pool.mutex);

    pthread_mutex_unlock(&g_parallel_dispatch_mutex);
}

typedef struct {
    const uint32_t *input;
    uint32_t *output;
    int case_type;  // 0 = lower, 1 = upper
} case_worker_ctx_t;

static void case_worker(size_t start, size_t end, void *ctx) {
    case_worker_ctx_t *c = (case_worker_ctx_t *)ctx;
    if (c->case_type == 1) {
        for (size_t i = start; i < end; i++) {
            c->output[i] = decoder_to_upper(c->input[i]);
        }
    } else {
        for (size_t i = start; i < end; i++) {
            c->output[i] = decoder_to_lower(c->input[i]);
        }
    }
}

void decoder_parallel_to_upper(const uint32_t *input, size_t len, uint32_t *output) {
    if (!input || !output || len == 0)
        return;

    case_worker_ctx_t ctx = {.input = input, .output = output, .case_type = 1};
    decoder_parallel_for(len, case_worker, &ctx);
}

void decoder_parallel_to_lower(const uint32_t *input, size_t len, uint32_t *output) {
    if (!input || !output || len == 0)
        return;

    case_worker_ctx_t ctx = {.input = input, .output = output, .case_type = 0};
    decoder_parallel_for(len, case_worker, &ctx);
}

// =============================================================================
// Parallel Normalization
// =============================================================================
//
// Strategy: Find "safe split points" — codepoints with CCC=0 (starters)
// that don't begin a combining sequence. Each chunk can be normalized
// independently and concatenated.
//
// For NFC: we split at starter boundaries, normalize each independently.
// The only subtlety: a combining mark at the start of a chunk could compose
// with the last codepoint of the previous chunk. We avoid this by only
// splitting at locations where the NEXT codepoint is also a starter.
//

typedef struct {
    const uint32_t *input;
    size_t *split_points;      // Array of split positions
    uint32_t **chunk_outputs;  // Per-chunk output buffers
    size_t *chunk_caps;        // Per-chunk output capacities
    size_t *chunk_lengths;     // Per-chunk output lengths
    int *chunk_errors;         // Per-chunk error codes
    normalization_form_t form;
} normalize_worker_ctx_t;

static void normalize_chunk_worker(size_t start, size_t end, void *ctx) {
    normalize_worker_ctx_t *c = (normalize_worker_ctx_t *)ctx;

    for (size_t chunk_idx = start; chunk_idx < end; chunk_idx++) {
        size_t in_start = c->split_points[chunk_idx];
        size_t in_end = c->split_points[chunk_idx + 1];
        size_t in_len = in_end - in_start;

        if (in_len == 0) {
            c->chunk_outputs[chunk_idx] = NULL;
            c->chunk_lengths[chunk_idx] = 0;
            c->chunk_errors[chunk_idx] = 0;
            continue;
        }

        size_t out_len = 0;
        int err = normalize(c->form, c->input + in_start, in_len, c->chunk_outputs[chunk_idx],
                            c->chunk_caps[chunk_idx], &out_len);
        c->chunk_lengths[chunk_idx] = out_len;
        c->chunk_errors[chunk_idx] = err;
    }
}

// External CCC lookup — declared in uax15_normalization.c
// get_ccc() is declared in normalization.h

static int parallel_normalize_impl(normalization_form_t form, const uint32_t *input, size_t len,
                                   uint32_t *output, size_t cap, size_t *output_len) {
    if (!input || !output || !output_len) {
        if (output_len)
            *output_len = 0;
        return DECODER_ERROR_INVALID_INPUT;
    }

    if (len == 0) {
        *output_len = 0;
        return DECODER_SUCCESS;
    }

    int nthreads = get_thread_count();

    // For small inputs, just call normalize directly
    if (len < 4096 || nthreads <= 1) {
        return normalize(form, input, len, output, cap, output_len);
    }

    // Find safe split points (CCC=0 starters)
    // Target: ~nthreads*2 chunks for load balancing
    size_t target_chunks = (size_t)nthreads * 2;
    if (target_chunks > DECODER_PARALLEL_MAX_CHUNKS)
        target_chunks = DECODER_PARALLEL_MAX_CHUNKS;
    size_t min_chunk_size = len / target_chunks;
    if (min_chunk_size < 256)
        min_chunk_size = 256;

    // Collect split points
    size_t max_splits = target_chunks + 2;
    size_t splits[DECODER_PARALLEL_MAX_CHUNKS + 2];
    uint32_t *chunk_outputs[DECODER_PARALLEL_MAX_CHUNKS];
    size_t chunk_caps[DECODER_PARALLEL_MAX_CHUNKS];
    size_t chunk_lengths[DECODER_PARALLEL_MAX_CHUNKS];
    int chunk_errors[DECODER_PARALLEL_MAX_CHUNKS];
    memset(chunk_outputs, 0, sizeof(chunk_outputs));
    memset(chunk_caps, 0, sizeof(chunk_caps));
    memset(chunk_lengths, 0, sizeof(chunk_lengths));
    memset(chunk_errors, 0, sizeof(chunk_errors));

    size_t num_chunks = 0;
    splits[num_chunks++] = 0;

    size_t pos = min_chunk_size;
    while (pos < len && num_chunks < max_splits - 1) {
        // Find next starter (CCC=0) at or after pos that is safe to split
        while (pos < len) {
            uint32_t cp = input[pos];
            if (get_ccc(cp) == 0) {
                // Hangul V and T Jamos have CCC=0 but compose backwards with L/LV.
                if (cp >= 0x1160 && cp <= 0x11FF) {
                    pos++;
                    continue;
                }
                break;
            }
            pos++;
        }
        if (pos < len) {
            splits[num_chunks++] = pos;
            pos += min_chunk_size;
        } else {
            break;
        }
    }
    splits[num_chunks] = len;  // sentinel

    size_t total_chunk_cap = 0;
    for (size_t i = 0; i < num_chunks; i++) {
        size_t in_len = splits[i + 1] - splits[i];
        size_t chunk_cap = in_len * 4 + 64;
        chunk_caps[i] = chunk_cap;
        total_chunk_cap += chunk_cap;
    }

    uint32_t *chunk_storage = (uint32_t *)malloc(total_chunk_cap * sizeof(uint32_t));
    if (!chunk_storage)
        return normalize(form, input, len, output, cap, output_len);

    size_t chunk_offset = 0;
    for (size_t i = 0; i < num_chunks; i++) {
        chunk_outputs[i] = chunk_storage + chunk_offset;
        chunk_offset += chunk_caps[i];
    }

    // Dispatch parallel normalization
    normalize_worker_ctx_t ctx = {.input = input,
                                  .split_points = splits,
                                  .chunk_outputs = chunk_outputs,
                                  .chunk_caps = chunk_caps,
                                  .chunk_lengths = chunk_lengths,
                                  .chunk_errors = chunk_errors,
                                  .form = form};

    decoder_parallel_for(num_chunks, normalize_chunk_worker, &ctx);

    // Check for errors and compute total length
    size_t total_len = 0;
    int any_error = 0;
    for (size_t i = 0; i < num_chunks; i++) {
        if (chunk_errors[i] != 0) {
            any_error = chunk_errors[i];
            break;
        }
        total_len += chunk_lengths[i];
    }

    int result = 0;
    if (any_error) {
        if (any_error == -2) {
            // Internal chunk buffer was too small (rare expansion case). Fall back to sequential.
            free(chunk_storage);
            return normalize(form, input, len, output, cap, output_len);
        }
        result = any_error;
    } else if (total_len > cap) {
        *output_len = total_len;
        result = -2;
    } else {
        // Concatenate results
        size_t out_pos = 0;
        for (size_t i = 0; i < num_chunks; i++) {
            if (chunk_lengths[i] > 0) {
                memcpy(output + out_pos, chunk_outputs[i], chunk_lengths[i] * sizeof(uint32_t));
                out_pos += chunk_lengths[i];
            }
        }
        *output_len = out_pos;
    }

    // Cleanup
    free(chunk_storage);

    return result;
}

int decoder_parallel_normalize_nfc(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                                   size_t *output_len) {
    return parallel_normalize_impl(NFC, input, len, output, cap, output_len);
}

int decoder_parallel_normalize_nfd(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                                   size_t *output_len) {
    return parallel_normalize_impl(NFD, input, len, output, cap, output_len);
}

// =============================================================================
// Parallel Confusable Skeleton
// =============================================================================

typedef struct {
    const uint32_t *input;
    uint32_t *output;
    size_t cap;
    size_t output_len;
    int error;
} skeleton_worker_ctx_t;

// For skeleton, each codepoint maps independently to 0-N replacement codepoints.
// Since output length is variable per codepoint, we can't trivially split output.
// Instead, we process in chunks and collect into per-thread buffers.

typedef struct {
    const uint32_t *input;
    size_t *split_points;
    uint32_t **chunk_outputs;
    size_t *chunk_caps;
    size_t *chunk_lengths;
    int *chunk_errors;
} skeleton_parallel_ctx_t;

static void skeleton_chunk_worker(size_t start, size_t end, void *ctx) {
    skeleton_parallel_ctx_t *c = (skeleton_parallel_ctx_t *)ctx;

    for (size_t chunk_idx = start; chunk_idx < end; chunk_idx++) {
        size_t in_start = c->split_points[chunk_idx];
        size_t in_end = c->split_points[chunk_idx + 1];
        size_t in_len = in_end - in_start;

        if (in_len == 0) {
            c->chunk_outputs[chunk_idx] = NULL;
            c->chunk_lengths[chunk_idx] = 0;
            c->chunk_errors[chunk_idx] = 0;
            continue;
        }

        size_t out_len = 0;
        int err = decoder_get_skeleton(c->input + in_start, in_len, c->chunk_outputs[chunk_idx],
                                       c->chunk_caps[chunk_idx], &out_len);
        c->chunk_lengths[chunk_idx] = out_len;
        c->chunk_errors[chunk_idx] = err;
    }
}

int decoder_parallel_get_skeleton(const uint32_t *input, size_t len, uint32_t *output, size_t cap,
                                  size_t *output_len) {
    if (!input || !output || !output_len) {
        if (output_len)
            *output_len = 0;
        return DECODER_ERROR_INVALID_INPUT;
    }

    if (len == 0) {
        *output_len = 0;
        return DECODER_SUCCESS;
    }

    int nthreads = get_thread_count();
    if (len < 1024 || nthreads <= 1) {
        return decoder_get_skeleton(input, len, output, cap, output_len);
    }

    // Find safe split points (CCC=0 starters)
    size_t target_chunks = (size_t)nthreads * 2;
    if (target_chunks > DECODER_PARALLEL_MAX_CHUNKS) target_chunks = DECODER_PARALLEL_MAX_CHUNKS;
    size_t min_chunk_size = len / target_chunks;
    if (min_chunk_size < 256) min_chunk_size = 256;

    size_t max_splits = target_chunks + 2;
    size_t splits[DECODER_PARALLEL_MAX_CHUNKS + 2];
    uint32_t *chunk_outputs[DECODER_PARALLEL_MAX_CHUNKS];
    size_t chunk_caps[DECODER_PARALLEL_MAX_CHUNKS];
    size_t chunk_lengths[DECODER_PARALLEL_MAX_CHUNKS];
    int chunk_errors[DECODER_PARALLEL_MAX_CHUNKS];
    memset(chunk_outputs, 0, sizeof(chunk_outputs));
    memset(chunk_caps, 0, sizeof(chunk_caps));
    memset(chunk_lengths, 0, sizeof(chunk_lengths));
    memset(chunk_errors, 0, sizeof(chunk_errors));

    size_t num_chunks = 0;
    splits[num_chunks++] = 0;

    size_t pos = min_chunk_size;
    while (pos < len && num_chunks < max_splits - 1) {
        while (pos < len) {
            uint32_t cp = input[pos];
            if (get_ccc(cp) == 0) {
                if (cp >= 0x1160 && cp <= 0x11FF) {
                    pos++;
                    continue;
                }
                break;
            }
            pos++;
        }
        if (pos < len) {
            splits[num_chunks++] = pos;
            pos += min_chunk_size;
        } else {
            break;
        }
    }
    splits[num_chunks] = len;

    size_t total_chunk_cap = 0;
    for (size_t i = 0; i < num_chunks; i++) {
        size_t in_len = splits[i + 1] - splits[i];
        size_t chunk_cap = in_len * 18 + 64; // Skeleton can expand up to 18x
        chunk_caps[i] = chunk_cap;
        total_chunk_cap += chunk_cap;
    }

    uint32_t *chunk_storage = (uint32_t *)malloc(total_chunk_cap * sizeof(uint32_t));
    if (!chunk_storage) return decoder_get_skeleton(input, len, output, cap, output_len);

    size_t chunk_offset = 0;
    for (size_t i = 0; i < num_chunks; i++) {
        chunk_outputs[i] = chunk_storage + chunk_offset;
        chunk_offset += chunk_caps[i];
    }

    skeleton_parallel_ctx_t ctx = {.input = input,
                                   .split_points = splits,
                                   .chunk_outputs = chunk_outputs,
                                   .chunk_caps = chunk_caps,
                                   .chunk_lengths = chunk_lengths,
                                   .chunk_errors = chunk_errors};

    decoder_parallel_for(num_chunks, skeleton_chunk_worker, &ctx);

    // Concatenate
    size_t total = 0;
    int result = 0;
    for (size_t i = 0; i < num_chunks; i++) {
        if (chunk_errors[i] != 0) {
            result = chunk_errors[i];
            break;
        }
        total += chunk_lengths[i];
    }

    if (result == -2) {
        // Internal chunk buffer too small due to extreme expansion. Fallback to sequential.
        free(chunk_storage);
        return decoder_get_skeleton(input, len, output, cap, output_len);
    }

    if (result == 0 && total > cap) {
        *output_len = total;
        result = -2;
    } else if (result == 0) {
        size_t pos = 0;
        for (size_t i = 0; i < num_chunks; i++) {
            if (chunk_lengths[i] > 0) {
                memcpy(output + pos, chunk_outputs[i], chunk_lengths[i] * sizeof(uint32_t));
                pos += chunk_lengths[i];
            }
        }
        *output_len = pos;
    }

    free(chunk_storage);

    return result;
}
