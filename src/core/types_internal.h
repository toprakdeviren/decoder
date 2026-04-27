#ifndef TYPES_INTERNAL_H
#define TYPES_INTERNAL_H

/**
 * Internal type hub for the core layer.
 *
 * These headers define the private enums and structs shared across the
 * algorithm and wrapper layers. Public code should use `include/types.h`.
 */

// Domain-specific type headers
#include "types/emoji.h"
#include "types/error.h"
#include "types/legacy.h"
#include "types/module.h"
#include "types/properties.h"
#include "types/security.h"
#include "types/symbol.h"
#include "types/text.h"

#endif /* TYPES_INTERNAL_H */
