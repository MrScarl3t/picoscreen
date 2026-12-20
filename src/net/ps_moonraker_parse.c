#include "net/ps_moonraker.h"
#include "net/ps_moonraker_parse_internal.h"

#include <stdio.h>

static yyjson_val *query_status_object(ps_json_doc *document) {
    yyjson_val *result = result_object(document);
    yyjson_val *status = result == NULL ? NULL : yyjson_obj_get(result, "status");
    return yyjson_is_obj(status) ? status : NULL;
}

static bool copy_string(yyjson_val *object, const char *key, char *out, size_t capacity) {
    yyjson_val *value = yyjson_obj_get(object, key);
    const char *text;
    size_t length;
    if (out == NULL || capacity == 0) {
        return false;
    }
    out[0] = '\0';
    if (!yyjson_is_str(value)) {
        return false;
    }
    text = yyjson_get_str(value);
    length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(out, text, length);
    out[length] = '\0';
    return true;
}

static bool looks_like_klipper_version(const char *text) {
    return (text[0] == 'v' && text[1] >= '0' && text[1] <= '9') || contains_ci(text, "klipper") ||
           contains_ci(text, "kalico");
}

static void detect_firmware(ps_server_info *server) {
    if (contains_ci(server->klippy_version, "kalico") ||
        contains_ci(server->software_version, "kalico") || contains_ci(server->mcu_app, "kalico")) {
        server->firmware = PS_FIRMWARE_KALICO;
    } else if (contains_ci(server->klippy_version, "klipper") ||
               contains_ci(server->software_version, "klipper") ||
               contains_ci(server->mcu_app, "klipper") ||
               looks_like_klipper_version(server->klippy_version)) {
        server->firmware = PS_FIRMWARE_KLIPPER;
    }
}

static void detect_app(ps_server_info *server) {
    if (contains_ci(server->app_name, "cosmos")) {
        server->app = PS_APP_KIND_COSMOS;
    } else if (server->moonraker_version[0] != '\0' || server->klippy_state[0] != '\0') {
        server->app = PS_APP_KIND_MOONRAKER;
    }
}

void ps_server_info_refresh(ps_server_info *server) {
    if (server == NULL) {
        return;
    }
    detect_app(server);
    detect_firmware(server);
}

ps_err_t ps_parse_server_result(yyjson_val *result, ps_server_info *server) {
    yyjson_val *value;
    if (server == NULL) {
        return PS_ERR_INVALID;
    }
    memset(server, 0, sizeof(*server));
    if (!yyjson_is_obj(result)) {
        return PS_ERR_PROTOCOL;
    }
    (void)copy_string(result, "moonraker_version", server->moonraker_version,
                      sizeof(server->moonraker_version));
    (void)copy_string(result, "klippy_version", server->klippy_version,
                      sizeof(server->klippy_version));
    (void)copy_string(result, "klippy_state", server->klippy_state, sizeof(server->klippy_state));
    value = yyjson_obj_get(result, "api_version");
    if (yyjson_is_str(value)) {
        (void)copy_string(result, "api_version", server->api_version, sizeof(server->api_version));
    } else if (yyjson_is_arr(value) && yyjson_arr_size(value) > 0) {
        yyjson_val *first = yyjson_arr_get(value, 0);
        if (yyjson_is_str(first)) {
            snprintf(server->api_version, sizeof(server->api_version), "%s", yyjson_get_str(first));
        } else if (yyjson_arr_size(value) == 3 && yyjson_is_uint(first) &&
                   yyjson_is_uint(yyjson_arr_get(value, 1)) &&
                   yyjson_is_uint(yyjson_arr_get(value, 2)) && yyjson_get_uint(first) <= 999999u &&
                   yyjson_get_uint(yyjson_arr_get(value, 1)) <= 999999u &&
                   yyjson_get_uint(yyjson_arr_get(value, 2)) <= 999999u) {
            snprintf(server->api_version, sizeof(server->api_version), "%u.%u.%u",
                     (unsigned)yyjson_get_uint(first),
                     (unsigned)yyjson_get_uint(yyjson_arr_get(value, 1)),
                     (unsigned)yyjson_get_uint(yyjson_arr_get(value, 2)));
        }
    }
    value = yyjson_obj_get(result, "warnings");
    server->has_warnings = yyjson_is_arr(value) && yyjson_arr_size(value) > 0;
    if (server->has_warnings) {
        yyjson_val *first = yyjson_arr_get(value, 0);
        if (yyjson_is_str(first)) {
            snprintf(server->warning, sizeof(server->warning), "%s", yyjson_get_str(first));
        }
    }
    value = yyjson_obj_get(result, "failed_components");
    server->has_failed_components = yyjson_is_arr(value) && yyjson_arr_size(value) > 0;
    value = yyjson_obj_get(result, "components");
    if (yyjson_is_arr(value)) {
        size_t index;
        for (index = 0; index < yyjson_arr_size(value); index++) {
            yyjson_val *component = yyjson_arr_get(value, index);
            if (!yyjson_is_str(component)) {
                continue;
            }
            if (strcmp(yyjson_get_str(component), "job_queue") == 0) {
                server->has_job_queue = true;
            } else if (strcmp(yyjson_get_str(component), "history") == 0) {
                server->has_history = true;
            } else if (strcmp(yyjson_get_str(component), "spoolman") == 0) {
                server->has_spoolman = true;
            } else if (strcmp(yyjson_get_str(component), "device_power") == 0) {
                server->has_power = true;
            } else if (strcmp(yyjson_get_str(component), "update_manager") == 0) {
                server->has_update = true;
            } else if (strcmp(yyjson_get_str(component), "webcam") == 0 ||
                       strcmp(yyjson_get_str(component), "camera") == 0) {
                server->has_camera = true;
            }
        }
    }
    detect_firmware(server);
    detect_app(server);
    return PS_OK;
}

ps_err_t ps_parse_server_info(char *json, size_t length, ps_server_info *server) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    ps_err_t error;
    if (server == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        memset(server, 0, sizeof(*server));
        return error;
    }
    error = ps_parse_server_result(result_object(&document), server);
    ps_json_release(&document);
    return error;
}

ps_err_t ps_parse_printer_result(yyjson_val *result, ps_server_info *server,
                                 ps_printer_id *printer) {
    if (server == NULL || printer == NULL) {
        return PS_ERR_INVALID;
    }
    memset(printer, 0, sizeof(*printer));
    if (!yyjson_is_obj(result)) {
        return PS_ERR_PROTOCOL;
    }
    (void)copy_string(result, "state", server->klippy_state, sizeof(server->klippy_state));
    (void)copy_string(result, "state_message", server->state_message,
                      sizeof(server->state_message));
    (void)copy_string(result, "hostname", server->hostname, sizeof(server->hostname));
    (void)copy_string(result, "hostname", printer->name, sizeof(printer->name));
    (void)copy_string(result, "app", server->app_name, sizeof(server->app_name));
    (void)copy_string(result, "software_version", server->software_version,
                      sizeof(server->software_version));
    if (server->klippy_version[0] == '\0' && looks_like_klipper_version(server->software_version)) {
        snprintf(server->klippy_version, sizeof(server->klippy_version), "%s",
                 server->software_version);
    }
    (void)copy_string(result, "api_version", server->api_version, sizeof(server->api_version));
    detect_firmware(server);
    detect_app(server);
    return PS_OK;
}

ps_err_t ps_parse_printer_info(char *json, size_t length, ps_server_info *server,
                               ps_printer_id *printer) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    ps_err_t error;
    if (server == NULL || printer == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        memset(printer, 0, sizeof(*printer));
        return error;
    }
    error = ps_parse_printer_result(result_object(&document), server, printer);
    ps_json_release(&document);
    return error;
}

ps_err_t ps_parse_mcu_info(char *json, size_t length, ps_server_info *server) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *status;
    yyjson_val *mcu;
    ps_err_t error;
    if (server == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    status = query_status_object(&document);
    mcu = status == NULL ? NULL : yyjson_obj_get(status, "mcu");
    if (!yyjson_is_obj(mcu)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    (void)copy_string(mcu, "app", server->mcu_app, sizeof(server->mcu_app));
    detect_firmware(server);
    ps_json_release(&document);
    return PS_OK;
}
