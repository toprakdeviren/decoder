/**
 * Unicode Confusables Data
 * UTS #39 - Unicode Security Mechanisms
 *
 * Confusable mapping data for security detection
 */

#ifndef CONFUSABLES_H
#define CONFUSABLES_H

#include <stdint.h>
#include "security.h"

#ifdef __cplusplus
extern "C" {
#endif

// Confusables array (external)
extern const confusable_mapping_t confusables[];

// Confusables data functions
#ifdef __cplusplus
}
#endif

#endif /* CONFUSABLES_H */
