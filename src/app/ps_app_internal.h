/*
 * Purpose: Shares the runtime context between the app loop and LVGL display glue.
 * Ownership: ps_app_run owns every field; display helpers borrow the context.
 * Threading: Single-threaded LVGL/render thread only.
 * Lifetime: Pointers live for one ps_app_run call; no heap beyond draw buffers.
 * Related: app/ps_app.c, app/ps_app_display.c, ui/ps_ui.h.
 */
#ifndef PS_APP_INTERNAL_H
#define PS_APP_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "app/ps_app.h"
#include "app/ps_app_caps.h"
#include "app/ps_app_device.h"
#include "app/ps_app_files.h"
#include "app/ps_app_usb.h"
#include "ps_build_config.h"
#if PS_TIER_ID >= 3
#include "app/ps_app_spools.h"
#endif
#if PS_TIER_ID >= 3
#include "app/ps_app_self_update_flow.h"
#include "app/ps_app_updates.h"
#endif
#include "config/ps_device_cfg.h"
#include "core/ps_diag.h"
#include "lvgl.h"
#include "net/ps_http.h"
#include "net/ps_http_async.h"
#include "net/ps_session.h"
#include "platform/ps_backlight.h"
#include "platform/ps_evdev.h"
#include "platform/ps_fbdev.h"
#include "platform/ps_usb_mount.h"
#include "ui/ps_ui_types.h"

typedef struct ps_app_touch_sample {
    bool pressed;
    int32_t x;
    int32_t y;
    int32_t raw_x;
    int32_t raw_y;
} ps_app_touch_sample;

#define PS_APP_TOUCH_QUEUE 32
#define PS_APP_TOUCH_DRAIN_MAX 256
#define PS_APP_TOUCH_ACTIVE_MS 1500
#define PS_APP_TOUCH_TICK_MS 16
#define PS_APP_ACTIVE_TICK_MS 33
#define PS_APP_IDLE_TICK_MS 500
#define PS_APP_CONFIG_SAVE_DEBOUNCE_MS 500

typedef struct ps_app {
    ps_app_options options;
    ps_device_cfg device_cfg;
    char device_cfg_path[PS_DEVICE_CFG_PATH_MAX];
    bool device_cfg_ready;
    ps_fbdev fb;
    ps_evdev touch;
    bool touch_ready;
    ps_backlight backlight;
    ps_power power;
    lv_display_t *display;
    lv_indev_t *indev;
    uint16_t *draw_buf;
    ps_session session;
    bool session_ready;
    ps_app_files files;
    ps_usb_mount usb_mount;
    int64_t next_usb_poll_ms;
    ps_app_usb usb;
#if PS_TIER_ID >= 3
    ps_app_spools spools;
#endif
#if PS_TIER_ID >= 3
    ps_app_updates updates;
    ps_app_update_flow *update_install;
#endif
    ps_diag diag;
    int64_t next_diag_ms;
    ps_ui_model model;
    bool caps_live;
    uint64_t sequence;
    int32_t link_seen;
    bool stale_seen;
    ps_app_touch_sample touch_queue[PS_APP_TOUCH_QUEUE];
    ps_app_touch_sample touch_last;
    bool touch_down;
    int64_t last_touch_ms;
    int64_t touch_retry_ms;
    bool display_dark;
    bool display_ready;
    bool display_frame_failed;
    bool display_frame_retry;
    unsigned display_frame_retries;
    bool display_blank_target;
    int32_t display_ready_rows;
    int32_t display_brightness;
    bool display_brightness_valid;
    bool console_seeded;
    int64_t console_retry_ms;
    /* One active seed request. Only its initiating reader may step it. */
    enum { PS_SEED_CONSOLE, PS_SEED_KINEMATICS, PS_SEED_CALIBRATION } seed_owner;
    ps_http_async seed_job;
    bool kinematics_seeded;
    int64_t kinematics_retry_ms;
    uint8_t kinematics_path;
    bool calibration_seeded;
    int64_t calibration_retry_ms;
    uint8_t calibration_path;
    bool calibration_shares_job;
    /* Borrowed by each synchronous completion handler until it returns. */
    ps_http_response startup_resp;
    uint8_t touch_head;
    uint8_t touch_tail;
    uint8_t touch_count;
    int wake_fds[2];
    bool wake_ready;
    int64_t started_ms;
    int64_t deadline_ms;
    uint64_t flushes;
    bool bench;
    bool config_dirty;
    int64_t config_save_due_ms;
    bool ui_refresh_pending;
    uint64_t ui_model_hash;
    bool ui_model_hash_valid;
} ps_app;

/* Creates LVGL, the partial RGB565 draw buffer, and the fbdev flush path. */
ps_err_t ps_app_display_init(ps_app *app);
/* Registers a pointer indev fed by the evdev polling loop. */
void ps_app_indev_init(ps_app *app);
/* Applies blanking, AOD overlay, fault attention, and backlight for current power. */
void ps_app_display_power(ps_app *app);
/* Pauses UI timers while fully blanked; returns true only when timers must stop. */
bool ps_app_display_dark(ps_app *app);
/* Pure activity predicate shared with offline tick tests. */
bool ps_app_display_active_state(bool touch_down, uint32_t touch_count, int64_t last_touch_ms,
                                 bool animation_running, int64_t now);
/* False while timers/rendering are disabled; AOD and fault keep timers active. */
bool ps_app_loop_timers_enabled(bool dark);
/* Computes the poll timeout, including active/idle caps and job deadlines. */
int ps_app_poll_timeout(const ps_app *app, bool dark, uint32_t idle_ms, int64_t now);
/* Async seeding state machines; exposed for offline loopback-mock tests. */
void ps_app_seed_console(ps_app *app, bool live, int64_t now);
bool ps_app_seed_kinematics(ps_app *app, bool live, int64_t now);
/* Fetches bounded raw printer.cfg includes; true when calibration fields were updated. */
bool ps_app_seed_calibration(ps_app *app, bool live, int64_t now);
/* Advances both config readers, sharing exact-path requests they start together. */
bool ps_app_seed_config(ps_app *app, bool live, int64_t now);
/* Runs the poll loop until a deadline, signal, or fatal poll error. */
ps_err_t ps_app_loop(ps_app *app);
#if PS_TIER_ID >= 3
/* Internal install entry points. The active UI does not invoke them. */
bool ps_app_install_ui_enabled(void);
ps_err_t ps_app_install_prepare(ps_app *app, int64_t now);
ps_err_t ps_app_install_confirm(ps_app *app, int32_t offer_id, int64_t now, bool allow_unknown);
void ps_app_install_copy_model(ps_app *app);
#endif
/* True after SIGINT/SIGTERM or a self-pipe wake request. */
bool ps_app_stop_requested(void);
bool ps_app_stop_open_pipe(ps_app *app);
void ps_app_stop_close_pipe(ps_app *app);
/* Disables touch after an fd error. */
void ps_app_touch_disable(ps_app *app);
/* Drains all bounded evdev frames and feeds queued samples to LVGL. */
void ps_app_touch_poll(ps_app *app);
/* Applies persisted touch bounds; invalid spans clear calibration when requested. */
void ps_app_touch_apply_calibration(ps_app *app, bool clear_invalid);
/* Handles one cfg key/value update; false for unknown keys or invalid values. */
bool ps_app_cfg_set(ps_app *app, const char *key, const char *value);
/* Frees the draw buffer; caller deinitializes LVGL separately. */
void ps_app_display_free(ps_app *app);
/* True for http:// URLs that stay on the local machine. */
bool ps_app_loopback_url(const char *url);
/* Configures and starts the Moonraker session plus the intent sink. */
ps_err_t ps_app_session_open(ps_app *app);
/* Saves debounced config changes when due; reschedules on failure. */
void ps_app_config_tick(ps_app *app, int64_t now);

#endif /* PS_APP_INTERNAL_H */
