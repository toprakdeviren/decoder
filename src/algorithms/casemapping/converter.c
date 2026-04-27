/**
 * @file converter.c
 * @brief Small internal case-converter object helpers.
 *
 * This file is a thin utility layer around `case_converter_t`. The converter
 * object is not the main public API surface; it exists so older internal call
 * sites can bundle mode/locale settings into one small heap-allocated object.
 */
#include "utils.h"

/**
 * @brief Allocate a converter with default settings.
 */
case_converter_t *case_converter_init(void) {
    case_converter_t *converter = calloc(1, sizeof(case_converter_t));
    if (!converter)
        return NULL;

    converter->mode = CASE_SIMPLE;
    converter->locale = CASE_LOCALE_DEFAULT;
    converter->full_case_folding = false;

    return converter;
}

/**
 * @brief Allocate a converter preconfigured for one locale.
 */
case_converter_t *case_converter_init_locale(case_locale_t locale) {
    case_converter_t *converter = case_converter_init();
    if (!converter)
        return NULL;

    converter->locale = locale;
    return converter;
}

/**
 * @brief Destroy a converter allocated by case_converter_init*().
 */
static CASEMAP_MAYBE_UNUSED void case_converter_destroy(case_converter_t *converter) {
    if (converter) {
        free(converter);
    }
}

/**
 * @brief Update the converter mode.
 */
static CASEMAP_MAYBE_UNUSED int case_converter_set_mode(case_converter_t *converter,
                                                        case_mode_t mode) {
    if (!converter)
        return INVALID_INPUT;
    converter->mode = mode;
    return OK;
}

/**
 * @brief Update the converter locale.
 */
static CASEMAP_MAYBE_UNUSED int case_converter_set_locale(case_converter_t *converter,
                                                          case_locale_t locale) {
    if (!converter)
        return INVALID_INPUT;
    converter->locale = locale;
    return OK;
}
