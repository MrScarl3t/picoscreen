#include "net/ps_json.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct ps_json_arena {
    uint8_t *memory;
    size_t capacity;
    size_t used;
} ps_json_arena;

static size_t align_size(size_t size) {
    if (size > (size_t)-1 - 15u) {
        return (size_t)-1;
    }
    return (size + 15u) & ~(size_t)15u;
}

static void *arena_malloc(void *context, size_t size) {
    ps_json_arena *arena = (ps_json_arena *)context;
    size_t aligned;
    void *result;
    if (size == 0) {
        return NULL;
    }
    aligned = align_size(size);
    if (aligned == (size_t)-1 || arena->used > arena->capacity ||
        aligned > arena->capacity - arena->used) {
        return NULL;
    }
    result = arena->memory + arena->used;
    arena->used += aligned;
    return result;
}

static void arena_free(void *context, void *pointer) {
    (void)context;
    (void)pointer;
}

static void *arena_realloc(void *context, void *pointer, size_t old_size, size_t size) {
    ps_json_arena *arena = (ps_json_arena *)context;
    size_t aligned = align_size(size);
    size_t old_aligned = align_size(old_size);
    uint8_t *bytes = (uint8_t *)pointer;
    uint8_t *end;
    if (size == 0)
        return NULL;
    if (pointer == NULL) {
        return arena_malloc(context, size);
    }
    if (aligned == (size_t)-1 || old_aligned == (size_t)-1 || arena->used > arena->capacity) {
        return NULL;
    }
    end = arena->memory + arena->used;
    if (old_aligned <= arena->used && bytes + old_aligned == end &&
        aligned <= arena->capacity - (arena->used - old_aligned)) {
        arena->used = arena->used - old_aligned + aligned;
        return pointer;
    }
    if (aligned > arena->capacity - arena->used) {
        return NULL;
    }
    memcpy(arena->memory + arena->used, pointer, old_size < size ? old_size : size);
    pointer = arena->memory + arena->used;
    arena->used += aligned;
    return pointer;
}

static ps_err_t parse(char *text, size_t length, void *arena_memory, size_t arena_capacity,
                      ps_json_doc *document, bool inplace) {
    yyjson_alc allocator;
    yyjson_read_err error;
    ps_json_arena arena;
    char *copy;
    size_t padded;
    uintptr_t base;
    uintptr_t aligned;
    size_t adjustment;
    if (text == NULL || arena_memory == NULL || document == NULL || arena_capacity == 0 ||
        length > (size_t)-1 - YYJSON_PADDING_SIZE) {
        return PS_ERR_INVALID;
    }
    memset(document, 0, sizeof(*document));
    base = (uintptr_t)arena_memory;
    aligned = (base + 15u) & ~(uintptr_t)15u;
    adjustment = (size_t)(aligned - base);
    if (adjustment >= arena_capacity) {
        return PS_ERR_NOMEM;
    }
    arena.memory = (uint8_t *)aligned;
    arena.capacity = arena_capacity - adjustment;
    arena.used = 0;
    allocator.malloc = arena_malloc;
    allocator.realloc = arena_realloc;
    allocator.free = arena_free;
    allocator.ctx = &arena;
    padded = length + YYJSON_PADDING_SIZE;
    copy = inplace ? text : (char *)arena_malloc(&arena, padded);
    if (copy == NULL) {
        return PS_ERR_NOMEM;
    }
    if (!inplace)
        memcpy(copy, text, length);
    memset(copy + length, 0, YYJSON_PADDING_SIZE);
    document->doc = yyjson_read_opts(copy, length, YYJSON_READ_INSITU, &allocator, &error);
    if (document->doc == NULL) {
        return error.code == YYJSON_READ_ERROR_MEMORY_ALLOCATION ? PS_ERR_NOMEM : PS_ERR_PROTOCOL;
    }
    document->root = yyjson_doc_get_root(document->doc);
    if (document->root == NULL) {
        ps_json_release(document);
        return PS_ERR_PROTOCOL;
    }
    return PS_OK;
}

ps_err_t ps_json_parse(char *text, size_t length, void *arena, size_t capacity,
                       ps_json_doc *document) {
    return parse(text, length, arena, capacity, document, false);
}

ps_err_t ps_json_parse_inplace(char *text, size_t length, void *arena, size_t capacity,
                               ps_json_doc *document) {
    return parse(text, length, arena, capacity, document, true);
}

ps_err_t ps_json_parse_temporary(char *text, size_t length, ps_json_doc *document) {
    void *arena = malloc(PS_JSON_ARENA_BYTES);
    if (!arena)
        return PS_ERR_NOMEM;
    ps_err_t result = ps_json_parse(text, length, arena, PS_JSON_ARENA_BYTES, document);
    if (result != PS_OK)
        free(arena);
    else
        document->owned_arena = arena;
    return result;
}

void ps_json_release(ps_json_doc *document) {
    if (document != NULL) {
        if (document->doc != NULL) {
            yyjson_doc_free(document->doc);
        }
        free(document->owned_arena);
        document->owned_arena = NULL;
        document->doc = NULL;
        document->root = NULL;
    }
}
