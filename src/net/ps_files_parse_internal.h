/*
 * Purpose: Shares bounded JSON access helpers for file and job parsers.
 * Ownership: Borrows JSON and copies strings into caller-provided buffers.
 * Threading: Single caller thread; no shared state.
 * Lifetime: Returned JSON values follow the document lifetime.
 * Related: net/ps_files_parse.c, net/ps_files_parse_jobs.c.
 */
#ifndef PS_FILES_PARSE_INTERNAL_H
#define PS_FILES_PARSE_INTERNAL_H

#include "core/ps_str.h"
#include "net/ps_json_access.h"
#include <float.h>
#include <math.h>
#include <string.h>

static inline double finite_number(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value;
    double number;
    if (!yyjson_is_obj(object)) {
        return fallback;
    }
    value = yyjson_obj_get(object, key);
    if (!yyjson_is_num(value)) {
        return fallback;
    }
    number = yyjson_get_num(value);
    return isfinite(number) ? number : fallback;
}

static inline float finite_float(yyjson_val *object, const char *key, float fallback) {
    double number = finite_number(object, key, (double)fallback);
    if (number > (double)FLT_MAX) {
        return FLT_MAX;
    }
    if (number < -(double)FLT_MAX) {
        return -FLT_MAX;
    }
    return (float)number;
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
