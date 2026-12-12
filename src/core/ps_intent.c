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

const char *ps_intent_kind_name(ps_intent_kind kind) {
    switch (kind) {
    case PS_INTENT_HOME:
        return "home";
    case PS_INTENT_JOG:
        return "jog";
    case PS_INTENT_MOTORS_OFF:
        return "motors-off";
    case PS_INTENT_EXTRUDE:
        return "extrude";
    case PS_INTENT_SET_HEATER:
        return "set-heater";
    case PS_INTENT_PREHEAT:
        return "preheat";
    case PS_INTENT_COOLDOWN:
        return "cooldown";
    case PS_INTENT_SET_FAN:
        return "set-fan";
    case PS_INTENT_SET_LIGHT:
        return "set-light";
    case PS_INTENT_PRINT_START:
        return "print-start";
    case PS_INTENT_PRINT_PAUSE:
        return "print-pause";
    case PS_INTENT_PRINT_RESUME:
        return "print-resume";
    case PS_INTENT_PRINT_CANCEL:
        return "print-cancel";
    case PS_INTENT_TUNE_SPEED:
        return "tune-speed";
    case PS_INTENT_TUNE_FLOW:
        return "tune-flow";
    case PS_INTENT_TUNE_ZOFFSET:
        return "tune-zoffset";
    case PS_INTENT_ESTOP:
        return "estop";
    case PS_INTENT_NONE:
    default:
        return "none";
    }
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

ps_command_intent ps_intent_print_start(const char *filename) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_PRINT_START);
    if (filename != NULL) {
        int written = snprintf(intent.data.print_start.filename,
                               sizeof(intent.data.print_start.filename), "%s", filename);
        intent.data.print_start.truncated =
            written < 0 || (size_t)written >= sizeof(intent.data.print_start.filename);
    }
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

bool ps_intent_needs_confirm(const ps_command_intent *intent, ps_print_state state) {
    if (intent == NULL) {
        return false;
    }
    switch (intent->kind) {
    case PS_INTENT_PRINT_START:
    case PS_INTENT_PRINT_CANCEL:
        return true;
    case PS_INTENT_MOTORS_OFF:
        return ps_print_state_is_active(state);
    case PS_INTENT_ESTOP:
        return intent->data.estop.mode == PS_ESTOP_PROMPT;
    default:
        return false;
    }
}
