/*
 * Purpose: Binds LVGL's partial RGB565 renderer to the platform framebuffer.
 * Ownership: Allocates only the draw buffer inside the caller's ps_app.
 * Threading: Single-threaded; flush runs inside lv_timer_handler().
 * Lifetime: Buffer is freed by ps_app_display_free; LVGL owns windows/widgets.
 * Related: app/ps_app_internal.h, platform/ps_fbdev.h.
 */
#include "app/ps_app_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/ps_time.h"
#include "ui/ps_overlays.h"
#include "ui/ps_ui.h"

static uint32_t tick_cb(void) {
    return (uint32_t)ps_now_ms();
}

static bool write_ready_pid(int fd) {
    char pid[48];
    int length = snprintf(pid, sizeof(pid), "%ld\n", (long)getpid());
    if (length <= 0 || (size_t)length >= sizeof(pid)) {
        return false;
    }
    size_t written = 0;
    while (written < (size_t)length) {
        ssize_t count = write(fd, pid + written, (size_t)length - written);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return false;
        }
        written += (size_t)count;
    }
    return fsync(fd) == 0;
}

/* Only a newly started real framebuffer service can acknowledge this transaction. */
static bool mark_display_ready(void) {
    static const char suffix[] = "/picoscreen";
    static const char lock[] = "/.picoscreen-install.lock";
    char path[512], tmp[48];
    ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (n <= (ssize_t)(sizeof(suffix) - 1) || (size_t)n == sizeof(path) - 1) {
        return true;
    }
    path[n] = '\0';
    char *tail = path + n - (sizeof(suffix) - 1);
    if (strcmp(tail, suffix) || (size_t)(tail - path) + sizeof(lock) > sizeof(path)) {
        return true;
    }
    memcpy(tail, lock, sizeof(lock));
    int dir = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dir < 0) {
        return errno == ENOENT;
    }
    struct stat state;
    if (fstatat(dir, "restart-state.json", &state, AT_SYMLINK_NOFOLLOW) != 0) {
        bool absent = errno == ENOENT;
        close(dir);
        return absent;
    }
    if (!S_ISREG(state.st_mode)) {
        close(dir);
        return false;
    }
    snprintf(tmp, sizeof(tmp), "display-ready.%ld", (long)getpid());
    bool recorded = false;
    int fd = openat(dir, tmp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd >= 0) {
        bool written = write_ready_pid(fd);
        int closed = close(fd);
        if (written && closed == 0 && renameat(dir, tmp, dir, "display-ready") == 0) {
            recorded = fsync(dir) == 0;
            if (!recorded)
                (void)unlinkat(dir, "display-ready", 0);
        }
        (void)unlinkat(dir, tmp, 0);
    }
    close(dir);
    return recorded;
}

static void flush_cb(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    ps_app *app = lv_display_get_user_data(display);
    if (app != NULL) {
        bool backing = app->fb.mem != NULL || app->fb.pwrite_mode;
        if (!ps_fbdev_present(&app->fb, area->x1, area->y1, area->x2, area->y2,
                              (const uint16_t *)pixels, lv_area_get_width(area))) {
            app->display_frame_failed = true;
        }
        if (backing) {
            app->flushes++;
        }
        /* LVGL splits full-width invalidations into successive horizontal bands.
         * A partial dirty refresh must never attest to pixels it did not write. */
        if (!app->display_ready && area->x1 <= 0 && area->x2 >= app->fb.width - 1 &&
            area->y1 <= app->display_ready_rows && area->y2 >= app->display_ready_rows) {
            app->display_ready_rows = area->y2 + 1;
        }
        if (lv_display_flush_is_last(display)) {
            if (!app->display_ready && !app->fb.mem_owned && app->fb.fd >= 0) {
                if (!app->display_frame_failed && app->display_ready_rows >= app->fb.height) {
                    app->display_ready = mark_display_ready();
                }
                app->display_frame_retry = !app->display_ready && app->display_frame_retries < 3;
            }
            app->display_frame_failed = false;
            app->display_ready_rows = 0;
        }
    }
    lv_display_flush_ready(display);
}

static void display_refresh_ready(lv_event_t *event) {
    ps_app *app = lv_event_get_user_data(event);
    if (app->display_frame_retry) {
        app->display_frame_retry = false;
        app->display_frame_retries++;
        /* LVGL has cleared the preceding invalid areas by REFR_READY. */
        lv_obj_invalidate(lv_display_get_screen_active(app->display));
    }
}

ps_err_t ps_app_display_init(ps_app *app) {
    uint32_t bytes;
    if (app == NULL || app->fb.width <= 0 || app->fb.height <= 0) {
        return PS_ERR_INVALID;
    }
    bytes = (uint32_t)(((size_t)app->fb.width * (size_t)app->fb.height / 10u) * sizeof(uint16_t));
    bytes &= ~3u;
    if (bytes < 1024u) {
        bytes = 1024u;
    }
    app->draw_buf = malloc(bytes);
    if (app->draw_buf == NULL) {
        return PS_ERR_NOMEM;
    }
    lv_tick_set_cb(tick_cb);
    app->display = lv_display_create(app->fb.width, app->fb.height);
    if (app->display == NULL) {
        free(app->draw_buf);
        app->draw_buf = NULL;
        return PS_ERR_NOMEM;
    }
    lv_display_set_user_data(app->display, app);
    lv_display_set_color_format(app->display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(app->display, app->draw_buf, NULL, bytes,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(app->display, flush_cb);
    lv_display_add_event_cb(app->display, display_refresh_ready, LV_EVENT_REFR_READY, app);
    return PS_OK;
}

static int32_t clamp_percent(int32_t percent) {
    if (percent < 0) {
        return 0;
    }
    if (percent > 100) {
        return 100;
    }
    return percent;
}

static void apply_display_brightness(ps_app *app, int32_t percent) {
    percent = clamp_percent(percent);
    if (app->backlight.fd >= 0) {
        if (app->backlight.applied == percent) {
            app->display_brightness = percent;
            app->display_brightness_valid = true;
            return;
        }
    } else if (app->display_brightness_valid && app->display_brightness == percent) {
        return;
    }
    app->display_brightness = percent;
    app->display_brightness_valid = true;
    (void)ps_backlight_apply(&app->backlight, percent);
}

void ps_app_display_power(ps_app *app) {
    bool fault;
    bool sleeping;
    ps_ambient_overlay_t ambient = PS_AMBIENT_OVERLAY_NONE;
    bool blank = false;
    int32_t brightness;
    if (app == NULL) {
        return;
    }
    fault = ps_overlays_fault_active();
    sleeping = app->power.state == PS_POWER_OFF;
    if (fault) {
        ambient = PS_AMBIENT_OVERLAY_NONE;
        blank = false;
        brightness = 100;
    } else if (sleeping && app->model.ambient_mode == 2) {
        ambient = PS_AMBIENT_OVERLAY_AOD;
        blank = false;
        brightness = app->model.ambient_brightness;
        if (brightness < 10) {
            brightness = 10;
        }
        if (brightness > 100) {
            brightness = 100;
        }
    } else {
        ambient = PS_AMBIENT_OVERLAY_NONE;
        blank = sleeping;
        if (sleeping) {
            brightness = 0;
        } else if (app->power.state == PS_POWER_DIM) {
            brightness = app->power.dim_percent;
        } else {
            brightness = app->backlight.percent;
        }
    }
    ps_overlays_set_ambient(ambient);
    if (app->display_blank_target != blank) {
        app->display_blank_target = blank;
        if (blank)
            ps_fbdev_clear(&app->fb);
        (void)ps_fbdev_set_blank(&app->fb, blank);
        if (!blank && lv_screen_active())
            lv_obj_invalidate(lv_screen_active());
    }
    apply_display_brightness(app, brightness);
}

bool ps_app_display_dark(ps_app *app) {
    bool sleeping;
    bool fault;
    bool timers_disabled;
    if (app == NULL) {
        return false;
    }
    sleeping = app->power.state == PS_POWER_OFF;
    fault = ps_overlays_fault_active();
    timers_disabled = sleeping && app->model.ambient_mode != 2 && !fault;
    if (timers_disabled != app->display_dark) {
        app->display_dark = timers_disabled;
        ps_ui_set_display_dark(timers_disabled);
    }
    return timers_disabled;
}

void ps_app_display_free(ps_app *app) {
    if (app == NULL) {
        return;
    }
    free(app->draw_buf);
    app->draw_buf = NULL;
    app->display = NULL;
    app->indev = NULL;
}
