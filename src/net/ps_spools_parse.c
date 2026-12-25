/*
 * Purpose: Implements bounded parsers for Spoolman status, spool-list, and active-id JSON.
 * Ownership: Caller owns destination models; no heap or JSON retained after return.
 * Threading: Pure single-call functions with temporary arenas; one owner thread at a time.
 * Lifetime: Copies strings/numbers into fixed ps_spools storage before release.
 * Related: net/ps_spools_net.h, net/ps_json.h, core/ps_spools.h.
 */
#include "core/ps_str.h"
#include "net/ps_json_access.h"
#include "net/ps_spools_net.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static yyjson_val *child(yyjson_val *object, const char *key) {
    yyjson_val *value;
    if (!yyjson_is_obj(object))
        return NULL;
    value = yyjson_obj_get(object, key);
    if (value == NULL) {
        yyjson_val *filament = yyjson_obj_get(object, "filament");
        if (yyjson_is_obj(filament))
            value = yyjson_obj_get(filament, key);
    }
    return value;
}
static const char *child_text(yyjson_val *object, const char *key) {
    yyjson_val *value = child(object, key);
    return yyjson_is_str(value) ? yyjson_get_str(value) : NULL;
}
static double child_number(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = child(object, key);
    double number;
    if (!yyjson_is_num(value)) {
        return fallback;
    }
    number = yyjson_get_num(value);
    return isfinite(number) ? number : fallback;
}

static float bounded_float(double value) {
    if (!isfinite(value)) {
        return 0.0f;
    }
    if (value > (double)FLT_MAX) {
        return FLT_MAX;
    }
    if (value < -(double)FLT_MAX) {
        return -FLT_MAX;
    }
    return (float)value;
}
static uint32_t number_u32(yyjson_val *object, const char *key, uint32_t fallback) {
    double number = child_number(object, key, (double)fallback);
    if (!isfinite(number) || number < 0.0)
        return fallback;
    return number > 4294967295.0 ? 4294967295u : (uint32_t)number;
}
static float percent_value(yyjson_val *object, const char *key) {
    double number = child_number(object, key, -1.0);
    return number >= 0.0 && number <= 100.0 ? (float)number : -1.0f;
}
static const char *vendor_text(yyjson_val *item) {
    yyjson_val *vendor;
    yyjson_val *name;
    if (!yyjson_is_obj(item))
        return NULL;
    name = yyjson_obj_get(item, "vendor_name");
    if (yyjson_is_str(name))
        return yyjson_get_str(name);
    vendor = yyjson_obj_get(item, "vendor");
    if (!vendor) {
        yyjson_val *filament = yyjson_obj_get(item, "filament");
        if (yyjson_is_obj(filament))
            vendor = yyjson_obj_get(filament, "vendor");
    }
    if (yyjson_is_str(vendor))
        return yyjson_get_str(vendor);
    if (yyjson_is_obj(vendor)) {
        name = yyjson_obj_get(vendor, "name");
        if (yyjson_is_str(name))
            return yyjson_get_str(name);
    }
    return NULL;
}
static float computed_percent(double remaining, double initial, double explicit_pct) {
    double pct;
    if (explicit_pct >= 0.0 && explicit_pct <= 100.0)
        return (float)explicit_pct;
    if (initial <= 0.0 || remaining < 0.0)
        return explicit_pct >= 0.0 ? -1.0f : 0.0f;
    pct = remaining * 100.0 / initial;
    if (pct < 0.0)
        pct = 0.0;
    if (pct > 100.0)
        pct = 100.0;
    return (float)pct;
}
static bool parse_spool(yyjson_val *item, ps_spool *spool) {
    const char *filament_name;
    const char *vendor;
    const char *material;
    const char *color;
    double remaining;
    double initial;
    double used;
    uint32_t id;
    if (!yyjson_is_obj(item))
        return false;
    id = number_u32(item, "id", number_u32(item, "spool_id", 0));
    if (id == 0)
        return false;
    memset(spool, 0, sizeof(*spool));
    spool->id = id;
    filament_name = child_text(item, "name");
    vendor = vendor_text(item);
    material = child_text(item, "material");
    if (vendor && vendor[0] && filament_name && filament_name[0]) {
        snprintf(spool->name, sizeof(spool->name), "%s %s", vendor, filament_name);
    } else {
        ps_copy_text(spool->name, sizeof(spool->name),
                     filament_name && filament_name[0]
                         ? filament_name
                         : (material && material[0] ? material : "Spool"));
    }
    ps_copy_text(spool->material, sizeof(spool->material), material);
    color = child_text(item, "color_hex");
    if (color == NULL)
        color = child_text(item, "color");
    spool->color_rgb = ps_spool_color_parse(color);
    remaining = child_number(item, "remaining_weight", -1.0);
    initial = child_number(item, "initial_weight", -1.0);
    if (initial <= 0.0)
        initial = child_number(item, "weight", -1.0);
    used = child_number(item, "used_weight", -1.0);
    if (remaining < 0.0 && initial > 0.0 && used >= 0.0)
        remaining = initial - used;
    if (remaining < 0.0)
        remaining = 0.0;
    spool->remaining_g = bounded_float(remaining);
    spool->remaining_pct =
        computed_percent(remaining, initial, child_number(item, "remaining_pct", -1.0));
    spool->active = yyjson_is_true(yyjson_obj_get(item, "active"));
    return true;
}
static void parse_lane(yyjson_val *item, ps_tool_lane *lane, uint8_t fallback_index) {
    if (!yyjson_is_obj(item))
        return;
    uint32_t index = number_u32(item, "index", number_u32(item, "lane", fallback_index));
    uint32_t spool_id = number_u32(item, "spool_id", 0);
    lane->present = true;
    lane->index = index > UINT8_MAX ? UINT8_MAX : (uint8_t)index;
    lane->spool_id = spool_id > (uint32_t)INT32_MAX ? INT32_MAX : (int32_t)spool_id;
    ps_copy_text(lane->material, sizeof(lane->material), child_text(item, "material"));
    lane->color_rgb = ps_spool_color_parse(child_text(item, "color_hex"));
    lane->remaining_pct = percent_value(item, "remaining_pct");
}
static void parse_lanes(yyjson_val *result, ps_spools *spools) {
    yyjson_val *lanes = yyjson_obj_get(result, "lane_status");
    size_t index;
    if (!yyjson_is_arr(lanes))
        lanes = yyjson_obj_get(result, "lanes");
    if (!yyjson_is_arr(lanes))
        return;
    for (index = 0; index < yyjson_arr_size(lanes); index++) {
        yyjson_val *item = yyjson_arr_get(lanes, index);
        if (!yyjson_is_obj(item))
            continue;
        if (spools->lane_count >= PS_TOOL_LANE_MAX) {
            spools->truncated = true;
            break;
        }
        parse_lane(item, &spools->lanes[spools->lane_count], spools->lane_count);
        spools->lane_count++;
    }
}
static void parse_spool_array(yyjson_val *items, ps_spools *spools) {
    size_t index;
    size_t total = yyjson_arr_size(items);
    for (index = 0; index < total && spools->spool_count < PS_SPOOL_MAX; index++) {
        if (parse_spool(yyjson_arr_get(items, index), &spools->spools[spools->spool_count]))
            spools->spool_count++;
    }
    if (total > PS_SPOOL_MAX)
        spools->truncated = true;
}
ps_err_t ps_parse_spoolman_status(char *json, size_t length, ps_spools *spools) {
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *items;
    size_t index;
    ps_err_t error;
    if (spools == NULL)
        return PS_ERR_INVALID;
    ps_spools_init(spools);
    error = ps_json_parse_temporary(json, length, &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    if (!yyjson_is_obj(result)) {
        ps_json_release(&document);
        return PS_ERR_UNSUPPORTED;
    }
    items = yyjson_obj_get(result, "spools");
    if (items && !yyjson_is_arr(items)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    {
        yyjson_val *enabled = yyjson_obj_get(result, "enabled");
        yyjson_val *connected = yyjson_obj_get(result, "spoolman_connected");
        if (yyjson_is_bool(enabled))
            spools->enabled = yyjson_get_bool(enabled);
        else if (yyjson_is_bool(connected))
            spools->enabled = yyjson_get_bool(connected);
        else
            spools->enabled = yyjson_obj_get(result, "spoolman_url") != NULL ||
                              yyjson_obj_get(result, "spools") != NULL;
    }
    spools->available = spools->enabled;
    if (yyjson_is_arr(items))
        parse_spool_array(items, spools);
    spools->active_id = number_u32(result, "active_spool_id", number_u32(result, "spool_id", 0));
    for (index = 0; index < spools->spool_count; index++)
        spools->spools[index].active = spools->spools[index].id == spools->active_id;
    parse_lanes(result, spools);
    ps_json_release(&document);
    return spools->enabled ? PS_OK : PS_ERR_UNSUPPORTED;
}
ps_err_t ps_parse_spoolman_spools(char *json, size_t length, ps_spools *spools) {
    ps_json_doc document;
    yyjson_val *container = NULL;
    yyjson_val *items = NULL;
    yyjson_val *result;
    size_t index;
    ps_err_t error;
    if (spools == NULL)
        return PS_ERR_INVALID;
    ps_spools_init(spools);
    error = ps_json_parse_temporary(json, length, &document);
    if (error != PS_OK) {
        return error;
    }
    if (yyjson_is_arr(document.root)) {
        items = document.root;
    } else {
        result = result_value(&document);
        if (yyjson_is_arr(result)) {
            items = result;
        } else if (yyjson_is_obj(result)) {
            container = result;
            items = yyjson_obj_get(result, "spools");
        } else if (yyjson_is_obj(document.root) && yyjson_obj_get(document.root, "error") == NULL) {
            items = yyjson_obj_get(document.root, "spools");
        }
    }
    if (!yyjson_is_arr(items)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    spools->enabled = true;
    spools->available = true;
    parse_spool_array(items, spools);
    if (container) {
        spools->active_id =
            number_u32(container, "active_spool_id", number_u32(container, "spool_id", 0));
    }
    for (index = 0; index < spools->spool_count; index++) {
        if (spools->spools[index].active && spools->active_id == 0)
            spools->active_id = spools->spools[index].id;
        spools->spools[index].active =
            spools->active_id != 0 && spools->spools[index].id == spools->active_id;
    }
    ps_json_release(&document);
    return PS_OK;
}
ps_err_t ps_parse_spoolman_spool_id(char *json, size_t length, ps_spools *spools) {
    ps_json_doc document;
    yyjson_val *result;
    uint32_t id;
    ps_err_t error;
    if (spools == NULL)
        return PS_ERR_INVALID;
    error = ps_json_parse_temporary(json, length, &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    if (!yyjson_is_obj(result)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    yyjson_val *value = yyjson_obj_get(result, "spool_id");
    if (!value)
        value = yyjson_obj_get(result, "id");
    if (yyjson_is_null(value)) {
        id = 0;
    } else if (yyjson_is_num(value)) {
        double number = yyjson_get_num(value);
        if (!isfinite(number) || number < 0 || number > UINT32_MAX ||
            number != (double)(uint32_t)number) {
            ps_json_release(&document);
            return PS_ERR_PROTOCOL;
        }
        id = (uint32_t)number;
    } else {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    spools->enabled = true;
    spools->available = true;
    spools->active_id = id;
    for (size_t i = 0; i < spools->spool_count && i < PS_SPOOL_MAX; i++)
        spools->spools[i].active = id != 0 && spools->spools[i].id == id;
    ps_json_release(&document);
    return PS_OK;
}
