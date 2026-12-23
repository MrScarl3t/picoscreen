/*
 * Purpose: Supplies typed intent names, material presets and confirmation rules.
 * Ownership: Returns static immutable data or plain values.
 * Threading: Pure functions over immutable tables; reentrant.
 * Lifetime: Static strings and preset pointers; no allocation.
 * Related: core/ps_intent.c, core/ps_intent_validate.c.
 */
#include "core/ps_intent.h"

#include <string.h>
#include <strings.h>

static const ps_material_preset PRESETS[] = {
    {"PLA", 205.0f, 60.0f},
    {"PETG", 240.0f, 80.0f},
    {"ABS", 260.0f, 100.0f},
    {"TPU", 230.0f, 50.0f},
};

static const char *const KIND_NAMES[PS_INTENT__COUNT] = {
    [PS_INTENT_NONE] = "none",
    [PS_INTENT_HOME] = "home",
    [PS_INTENT_JOG] = "jog",
    [PS_INTENT_MOTORS_OFF] = "motors-off",
    [PS_INTENT_EXTRUDE] = "extrude",
    [PS_INTENT_SET_HEATER] = "set-heater",
    [PS_INTENT_PREHEAT] = "preheat",
    [PS_INTENT_COOLDOWN] = "cooldown",
    [PS_INTENT_SET_FAN] = "set-fan",
    [PS_INTENT_SET_LIGHT] = "set-light",
    [PS_INTENT_PRINT_START] = "print-start",
    [PS_INTENT_PRINT_PAUSE] = "print-pause",
    [PS_INTENT_PRINT_RESUME] = "print-resume",
    [PS_INTENT_PRINT_CANCEL] = "print-cancel",
    [PS_INTENT_TUNE_LIMIT] = "tune-limit",
    [PS_INTENT_TUNE_SPEED] = "tune-speed",
    [PS_INTENT_TUNE_FLOW] = "tune-flow",
    [PS_INTENT_TUNE_ZOFFSET] = "tune-zoffset",
    [PS_INTENT_ESTOP] = "estop",
    [PS_INTENT_SET_SPOOL] = "set-spool",
    [PS_INTENT_SELECT_TOOL] = "select-tool",
    [PS_INTENT_BED_MESH_CALIBRATE] = "bed-mesh-calibrate",
    [PS_INTENT_PID_CALIBRATE] = "pid-calibrate",
    [PS_INTENT_MPC_CALIBRATE] = "mpc-calibrate",
    [PS_INTENT_SAVE_CONFIG] = "save-config",
    [PS_INTENT_POWER_TOGGLE] = "power-toggle",
    [PS_INTENT_UPDATE_COMPONENT] = "update-component",
    [PS_INTENT_QUEUE_ADD] = "queue-add",
    [PS_INTENT_QUEUE_CLEAR] = "queue-clear",
    [PS_INTENT_INPUT_SHAPER] = "input-shaper",
    [PS_INTENT_PROBE_CALIBRATE] = "probe-calibrate",
    [PS_INTENT_FIRMWARE_RESTART] = "firmware-restart",
    [PS_INTENT_HOST_REBOOT] = "host-reboot",
    [PS_INTENT_HOST_SHUTDOWN] = "host-shutdown",
    [PS_INTENT_SPOOL_LOAD] = "spool-load",
    [PS_INTENT_SPOOL_UNLOAD] = "spool-unload",
    [PS_INTENT_EXCLUDE_OBJECT] = "exclude-object",
    [PS_INTENT_SCREEN_LOCK] = "screen-lock",
    [PS_INTENT_GCODE] = "gcode",
    [PS_INTENT_SET_ZOFFSET_ABS] = "set-zoffset-abs",
    [PS_INTENT_SCREWS_TILT_CALCULATE] = "screws-tilt-calculate",
    [PS_INTENT_TUNE_ALL_HEATERS] = "tune-all-heaters",
    [PS_INTENT_FILE_DELETE] = "file-delete",
    [PS_INTENT_FILE_COPY] = "file-copy",
    [PS_INTENT_SPOOL_WEIGHT] = "spool-weight",
    [PS_INTENT_UPDATE_ALL] = "update-all",
    [PS_INTENT_UPDATE_REFRESH] = "update-refresh",
};

const char *ps_intent_kind_name(ps_intent_kind kind) {
    if ((unsigned)kind >= PS_INTENT__COUNT || KIND_NAMES[kind] == NULL) {
        return "none";
    }
    return KIND_NAMES[kind];
}

const char *ps_home_axes_name(ps_home_axes axes) {
    switch (axes) {
    case PS_HOME_X:
        return "X";
    case PS_HOME_Y:
        return "Y";
    case PS_HOME_Z:
        return "Z";
    case PS_HOME_XY:
        return "XY";
    case PS_HOME_ALL:
    default:
        return "all";
    }
}

const char *ps_heater_target_name(ps_heater_target target) {
    switch (target) {
    case PS_HEATER_BED:
        return "bed";
    case PS_HEATER_CHAMBER:
        return "chamber";
    case PS_HEATER_TOOLHEAD:
    default:
        return "toolhead";
    }
}

const char *ps_estop_mode_name(ps_estop_mode mode) {
    switch (mode) {
    case PS_ESTOP_SAFE:
        return "safe";
    case PS_ESTOP_HARD:
        return "hard";
    case PS_ESTOP_PROMPT:
    default:
        return "prompt";
    }
}

const ps_material_preset *ps_intent_preset(uint8_t index) {
    if (index >= sizeof(PRESETS) / sizeof(PRESETS[0])) {
        return NULL;
    }
    return &PRESETS[index];
}

int ps_intent_preset_index(const char *name) {
    size_t index;
    if (name == NULL) {
        return -1;
    }
    for (index = 0; index < sizeof(PRESETS) / sizeof(PRESETS[0]); index++) {
        if (strcasecmp(name, PRESETS[index].name) == 0) {
            return (int)index;
        }
    }
    return -1;
}

const char *ps_intent_preheat_heater(uint8_t tool) {
    static const char *const heaters[PS_PREHEAT_TOOL_COUNT] = {"extruder", "extruder1", "extruder2",
                                                               "extruder3"};
    return tool < PS_PREHEAT_TOOL_COUNT ? heaters[tool] : NULL;
}

bool ps_intent_preheat_tool_available(const ps_capabilities *caps, uint8_t tool) {
    const char *heater = ps_intent_preheat_heater(tool);
    if (!caps || !heater || !(caps->flags & PS_CAP_EXTRUDER))
        return false;
    /* Models with capability flags alone can represent the primary heater. */
    if (caps->object_count == 0)
        return tool == 0;
    for (uint16_t i = 0; i < caps->object_count && i < PS_MAX_OBJECTS; i++) {
        if (strncmp(caps->objects[i], heater, PS_OBJECT_NAME_MAX) == 0)
            return true;
    }
    return false;
}

bool ps_intent_needs_confirm(const ps_command_intent *intent, ps_print_state state) {
    if (intent == NULL) {
        return false;
    }
    switch (intent->kind) {
    case PS_INTENT_PRINT_START:
    case PS_INTENT_PRINT_CANCEL:
    case PS_INTENT_SET_SPOOL:
    case PS_INTENT_SELECT_TOOL:
    case PS_INTENT_BED_MESH_CALIBRATE:
    case PS_INTENT_PID_CALIBRATE:
    case PS_INTENT_MPC_CALIBRATE:
    case PS_INTENT_SAVE_CONFIG:
    case PS_INTENT_POWER_TOGGLE:
    case PS_INTENT_UPDATE_COMPONENT:
    case PS_INTENT_UPDATE_ALL:
    case PS_INTENT_INPUT_SHAPER:
    case PS_INTENT_PROBE_CALIBRATE:
    case PS_INTENT_FIRMWARE_RESTART:
    case PS_INTENT_HOST_REBOOT:
    case PS_INTENT_HOST_SHUTDOWN:
    case PS_INTENT_SPOOL_LOAD:
    case PS_INTENT_SPOOL_UNLOAD:
    case PS_INTENT_EXCLUDE_OBJECT:
    case PS_INTENT_SCREWS_TILT_CALCULATE:
    case PS_INTENT_TUNE_ALL_HEATERS:
    case PS_INTENT_FILE_DELETE:
    case PS_INTENT_QUEUE_CLEAR:
        return true;
    case PS_INTENT_QUEUE_ADD:
    case PS_INTENT_SCREEN_LOCK:
    case PS_INTENT_SET_ZOFFSET_ABS:
    case PS_INTENT_FILE_COPY:
    case PS_INTENT_SPOOL_WEIGHT:
    case PS_INTENT_UPDATE_REFRESH:
        return false;
    case PS_INTENT_MOTORS_OFF:
    case PS_INTENT_COOLDOWN:
        return ps_print_state_is_active(state);
    case PS_INTENT_ESTOP:
        return intent->data.estop.mode == PS_ESTOP_PROMPT;
    default:
        return false;
    }
}
