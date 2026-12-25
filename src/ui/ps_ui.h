/*
 * Purpose: Public UI facade: builds the shell, screens, subjects, and theme.
 * Ownership: Module owns the model copy and widget tree under the given parent.
 * Threading: Single UI thread; no I/O, no backend calls.
 * Lifetime: Model is copied; layout is read-only; widgets are LVGL-owned.
 * Related: ui/ps_shell.c, ui/screens, layout/ps_layout.h
 */
#ifndef PS_UI_H
#define PS_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_i18n.h"
#include "layout/ps_breakpoint.h"
#include "layout/ps_hw_guard.h"
#include "layout/ps_layout.h"
#include "ui/ps_ui_types.h"
#include "ui/screens_ids.h"

#include "lvgl.h"

typedef struct ps_ui_ctx {
    const ps_ui_model *model;
    const ps_layout *layout;
    ps_guard_ctx guard;
    ps_breakpoint bp;
} ps_ui_ctx;

void ps_ui_init(void);
/* Supply the physical panel diagonal after init and before building the UI. */
void ps_ui_set_panel_diagonal(int32_t tenths);
/* Selects the layout file used by ps_ui_init; call before init. */
void ps_ui_set_layout_path(const char *path);
void ps_ui_build(lv_obj_t *parent, const ps_ui_model *model);
void ps_ui_set_model(const ps_ui_model *model);
void ps_ui_apply(void);
void ps_ui_show_screen(int32_t index);
void ps_ui_rebuild(void);
/* Rebuilds only the active screen; keeps shell/nav alive for cheap tab switches. */
void ps_ui_refresh_screen(void);

/* Per-tab state memory: active sub-tab (and internal scroll memory) survives
 * main tab switches. `screen` is a PS_SCREEN_ID_* value; invalid/default
 * sub-tabs resolve to the screen's root view. */
int32_t ps_ui_screen_subtab(int32_t screen);
void ps_ui_set_screen_subtab(int32_t screen, int32_t subtab);
/* Resets one tab to its root view (sub-tab/root folder/scroll) and rebuilds it
 * when active. Used by sidebar re-tap and sub-tab double-tap shortcuts. */
void ps_ui_tab_root(int32_t screen);
/* Returns true when a repeat tap on an active sub-tab was handled as the
 * 450 ms double-tap root shortcut; single/different taps return false. */
bool ps_ui_subtab_pressed(int32_t screen, int32_t subtab);

/* Cross-tab return stack (bounded depth 8). Push the source screen/sub-tab
 * before opening a subpage in another tab; Back pops the exact origin. */
void ps_ui_nav_reset(void);
void ps_ui_nav_push(int32_t from_screen, int32_t from_subtab);
bool ps_ui_nav_back(void);
int32_t ps_ui_nav_depth(void);
void ps_ui_theme_toggle(void);
void ps_ui_set_seed(uint32_t seed);
/* Pauses app-owned UI timers while the display is blanked. */
void ps_ui_set_display_dark(bool dark);

/* Called after a user-driven theme/seed change so the app can keep its
 * authoritative model and settings in sync. Single UI thread only. */
typedef void (*ps_ui_theme_observer)(ps_ui_m3_mode_t mode, uint32_t seed, void *user);
void ps_ui_set_theme_observer(ps_ui_theme_observer observer, void *user);

/* Settings changed from System screens; the app applies hardware, persists,
 * and updates its authoritative model. Values passed are clamped/validated. */
typedef enum ps_ui_setting_kind {
    PS_UI_SETTING_BACKLIGHT = 0,
    PS_UI_SETTING_ROTATION = 1,
    PS_UI_SETTING_AUTO_SLEEP = 2,
    PS_UI_SETTING_MOTION_LEVEL = 3,
    PS_UI_SETTING_FONT,
    PS_UI_SETTING_MOTION_SPEED,
    PS_UI_SETTING_SLEEP_DURING_PRINT,
    PS_UI_SETTING_AMBIENT_MODE,
    PS_UI_SETTING_AMBIENT_BRIGHTNESS,
    PS_UI_SETTING_AMBIENT_CONTENT,
    PS_UI_SETTING_AMBIENT_PIXEL_SHIFT,
    PS_UI_SETTING_ESTOP_MODE,
    PS_UI_SETTING_TOUCH_LOCK_HOLD,
    PS_UI_SETTING_FAULT_ATTENTION,
    PS_UI_SETTING_LOG_LEVEL,
    PS_UI_SETTING_LANGUAGE,
    PS_UI_SETTING_AUTO_RECONNECT,
    PS_UI_SETTING_RETRY_DELAY,
    PS_UI_SETTING_FIRST_RUN_COMPLETE,
    PS_UI_SETTING_DEV_MODE,
    PS_UI_SETTING_PROFILE,
    PS_UI_SETTING_SHOW_GRAPH,
    PS_UI_SETTING_OVERVIEW_MODE,
    PS_UI_SETTING_GRAPH_HISTORY_PTS,
    PS_UI_SETTING_THUMBNAILS,
    PS_UI_SETTING_ANIMATIONS,
    PS_UI_SETTING_POLL_RATE_HZ,
    PS_UI_SETTING_CHANGED_ONLY,
    PS_UI_SETTING_CONSOLE_LIMIT,
    PS_UI_SETTING_DEBUG_OVERLAY,
    PS_UI_SETTING_TOUCH_TARGETS,
    PS_UI_SETTING_ACTIVE_SHEET,
    PS_UI_SETTING_SHEET_OFFSET_0,
    PS_UI_SETTING_SHEET_OFFSET_1,
    PS_UI_SETTING_SHEET_OFFSET_2,
    PS_UI_SETTING_SHEET_OFFSET_3,
    PS_UI_SETTING_MPC_FAN_BREAKPOINTS,
    PS_UI_SETTING_MPC_AMBIENT_SENSOR,
    PS_UI_SETTING_FILE_LAYOUT,
    PS_UI_SETTING_SCREEN_DIAGONAL, /* value: tenths of inch; 0=auto, 35,43,50,70 */
    /* action kinds; value ignored unless noted */
    PS_UI_SETTING_RECONNECT,
    PS_UI_SETTING_USB_REFRESH,
    PS_UI_SETTING_MARK_SERVICED, /* value: 0 carbon, 1 nozzle, 2 lube */
    PS_UI_SETTING_ACK_EVENTS,
    PS_UI_SETTING_EXPORT_CONFIG,
    PS_UI_SETTING_RESTORE_CONFIG,
    PS_UI_SETTING_RESET_CONFIG,
    PS_UI_SETTING_CONSOLE_DIRECTION,
    /* Alias matching settings.def naming; same numeric value as TOUCH_LOCK_HOLD. */
    PS_UI_SETTING_TOUCH_LOCK_HOLD_MS = PS_UI_SETTING_TOUCH_LOCK_HOLD
} ps_ui_setting_kind;
typedef void (*ps_ui_setting_observer)(ps_ui_setting_kind kind, int32_t value, void *user);
void ps_ui_set_setting_observer(ps_ui_setting_observer observer, void *user);
void ps_ui_notify_setting(ps_ui_setting_kind kind, int32_t value);

/* Serializes the current configuration for the System preview pane. The
 * provider returns the byte length written (NUL-terminated by the facade), or
 * 0 on failure/insufficient capacity. */
typedef size_t (*ps_ui_cfg_preview_cb)(char *out, size_t cap, void *user);
void ps_ui_set_cfg_preview_provider(ps_ui_cfg_preview_cb cb, void *user);
size_t ps_ui_cfg_preview(char *out, size_t cap);

/* String setting access for System screens; keys are "section.key". */
typedef bool (*ps_ui_cfg_get_cb)(const char *key, char *out, size_t cap, void *user);
typedef bool (*ps_ui_cfg_set_cb)(const char *key, const char *value, void *user);
void ps_ui_set_cfg_io(ps_ui_cfg_get_cb get, ps_ui_cfg_set_cb set, void *user);
void ps_ui_cfg_reloaded(void);
bool ps_ui_cfg_get(const char *key, char *out, size_t cap);
bool ps_ui_cfg_set(const char *key, const char *value);

typedef bool (*ps_ui_cfg_reset_cb)(const char *key, void *user);
void ps_ui_set_cfg_reset_provider(ps_ui_cfg_reset_cb cb, void *user);
bool ps_ui_cfg_reset(const char *key);

/* System screen actions (config backup/restore, wizard); observer selects handler. */
typedef enum ps_ui_action {
    PS_UI_ACTION_RECONNECT = 0,
    PS_UI_ACTION_EXPORT_SETTINGS,
    PS_UI_ACTION_IMPORT_SETTINGS,
    PS_UI_ACTION_RESET_SETTINGS,
    PS_UI_ACTION_OPEN_SETUP_WIZARD,
    PS_UI_ACTION_SAVE_CONFIG,
    PS_UI_ACTION_PRINTER_SWITCH, /* arg: printer profile index */
    PS_UI_ACTION_EJECT_USB,
    PS_UI_ACTION_UPDATE_CHECK,
    PS_UI_ACTION_INSTALL_PREPARE,
    PS_UI_ACTION_INSTALL_CONFIRM,         /* arg: self_install_offer_id */
    PS_UI_ACTION_INSTALL_CONFIRM_UNKNOWN, /* arg: same ID, with explicit unknown identity consent */
    PS_UI_ACTION_INSTALL_CANCEL           /* arg: self_install_offer_id */
} ps_ui_action;
/* Returns true when the action was accepted or completed; false on failure/unavailable. */
typedef bool (*ps_ui_action_observer)(ps_ui_action action, int32_t arg, void *user);
void ps_ui_set_action_observer(ps_ui_action_observer observer, void *user);
/* Returns the observer result, or false when no observer or policy gate rejects the action. */
bool ps_ui_request_action(ps_ui_action action, int32_t arg);

int32_t ps_ui_screen_count(void);
bool ps_ui_screen_eligible(int32_t index);
const ps_ui_model *ps_ui_model_get(void);
#define PS_UI_TR(key) PS_TR(key, ps_ui_model_get()->language)
lv_obj_t *ps_ui_layer(void);
const ps_ui_ctx *ps_ui_ctx_get(void);

/* Copies the retained hotend/bed/chamber/mcu/host samples oldest-first into out.
 * Returns the number written (at most max and PS_UI_TEMP_HISTORY_MAX).
 * The ring survives screen rebuilds and is fed from each ps_ui_apply(). */
size_t ps_ui_temp_history(ps_temp_sample_t *out, size_t max);
/* Drop previous printer samples and recreate plotted series on the next model. */
void ps_ui_temp_history_reset(void);

/* Screen factories; one per screens.def entry. */
lv_obj_t *ps_screen_home(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_screen_print(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_screen_console(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_screen_system(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_screen_dev(lv_obj_t *parent, const ps_ui_ctx *ctx);
#if PS_TIER_ID >= 3
lv_obj_t *ps_screen_spools(lv_obj_t *parent, const ps_ui_ctx *ctx);
#endif

/* Console Tune pane; lives in ps_console_tune.c to keep each file small. */
lv_obj_t *ps_console_tune_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);

/* Selects the Console tab used when the screen is next built (simulator). */
void ps_console_show_tab(int32_t index);

#endif /* PS_UI_H */
