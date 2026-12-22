/*
 * Purpose: Fetches and parses bounded Moonraker update and power-device JSON.
 * Ownership: Caller owns fetcher/models; module retains one refresh wake flag.
 * Threading: Blocking fetchers plus a single-threaded UI/app wake flag.
 * Lifetime: Temporary arena parsing; all strings copied; no heap retained.
 * Related: net/ps_updates_net.h, core/ps_updates.c, net/ps_json.h.
 */
#include "net/ps_updates_net.h"
#include "core/ps_str.h"

#include "net/ps_json_access.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool s_refresh_requested;

static bool bool_value(yyjson_val *object, const char *key, bool fallback) {
    yyjson_val *value = yyjson_obj_get(object, key);
    return yyjson_is_bool(value) ? yyjson_get_bool(value) : fallback;
}

static const char *normalized_version(const char *version) {
    return (version[0] == 'v' || version[0] == 'V') ? version + 1 : version;
}

typedef struct {
    unsigned long parts[4];
    size_t stage;
    unsigned long revision;
} ps_component_version;

static bool version_suffix(const char *suffix, ps_component_version *version) {
    static const char *const stages[] = {"alpha", "beta", "rc"};
    version->stage = sizeof(stages) / sizeof(*stages);
    if (*suffix == '\0')
        return true;
    if (*suffix++ != '-')
        return false;
    for (size_t i = 0; i < version->stage; i++) {
        size_t length = strlen(stages[i]);
        if (strncmp(suffix, stages[i], length) != 0)
            continue;
        version->stage = i;
        suffix += length;
        if (*suffix == '\0')
            return true;
        if (*suffix == '.')
            suffix++;
        if (!isdigit((unsigned char)*suffix))
            return false;
        char *end;
        version->revision = strtoul(suffix, &end, 10);
        return *end == '\0' && version->revision <= 999999u;
    }
    return false;
}

static bool numeric_version(const char *cursor, ps_component_version *version) {
    for (size_t i = 0; i < sizeof(version->parts) / sizeof(*version->parts); i++) {
        char *end;
        if (!isdigit((unsigned char)*cursor))
            return false;
        version->parts[i] = strtoul(cursor, &end, 10);
        if (version->parts[i] > 999999u)
            return false;
        if (*end != '.')
            return version_suffix(end, version);
        cursor = end + 1;
    }
    return false;
}

static bool newer_version(const char *current, const char *remote) {
    ps_component_version installed = {0}, available = {0};
    current = normalized_version(current);
    remote = normalized_version(remote);
    if (!numeric_version(current, &installed) || !numeric_version(remote, &available))
        return strcmp(current, remote) != 0;
    for (size_t i = 0; i < sizeof(installed.parts) / sizeof(*installed.parts); i++)
        if (installed.parts[i] != available.parts[i])
            return available.parts[i] > installed.parts[i];
    if (installed.stage != available.stage)
        return available.stage > installed.stage;
    return available.revision > installed.revision;
}

static ps_update_state derive_state(const ps_update_component *component, bool invalid,
                                    bool dirty) {
    if (invalid) {
        return PS_UPDATE_INVALID;
    }
    if (dirty) {
        return PS_UPDATE_DIRTY;
    }
    if (component->commits_behind > 0) {
        return PS_UPDATE_AVAILABLE;
    }
    if (component->remote[0] != '\0' && newer_version(component->current, component->remote)) {
        return PS_UPDATE_AVAILABLE;
    }
    return PS_UPDATE_UP_TO_DATE;
}

static uint32_t commits_behind_value(yyjson_val *item) {
    yyjson_val *value = yyjson_obj_get(item, "commits_behind");
    if (yyjson_is_num(value)) {
        double number = yyjson_get_num(value);
        return number > 0.0 ? (number > 4294967295.0 ? 4294967295u : (uint32_t)number) : 0u;
    }
    if (yyjson_is_arr(value)) {
        return (uint32_t)yyjson_arr_size(value);
    }
    return 0;
}

static bool parse_component(const char *key, yyjson_val *item, ps_update_component *component) {
    const char *name;
    if (!yyjson_is_obj(item)) {
        return false;
    }
    name = text_value(item, "name");
    if (name == NULL) {
        name = key;
    }
    if (name == NULL || name[0] == '\0' || strlen(name) >= sizeof(component->name)) {
        return false;
    }
    ps_copy_text(component->name, sizeof(component->name), name);
    ps_copy_text(component->current, sizeof(component->current), text_value(item, "version"));
    ps_copy_text(component->remote, sizeof(component->remote), text_value(item, "remote_version"));
    component->commits_behind = commits_behind_value(item);
    component->detached =
        bool_value(item, "detached", false) || bool_value(item, "is_detached", false);
    {
        bool invalid =
            bool_value(item, "invalid", false) || bool_value(item, "corrupt", false) ||
            (yyjson_obj_get(item, "is_valid") != NULL && !bool_value(item, "is_valid", true));
        bool dirty = bool_value(item, "dirty", false) || bool_value(item, "is_dirty", false);
        component->state = derive_state(component, invalid, dirty);
    }
    return true;
}

ps_err_t ps_parse_update_status(char *json, size_t length, ps_update_status *updates) {
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *info;
    yyjson_obj_iter iterator;
    yyjson_val *key;
    ps_err_t error;
    if (updates == NULL) {
        return PS_ERR_INVALID;
    }
    ps_updates_init(updates);
    error = ps_json_parse_temporary(json, length, &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    info = yyjson_is_obj(result) ? yyjson_obj_get(result, "version_info") : NULL;
    if (!yyjson_is_obj(info)) {
        ps_json_release(&document);
        return PS_ERR_UNSUPPORTED;
    }
    updates->enabled = true;
    updates->available = true;
    updates->busy = bool_value(result, "busy", false);
    iterator = yyjson_obj_iter_with(info);
    while ((key = yyjson_obj_iter_next(&iterator)) != NULL &&
           updates->count < PS_UPDATE_COMPONENT_MAX) {
        yyjson_val *item = yyjson_obj_iter_get_val(key);
        if (parse_component(yyjson_get_str(key), item, &updates->components[updates->count])) {
            updates->count++;
        } else {
            updates->truncated = true;
        }
    }
    updates->truncated |= yyjson_obj_size(info) > PS_UPDATE_COMPONENT_MAX;
    ps_json_release(&document);
    return PS_OK;
}

void ps_updates_request_refresh(void) {
    s_refresh_requested = true;
}

bool ps_updates_take_refresh_request(void) {
    bool requested = s_refresh_requested;
    s_refresh_requested = false;
    return requested;
}

ps_err_t ps_parse_power_devices(char *json, size_t length, ps_power_devices *power) {
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *devices;
    size_t index;
    ps_err_t error;
    if (power == NULL) {
        return PS_ERR_INVALID;
    }
    ps_power_devices_init(power);
    error = ps_json_parse_temporary(json, length, &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    devices = yyjson_is_obj(result) ? yyjson_obj_get(result, "devices") : NULL;
    if (!yyjson_is_arr(devices) && yyjson_is_arr(result)) {
        devices = result;
    }
    if (!yyjson_is_arr(devices)) {
        ps_json_release(&document);
        return PS_ERR_UNSUPPORTED;
    }
    power->enabled = true;
    power->available = true;
    for (index = 0; index < yyjson_arr_size(devices) && power->count < PS_POWER_DEVICE_MAX;
         index++) {
        yyjson_val *item = yyjson_arr_get(devices, index);
        ps_power_device *device = &power->devices[power->count];
        const char *name;
        const char *status;
        if (!yyjson_is_obj(item)) {
            continue;
        }
        name = text_value(item, "device");
        status = text_value(item, "status");
        if (name == NULL || name[0] == '\0' || strlen(name) >= sizeof(device->device)) {
            continue;
        }
        ps_copy_text(device->device, sizeof(device->device), name);
        ps_copy_text(device->status, sizeof(device->status), status);
        device->on = status != NULL && strcmp(status, "on") == 0;
        device->locked_while_printing = bool_value(item, "locked_while_printing", false);
        power->count++;
    }
    power->truncated = yyjson_arr_size(devices) > PS_POWER_DEVICE_MAX;
    ps_json_release(&document);
    return PS_OK;
}

static ps_err_t request(ps_updates_fetcher *fetcher, const char *path, ps_http_response *response) {
    return ps_http_get(&fetcher->url, path, fetcher->token, &fetcher->timeouts, response);
}

void ps_updates_fetcher_init(ps_updates_fetcher *fetcher) {
    if (fetcher == NULL) {
        return;
    }
    memset(fetcher, 0, sizeof(*fetcher));
    ps_http_timeouts_default(&fetcher->timeouts);
}

ps_err_t ps_updates_fetcher_configure(ps_updates_fetcher *fetcher, const char *url,
                                      const char *token, const ps_http_timeouts *timeouts) {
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
    ps_copy_text(fetcher->token, sizeof(fetcher->token), token);
    if (timeouts != NULL) {
        fetcher->timeouts = *timeouts;
    }
    return PS_OK;
}

ps_err_t ps_updates_fetch_status(ps_updates_fetcher *fetcher, ps_update_status *updates) {
    ps_http_response response;
    ps_err_t error;
    if (fetcher == NULL || updates == NULL) {
        return PS_ERR_INVALID;
    }
    error = request(fetcher, "/machine/update/status", &response);
    if (error != PS_OK) {
        return error == PS_ERR_HTTP && response.status == 404 ? PS_ERR_UNSUPPORTED : error;
    }
    return ps_parse_update_status(response.body, response.body_length, updates);
}

ps_err_t ps_updates_fetch_power(ps_updates_fetcher *fetcher, ps_power_devices *power) {
    ps_http_response response;
    ps_err_t error;
    if (fetcher == NULL || power == NULL) {
        return PS_ERR_INVALID;
    }
    error = request(fetcher, "/machine/device_power/devices", &response);
    if (error != PS_OK) {
        return error == PS_ERR_HTTP && response.status == 404 ? PS_ERR_UNSUPPORTED : error;
    }
    return ps_parse_power_devices(response.body, response.body_length, power);
}
