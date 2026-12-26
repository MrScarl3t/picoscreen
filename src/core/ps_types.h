/*
 * Purpose: Defines fixed-size printer domain types with no I/O or heap use.
 * Ownership: Callers own all structs; strings are inline bounded arrays.
 * Threading: Plain values; concurrent mutation requires external synchronization.
 * Lifetime: Values are copyable and valid for the caller's storage lifetime.
 * Related: core/ps_snapshot.h, core/ps_budget.h, net/ps_moonraker.h.
 */
#ifndef PS_TYPES_H
#define PS_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PS_HOST_MAX 64
#define PS_NAME_MAX 64
#define PS_FILENAME_MAX 128
#define PS_MESSAGE_MAX 128
/* Shared fixed entry width for the session ring and both UI model copies. */
#define PS_CONSOLE_ENTRY_BYTES 160
#define PS_VERSION_MAX 48
#define PS_OBJECT_NAME_MAX 48
/* Centauri/Cosmos exposes 126 objects; keep headroom for larger configs. */
#define PS_MAX_OBJECTS 192
#define PS_MAX_COMPONENTS 32
#define PS_MAX_EXCLUDED 16
/* Active exclude_object names mirrored into the UI; bounded for fixed storage. */
#define PS_SNAPSHOT_OBJECTS_MAX 32
#define PS_MESH_MAX 9

typedef enum ps_firmware {
    PS_FIRMWARE_UNKNOWN = 0,
    PS_FIRMWARE_KLIPPER = 1,
    PS_FIRMWARE_KALICO = 2
} ps_firmware;

typedef enum ps_app_kind {
    PS_APP_KIND_UNKNOWN = 0,
    PS_APP_KIND_MOONRAKER = 1,
    PS_APP_KIND_COSMOS = 2
} ps_app_kind;

typedef enum ps_print_state {
    PS_PRINT_UNKNOWN = 0,
    PS_PRINT_STANDBY = 1,
    PS_PRINT_PRINTING = 2,
    PS_PRINT_PAUSED = 3,
    PS_PRINT_COMPLETE = 4,
    PS_PRINT_ERROR = 5,
    PS_PRINT_CANCELLED = 6
} ps_print_state;

typedef struct ps_printer_id {
    char host[PS_HOST_MAX];
    uint16_t port;
    char name[PS_NAME_MAX];
} ps_printer_id;

typedef struct ps_heater_state {
    bool present;
    float current_c;
    float target_c;
} ps_heater_state;

/* Read-only temperature sensor (host CPU, MCU board, chamber probe). */
typedef struct ps_sensor_state {
    bool present;
    float current_c;
} ps_sensor_state;

/* Part-cooling fan output; percent is 0..100. */
typedef struct ps_fan_state {
    bool present;
    float percent;
} ps_fan_state;

enum ps_capability_flag {
    PS_CAP_EXTRUDER = 1u << 0,
    PS_CAP_HEATER_BED = 1u << 1,
    PS_CAP_CHAMBER = 1u << 2,
    PS_CAP_PROBE = 1u << 3,
    PS_CAP_BED_MESH = 1u << 4,
    PS_CAP_INPUT_SHAPER = 1u << 5,
    PS_CAP_MPC = 1u << 6,
    PS_CAP_FILAMENT_SENSOR = 1u << 7,
    PS_CAP_MMU = 1u << 8,
    PS_CAP_AFC = 1u << 9,
    PS_CAP_CAMERA = 1u << 10,
    PS_CAP_SPOOLMAN = 1u << 11,
    PS_CAP_TOOLHEAD = 1u << 12,
    PS_CAP_GCODE_MOVE = 1u << 13,
    PS_CAP_PRINT_STATS = 1u << 14,
    PS_CAP_VIRTUAL_SDCARD = 1u << 15,
    PS_CAP_EXCLUDE_OBJECT = 1u << 16,
    PS_CAP_FAN = 1u << 17,
    PS_CAP_LIGHT = 1u << 18,
    PS_CAP_JOB_QUEUE = 1u << 19,
    PS_CAP_HISTORY = 1u << 20,
    PS_CAP_POWER = 1u << 21,
    PS_CAP_UPDATE = 1u << 22,
    PS_CAP_TEMP_SENSOR = 1u << 23,
    PS_CAP_PURGE_LINE = 1u << 24,
    PS_CAP_FILAMENT_MACROS = 1u << 25,
    PS_CAP_DRYER = 1u << 26,
    PS_CAP_RESONANCE_TESTER = 1u << 27,
    PS_CAP_SCREWS_TILT = 1u << 28
};

typedef struct ps_capabilities {
    uint32_t flags;
    uint16_t object_count;
    bool truncated;
    char objects[PS_MAX_OBJECTS][PS_OBJECT_NAME_MAX];
} ps_capabilities;

typedef struct ps_server_info {
    char moonraker_version[PS_VERSION_MAX];
    char klippy_version[PS_VERSION_MAX];
    char klippy_state[PS_VERSION_MAX];
    char api_version[PS_VERSION_MAX];
    char hostname[PS_NAME_MAX];
    char state_message[PS_MESSAGE_MAX];
    char warning[PS_MESSAGE_MAX];
    char app_name[PS_NAME_MAX];
    char software_version[PS_VERSION_MAX];
    char mcu_app[PS_NAME_MAX];
    ps_firmware firmware;
    ps_app_kind app;
    bool has_warnings;
    bool has_failed_components;
    bool has_job_queue;
    bool has_history;
    bool has_spoolman;
    bool has_power;
    bool has_update;
    bool has_camera;
} ps_server_info;

typedef struct ps_snapshot {
    ps_printer_id printer;
    ps_print_state state;
    ps_heater_state hotend;
    ps_heater_state bed;
    ps_heater_state chamber;
    float progress;
    float speed_factor;
    float flow_factor;
    uint32_t print_duration_s;
    uint32_t estimated_total_s;
    uint32_t file_position;
    uint8_t homed_axes;
    ps_sensor_state host_temp;
    ps_sensor_state mcu_temp;
    /* Precedence (0 none, 1 nozzle MCU, 2 other MCU, 3 mainboard MCU) of mcu_temp. */
    uint8_t mcu_temp_priority;
    ps_fan_state fan;
    bool light_present;
    bool light_on;
    uint8_t light_percent;
    bool z_offset_present;
    float z_offset_mm;
    bool layers_present;
    uint16_t layer;
    uint16_t total_layers;
    bool filament_used_valid;
    float filament_used_mm;
    uint8_t excluded_count;
    char excluded[PS_MAX_EXCLUDED][PS_NAME_MAX];
    uint8_t object_count;
    char objects[PS_SNAPSHOT_OBJECTS_MAX][PS_NAME_MAX];
    bool pressure_advance_valid;
    float pressure_advance;
    bool max_accel_valid;
    float max_accel;
    bool max_velocity_valid;
    float max_velocity;
    bool mesh_valid;
    uint8_t mesh_rows;
    uint8_t mesh_cols;
    float mesh[PS_MESH_MAX][PS_MESH_MAX];
    char mesh_profile[PS_NAME_MAX];
    uint64_t sequence;
    int64_t updated_monotonic_ms;
    char filename[PS_FILENAME_MAX];
    char message[PS_MESSAGE_MAX];
} ps_snapshot;

const char *ps_print_state_name(ps_print_state state);
ps_print_state ps_print_state_from_string(const char *text);
bool ps_print_state_is_active(ps_print_state state);
const char *ps_firmware_name(ps_firmware firmware);

#endif
