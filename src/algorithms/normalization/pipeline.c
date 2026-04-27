/**
 * @file pipeline.c
 * @brief Optional batch-processing and performance-statistics helpers.
 *
 * The public normalization API does not require this file, but internal tools
 * and benchmarks use it to run larger batches through the same engine while
 * collecting throughput statistics and toggling optional SIMD/batch behavior.
 *
 * This layer deliberately delegates to the core normalization engine for
 * correctness. Its job is orchestration and measurement, not a separate
 * normalization implementation.
 */
#include "utils.h"

// Global state variables
static normalization_pipeline_config_t g_pipeline_config = {0};
static bool g_pipeline_initialized = false;

/**
 * @brief Finalize throughput counters for a completed batch run.
 */
static void finalize_pipeline_stats(normalization_performance_stats_t *stats, size_t input_length,
                                    clock_t start, clock_t end) {
    stats->processing_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    if (stats->processing_time > 0.0) {
        stats->characters_per_second = input_length / stats->processing_time;
    } else {
        stats->characters_per_second = 0.0;
    }
}

/**
 * @brief Run one batch through ASCII fast path, SIMD path, or core fallback.
 */
int normalization_pipeline_batch_process(const uint32_t *input, size_t input_length,
                                         uint32_t *output, size_t *output_length,
                                         normalization_form_t form,
                                         normalization_performance_stats_t *stats) {
    if (!input || !output || !output_length)
        return -1;

    clock_t start = clock();
    normalization_performance_stats_t local_stats = {0};
    if (!stats)
        stats = &local_stats;

    stats->characters_processed = input_length;

    // ASCII fast path
    if (normalization_is_ascii_text(input, input_length)) {
        int result =
            normalization_ascii_fast_path(input, input_length, output, output_length, form);
        if (result == 0) {
            clock_t end = clock();
            finalize_pipeline_stats(stats, input_length, start, end);
        }
        return result;
    }

    // Use SIMD for large inputs
    if (input_length >= 16 && g_pipeline_config.enable_simd) {
        return normalization_simd_batch_process(input, input_length, output, output_length, form);
    }

    // Fallback to the core engine so mixed-script and recomposition-heavy input
    // shares the same semantics as the public normalization APIs.
    int core_result = normalize(form, input, input_length, output, *output_length, output_length);

    clock_t end = clock();
    finalize_pipeline_stats(stats, input_length, start, end);

    return core_result;
}

// =============================================================================
// Pipeline Management
// =============================================================================

/**
 * @brief Initialize the optional internal normalization pipeline state.
 */
int normalization_pipeline_init(const normalization_pipeline_config_t *config) {
    if (g_pipeline_initialized)
        return -1;  // Already initialized

    if (config) {
        g_pipeline_config = *config;
    } else {
        // Default configuration
        g_pipeline_config.enable_batch_processing = true;
        g_pipeline_config.enable_caching = true;
        g_pipeline_config.enable_simd = true;
        g_pipeline_config.batch_size = 1000;
        g_pipeline_config.cache_size = 8192;
    }

    // Initialize perfect hash table for composition
    init_compose_hash();

    g_pipeline_initialized = true;
    return 0;
}

/**
 * @brief Tear down the optional internal normalization pipeline state.
 */
void normalization_pipeline_cleanup(void) {
    if (!g_pipeline_initialized)
        return;

    g_pipeline_initialized = false;
}

// =============================================================================
// Performance Statistics
// =============================================================================

/**
 * @brief Reset a performance-statistics struct to zero.
 */
void normalization_performance_stats_reset(normalization_performance_stats_t *stats) {
    if (!stats)
        return;

    stats->characters_processed = 0;
    stats->decompositions_applied = 0;
    stats->compositions_applied = 0;
    stats->cache_hits = 0;
    stats->cache_misses = 0;
    stats->processing_time = 0.0;
    stats->characters_per_second = 0.0;
}

static NORMALIZATION_MAYBE_UNUSED void normalization_performance_stats_print(
    const normalization_performance_stats_t *stats) {
    if (!stats)
        return;

    printf("Normalization Performance Statistics:\n");
    printf("  Characters Processed: %llu\n", (unsigned long long)stats->characters_processed);
    printf("  Decompositions Applied: %llu\n", (unsigned long long)stats->decompositions_applied);
    printf("  Compositions Applied: %llu\n", (unsigned long long)stats->compositions_applied);
    printf("  Cache Hits: %llu\n", (unsigned long long)stats->cache_hits);
    printf("  Cache Misses: %llu\n", (unsigned long long)stats->cache_misses);
    printf("  Processing Time: %.6f seconds\n", stats->processing_time);
    printf("  Characters per Second: %.0f\n", stats->characters_per_second);

    if (stats->cache_hits + stats->cache_misses > 0) {
        double hit_rate = (double)stats->cache_hits / (stats->cache_hits + stats->cache_misses);
        printf("  Cache Hit Rate: %.2f%%\n", hit_rate * 100.0);
    }
}

// =============================================================================
// Data Lookup Functions (moved from data/lut/lut_normalization.c)
// These operate on the auto-generated tables via extern.
// =============================================================================
