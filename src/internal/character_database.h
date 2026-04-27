/**
 * UAX #44 character database helpers used by higher-level modules.
 *
 * This is the logic layer over the generated lookup tables under `generated/lut/`.
 * Public APIs should generally go through the wrappers in `src/core/`.
 */

#ifndef CHARACTER_DATABASE_H
#define CHARACTER_DATABASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "types_internal.h"
// types included via types.h
#include "decoder.h"

bool is_surrogate(uint32_t cp);
bool is_private_use(uint32_t cp);
bool is_noncharacter(uint32_t cp);

/*
 * Returns the internal UnicodeData.txt General_Category enum (`CATEGORY_*`),
 * not the public `decoder_category_t` exposed by the stable API.
 */
general_category_t get_general_category(uint32_t codepoint);

bool is_letter(uint32_t cp);
bool is_number(uint32_t cp);
bool is_punctuation(uint32_t cp);
bool is_control(uint32_t cp);
bool is_format(uint32_t cp);
bool is_whitespace(uint32_t cp);
bool is_alphabetic(uint32_t cp);

double get_numeric_value(uint32_t cp);
int get_digit_value(uint32_t cp);
int get_name(uint32_t cp, char *buf, size_t cap);
uint32_t from_name(const char *name);
const char *get_age(uint32_t cp);
decoder_script_t get_script(uint32_t codepoint);
const char *get_block_name(uint32_t cp);

/*
 * Internal block indices are 1-based so that 0 remains reserved for
 * `DECODER_BLOCK_NO_BLOCK` across the public API surface.
 */
int get_block_range(uint16_t block_index, uint32_t *start, uint32_t *end);
uint16_t get_block_index(uint32_t cp);
bool is_in_version(uint32_t cp, int major, int minor);

decoder_indic_syllabic_category_t get_indic_syllabic_category(uint32_t cp);
decoder_indic_positional_category_t get_indic_positional_category(uint32_t cp);
const char *get_indic_syllabic_category_name(decoder_indic_syllabic_category_t category);
const char *get_indic_positional_category_name(decoder_indic_positional_category_t category);

#endif /* CHARACTER_DATABASE_H */
