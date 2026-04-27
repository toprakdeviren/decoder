/**
 * Memory Pool Implementation
 * Minimal memory pool for Unicode processing
 */

#include "memory_pool.h"
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// =============================================================================
// Memory Pool Structure
// =============================================================================

struct memory_pool {
    memory_pool_config_t config;
    void *pool_data;
    size_t pool_size;
    size_t current_offset;
    pthread_mutex_t mutex;
    memory_pool_stats_t stats;
    bool is_initialized;
};

// =============================================================================
// Global State
// =============================================================================

static bool g_system_initialized = false;
static pthread_mutex_t g_system_mutex = PTHREAD_MUTEX_INITIALIZER;

// =============================================================================
// Internal Functions
// =============================================================================

static size_t align_size(size_t size, size_t alignment) {
    return (size + alignment - 1) & ~(alignment - 1);
}

// =============================================================================
// Public API Implementation
// =============================================================================

bool memory_pool_system_init(void) {
    pthread_mutex_lock(&g_system_mutex);

    if (g_system_initialized) {
        pthread_mutex_unlock(&g_system_mutex);
        return true;
    }

    g_system_initialized = true;
    pthread_mutex_unlock(&g_system_mutex);
    return true;
}

void memory_pool_system_cleanup(void) {
    pthread_mutex_lock(&g_system_mutex);
    g_system_initialized = false;
    pthread_mutex_unlock(&g_system_mutex);
}

memory_pool_t *memory_pool_init(const memory_pool_config_t *config) {
    if (!g_system_initialized || !config) {
        return NULL;
    }

    memory_pool_t *pool = malloc(sizeof(memory_pool_t));
    if (!pool) {
        return NULL;
    }

    pool->config = *config;
    pool->pool_size = config->pool_size;
    pool->current_offset = 0;
    pool->stats.total_allocations = 0;
    pool->stats.total_deallocations = 0;
    pool->stats.current_usage = 0;
    pool->stats.peak_usage = 0;
    pool->is_initialized = false;

    if (pthread_mutex_init(&pool->mutex, NULL) != 0) {
        free(pool);
        return NULL;
    }

    // Allocate pool data
    pool->pool_data = aligned_alloc(config->alignment, config->pool_size);
    if (!pool->pool_data) {
        pthread_mutex_destroy(&pool->mutex);
        free(pool);
        return NULL;
    }

    pool->is_initialized = true;
    return pool;
}

void memory_pool_destroy(memory_pool_t *pool) {
    if (!pool || !pool->is_initialized) {
        return;
    }

    pthread_mutex_lock(&pool->mutex);

    if (pool->pool_data) {
        free(pool->pool_data);
        pool->pool_data = NULL;
    }

    pthread_mutex_unlock(&pool->mutex);
    pthread_mutex_destroy(&pool->mutex);
    free(pool);
}

void *memory_pool_alloc(memory_pool_t *pool, size_t size) {
    return memory_pool_alloc_aligned(pool, size, pool->config.alignment);
}

void *memory_pool_calloc(memory_pool_t *pool, size_t count, size_t size) {
    if (!pool || !pool->is_initialized || count == 0 || size == 0) {
        return NULL;
    }

    size_t total_size = count * size;
    void *ptr = memory_pool_alloc(pool, total_size);
    if (ptr) {
        memset(ptr, 0, total_size);
    }
    return ptr;
}

void *memory_pool_alloc_aligned(memory_pool_t *pool, size_t size, size_t alignment) {
    if (!pool || !pool->is_initialized || size == 0) {
        return NULL;
    }

    pthread_mutex_lock(&pool->mutex);

    size_t aligned_size = align_size(size, alignment);
    size_t aligned_offset = align_size(pool->current_offset, alignment);

    if (aligned_offset + aligned_size > pool->pool_size) {
        pthread_mutex_unlock(&pool->mutex);
        return NULL;  // Pool exhausted
    }

    void *ptr = (char *)pool->pool_data + aligned_offset;
    pool->current_offset = aligned_offset + aligned_size;
    pool->stats.total_allocations++;
    pool->stats.current_usage += aligned_size;

    if (pool->stats.current_usage > pool->stats.peak_usage) {
        pool->stats.peak_usage = pool->stats.current_usage;
    }

    pthread_mutex_unlock(&pool->mutex);
    return ptr;
}

/**
 * No-op for bump allocator: individual frees are not supported.
 * The only way to reclaim memory is memory_pool_reset() (releases everything)
 * or memory_pool_destroy() (frees the entire pool).
 *
 * This function exists for API symmetry and stats tracking only.
 */
void memory_pool_free(memory_pool_t *pool, void *ptr) {
    if (!pool || !pool->is_initialized || !ptr) {
        return;
    }

    pthread_mutex_lock(&pool->mutex);
    pool->stats.total_deallocations++;
    pthread_mutex_unlock(&pool->mutex);
}

void memory_pool_reset(memory_pool_t *pool) {
    if (!pool || !pool->is_initialized) {
        return;
    }

    pthread_mutex_lock(&pool->mutex);

    pool->current_offset = 0;
    pool->stats.current_usage = 0;

    pthread_mutex_unlock(&pool->mutex);
}

void memory_pool_get_stats(memory_pool_t *pool, memory_pool_stats_t *stats) {
    if (!pool || !pool->is_initialized || !stats) {
        return;
    }

    pthread_mutex_lock(&pool->mutex);
    *stats = pool->stats;
    pthread_mutex_unlock(&pool->mutex);
}

memory_pool_config_t memory_pool_get_default_config(void) {
    memory_pool_config_t config = {0};
    config.pool_size = 1024 * 1024;  // 1MB
    config.alignment = 64;           // Cache line alignment
    config.enable_thread_local = false;
    return config;
}

// =============================================================================
// Global Memory Pool API (for compatibility)
// =============================================================================

static _Atomic(memory_pool_t *) g_global_pool = ATOMIC_VAR_INIT(NULL);

void *global_memory_pool_calloc(size_t count, size_t size) {
    memory_pool_t *pool = atomic_load_explicit(&g_global_pool, memory_order_acquire);
    if (!pool) {
        pthread_mutex_lock(&g_system_mutex);
        pool = atomic_load_explicit(&g_global_pool, memory_order_relaxed);
        if (!pool) {
            if (!g_system_initialized) {
                g_system_initialized = true;
            }
            memory_pool_config_t config = memory_pool_get_default_config();
            pool = memory_pool_init(&config);
            atomic_store_explicit(&g_global_pool, pool, memory_order_release);
        }
        pthread_mutex_unlock(&g_system_mutex);
        if (!pool) {
            return NULL;
        }
    }
    return memory_pool_calloc(pool, count, size);
}

/**
 * No-op: bump allocator memory cannot be individually freed.
 * Pool memory is reclaimed only via memory_pool_reset() or memory_pool_destroy().
 *
 * WARNING: Do NOT call standard free() on pool-allocated pointers —
 * that is undefined behavior.
 */
void global_memory_pool_free(void *ptr) {
    memory_pool_t *pool = atomic_load_explicit(&g_global_pool, memory_order_acquire);
    if (!ptr || !pool) {
        return;
    }
    memory_pool_free(pool, ptr);  // Stats-only no-op
}
