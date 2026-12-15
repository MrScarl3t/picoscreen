/*
 * Purpose: Fetches and parses bounded Spoolman status and active spool ids.
 * Ownership: Caller owns fetcher and models; this module retains nothing.
 * Threading: Blocking poll-deadline calls; one fetcher per owner thread.
 * Lifetime: Stack arena parsing; all strings copied before release.
 * Related: net/ps_spools_net.h, core/ps_spools.c, net/ps_json.h.
 */
#include "net/ps_spools_net.h"

#include <string.h>

#include "net/ps_json.h"

static yyjson_val *result_value(ps_json_doc *document) {
    if (!yyjson_is_obj(document->root) || yyjson_obj_get(document->root, "error") != NULL) {
        return NULL;
    }
    return yyjson_obj_get(document->root, "result");
}

static void copy_text(char *out, size_t capacity, const char *text) {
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

static yyjson_val *child(yyjson_val *object, const char *key) {
    yyjson_val *value;
    if (!yyjson_is_obj(object)) {
        return NULL;
    }
    value = yyjson_obj_get(object, key);
    if (value == NULL && yyjson_obj_get(object, "filament") != NULL) {
        value = yyjson_obj_get(yyjson_obj_get(object, "filament"), key);
    }
    return value;
}

static const char *child_text(yyjson_val *object, const char *key) {
    yyjson_val *value = child(object, key);
    return yyjson_is_str(value) ? yyjson_get_str(value) : NULL;
}

static double child_number(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = child(object, key);
    return yyjson_is_num(value) ? yyjson_get_num(value) : fallback;
}

static uint32_t number_u32(yyjson_val *object, const char *key, uint32_t fallback) {
    double number = child_number(object, key, (double)fallback);
    if (number < 0.0) {
        return fallback;
    }
    return number > 4294967295.0 ? 4294967295u : (uint32_t)number;
}

static float percent_value(yyjson_val *object, const char *key) {
    double number = child_number(object, key, -1.0);
    return number >= 0.0 && number <= 100.0 ? (float)number : -1.0f;
}

static bool parse_spool(yyjson_val *item, ps_spool *spool) {
    uint32_t id;
    const char *name;
    const char *material;
    const char *color;
    if (!yyjson_is_obj(item)) {
        return false;
    }
    id = number_u32(item, "id", number_u32(item, "spool_id", 0));
    if (id == 0) {
        return false;
    }
    spool->id = id;
    name = child_text(item, "name");
    material = child_text(item, "material");
    color = child_text(item, "color_hex");
    if (color == NULL) {
        color = child_text(item, "color");
    }
    copy_text(spool->name, sizeof(spool->name), name);
    copy_text(spool->material, sizeof(spool->material), material);
    spool->color_rgb = ps_spool_color_parse(color);
    spool->remaining_g = (float)child_number(item, "remaining_weight", 0.0);
    spool->remaining_pct = percent_value(item, "remaining_pct");
    return true;
}

static void parse_lane(yyjson_val *item, ps_tool_lane *lane, uint8_t fallback_index) {
    const char *material;
    const char *color;
    if (!yyjson_is_obj(item)) {
        return;
    }
    lane->present = true;
    lane->index = (uint8_t)number_u32(item, "index", number_u32(item, "lane", fallback_index));
    lane->spool_id = (int32_t)number_u32(item, "spool_id", 0);
    material = child_text(item, "material");
    color = child_text(item, "color_hex");
    copy_text(lane->material, sizeof(lane->material), material);
    lane->color_rgb = ps_spool_color_parse(color);
    lane->remaining_pct = percent_value(item, "remaining_pct");
}

static void parse_lanes(yyjson_val *result, ps_spools *spools) {
    yyjson_val *lanes = yyjson_obj_get(result, "lane_status");
    size_t index;
    if (!yyjson_is_arr(lanes)) {
        lanes = yyjson_obj_get(result, "lanes");
    }
    if (!yyjson_is_arr(lanes)) {
        return;
    }
    for (index = 0; index < yyjson_arr_size(lanes); index++) {
        yyjson_val *item = yyjson_arr_get(lanes, index);
        if (!yyjson_is_obj(item)) {
            continue;
        }
        if (spools->lane_count >= PS_TOOL_LANE_MAX) {
            spools->truncated = true;
            break;
        }
        parse_lane(item, &spools->lanes[spools->lane_count], (uint8_t)spools->lane_count);
        spools->lane_count++;
    }
}

ps_err_t ps_parse_spoolman_status(char *json, size_t length, ps_spools *spools) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *items;
    size_t index;
    ps_err_t error;
    if (spools == NULL) {
        return PS_ERR_INVALID;
    }
    ps_spools_init(spools);
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    if (!yyjson_is_obj(result)) {
        ps_json_release(&document);
        return PS_ERR_UNSUPPORTED;
    }
    spools->enabled = true;
    spools->available = true;
    {
        yyjson_val *enabled = yyjson_obj_get(result, "enabled");
        yyjson_val *connected = yyjson_obj_get(result, "spoolman_connected");
        if (yyjson_is_bool(enabled)) {
            spools->enabled = yyjson_get_bool(enabled);
        } else if (yyjson_is_bool(connected)) {
            spools->enabled = yyjson_get_bool(connected);
        } else {
            spools->enabled = yyjson_obj_get(result, "spoolman_url") != NULL ||
                              yyjson_obj_get(result, "spools") != NULL;
        }
    }
    spools->available = spools->enabled;
    items = yyjson_obj_get(result, "spools");
    if (yyjson_is_arr(items)) {
        size_t total = yyjson_arr_size(items);
        for (index = 0; index < total && spools->spool_count < PS_SPOOL_MAX; index++) {
            if (parse_spool(yyjson_arr_get(items, index), &spools->spools[spools->spool_count])) {
                spools->spool_count++;
            }
        }
        spools->truncated = total > PS_SPOOL_MAX;
    }
    spools->active_id = number_u32(result, "active_spool_id", number_u32(result, "spool_id", 0));
    for (index = 0; index < spools->spool_count; index++) {
        spools->spools[index].active = spools->spools[index].id == spools->active_id;
    }
    parse_lanes(result, spools);
    ps_json_release(&document);
    return spools->enabled ? PS_OK : PS_ERR_UNSUPPORTED;
}

ps_err_t ps_parse_spoolman_spool_id(char *json, size_t length, ps_spools *spools) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *value;
    uint32_t id;
    ps_err_t error;
    if (spools == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    if (!yyjson_is_obj(result)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    value = yyjson_obj_get(result, "spool_id");
    if (!yyjson_is_num(value)) {
        value = yyjson_obj_get(result, "id");
    }
    id = number_u32(result, "spool_id", number_u32(result, "id", 0));
    spools->enabled = true;
    spools->available = true;
    if (id != 0) {
        spools->active_id = id;
        (void)ps_spools_set_active(spools, id);
    }
    ps_json_release(&document);
    return PS_OK;
}

static ps_err_t request(ps_spools_fetcher *fetcher, const char *path, ps_http_response *response) {
    ps_err_t error = ps_http_get(&fetcher->url, path, fetcher->token, &fetcher->timeouts, response);
    if (error == PS_ERR_HTTP && (response->status == 401 || response->status == 403)) {
        return PS_ERR_AUTH;
    }
    return error;
}

void ps_spools_fetcher_init(ps_spools_fetcher *fetcher) {
    if (fetcher == NULL) {
        return;
    }
    memset(fetcher, 0, sizeof(*fetcher));
    ps_http_timeouts_default(&fetcher->timeouts);
}

ps_err_t ps_spools_fetcher_configure(ps_spools_fetcher *fetcher, const char *url, const char *token,
                                     const ps_http_timeouts *timeouts) {
    ps_err_t error;
    if (fetcher == NULL || url == NULL) {
        return PS_ERR_INVALID;
    }
    if (!ps_http_token_valid(token, sizeof(fetcher->token))) {
        return PS_ERR_INVALID;
    }
    error = ps_url_parse(url, &fetcher->url);
    if (error != PS_OK) {
        return error;
    }
    copy_text(fetcher->token, sizeof(fetcher->token), token);
    if (timeouts != NULL) {
        fetcher->timeouts = *timeouts;
    }
    return PS_OK;
}

ps_err_t ps_spools_fetch_status(ps_spools_fetcher *fetcher, ps_spools *spools) {
    ps_http_response response;
    ps_err_t error;
    if (fetcher == NULL || spools == NULL) {
        return PS_ERR_INVALID;
    }
    error = request(fetcher, "/server/spoolman/status", &response);
    if (error != PS_OK) {
        return error == PS_ERR_HTTP && response.status == 404 ? PS_ERR_UNSUPPORTED : error;
    }
    return ps_parse_spoolman_status(response.body, response.body_length, spools);
}

ps_err_t ps_spools_fetch_spool_id(ps_spools_fetcher *fetcher, ps_spools *spools) {
    ps_http_response response;
    ps_err_t error;
    if (fetcher == NULL || spools == NULL) {
        return PS_ERR_INVALID;
    }
    error = request(fetcher, "/server/spoolman/spool_id", &response);
    if (error != PS_OK) {
        return error == PS_ERR_HTTP && response.status == 404 ? PS_ERR_UNSUPPORTED : error;
    }
    return ps_parse_spoolman_spool_id(response.body, response.body_length, spools);
}
