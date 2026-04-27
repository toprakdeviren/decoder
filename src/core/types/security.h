#ifndef TYPES_SECURITY_H
#define TYPES_SECURITY_H

/* Internal confusability enums shared by the security algorithms. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Security and Confusability Types (UTS #39)
// =============================================================================

// Confusable type enumeration
typedef enum {
    CONFUSABLE_NONE = 0,
    CONFUSABLE_SINGLE = 1,
    CONFUSABLE_MIXED_SCRIPT = 2,
    CONFUSABLE_RESTRICTED = 3,
    CONFUSABLE_LOOKALIKE = 4,
    CONFUSABLE_HOMOGLYPH = 5
} confusable_type_t;

#ifdef __cplusplus
}
#endif

#endif /* TYPES_SECURITY_H */
