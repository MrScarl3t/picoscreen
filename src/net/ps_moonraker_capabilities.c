/*
 * Purpose: Parses Moonraker object lists and derives printer capabilities.
 * Ownership: Mutates only the supplied capability set.
 * Threading: Single caller thread.
 * Lifetime: Copies object names; retains no JSON pointers.
 * Related: net/ps_moonraker_parse.c, net/ps_moonraker_parse_internal.h.
 */
#include "net/ps_moonraker.h"
#include "net/ps_moonraker_parse_internal.h"
#include "net/ps_sensor_parse.h"

#include <strings.h>

static uint32_t capability_for(const char *name) {
    uint32_t flags = 0;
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
        flags |= PS_CAP_CHAMBER;
    }
    if (contains_ci(name, "webcam") || contains_ci(name, "camera")) {
        flags |= PS_CAP_CAMERA;
    }
    if (contains_ci(name, "dryer") || contains_ci(name, "filament_dryer")) {
        return flags | PS_CAP_DRYER;
    }
    if (strcmp(name, "probe") == 0 || strcmp(name, "probe_eddy_current") == 0) {
        return flags | PS_CAP_PROBE;
    }
    if (strcmp(name, "bed_mesh") == 0) {
        return flags | PS_CAP_BED_MESH;
    }
    if (strcmp(name, "input_shaper") == 0) {
        return flags | PS_CAP_INPUT_SHAPER;
    }
    if (strcmp(name, "resonance_tester") == 0)
        return flags | PS_CAP_RESONANCE_TESTER;
    if (strcmp(name, "screws_tilt_adjust") == 0)
        return flags | PS_CAP_SCREWS_TILT;
    if (strcmp(name, "mpc") == 0) {
        return flags | PS_CAP_MPC;
    }
    if (strncmp(name, "temperature_sensor", 18) == 0 || is_temperature_host(name) ||
        strncmp(name, "temperature_fan", 15) == 0) {
        flags |= PS_CAP_TEMP_SENSOR;
    }
    if (strstr(name, "filament_switch_sensor") != NULL ||
        strstr(name, "filament_motion_sensor") != NULL) {
        return flags | PS_CAP_FILAMENT_SENSOR;
    }
    if (strstr(name, "mmu") != NULL) {
        return flags | PS_CAP_MMU;
    }
    if (strncasecmp(name, "AFC", 3) == 0) {
        return flags | PS_CAP_AFC;
    }
    if (strcmp(name, "toolhead") == 0) {
        return flags | PS_CAP_TOOLHEAD;
    }
    if (strcmp(name, "gcode_move") == 0) {
        return flags | PS_CAP_GCODE_MOVE;
    }
    if (strcmp(name, "print_stats") == 0) {
        return flags | PS_CAP_PRINT_STATS;
    }
    if (strcmp(name, "virtual_sdcard") == 0) {
        return flags | PS_CAP_VIRTUAL_SDCARD;
    }
    if (strcmp(name, "exclude_object") == 0) {
        return flags | PS_CAP_EXCLUDE_OBJECT;
    }
    if (strcmp(name, "fan") == 0 || strstr(name, "fan_generic") != NULL ||
        strcmp(name, "heater_fan") == 0 || strcmp(name, "controller_fan") == 0 ||
        strstr(name, "fan") != NULL) {
        flags |= PS_CAP_FAN;
    }
    /* Home sends SET_LED LED=light0; unrelated status LEDs and output pins
     * cannot receive that command. */
    if (strcmp(name, "led light0") == 0 || strcmp(name, "neopixel light0") == 0 ||
        strcmp(name, "dotstar light0") == 0) {
        flags |= PS_CAP_LIGHT;
    }
    return flags;
}

ps_err_t ps_parse_objects_result(yyjson_val *result, ps_capabilities *capabilities) {
    yyjson_val *objects;
    size_t count;
    size_t index;
    if (capabilities == NULL) {
        return PS_ERR_INVALID;
    }
    memset(capabilities, 0, sizeof(*capabilities));
    objects = !yyjson_is_obj(result) ? NULL : yyjson_obj_get(result, "objects");
    if (!yyjson_is_arr(objects)) {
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
        size_t name_length = strlen(name);
        if (name_length >= PS_OBJECT_NAME_MAX) {
            capabilities->truncated = true;
            continue;
        }
        capabilities->flags |= capability_for(name);
        if (capabilities->object_count < PS_MAX_OBJECTS) {
            char *out = capabilities->objects[capabilities->object_count];
            memcpy(out, name, name_length);
            out[name_length] = '\0';
            capabilities->object_count++;
        } else {
            capabilities->truncated = true;
        }
    }
    return PS_OK;
}

ps_err_t ps_parse_objects_list(char *json, size_t length, ps_capabilities *capabilities) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    ps_err_t error;
    if (capabilities == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        memset(capabilities, 0, sizeof(*capabilities));
        return error;
    }
    error = ps_parse_objects_result(result_object(&document), capabilities);
    ps_json_release(&document);
    return error;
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
