/**
 * @file skeleton.c
 * @brief Skeleton mapping and skeleton-based confusable comparison.
 */

#include "security_internal.h"

static SECURITY_MAYBE_UNUSED size_t get_skeleton_mapping_count(void) {
    return confusable_entries_count;
}

int skeleton(const uint32_t *input, size_t input_len, uint32_t *output, size_t output_cap,
             size_t *output_len) {
    if (!input || !output || !output_len) {
        return DECODER_ERROR_INVALID_INPUT;
    }

    *output_len = 0;

    uint32_t stack_buf[256];
    uint32_t *normalized;
    bool heap_allocated = false;

    if (input_len <= 256) {
        normalized = stack_buf;
    } else {
        normalized = malloc(input_len * sizeof(uint32_t));
        if (!normalized) {
            return -1;
        }
        heap_allocated = true;
    }

    memcpy(normalized, input, input_len * sizeof(uint32_t));
    size_t normalized_len = input_len;
    int status = DECODER_SUCCESS;

    for (size_t i = 0; i < normalized_len; i++) {
        uint32_t tmptarget[16];
        size_t mapped = get_skeleton_mapping(normalized[i], tmptarget, 16);
        for (size_t j = 0; j < mapped; j++) {
            if (*output_len >= output_cap) {
                status = DECODER_ERROR_BUFFER_TOO_SMALL;
                break;
            }
            output[(*output_len)++] = tmptarget[j];
        }
        if (status != DECODER_SUCCESS) {
            break;
        }
    }

    if (heap_allocated) {
        free(normalized);
    }
    return status;
}

bool skeletons_are_identical(const uint32_t *text1, size_t len1, const uint32_t *text2,
                             size_t len2) {
    if (!text1 || !text2) {
        return false;
    }

    uint32_t *skeleton1 = malloc(len1 * 18 * sizeof(uint32_t));
    uint32_t *skeleton2 = malloc(len2 * 18 * sizeof(uint32_t));

    if (!skeleton1 || !skeleton2) {
        free(skeleton1);
        free(skeleton2);
        return false;
    }

    size_t skel1_len;
    size_t skel2_len;
    int result1 = skeleton(text1, len1, skeleton1, len1 * 18, &skel1_len);
    int result2 = skeleton(text2, len2, skeleton2, len2 * 18, &skel2_len);

    bool identical = false;
    if (result1 == 0 && result2 == 0 && skel1_len == skel2_len) {
        identical = (memcmp(skeleton1, skeleton2, skel1_len * sizeof(uint32_t)) == 0);
    }

    free(skeleton1);
    free(skeleton2);
    return identical;
}

bool are_confusable_with_skeleton(const uint32_t *text1, size_t len1, const uint32_t *text2,
                                  size_t len2) {
    return skeletons_are_identical(text1, len1, text2, len2);
}

static SECURITY_MAYBE_UNUSED bool are_confusable(const uint32_t *text1, size_t len1,
                                                 const uint32_t *text2, size_t len2) {
    if (!text1 || !text2 || len1 != len2) {
        return false;
    }

    for (size_t i = 0; i < len1; i++) {
        const confusable_entry_t *mapping1 = lookup_confusable(text1[i]);
        const confusable_entry_t *mapping2 = lookup_confusable(text2[i]);

        if (mapping1 && mapping1->target == text2[i]) {
            return true;
        }
        if (mapping2 && mapping2->target == text1[i]) {
            return true;
        }
    }

    return false;
}

const skeleton_mapping_t *find_skeleton_mapping(uint32_t source) {
    (void)source;
    return NULL;
}

uint32_t get_skeleton_character(uint32_t source) {
    const confusable_entry_t *entry = lookup_confusable(source);
    if (entry) {
        if (entry->pool_length > 0) {
            return confusable_prototype_pool[entry->pool_offset];
        }
        return entry->target;
    }

    return source;
}

size_t get_skeleton_mapping(uint32_t source, uint32_t *target, size_t cap) {
    const confusable_entry_t *entry = lookup_confusable(source);
    if (entry) {
        if (entry->pool_length > 0) {
            size_t count = entry->pool_length;
            if (count > cap) {
                return 0;
            }
            for (size_t i = 0; i < count; i++) {
                target[i] = confusable_prototype_pool[entry->pool_offset + i];
            }
            return count;
        }

        if (cap > 0) {
            target[0] = entry->target;
            return 1;
        }
        return 0;
    }

    if (cap > 0) {
        target[0] = source;
        return 1;
    }

    return 0;
}

bool has_skeleton_mapping(uint32_t source) {
    return lookup_confusable(source) != NULL;
}
