/*
 * Purpose: Shares bounded JSON access helpers for file and job parsers.
 * Ownership: Borrows JSON and copies strings into caller-provided buffers.
 * Threading: Single caller thread; no shared state.
 * Lifetime: Returned JSON values follow the document lifetime.
 * Related: net/ps_files_parse.c, net/ps_files_parse_jobs.c.
 */
#ifndef PS_FILES_PARSE_INTERNAL_H
#define PS_FILES_PARSE_INTERNAL_H

#include "net/ps_json.h"
#include <math.h>
#include <string.h>

static inline yyjson_val *result_value(ps_json_doc *document) {
    if (!yyjson_is_obj(document->root)) {
        return NULL;
    }
    if (yyjson_obj_get(document->root, "error") != NULL) {
        return NULL;
    }
    return yyjson_obj_get(document->root, "result");
}

static inline void copy_text(char *out, size_t capacity, const char *text) {
    size_t length;
    if (out == NULL || capacity == 0) {
        return;
    }
    out[0] = '\0';
    if (text == NULL) {
        return;
    }
    length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(out, text, length);
    out[length] = '\0';
}

static inline const char *text_value(yyjson_val *object, const char *key) {
    yyjson_val *value = yyjson_obj_get(object, key);
    return yyjson_is_str(value) ? yyjson_get_str(value) : NULL;
}

static inline double finite_number(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = yyjson_obj_get(object, key);
    double number;
    if (!yyjson_is_num(value)) {
        return fallback;
    }
    number = yyjson_get_num(value);
    return isfinite(number) ? number : fallback;
}

static inline uint64_t number_u64(yyjson_val *object, const char *key, uint64_t fallback) {
    double number = finite_number(object, key, (double)fallback);
    if (number < 0.0) {
        return fallback;
    }
    if (number > 9.0e18) {
        return 9000000000000000000ull;
    }
    return (uint64_t)number;
}

static inline int64_t number_i64(yyjson_val *object, const char *key, int64_t fallback) {
    double number = finite_number(object, key, (double)fallback);
    if (number > 9.0e18) {
        return 9000000000000000000ll;
    }
    if (number < -9.0e18) {
        return -9000000000000000000ll;
    }
    return (int64_t)number;
}

static inline uint32_t number_u32(yyjson_val *object, const char *key, uint32_t fallback) {
    double number = finite_number(object, key, (double)fallback);
    if (number < 0.0) {
        return fallback;
    }
    if (number > 4294967295.0) {
        return UINT32_MAX;
    }
    return (uint32_t)number;
}

static inline const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash == NULL ? path : slash + 1;
}

#endif /* PS_FILES_PARSE_INTERNAL_H */
