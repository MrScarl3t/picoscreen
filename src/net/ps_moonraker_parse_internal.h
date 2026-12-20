/*
 * Purpose: Shares response JSON and case-insensitive substring helpers.
 * Ownership: Borrows JSON and text supplied by callers.
 * Threading: Single caller thread; no shared state.
 * Lifetime: Returned JSON values follow the document lifetime.
 * Related: net/ps_moonraker_parse.c, net/ps_moonraker_capabilities.c.
 */
#ifndef PS_MOONRAKER_PARSE_INTERNAL_H
#define PS_MOONRAKER_PARSE_INTERNAL_H

#include "net/ps_json.h"
#include <string.h>

#include "net/ps_moonraker.h"

ps_err_t ps_parse_server_result(yyjson_val *result, ps_server_info *server);
ps_err_t ps_parse_printer_result(yyjson_val *result, ps_server_info *server,
                                 ps_printer_id *printer);
ps_err_t ps_parse_objects_result(yyjson_val *result, ps_capabilities *capabilities);

static inline yyjson_val *result_object(ps_json_doc *document) {
    yyjson_val *result;
    if (!yyjson_is_obj(document->root)) {
        return NULL;
    }
    result = yyjson_obj_get(document->root, "result");
    return yyjson_is_obj(result) ? result : NULL;
}

static inline bool contains_ci(const char *text, const char *needle) {
    size_t length = strlen(text);
    size_t needle_length = strlen(needle);
    size_t index;
    for (index = 0; index + needle_length <= length; index++) {
        size_t offset;
        for (offset = 0; offset < needle_length; offset++) {
            char left = text[index + offset];
            char right = needle[offset];
            if (left >= 'A' && left <= 'Z') {
                left = (char)(left - 'A' + 'a');
            }
            if (right >= 'A' && right <= 'Z') {
                right = (char)(right - 'A' + 'a');
            }
            if (left != right) {
                break;
            }
        }
        if (offset == needle_length) {
            return true;
        }
    }
    return false;
}

#endif /* PS_MOONRAKER_PARSE_INTERNAL_H */
