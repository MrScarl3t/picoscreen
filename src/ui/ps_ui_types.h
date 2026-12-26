/*
 * Purpose: Defines the immutable UI view model handed from the session to screens.
 * Ownership: Caller owns the struct; UI copies what it needs.
 * Threading: Values are passed on the UI thread only.
 * Lifetime: Fixed arrays with bounded strings; no pointers inside.
 * Related: ui/ps_subjects.c, ui/ps_shell.c, sim/ps_mock.c
 */
#ifndef PS_UI_TYPES_H
#define PS_UI_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "core/ps_types.h"
#include "ps_build_config.h"
#include "ui/widgets/ps_ui_widgets.h"

#if PS_TIER_ID >= 3
#include "core/ps_spools.h"
#endif
#if PS_TIER_ID >= 3
#include "core/ps_updates.h"
#endif
#include "core/ps_diag.h"
#include "net/ps_session_merge.h"
#include "platform/ps_host_metrics.h"

#define PS_UI_FILES_MAX 16
#define PS_UI_USB_FILES_MAX 16
#define PS_UI_QUEUE_MAX 8
#define PS_UI_HISTORY_MAX 12
#define PS_UI_ALERTS_MAX 4
#define PS_UI_COLORS_MAX 64
#define PS_UI_CONSOLE_LINES 24
#define PS_UI_CONSOLE_WIDTH PS_CONSOLE_ENTRY_BYTES
#define PS_UI_FANS_MAX 3
#define PS_UI_PATH_MAX 192
#define PS_UI_THUMB_MAX 160
#define PS_UI_FILAMENT_TYPE_MAX 24

typedef enum ps_console_direction {
    PS_CONSOLE_TOP_TO_BOTTOM = 0,
    PS_CONSOLE_BOTTOM_TO_TOP = 1,
} ps_console_direction;

typedef enum ps_ui_install_phase {
    PS_UI_INSTALL_IDLE = 0,
    PS_UI_INSTALL_PREPARING,
    PS_UI_INSTALL_CONFIRM_READY,
    PS_UI_INSTALL_CONFIRMING,
    PS_UI_INSTALL_LAUNCHING,
    PS_UI_INSTALL_ACCEPTED,
    PS_UI_INSTALL_FAILED,
    PS_UI_INSTALL_UNKNOWN,
} ps_ui_install_phase;
#define PS_UI_HISTORY_STATUS_MAX 24
#define PS_UI_TEMP_HISTORY_MAX 128
#define PS_UI_EXCLUDED_MAX 16
#define PS_UI_OBJECTS_MAX 32

typedef struct ps_temp_sample {
    int64_t at_ms;
    float hotend_c;
    float bed_c;
    float chamber_c;
    float mcu_c;
    float host_c;
} ps_temp_sample_t;

typedef struct ps_ui_file {
    char name[PS_FILENAME_MAX];
    char path[PS_UI_PATH_MAX];
    char thumbnail[PS_UI_THUMB_MAX];
    char filament_type[PS_UI_FILAMENT_TYPE_MAX];
    uint64_t size;
    int64_t modified;
    uint32_t minutes;
    float grams;
} ps_ui_file;

typedef struct ps_ui_queue_item {
    char name[PS_FILENAME_MAX];
    uint32_t minutes;
} ps_ui_queue_item;

typedef struct ps_ui_history_item {
    char name[PS_FILENAME_MAX];
    char status[PS_UI_HISTORY_STATUS_MAX];
    uint32_t minutes;
    float grams;
} ps_ui_history_item;

typedef enum ps_link_state {
    PS_LINK_DISCONNECTED = 0,
    PS_LINK_CONNECTING,
    PS_LINK_LIVE,
    PS_LINK_STALE
} ps_link_state;

typedef struct ps_ui_model {
    ps_snapshot snap;
    ps_capabilities caps;
    ps_firmware firmware;
    char moonraker_version[PS_VERSION_MAX];
    char klipper_version[PS_VERSION_MAX];
    uint8_t toolheads;
    ps_calibration cal;

    float z_offset;
    bool z_offset_valid;
    uint16_t layer;
    uint16_t layers;
    bool layers_valid;
    uint32_t eta_s;
    int32_t pid_temp;
    int32_t pid_target;

    float mcu_temp_c;
    bool mcu_temp_valid;
    float host_temp_c;
    bool host_temp_valid;
    ps_host_metrics host_metrics;
    /* Deterministic LAN fixture for simulator captures. */
    bool mock_host_metrics;
    bool mock_usb_lan;

    bool light_on;
    bool light_valid;
    uint8_t fans[PS_UI_FANS_MAX];
    uint8_t fan_count;
    bool fans_valid;

    /* Current job file metadata, fetched asynchronously by app/ps_app_files. */
    uint32_t current_estimated_s;
    float current_filament_g;
    char current_thumbnail[PS_UI_THUMB_MAX];
    bool current_meta_valid;

    char excluded[PS_UI_EXCLUDED_MAX][PS_NAME_MAX];
    uint8_t excluded_count;
    char objects[PS_UI_OBJECTS_MAX][PS_NAME_MAX];
    uint8_t object_count;

    char colors[PS_UI_COLORS_MAX][24];
    uint8_t color_count;
    uint8_t active_color;

    char alerts[PS_UI_ALERTS_MAX][PS_MESSAGE_MAX];
    uint8_t alert_count;

    ps_ui_file files[PS_UI_FILES_MAX];
    uint8_t file_count;
    uint32_t job_thumb_revision;
    bool usb_present;
    bool usb_refreshing;
    char usb_mount[PS_UI_PATH_MAX];
    ps_ui_file usb_files[PS_UI_USB_FILES_MAX];
    uint8_t usb_file_count;
    ps_ui_queue_item queue[PS_UI_QUEUE_MAX];
    uint8_t queue_count;
    ps_ui_history_item history[PS_UI_HISTORY_MAX];
    uint8_t history_count;
    uint32_t modules;

    /* Entries are copied oldest to newest; console_seq identifies the newest. */
    char console[PS_UI_CONSOLE_LINES][PS_UI_CONSOLE_WIDTH];
    uint8_t console_count;
    uint32_t console_seq;
    ps_console_direction console_direction;

    char gcode[96];
    /* Discovered printer kinematics: CoreXY, Cartesian, Delta; empty until known. */
    char kinematics[16];
    ps_ui_m3_mode_t theme;
    uint32_t seed;
    int32_t rotation;
    int32_t screen_diagonal_tenths; /* 0=auto, 35=3.5in, 43, 50, 70 */
    int32_t backlight;
    int32_t auto_sleep;
    int32_t motion_level;
    int32_t font;
    uint8_t file_layout; /* 0=auto, 1=list, 2=2x2, 3=4x2 */
    int32_t motion_speed;
    bool sleep_during_print;
    int32_t ambient_mode;
    int32_t ambient_brightness;
    int32_t ambient_content;
    bool ambient_pixel_shift;
    int32_t estop_mode;
    int32_t touch_lock_hold_ms;
    int32_t fault_attention;
    int32_t log_level;
    int32_t language; /* index 0=EN,1=NL,2=DE,3=FR,4=ES */
    bool auto_reconnect;
    bool first_run_complete;
    bool dev_mode;
    int32_t profile;
    bool show_graph;
    int32_t overview_mode;
    int32_t graph_history_pts;
    bool thumbnails;
    bool animations;
    int32_t poll_rate_hz;
    bool changed_only;
    int32_t console_limit;
    bool debug_overlay;
    bool touch_targets;
    int32_t network_timeout;
    int32_t maint_carbon_h;
    int32_t maint_nozzle_h;
    int32_t maint_lube_h;
    int32_t active_screen;
    int32_t active_sheet;
    int32_t sheet_offsets_milli[4];
    int32_t mpc_fan_breakpoints;
    bool mpc_ambient_sensor;
    int32_t link_state;
    bool link_stale;
    char klippy_state[PS_VERSION_MAX];
    bool klippy_shutdown;
    uint64_t generation;
    bool control_enabled;
    uint32_t update_pending;
    bool update_restart_required;
    int32_t host_pressure;

#if PS_TIER_ID >= 3
    ps_spools spools;
#endif
#if PS_TIER_ID >= 3
    ps_update_status updates;
    bool updates_refreshing;
    bool updates_installing;
    ps_power_devices power;
    ps_err_t self_update_status;
    char self_update_installed_version[21];
    char self_update_installed_commit[41];
    char self_update_available_version[21];
    char self_update_available_commit[41];
    bool self_install_can_request;
    bool self_install_allow_unknown;
    int32_t self_install_offer_id;
    ps_err_t self_install_error;
    ps_ui_install_phase self_install_phase;
#endif
    ps_diag diag;
} ps_ui_model;

#endif /* PS_UI_TYPES_H */
