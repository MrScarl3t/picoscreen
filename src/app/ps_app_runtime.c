/*
 * Purpose: Resets runtime state and disables failed touch input.
 * Ownership: Mutates only caller-owned app state and models.
 * Threading: Single runtime poll-loop and UI owner.
 * Lifetime: App owns the state and callbacks do not retain borrowed pointers.
 * Related: app/ps_app.c, app/ps_app_runtime_internal.h.
 */
#include "app/ps_app_runtime_internal.h"

#include <string.h>

#include "core/ps_time.h"
void ps_app_touch_disable(ps_app *app) {
    ps_evdev_close(&app->touch);
    if (app->indev != NULL) {
        if (app->display != NULL)
            lv_indev_delete(app->indev);
        app->indev = NULL;
    }
    app->touch_ready = false;
    app->touch_retry_ms = ps_now_ms() + 2000;
    app->touch_last.pressed = false;
    app->touch_last.raw_x = 0;
    app->touch_last.raw_y = 0;
    app->touch_down = false;
    app->last_touch_ms = ps_now_ms() - PS_APP_TOUCH_ACTIVE_MS;
    app->touch_count = 0;
    app->touch_head = 0;
    app->touch_tail = 0;
}

void ps_app_reset_runtime(ps_app *app) {
#if PS_TIER_ID >= 3
    app->update_install = NULL;
#endif
    memset(&app->device_cfg, 0, sizeof(app->device_cfg));
    app->device_cfg_path[0] = '\0';
    app->device_cfg_ready = false;
    memset(&app->fb, 0, sizeof(app->fb));
    app->fb.fd = -1;
    app->touch.fd = -1;
    app->touch_ready = false;
    app->touch_retry_ms = 0;
    app->backlight.fd = -1;
    app->backlight.max_value = 0;
    app->backlight.percent = 0;
    app->backlight.applied = 0;
    app->backlight.path[0] = '\0';
    app->display = NULL;
    app->display_ready = false;
    app->display_frame_failed = false;
    app->display_frame_retry = false;
    app->display_frame_retries = 0;
    app->display_blank_target = false;
    app->display_ready_rows = 0;
    app->indev = NULL;
    app->draw_buf = NULL;
    app->session_ready = false;
    ps_usb_mount_init(&app->usb_mount);
    app->next_usb_poll_ms = 0;
    ps_http_async_reset(&app->files.job);
    ps_http_async_reset(&app->usb.job);
#if PS_TIER_ID >= 3
    ps_http_async_reset(&app->spools.job);
#endif
#if PS_TIER_ID >= 3
    ps_http_async_reset(&app->updates.job);
#endif
    app->next_diag_ms = 0;
    app->sequence = 0;
    app->link_seen = 0;
    app->stale_seen = false;
    app->touch_last = (ps_app_touch_sample){0};
    app->touch_down = false;
    app->last_touch_ms = 0;
    app->display_dark = false;
    app->display_brightness = 0;
    app->display_brightness_valid = false;
    app->caps_live = false;
    app->console_seeded = false;
    app->console_retry_ms = 0;
    ps_http_async_reset(&app->seed_job);
    app->kinematics_seeded = false;
    app->kinematics_retry_ms = 0;
    app->kinematics_path = 0;
    app->calibration_seeded = false;
    app->calibration_retry_ms = 0;
    app->calibration_path = 0;
    app->calibration_shares_job = false;
    ps_http_response_reset(&app->startup_resp);
    app->touch_head = 0;
    app->touch_tail = 0;
    app->touch_count = 0;
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
    app->wake_ready = false;
    app->started_ms = 0;
    app->deadline_ms = 0;
    app->flushes = 0;
    app->bench = false;
    app->config_dirty = false;
    app->config_save_due_ms = 0;
    app->ui_refresh_pending = false;
    app->ui_model_hash = 0;
    app->ui_model_hash_valid = false;
}
