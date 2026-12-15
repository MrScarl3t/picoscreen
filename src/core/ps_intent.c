/*
 * Purpose: Builds typed command intents and names; contains no transport logic.
 * Ownership: Returns plain values; the caller copies and owns them.
 * Threading: Pure functions over immutable preset table; reentrant.
 * Lifetime: Static strings and value returns; no allocation.
 * Related: core/ps_intent.h, core/ps_intent_validate.c, net/ps_cmd.c.
 */
#include "core/ps_intent.h"

#include <stdio.h>
#include <string.h>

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
        if (strcmp(name, PRESETS[index].name) == 0) {
            return (int)index;
        }
    }
    return -1;
}

ps_command_intent ps_intent_make(ps_intent_kind kind) {
    ps_command_intent intent;
    memset(&intent, 0, sizeof(intent));
    intent.kind = kind;
    return intent;
}

ps_command_intent ps_intent_home(ps_home_axes axes) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_HOME);
    intent.data.home.axes = axes;
    return intent;
}

ps_command_intent ps_intent_jog(char axis, float delta_mm, uint32_t feedrate) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_JOG);
    intent.data.jog.axis = axis;
    intent.data.jog.delta_mm = delta_mm;
    intent.data.jog.feedrate = feedrate;
    return intent;
}

ps_command_intent ps_intent_motors_off(void) {
    return ps_intent_make(PS_INTENT_MOTORS_OFF);
}

ps_command_intent ps_intent_extrude(uint8_t extruder, float delta_mm, float speed_mm_s) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_EXTRUDE);
    intent.data.extrude.extruder = extruder;
    intent.data.extrude.delta_mm = delta_mm;
    intent.data.extrude.speed_mm_s = speed_mm_s;
    return intent;
}

ps_command_intent ps_intent_heater(ps_heater_target target, float target_c) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SET_HEATER);
    intent.data.heater.target = target;
    intent.data.heater.target_c = target_c;
    return intent;
}

ps_command_intent ps_intent_preheat(uint8_t preset) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_PREHEAT);
    intent.data.preheat.preset = preset;
    return intent;
}

ps_command_intent ps_intent_cooldown(void) {
    return ps_intent_make(PS_INTENT_COOLDOWN);
}

ps_command_intent ps_intent_fan(uint8_t index, uint8_t percent) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SET_FAN);
    intent.data.level.index = index;
    intent.data.level.percent = percent;
    return intent;
}

ps_command_intent ps_intent_light(uint8_t index, uint8_t percent) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SET_LIGHT);
    intent.data.level.index = index;
    intent.data.level.percent = percent;
    return intent;
}

ps_command_intent ps_intent_light_on(uint8_t index) {
    return ps_intent_light(index, 100u);
}

ps_command_intent ps_intent_light_off(uint8_t index) {
    return ps_intent_light(index, 0u);
}

static bool copy_bounded(char *out, size_t capacity, const char *text) {
    if (text == NULL) {
        return false;
    }
    int written = snprintf(out, capacity, "%s", text);
    return written >= 0 && (size_t)written < capacity;
}

ps_command_intent ps_intent_print_start(const char *filename) {
    return ps_intent_print_start_ex(filename, false, false, false);
}

ps_command_intent ps_intent_print_start_ex(const char *filename, bool bed_mesh, bool level,
                                           bool purge) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_PRINT_START);
    intent.data.print_start.truncated = !copy_bounded(
        intent.data.print_start.filename, sizeof(intent.data.print_start.filename), filename);
    intent.data.print_start.bed_mesh = bed_mesh;
    intent.data.print_start.level = level;
    intent.data.print_start.purge = purge;
    return intent;
}

ps_command_intent ps_intent_print(ps_intent_kind kind) {
    return ps_intent_make(kind);
}

ps_command_intent ps_intent_tune_speed(uint8_t percent) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_TUNE_SPEED);
    intent.data.tune.percent = percent;
    return intent;
}

ps_command_intent ps_intent_tune_flow(uint8_t percent) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_TUNE_FLOW);
    intent.data.tune.percent = percent;
    return intent;
}

ps_command_intent ps_intent_zoffset(float delta_mm) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_TUNE_ZOFFSET);
    intent.data.zoffset.delta_mm = delta_mm;
    return intent;
}

ps_command_intent ps_intent_estop(ps_estop_mode mode) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_ESTOP);
    intent.data.estop.mode = mode;
    return intent;
}

ps_command_intent ps_intent_set_spool(uint32_t spool_id) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SET_SPOOL);
    intent.data.set_spool.spool_id = spool_id;
    return intent;
}

ps_command_intent ps_intent_select_tool(uint8_t tool) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SELECT_TOOL);
    intent.data.select_tool.tool = tool;
    return intent;
}

ps_command_intent ps_intent_bed_mesh_calibrate(void) {
    return ps_intent_make(PS_INTENT_BED_MESH_CALIBRATE);
}

ps_command_intent ps_intent_pid_calibrate(ps_heater_target target, float target_c) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_PID_CALIBRATE);
    intent.data.calibrate.target = target;
    intent.data.calibrate.target_c = target_c;
    return intent;
}

ps_command_intent ps_intent_mpc_calibrate(ps_heater_target target, float target_c) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_MPC_CALIBRATE);
    intent.data.calibrate.target = target;
    intent.data.calibrate.target_c = target_c;
    return intent;
}

ps_command_intent ps_intent_save_config(void) {
    return ps_intent_make(PS_INTENT_SAVE_CONFIG);
}

ps_command_intent ps_intent_power_toggle(const char *device, bool on, bool safe) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_POWER_TOGGLE);
    if (device != NULL && strlen(device) < sizeof(intent.data.power.device)) {
        snprintf(intent.data.power.device, sizeof(intent.data.power.device), "%s", device);
    }
    intent.data.power.on = on;
    intent.data.power.safe = safe;
    return intent;
}

ps_command_intent ps_intent_update_component(const char *name) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_UPDATE_COMPONENT);
    if (name != NULL && strlen(name) < sizeof(intent.data.update.name)) {
        snprintf(intent.data.update.name, sizeof(intent.data.update.name), "%s", name);
    }
    return intent;
}

ps_command_intent ps_intent_update_all(void) {
    return ps_intent_make(PS_INTENT_UPDATE_ALL);
}

ps_command_intent ps_intent_update_refresh(void) {
    return ps_intent_make(PS_INTENT_UPDATE_REFRESH);
}

ps_command_intent ps_intent_queue_add(const char *filename) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_QUEUE_ADD);
    intent.data.print_start.truncated = !copy_bounded(
        intent.data.print_start.filename, sizeof(intent.data.print_start.filename), filename);
    return intent;
}

ps_command_intent ps_intent_input_shaper(char axis) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_INPUT_SHAPER);
    intent.data.shaper.axis = axis;
    return intent;
}

ps_command_intent ps_intent_probe_calibrate(void) {
    return ps_intent_make(PS_INTENT_PROBE_CALIBRATE);
}

ps_command_intent ps_intent_firmware_restart(void) {
    return ps_intent_make(PS_INTENT_FIRMWARE_RESTART);
}

ps_command_intent ps_intent_host_reboot(void) {
    return ps_intent_make(PS_INTENT_HOST_REBOOT);
}

ps_command_intent ps_intent_host_shutdown(void) {
    return ps_intent_make(PS_INTENT_HOST_SHUTDOWN);
}

ps_command_intent ps_intent_spool_load(uint32_t spool_id) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SPOOL_LOAD);
    intent.data.spool.spool_id = spool_id;
    intent.data.spool.load = true;
    return intent;
}

ps_command_intent ps_intent_spool_unload(void) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SPOOL_UNLOAD);
    intent.data.spool.load = false;
    return intent;
}

ps_command_intent ps_intent_exclude_object(const char *name) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_EXCLUDE_OBJECT);
    if (!copy_bounded(intent.data.exclude.name, sizeof(intent.data.exclude.name), name)) {
        intent.data.exclude.name[0] = '\0';
    }
    return intent;
}

ps_command_intent ps_intent_screen_lock(bool locked) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SCREEN_LOCK);
    intent.data.lock.locked = locked;
    return intent;
}

ps_command_intent ps_intent_gcode(const char *text) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_GCODE);
    intent.data.gcode.truncated =
        !copy_bounded(intent.data.gcode.text, sizeof(intent.data.gcode.text), text);
    return intent;
}

ps_command_intent ps_intent_zoffset_abs(float offset_mm) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SET_ZOFFSET_ABS);
    intent.data.zoffset_abs.offset_mm = offset_mm;
    return intent;
}

ps_command_intent ps_intent_screws_tilt_calculate(void) {
    return ps_intent_make(PS_INTENT_SCREWS_TILT_CALCULATE);
}

ps_command_intent ps_intent_tune_all_heaters(void) {
    return ps_intent_make(PS_INTENT_TUNE_ALL_HEATERS);
}

ps_command_intent ps_intent_file_delete(const char *path) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_FILE_DELETE);
    if (!copy_bounded(intent.data.file_delete.path, sizeof(intent.data.file_delete.path), path)) {
        intent.data.file_delete.path[0] = '\0';
    }
    return intent;
}

ps_command_intent ps_intent_file_copy(const char *source, const char *dest) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_FILE_COPY);
    if (!copy_bounded(intent.data.file_copy.source, sizeof(intent.data.file_copy.source), source)) {
        intent.data.file_copy.source[0] = '\0';
    }
    if (!copy_bounded(intent.data.file_copy.dest, sizeof(intent.data.file_copy.dest), dest)) {
        intent.data.file_copy.dest[0] = '\0';
    }
    return intent;
}

ps_command_intent ps_intent_spool_weight(uint32_t spool_id, float remaining_g) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_SPOOL_WEIGHT);
    intent.data.spool_weight.spool_id = spool_id;
    intent.data.spool_weight.remaining_g = remaining_g;
    return intent;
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
        return true;
    case PS_INTENT_QUEUE_ADD:
    case PS_INTENT_SCREEN_LOCK:
    case PS_INTENT_SET_ZOFFSET_ABS:
    case PS_INTENT_FILE_COPY:
    case PS_INTENT_SPOOL_WEIGHT:
    case PS_INTENT_UPDATE_REFRESH:
        return false;
    case PS_INTENT_MOTORS_OFF:
        return ps_print_state_is_active(state);
    case PS_INTENT_ESTOP:
        return intent->data.estop.mode == PS_ESTOP_PROMPT;
    default:
        return false;
    }
}
