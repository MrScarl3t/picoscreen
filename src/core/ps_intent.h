/*
 * Purpose: Defines typed, bounded printer command intents and their safety gate.
 * Ownership: Callers own intent values; validation mutates only the caller's gate.
 * Threading: Pure value code; no globals, no I/O, no locks, no allocation.
 * Lifetime: Intents are copyable; filenames are inline fixed buffers.
 * Related: core/ps_types.h, core/ps_snapshot.h, net/ps_cmd.h.
 */
#ifndef PS_INTENT_H
#define PS_INTENT_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "core/ps_types.h"

#define PS_INTENT_MIN_EXTRUDE_C 170.0f
#define PS_INTENT_MAX_TOOLHEAD_C 300.0f
#define PS_INTENT_MAX_BED_C 120.0f
#define PS_INTENT_MAX_CHAMBER_C 70.0f
#define PS_INTENT_MIN_FEEDRATE 1u
#define PS_INTENT_MAX_FEEDRATE 15000u
#define PS_INTENT_MAX_JOG_MM 100.0f
#define PS_INTENT_MAX_EXTRUDE_MM 100.0f
#define PS_INTENT_MIN_EXTRUDE_SPEED 0.1f
#define PS_INTENT_MAX_EXTRUDE_SPEED 3000.0f
#define PS_INTENT_MAX_PERCENT 200u
#define PS_INTENT_MAX_ZOFFSET_MM 5.0f
#define PS_INTENT_MAX_LEVEL_INDEX 2u
#define PS_INTENT_MAX_PRESET 3u

typedef enum ps_intent_kind {
    PS_INTENT_NONE = 0,
    PS_INTENT_HOME,
    PS_INTENT_JOG,
    PS_INTENT_MOTORS_OFF,
    PS_INTENT_EXTRUDE,
    PS_INTENT_SET_HEATER,
    PS_INTENT_PREHEAT,
    PS_INTENT_COOLDOWN,
    PS_INTENT_SET_FAN,
    PS_INTENT_SET_LIGHT,
    PS_INTENT_PRINT_START,
    PS_INTENT_PRINT_PAUSE,
    PS_INTENT_PRINT_RESUME,
    PS_INTENT_PRINT_CANCEL,
    PS_INTENT_TUNE_SPEED,
    PS_INTENT_TUNE_FLOW,
    PS_INTENT_TUNE_ZOFFSET,
    PS_INTENT_ESTOP,
    PS_INTENT_SET_SPOOL,
    PS_INTENT_SELECT_TOOL,
    PS_INTENT_BED_MESH_CALIBRATE,
    PS_INTENT_PID_CALIBRATE,
    PS_INTENT_MPC_CALIBRATE,
    PS_INTENT_SAVE_CONFIG,
    PS_INTENT_POWER_TOGGLE,
    PS_INTENT_UPDATE_COMPONENT,
    PS_INTENT__COUNT
} ps_intent_kind;

typedef enum ps_home_axes {
    PS_HOME_ALL = 0,
    PS_HOME_X = 1,
    PS_HOME_Y = 2,
    PS_HOME_Z = 3,
    PS_HOME_XY = 4
} ps_home_axes;

typedef enum ps_heater_target {
    PS_HEATER_TOOLHEAD = 0,
    PS_HEATER_BED = 1,
    PS_HEATER_CHAMBER = 2
} ps_heater_target;

typedef enum ps_estop_mode {
    PS_ESTOP_PROMPT = 0,
    PS_ESTOP_SAFE = 1,
    PS_ESTOP_HARD = 2
} ps_estop_mode;

typedef struct ps_command_intent {
    ps_intent_kind kind;
    uint64_t snapshot_gen;
    bool confirmed;
    union {
        struct {
            ps_home_axes axes;
        } home;
        struct {
            char axis;
            float delta_mm;
            uint32_t feedrate;
        } jog;
        struct {
            uint8_t extruder;
            float delta_mm;
            float speed_mm_s;
        } extrude;
        struct {
            ps_heater_target target;
            float target_c;
        } heater;
        struct {
            uint8_t preset;
        } preheat;
        struct {
            uint8_t index;
            uint8_t percent;
        } level;
        struct {
            char filename[PS_FILENAME_MAX];
            bool truncated;
        } print_start;
        struct {
            uint8_t percent;
        } tune;
        struct {
            float delta_mm;
        } zoffset;
        struct {
            ps_estop_mode mode;
        } estop;
        struct {
            uint32_t spool_id;
        } set_spool;
        struct {
            uint8_t tool;
        } select_tool;
        struct {
            ps_heater_target target;
            float target_c;
        } calibrate;
        struct {
            char name[PS_NAME_MAX];
        } save_config;
        struct {
            char device[PS_NAME_MAX];
            bool on;
            bool safe;
        } power;
        struct {
            char name[PS_NAME_MAX];
        } update;
    } data;
} ps_command_intent;

typedef struct ps_material_preset {
    const char *name;
    float toolhead_c;
    float bed_c;
} ps_material_preset;

const char *ps_intent_kind_name(ps_intent_kind kind);
const char *ps_home_axes_name(ps_home_axes axes);
const char *ps_heater_target_name(ps_heater_target target);
const char *ps_estop_mode_name(ps_estop_mode mode);
const ps_material_preset *ps_intent_preset(uint8_t index);
int ps_intent_preset_index(const char *name);

ps_command_intent ps_intent_make(ps_intent_kind kind);
ps_command_intent ps_intent_home(ps_home_axes axes);
ps_command_intent ps_intent_jog(char axis, float delta_mm, uint32_t feedrate);
ps_command_intent ps_intent_motors_off(void);
ps_command_intent ps_intent_extrude(uint8_t extruder, float delta_mm, float speed_mm_s);
ps_command_intent ps_intent_heater(ps_heater_target target, float target_c);
ps_command_intent ps_intent_preheat(uint8_t preset);
ps_command_intent ps_intent_cooldown(void);
ps_command_intent ps_intent_fan(uint8_t index, uint8_t percent);
ps_command_intent ps_intent_light(uint8_t index, uint8_t percent);
ps_command_intent ps_intent_print_start(const char *filename);
ps_command_intent ps_intent_print(ps_intent_kind kind);
ps_command_intent ps_intent_tune_speed(uint8_t percent);
ps_command_intent ps_intent_tune_flow(uint8_t percent);
ps_command_intent ps_intent_zoffset(float delta_mm);
ps_command_intent ps_intent_estop(ps_estop_mode mode);
ps_command_intent ps_intent_set_spool(uint32_t spool_id);
ps_command_intent ps_intent_select_tool(uint8_t tool);
ps_command_intent ps_intent_bed_mesh_calibrate(void);
ps_command_intent ps_intent_pid_calibrate(ps_heater_target target, float target_c);
ps_command_intent ps_intent_mpc_calibrate(ps_heater_target target, float target_c);
ps_command_intent ps_intent_save_config(void);
ps_command_intent ps_intent_power_toggle(const char *device, bool on, bool safe);
ps_command_intent ps_intent_update_component(const char *name);

/* True when the intent needs explicit confirmation before transmission. */
bool ps_intent_needs_confirm(const ps_command_intent *intent, ps_print_state state);

typedef enum ps_intent_session {
    PS_INTENT_OFFLINE = 0,
    PS_INTENT_READ_ONLY = 1,
    PS_INTENT_CONTROL = 2
} ps_intent_session;

typedef struct ps_intent_context {
    const ps_snapshot *snapshot;
    const ps_capabilities *caps;
    int64_t now_ms;
    ps_intent_session session;
    ps_firmware firmware;
} ps_intent_context;

typedef struct ps_intent_gate {
    uint64_t session_gen;
    uint64_t accepted_gen;
} ps_intent_gate;

/* Validates and consumes one intent against the session generation gate. */
ps_err_t ps_intent_validate(const ps_command_intent *intent, const ps_intent_context *context,
                            ps_intent_gate *gate);

#endif /* PS_INTENT_H */
