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

#include "core/ps_intent_limits.h"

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
    PS_INTENT_QUEUE_ADD,
    PS_INTENT_INPUT_SHAPER,
    PS_INTENT_PROBE_CALIBRATE,
    PS_INTENT_FIRMWARE_RESTART,
    PS_INTENT_HOST_REBOOT,
    PS_INTENT_HOST_SHUTDOWN,
    PS_INTENT_SPOOL_LOAD,
    PS_INTENT_SPOOL_UNLOAD,
    PS_INTENT_EXCLUDE_OBJECT,
    PS_INTENT_SCREEN_LOCK,
    PS_INTENT_GCODE,
    PS_INTENT_SET_ZOFFSET_ABS,
    PS_INTENT_SCREWS_TILT_CALCULATE,
    PS_INTENT_TUNE_ALL_HEATERS,
    PS_INTENT_FILE_DELETE,
    PS_INTENT_FILE_COPY,
    PS_INTENT_SPOOL_WEIGHT,
    PS_INTENT_UPDATE_ALL,
    PS_INTENT_UPDATE_REFRESH,
    PS_INTENT_QUEUE_CLEAR,
    PS_INTENT_TUNE_LIMIT,
    PS_INTENT__COUNT
} ps_intent_kind;

typedef enum ps_tune_limit {
    PS_TUNE_PRESSURE_ADVANCE,
    PS_TUNE_ACCELERATION,
    PS_TUNE_VELOCITY
} ps_tune_limit;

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

typedef struct ps_tune_job {
    ps_heater_target target;
    float target_c;
    bool mpc;
} ps_tune_job;

typedef struct ps_command_intent {
    ps_intent_kind kind;
    uint64_t snapshot_gen;
    bool confirmed;
    uint32_t completion_tag;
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
            uint8_t tool;
            bool heat_bed;
        } preheat;
        struct {
            uint8_t index;
            uint8_t percent;
        } level;
        struct {
            /* Canonical target: "<rel>" under gcodes root or "usb/<rel>" under USB root. */
            char filename[PS_INTENT_PATH_MAX];
            bool truncated;
            bool bed_mesh;
            bool level;
            bool purge;
        } print_start;
        struct {
            uint8_t percent;
        } tune;
        struct {
            ps_tune_limit kind;
            float value;
        } tune_limit;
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
        struct {
            char axis;
        } shaper;
        struct {
            uint32_t spool_id;
            bool load;
        } spool;
        struct {
            char name[PS_NAME_MAX];
        } exclude;
        struct {
            bool locked;
        } lock;
        struct {
            char text[PS_GCODE_MAX];
            bool truncated;
        } gcode;
        struct {
            float offset_mm;
        } zoffset_abs;
        struct {
            uint8_t count;
            ps_tune_job jobs[PS_INTENT_MAX_TUNE_JOBS];
        } tune_all;
        struct {
            char path[PS_INTENT_PATH_MAX];
        } file_delete;
        struct {
            char source[PS_INTENT_PATH_MAX];
            char dest[PS_INTENT_PATH_MAX];
        } file_copy;
        struct {
            uint32_t spool_id;
            float remaining_g;
        } spool_weight;
    } data;
} ps_command_intent;

#define PS_PREHEAT_TOOL_COUNT 4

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
const char *ps_intent_preheat_heater(uint8_t tool);
bool ps_intent_preheat_tool_available(const ps_capabilities *caps, uint8_t tool);

ps_command_intent ps_intent_make(ps_intent_kind kind);
ps_command_intent ps_intent_home(ps_home_axes axes);
ps_command_intent ps_intent_jog(char axis, float delta_mm, uint32_t feedrate);
ps_command_intent ps_intent_motors_off(void);
/* Cold extrude (< PS_INTENT_MIN_EXTRUDE_C) requires intent.confirmed = true. */
ps_command_intent ps_intent_extrude(uint8_t extruder, float delta_mm, float speed_mm_s);
ps_command_intent ps_intent_heater(ps_heater_target target, float target_c);
ps_command_intent ps_intent_preheat(uint8_t preset);
ps_command_intent ps_intent_preheat_tool(uint8_t preset, uint8_t tool, bool heat_bed);
ps_command_intent ps_intent_cooldown(void);
ps_command_intent ps_intent_fan(uint8_t index, uint8_t percent);
ps_command_intent ps_intent_light(uint8_t index, uint8_t percent);
/* Targets are gcode-root relative ("dir/file.gcode") or USB-root prefixed
 * ("usb/file.gcode"); a "gcodes/" prefix is accepted and normalized away. */
ps_command_intent ps_intent_print_start(const char *filename);
ps_command_intent ps_intent_print_start_ex(const char *filename, bool bed_mesh, bool level,
                                           bool purge);
ps_command_intent ps_intent_print(ps_intent_kind kind);
ps_command_intent ps_intent_tune_speed(uint8_t percent);
ps_command_intent ps_intent_tune_flow(uint8_t percent);
ps_command_intent ps_intent_tune_limit(ps_tune_limit kind, float value);
bool ps_intent_tune_limit_bounds(ps_tune_limit kind, float *lo, float *hi);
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
ps_command_intent ps_intent_update_all(void);
ps_command_intent ps_intent_update_refresh(void);
ps_command_intent ps_intent_queue_add(const char *filename);
ps_command_intent ps_intent_input_shaper(char axis);
ps_command_intent ps_intent_probe_calibrate(void);
ps_command_intent ps_intent_firmware_restart(void);
ps_command_intent ps_intent_host_reboot(void);
ps_command_intent ps_intent_host_shutdown(void);
ps_command_intent ps_intent_spool_load(uint32_t spool_id);
ps_command_intent ps_intent_spool_unload(void);
ps_command_intent ps_intent_exclude_object(const char *name);
ps_command_intent ps_intent_screen_lock(bool locked);
ps_command_intent ps_intent_gcode(const char *text);
ps_command_intent ps_intent_zoffset_abs(float offset_mm);
ps_command_intent ps_intent_screws_tilt_calculate(void);
ps_command_intent ps_intent_tune_all_heaters(void);
ps_command_intent ps_intent_file_delete(const char *path);
ps_command_intent ps_intent_file_copy(const char *source, const char *dest);
ps_command_intent ps_intent_spool_weight(uint32_t spool_id, float remaining_g);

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
