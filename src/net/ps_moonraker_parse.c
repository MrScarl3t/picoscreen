#include "net/ps_moonraker.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "net/ps_json.h"

static yyjson_val *result_object(ps_json_doc *document) {
    yyjson_val *result;
    if (!yyjson_is_obj(document->root)) {
        return NULL;
    }
    result = yyjson_obj_get(document->root, "result");
    return yyjson_is_obj(result) ? result : NULL;
}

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

static bool contains_ci(const char *text, const char *needle) {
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

ps_err_t ps_parse_server_info(char *json, size_t length, ps_server_info *server) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *value;
    ps_err_t error;
    if (server == NULL) {
        return PS_ERR_INVALID;
    }
    memset(server, 0, sizeof(*server));
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_object(&document);
    if (result == NULL) {
        ps_json_release(&document);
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
    ps_json_release(&document);
    return PS_OK;
}

ps_err_t ps_parse_printer_info(char *json, size_t length, ps_server_info *server,
                               ps_printer_id *printer) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *result;
    ps_err_t error;
    if (server == NULL || printer == NULL) {
        return PS_ERR_INVALID;
    }
    memset(printer, 0, sizeof(*printer));
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_object(&document);
    if (result == NULL) {
        ps_json_release(&document);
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
    ps_json_release(&document);
    return PS_OK;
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

static bool is_temperature_host(const char *name) {
    return strncmp(name, "temperature_host", 16) == 0 && (name[16] == '\0' || name[16] == ' ');
}

static uint32_t capability_for(const char *name) {
    if (strncmp(name, "gcode_macro ", 12) == 0) {
        const char *macro = name + 12;
        if (strcasecmp(macro, "PURGE_LINE") == 0) {
            return PS_CAP_PURGE_LINE;
        }
        if (strcasecmp(macro, "LOAD_FILAMENT") == 0 || strcasecmp(macro, "UNLOAD_FILAMENT") == 0) {
            return PS_CAP_FILAMENT_MACROS;
        }
        return 0;
    }
    if (strcmp(name, "extruder") == 0 || strncmp(name, "extruder", 8) == 0) {
        return PS_CAP_EXTRUDER;
    }
    if (strcmp(name, "heater_bed") == 0) {
        return PS_CAP_HEATER_BED;
    }
    if (strstr(name, "chamber") != NULL) {
        return PS_CAP_CHAMBER;
    }
    if (contains_ci(name, "webcam") || contains_ci(name, "camera")) {
        return PS_CAP_CAMERA;
    }
    if (contains_ci(name, "dryer") || contains_ci(name, "filament_dryer")) {
        return PS_CAP_DRYER;
    }
    if (strcmp(name, "probe") == 0 || strcmp(name, "probe_eddy_current") == 0) {
        return PS_CAP_PROBE;
    }
    if (strcmp(name, "bed_mesh") == 0) {
        return PS_CAP_BED_MESH;
    }
    if (strcmp(name, "input_shaper") == 0) {
        return PS_CAP_INPUT_SHAPER;
    }
    if (strcmp(name, "mpc") == 0) {
        return PS_CAP_MPC;
    }
    if (strncmp(name, "temperature_sensor", 18) == 0 || is_temperature_host(name) ||
        strncmp(name, "temperature_fan", 15) == 0) {
        return PS_CAP_TEMP_SENSOR;
    }
    if (strstr(name, "filament_switch_sensor") != NULL ||
        strstr(name, "filament_motion_sensor") != NULL) {
        return PS_CAP_FILAMENT_SENSOR;
    }
    if (strstr(name, "mmu") != NULL) {
        return PS_CAP_MMU;
    }
    if (strncmp(name, "AFC", 3) == 0) {
        return PS_CAP_AFC;
    }
    if (strcmp(name, "toolhead") == 0) {
        return PS_CAP_TOOLHEAD;
    }
    if (strcmp(name, "gcode_move") == 0) {
        return PS_CAP_GCODE_MOVE;
    }
    if (strcmp(name, "print_stats") == 0) {
        return PS_CAP_PRINT_STATS;
    }
    if (strcmp(name, "virtual_sdcard") == 0) {
        return PS_CAP_VIRTUAL_SDCARD;
    }
    if (strcmp(name, "exclude_object") == 0) {
        return PS_CAP_EXCLUDE_OBJECT;
    }
    if (strcmp(name, "fan") == 0 || strstr(name, "fan_generic") != NULL ||
        strcmp(name, "heater_fan") == 0 || strcmp(name, "controller_fan") == 0 ||
        strstr(name, "fan") != NULL) {
        return PS_CAP_FAN;
    }
    if (strstr(name, "led") != NULL || strstr(name, "neopixel") != NULL ||
        strstr(name, "dotstar") != NULL) {
        return PS_CAP_LIGHT;
    }
    return 0;
}

ps_err_t ps_parse_objects_list(char *json, size_t length, ps_capabilities *capabilities) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *objects;
    size_t count;
    size_t index;
    ps_err_t error;
    if (capabilities == NULL) {
        return PS_ERR_INVALID;
    }
    memset(capabilities, 0, sizeof(*capabilities));
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_object(&document);
    objects = result == NULL ? NULL : yyjson_obj_get(result, "objects");
    if (!yyjson_is_arr(objects)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    count = yyjson_arr_size(objects);
    for (index = 0; index < count; index++) {
        yyjson_val *item = yyjson_arr_get(objects, index);
        const char *name;
        if (!yyjson_is_str(item)) {
            continue;
        }
        name = yyjson_get_str(item);
        capabilities->flags |= capability_for(name);
        if (capabilities->object_count < PS_MAX_OBJECTS) {
            char *out = capabilities->objects[capabilities->object_count];
            size_t name_length = strlen(name);
            if (name_length >= PS_OBJECT_NAME_MAX) {
                name_length = PS_OBJECT_NAME_MAX - 1;
            }
            memcpy(out, name, name_length);
            out[name_length] = '\0';
            capabilities->object_count++;
        } else {
            capabilities->truncated = true;
        }
    }
    ps_json_release(&document);
    return PS_OK;
}

void ps_capabilities_apply_server(ps_capabilities *capabilities, const ps_server_info *server) {
    if (capabilities == NULL || server == NULL) {
        return;
    }
    if (server->has_job_queue) {
        capabilities->flags |= PS_CAP_JOB_QUEUE;
    }
    if (server->has_history) {
        capabilities->flags |= PS_CAP_HISTORY;
    }
    if (server->has_spoolman) {
        capabilities->flags |= PS_CAP_SPOOLMAN;
    }
    if (server->has_power) {
        capabilities->flags |= PS_CAP_POWER;
    }
    if (server->has_update) {
        capabilities->flags |= PS_CAP_UPDATE;
    }
    if (server->has_camera) {
        capabilities->flags |= PS_CAP_CAMERA;
    }
}
