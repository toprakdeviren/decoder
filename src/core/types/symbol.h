#ifndef TYPES_SYMBOL_H
#define TYPES_SYMBOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Symbol Classification & Statistics Types
// =============================================================================

// Symbol type enumeration
typedef enum {
    SYMBOL_TYPE_UNKNOWN = 0,
    SYMBOL_TYPE_CURRENCY = 1,
    SYMBOL_TYPE_MATHEMATICAL = 2,
    SYMBOL_TYPE_MISCELLANEOUS = 3,
    SYMBOL_TYPE_DINGBAT = 4,
    SYMBOL_TYPE_ARROW = 5,
    SYMBOL_TYPE_BRAILLE = 6,
    SYMBOL_TYPE_MUSICAL = 7,
    SYMBOL_TYPE_ANCIENT = 8,
    SYMBOL_TYPE_GEOMETRIC = 9,
    SYMBOL_TYPE_PICTOGRAPHIC = 10
} symbol_type_t;

// Symbol information structure
typedef struct {
    uint32_t codepoint;
    symbol_type_t type;
    bool is_mathematical;
    bool is_currency;
    bool is_arrow;
    bool is_geometric;
    bool is_pictographic;
    bool is_braille;
    bool is_decorative;
    bool is_operator;
    bool has_semantic_meaning;
    const char *name;
    const char *description;
    const char *symbol_name;
    const char *usage_context;
} symbol_info_t;

// Symbol statistics structure
typedef struct {
    size_t total_symbols;
    size_t math_symbols;
    size_t currency_symbols;
    size_t arrow_symbols;
    size_t geometric_symbols;
    size_t miscellaneous_symbols;
    size_t dingbats;
    size_t braille_patterns;
    size_t musical_symbols;
    size_t ancient_symbols;
    size_t miscellaneous_count;
    size_t dingbat_count;
    size_t geometric_count;
    size_t pictographic_count;
    size_t mathematical_count;
    size_t currency_count;
    size_t arrow_count;
    size_t braille_count;
} symbol_stats_t;

#ifdef __cplusplus
}
#endif

#endif /* TYPES_SYMBOL_H */
