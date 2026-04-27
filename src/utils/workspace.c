#include "internal/workspace.h"
#include <stdlib.h>

#include <pthread.h>

static pthread_key_t g_workspace_key;
static pthread_once_t g_workspace_key_once = PTHREAD_ONCE_INIT;

static void workspace_destructor(void *ptr) {
    if (ptr) {
        decoder_workspace_t *ws = (decoder_workspace_t *)ptr;
        decoder_workspace_cleanup(ws);
        free(ws);
    }
}

static void make_workspace_key(void) {
    pthread_key_create(&g_workspace_key, workspace_destructor);
}

decoder_workspace_t *decoder_thread_workspace(void) {
    pthread_once(&g_workspace_key_once, make_workspace_key);
    decoder_workspace_t *ws = (decoder_workspace_t *)pthread_getspecific(g_workspace_key);
    if (!ws) {
        ws = calloc(1, sizeof(decoder_workspace_t));
        pthread_setspecific(g_workspace_key, ws);
    }
    return ws;
}

static bool _ensure_buffer(uint32_t **buffer, size_t *capacity, size_t required) {
    if (required == 0) required = 1;
    if (*capacity >= required) return true;

    size_t new_capacity = (*capacity > 0) ? *capacity : 256;
    while (new_capacity < required) {
        if (new_capacity > (SIZE_MAX / 2)) {
            new_capacity = required;
            break;
        }
        new_capacity *= 2;
    }

    uint32_t *new_buffer = (uint32_t *)realloc(*buffer, new_capacity * sizeof(uint32_t));
    if (!new_buffer) return false;

    *buffer = new_buffer;
    *capacity = new_capacity;
    return true;
}

bool decoder_workspace_ensure_decode(decoder_workspace_t *ws, size_t required) {
    if (!ws) return false;
    return _ensure_buffer(&ws->decode_buf, &ws->decode_cap, required);
}

bool decoder_workspace_ensure_process(decoder_workspace_t *ws, size_t required) {
    if (!ws) return false;
    return _ensure_buffer(&ws->process_buf, &ws->process_cap, required);
}

bool decoder_workspace_ensure_scratch(decoder_workspace_t *ws, size_t required) {
    if (!ws) return false;
    return _ensure_buffer(&ws->scratch_buf, &ws->scratch_cap, required);
}

void decoder_workspace_cleanup(decoder_workspace_t *ws) {
    if (!ws) return;
    free(ws->decode_buf);
    free(ws->process_buf);
    free(ws->scratch_buf);
    ws->decode_buf = NULL;
    ws->process_buf = NULL;
    ws->scratch_buf = NULL;
    ws->decode_cap = 0;
    ws->process_cap = 0;
    ws->scratch_cap = 0;
}

void decoder_thread_workspace_cleanup(void) {
    // With pthread_key destructors, this function is mostly obsolete for manual calls,
    // but we can proactively clean the current thread's workspace if requested.
    pthread_once(&g_workspace_key_once, make_workspace_key);
    decoder_workspace_t *ws = (decoder_workspace_t *)pthread_getspecific(g_workspace_key);
    if (ws) {
        decoder_workspace_cleanup(ws);
        free(ws);
        pthread_setspecific(g_workspace_key, NULL);
    }
}
