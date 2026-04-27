/**
 * Unicode Skeleton Data
 * UTS #39 - Unicode Security Mechanisms
 *
 * Skeleton mapping data for confusable detection
 */

#ifndef SKELETON_DATA_H
#define SKELETON_DATA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Skeleton mapping structure
typedef struct {
    uint32_t source;    // Source character
    uint32_t skeleton;  // Skeleton character
    uint32_t flags;     // Mapping flags
} skeleton_mapping_t;

// Skeleton mappings array (external)
extern const skeleton_mapping_t skeleton_mappings[];

// Skeleton data functions
#ifdef __cplusplus
}
#endif

#endif /* SKELETON_DATA_H */
