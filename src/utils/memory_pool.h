/**
 * Memory Pool for Unicode Processing
 * Minimal memory pool implementation for Unicode operations
 */

#ifndef MEMORY_POOL_H
#define MEMORY_POOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Memory Pool Types
// =============================================================================

typedef struct memory_pool memory_pool_t;

typedef struct {
    size_t pool_size;
    size_t alignment;
    bool enable_thread_local;
} memory_pool_config_t;

typedef struct {
    size_t total_allocations;
    size_t total_deallocations;
    size_t current_usage;
    size_t peak_usage;
} memory_pool_stats_t;

// =============================================================================
// Public API
// =============================================================================

/**
 * Initialize memory pool system
 * @return true on success, false on failure
 */
bool memory_pool_system_init(void);

/**
 * Cleanup memory pool system
 */
void memory_pool_system_cleanup(void);

/**
 * Init a new memory pool
 * @param config Pool configuration
 * @return New pool instance or NULL on failure
 */
memory_pool_t *memory_pool_init(const memory_pool_config_t *config);

/**
 * Destroy a memory pool
 * @param pool Pool to destroy
 */
void memory_pool_destroy(memory_pool_t *pool);

/**
 * Allocate memory from pool
 * @param pool Pool to allocate from
 * @param size Size to allocate
 * @return Allocated memory or NULL on failure
 */
void *memory_pool_alloc(memory_pool_t *pool, size_t size);

/**
 * Allocate and zero-initialize memory from pool
 * @param pool Pool to allocate from
 * @param count Number of elements
 * @param size Size of each element
 * @return Allocated memory or NULL on failure
 */
void *memory_pool_calloc(memory_pool_t *pool, size_t count, size_t size);

/**
 * Allocate aligned memory from pool
 * @param pool Pool to allocate from
 * @param size Size to allocate
 * @param alignment Alignment requirement
 * @return Allocated memory or NULL on failure
 */
void *memory_pool_alloc_aligned(memory_pool_t *pool, size_t size, size_t alignment);

/**
 * No-op for bump allocator: individual frees are not supported.
 * This function updates deallocation stats only.
 * Use memory_pool_reset() to reclaim all pool memory at once.
 * @param pool Pool instance
 * @param ptr Pointer (not actually freed — stats tracking only)
 */
void memory_pool_free(memory_pool_t *pool, void *ptr);

/**
 * Reset pool (free all allocations)
 * @param pool Pool to reset
 */
void memory_pool_reset(memory_pool_t *pool);

/**
 * Get pool statistics
 * @param pool Pool to get stats for
 * @param stats Output statistics
 */
void memory_pool_get_stats(memory_pool_t *pool, memory_pool_stats_t *stats);

/**
 * Get default pool configuration
 * @return Default configuration
 */
memory_pool_config_t memory_pool_get_default_config(void);

// =============================================================================
// Global Memory Pool API (for compatibility)
// =============================================================================

/**
 * Allocate memory using global memory pool
 * @param count Number of elements
 * @param size Size of each element
 * @return Allocated memory or NULL on failure
 */
void *global_memory_pool_calloc(size_t count, size_t size);

/**
 * No-op: bump allocator memory cannot be individually freed.
 * Exists for API compatibility — use memory_pool_reset() to reclaim.
 * @param ptr Pointer (not actually freed)
 */
void global_memory_pool_free(void *ptr);

#ifdef __cplusplus
}
#endif

#endif /* MEMORY_POOL_H */
