/**
 * Internal UAX #24 script helpers.
 */

#ifndef UAX24_SCRIPTS_H
#define UAX24_SCRIPTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "decoder.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SCRIPTS_SUCCESS = 0,
    SCRIPTS_ERROR = -1,
    SCRIPTS_ERROR_INVALID_PARAM = -2,
    SCRIPTS_ERROR_MEMORY = -3,
    SCRIPTS_ERROR_NOT_FOUND = -4
} scripts_result_t;

typedef struct {
    uint32_t codepoint;
    decoder_script_t script;
    const char *script_name;
    const char *description;
    bool is_historical;
    bool is_alphabetic;
    bool is_bidirectional;
    bool is_right_to_left;
    bool has_joining_behavior;
    bool is_syllabic;
    bool has_case_mapping;
} script_info_t;

typedef struct {
    decoder_script_t *scripts;
    size_t count;
    size_t capacity;
} script_extensions_t;

typedef struct {
    uint32_t codepoint;
    decoder_script_t scripts[8];
    size_t count;
} script_extension_entry_t;

typedef struct {
    decoder_script_t script;
    size_t start;
    size_t end;
    bool is_common;
    bool is_inherited;
} script_run_t;

typedef struct {
    script_run_t *runs;
    size_t count;
    size_t capacity;
} script_runs_t;

typedef struct {
    size_t total_chars;
    bool is_mixed_script;
    decoder_script_t dominant_script;
    size_t script_diversity;
    size_t script_counts[256];
} script_statistics_t;

extern const char *script_names[];
extern const size_t script_names_count;
extern const char *script_descriptions[];
extern const size_t script_descriptions_count;
extern const script_extension_entry_t script_extensions_data[];
extern const size_t script_extensions_data_count;

decoder_script_t get_script(uint32_t cp);
script_info_t get_script_info(uint32_t cp);
const char *get_script_name(decoder_script_t script);
const char *get_script_description(decoder_script_t script);

bool is_valid_script(decoder_script_t script);
bool is_implicit_script(decoder_script_t script);

decoder_script_family_t get_script_family(decoder_script_t script);
const char *get_script_family_name(decoder_script_family_t family);

bool is_latin_character(uint32_t cp);
bool is_cyrillic_character(uint32_t cp);
bool is_greek_character(uint32_t cp);
bool is_arabic_character(uint32_t cp);
bool is_hebrew_character(uint32_t cp);
bool is_devanagari_character(uint32_t cp);
bool is_thai_character(uint32_t cp);
bool is_cjk_character(uint32_t cp);
bool is_hangul_character(uint32_t cp);
bool is_hiragana_character(uint32_t cp);
bool is_katakana_character(uint32_t cp);

script_extensions_t *get_script_extensions(uint32_t cp);
void script_extensions_free(script_extensions_t *extensions);

script_runs_t *detect_script_runs(const uint32_t *text, size_t length);
void script_runs_free(script_runs_t *runs);
script_run_t *script_runs_get(script_runs_t *runs, size_t index);

bool is_script_mixed(const uint32_t *text, size_t length);
bool is_mixed_script(const uint32_t *text, size_t len);
decoder_script_t get_primary_script(const uint32_t *text, size_t length);
size_t count_scripts(const uint32_t *text, size_t length);

scripts_result_t detect_scripts_ascii(const uint8_t *input, size_t length, uint8_t *output);
scripts_result_t count_scripts_bulk(const uint32_t *input, size_t length, size_t *script_counts);
scripts_result_t count_scripts_ascii(const uint8_t *input, size_t length, size_t *script_counts);
scripts_result_t calculate_script_statistics_bulk(const uint32_t *input, size_t length,
                                                  script_statistics_t *stats);
scripts_result_t calculate_script_statistics_ascii(const uint8_t *input, size_t length,
                                                   script_statistics_t *stats);
scripts_result_t classify_scripts_bulk(const uint32_t *input, size_t length, uint8_t *output);
scripts_result_t lookup_scripts_bulk(const uint32_t *input, size_t length, uint8_t *output);
scripts_result_t lookup_scripts_ascii(const uint8_t *input, size_t length, uint8_t *output);

void detect_scripts_bulk(const uint32_t *input, size_t length, uint8_t *output);
bool is_script_mixed_bulk(const uint32_t *input, size_t length);
bool is_script_mixed_ascii(const uint8_t *input, size_t length);
size_t detect_script_runs_bulk(const uint32_t *input, size_t length, script_run_t *runs,
                               size_t max_runs);
size_t detect_script_runs_ascii(const uint8_t *input, size_t length, script_run_t *runs,
                                size_t max_runs);

#ifdef __cplusplus
}
#endif

#endif /* UAX24_SCRIPTS_H */
