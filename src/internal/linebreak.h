/**
 * Unicode Line Breaking Algorithm API
 * Implements UAX #14 - Unicode Line Breaking Algorithm
 */

#ifndef LINE_BREAK_H
#define LINE_BREAK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// Line Break Property Values (UAX #14)
// Based on Unicode 17.0 Line Breaking Properties
// =============================================================================

typedef enum {
    LB_XX = 0,    // Unknown
    LB_OP = 1,    // Opening Punctuation
    LB_CL = 2,    // Closing Punctuation
    LB_CP = 3,    // Closing Parenthesis
    LB_QU = 4,    // Quotation
    LB_GL = 5,    // Glue
    LB_NS = 6,    // Nonstarter
    LB_EX = 7,    // Exclamation/Interrogation
    LB_SY = 8,    // Symbols Allowing Break After
    LB_IS = 9,    // Infix Separator
    LB_PR = 10,   // Prefix
    LB_PO = 11,   // Postfix
    LB_NU = 12,   // Numeric
    LB_AL = 13,   // Alphabetic
    LB_HL = 14,   // Hebrew Letter
    LB_ID = 15,   // Ideographic
    LB_IN = 16,   // Inseparable
    LB_HY = 17,   // Hyphen
    LB_BA = 18,   // Break After
    LB_BB = 19,   // Break Before
    LB_B2 = 20,   // Break Opportunity Before and After
    LB_ZW = 21,   // Zero Width Space
    LB_CM = 22,   // Combining Mark
    LB_WJ = 23,   // Word Joiner
    LB_H2 = 24,   // Hangul LV Syllable
    LB_H3 = 25,   // Hangul LVT Syllable
    LB_JL = 26,   // Hangul L Jamo
    LB_JV = 27,   // Hangul V Jamo
    LB_JT = 28,   // Hangul T Jamo
    LB_RI = 29,   // Regional Indicator
    LB_EB = 30,   // Emoji Base
    LB_EM = 31,   // Emoji Modifier
    LB_ZWJ = 32,  // Zero Width Joiner
    LB_CB = 33,   // Contingent Break
    LB_AI = 34,   // Ambiguous (Alphabetic or Ideographic)
    LB_BK = 35,   // Mandatory Break
    LB_CR = 36,   // Carriage Return
    LB_LF = 37,   // Line Feed
    LB_NL = 38,   // Next Line
    LB_SA = 39,   // Complex Context (South East Asian)
    LB_SG = 40,   // Surrogate
    LB_SP = 41,   // Space
    LB_CJ = 42    // Conditional Japanese Starter
} line_break_property_t;

// Line break action types
typedef enum {
    LB_ACTION_DIRECT_BREAK = 0,          // Direct break opportunity
    LB_ACTION_INDIRECT_BREAK = 1,        // Indirect break opportunity
    LB_ACTION_COMBINING_INDIRECT = 2,    // Combining mark indirect break
    LB_ACTION_COMBINING_PROHIBITED = 3,  // Combining mark prohibited break
    LB_ACTION_PROHIBITED = 4,            // Prohibited break
    LB_ACTION_EXPLICIT = 5               // Explicit break (BK, CR, LF, NL)
} line_break_action_t;

// Line break options
typedef struct {
    bool use_cjk_rules;     // Apply CJK-specific line breaking rules
    bool use_strict_rules;  // Use strict line breaking rules
    bool break_on_spaces;   // Allow break after spaces
    bool break_on_hyphens;  // Allow break after hyphens
    int max_line_width;     // Maximum line width (-1 for unlimited)
} line_break_options_t;

// =============================================================================
// API Functions
// =============================================================================

// Get line break property for a codepoint
line_break_property_t get_line_break_property(uint32_t cp);

// Check if there can be a line break between two characters
line_break_action_t get_line_break_action(line_break_property_t before,
                                          line_break_property_t after);

// Find all possible line break positions in text
int find_line_breaks(const uint32_t *text, size_t len, size_t *break_positions, size_t max_breaks,
                     const line_break_options_t *options);

// Find next line break position
int next_line_break(const uint32_t *text, size_t len, size_t start_pos,
                    const line_break_options_t *options);

// Check if break is allowed at position
bool is_line_break_allowed(const uint32_t *text, size_t len, size_t pos,
                           const line_break_options_t *options);

// Get default options
line_break_options_t get_default_line_break_options(void);

// =============================================================================
// Error Codes
// =============================================================================

#define LINE_BREAK_OK 0
#define LINE_BREAK_INVALID_INPUT -1
#define LINE_BREAK_BUFFER_OVERFLOW -2

// =============================================================================
// Line Break Action Table (hand-maintained rule table)
// =============================================================================

// Line break action table entries
typedef struct {
    line_break_property_t prop1;
    line_break_property_t prop2;
    line_break_action_t action;
} linebreak_action_entry_t;

extern const linebreak_action_entry_t linebreak_action_table[];
extern const size_t linebreak_action_table_count;

#ifdef __cplusplus
}
#endif

#endif /* LINE_BREAK_H */
