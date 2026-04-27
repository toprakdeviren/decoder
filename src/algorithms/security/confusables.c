/**
 * @file confusables.c
 * @brief Legacy confusable and compatibility views backed by LUT data.
 */

#include "security_internal.h"

const skeleton_mapping_t skeleton_mappings[] = {
    {0x0000, 0x0000, 0}
};

const confusable_mapping_t confusables[] = {
    {0, 0, 0}
};

static SECURITY_MAYBE_UNUSED size_t get_confusable_count(void) {
    return confusable_entries_count;
}

static decoder_confusable_type_t decode_confusable_mapping_type(uint8_t mapping_type) {
    switch (mapping_type) {
        case CONFUSABLE_TYPE_MA:
        case CONFUSABLE_TYPE_SA:
        case CONFUSABLE_TYPE_SL:
            return DECODER_CONFUSABLE_SINGLE_SCRIPT;
        default:
            return DECODER_CONFUSABLE_NONE;
    }
}

const confusable_mapping_t *find_confusable_mapping(uint32_t source) {
    const confusable_entry_t *entry = lookup_confusable(source);
    static SECURITY_THREAD_LOCAL confusable_mapping_t legacy_mapping;

    if (!entry) {
        return NULL;
    }

    legacy_mapping.source = entry->source;
    legacy_mapping.target = entry->target;
    legacy_mapping.type = decode_confusable_mapping_type(entry->mapping_type);
    legacy_mapping.description = NULL;
    return &legacy_mapping;
}

size_t get_confusable_mappings(uint32_t cp, confusable_mapping_t *mappings, size_t max_count) {
    if (!mappings || max_count == 0) {
        return 0;
    }

    const confusable_entry_t *entry = lookup_confusable(cp);
    if (!entry) {
        return 0;
    }

    mappings[0].source = entry->source;
    mappings[0].target = entry->target;
    mappings[0].type = decode_confusable_mapping_type(entry->mapping_type);
    mappings[0].description = NULL;
    return 1;
}
