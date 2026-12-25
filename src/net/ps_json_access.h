/* Purpose: Common readers for borrowed JSON objects and result envelopes. */
/* Ownership: Returned values are borrowed from the supplied document. */
/* Threading: Reentrant when callers use independent documents. */
/* Lifetime: Values remain valid until the owning JSON document is released. */
/* Related: net/ps_json.h and domain response parsers. */
#ifndef PS_JSON_ACCESS_H
#define PS_JSON_ACCESS_H

#include "net/ps_json.h"
#include <string.h>

static inline yyjson_val *object_at(yyjson_val *parent, const char *key) {
    yyjson_val *value = parent == NULL ? NULL : yyjson_obj_get(parent, key);
    return yyjson_is_obj(value) ? value : NULL;
}

static inline double number_at(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    return yyjson_is_num(value) ? yyjson_get_num(value) : fallback;
}

static inline yyjson_val *first_prefixed(yyjson_val *parent, const char *prefix) {
    size_t prefix_length = strlen(prefix);
    yyjson_obj_iter iterator;
    yyjson_val *key;
    if (!yyjson_is_obj(parent)) {
        return NULL;
    }
    iterator = yyjson_obj_iter_with(parent);
    while ((key = yyjson_obj_iter_next(&iterator)) != NULL) {
        const char *name = yyjson_get_str(key);
        if (name != NULL && strncmp(name, prefix, prefix_length) == 0) {
            return yyjson_obj_iter_get_val(key);
        }
    }
    return NULL;
}

/* JSON-RPC error is absent or explicit null on success; any other value fails. */
static inline bool jsonrpc_envelope_ok(yyjson_val *root) {
    yyjson_val *error;
    if (!yyjson_is_obj(root)) {
        return false;
    }
    error = yyjson_obj_get(root, "error");
    return error == NULL || yyjson_is_null(error);
}

static inline yyjson_val *jsonrpc_result(yyjson_val *root) {
    if (!jsonrpc_envelope_ok(root)) {
        return NULL;
    }
    return yyjson_obj_get(root, "result");
}

static inline yyjson_val *result_value(ps_json_doc *document) {
    if (document == NULL) {
        return NULL;
    }
    return jsonrpc_result(document->root);
}

static inline const char *text_value(yyjson_val *object, const char *key) {
    yyjson_val *value;
    if (!yyjson_is_obj(object) || key == NULL) {
        return NULL;
    }
    value = yyjson_obj_get(object, key);
    return yyjson_is_str(value) ? yyjson_get_str(value) : NULL;
}

#endif
