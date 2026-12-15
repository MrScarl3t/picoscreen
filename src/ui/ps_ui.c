/*
 * Purpose: Implements the UI facade, model copy, layout load, and screen switching.
 * Ownership: Owns one model copy and the loaded layout; widgets belong to LVGL.
 * Threading: Single UI thread only.
 * Lifetime: Static storage; rebuilds delete and recreate children.
 * Related: ui/ps_ui.h, ui/ps_shell.c, layout/ps_layout.h
 */
#include "ui/ps_ui.h"

#include <stdio.h>
#include <string.h>

#include "core/ps_budget.h"
#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_usb_banner.h"

static ps_ui_model s_model;
static ps_layout s_layout;
static ps_ui_ctx s_ctx;
static lv_obj_t *s_parent;
static lv_obj_t *s_layer;
static char s_layout_path[160] = PS_LAYOUT_DEFAULT_PATH;
static ps_temp_sample_t s_history[PS_UI_TEMP_HISTORY_MAX];
static size_t s_history_head;
static size_t s_history_count;
static ps_ui_theme_observer s_theme_observer;
static void *s_theme_user;
static ps_ui_setting_observer s_setting_observer;
static void *s_setting_user;
static ps_ui_action_observer s_action_observer;
static void *s_action_user;
static ps_ui_cfg_preview_cb s_cfg_preview_cb;
static void *s_cfg_preview_user;
static ps_ui_cfg_get_cb s_cfg_get_cb;
static ps_ui_cfg_set_cb s_cfg_set_cb;
static void *s_cfg_io_user;
static ps_ui_cfg_reset_cb s_cfg_reset_cb;
static void *s_cfg_reset_user;
static bool s_built_dev_mode;
static bool s_usb_prev;

#define PS_UI_DEFAULT_SEED 0x3B82F6u
#define PS_SCROLL_MAX 8

typedef struct ps_scroll_snapshot {
    int32_t y[PS_SCROLL_MAX];
    uint8_t count;
} ps_scroll_snapshot;

static ps_scroll_snapshot s_pending_scroll;
static bool s_pending_scroll_valid;
static bool s_reset_scroll_on_rebuild;

static bool vertical_scrollable(lv_obj_t *obj) {
    if (!obj || !lv_obj_is_scrollable(obj) || lv_obj_get_child_count(obj) == 0)
        return false;
    return (lv_obj_get_scroll_dir(obj) & LV_DIR_VER) != 0;
}

static void capture_scrolls(lv_obj_t *obj, ps_scroll_snapshot *snap) {
    if (!obj || !snap)
        return;
    if (vertical_scrollable(obj) && snap->count < PS_SCROLL_MAX)
        snap->y[snap->count++] = lv_obj_get_scroll_y(obj);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        capture_scrolls(lv_obj_get_child(obj, (int32_t)i), snap);
}

static void restore_scrolls(lv_obj_t *obj, const ps_scroll_snapshot *snap, int32_t *index) {
    if (!obj || !snap || !index)
        return;
    if (vertical_scrollable(obj)) {
        if (*index < snap->count && snap->y[*index] != 0)
            lv_obj_scroll_to_y(obj, snap->y[*index], LV_ANIM_OFF);
        (*index)++;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        restore_scrolls(lv_obj_get_child(obj, (int32_t)i), snap, index);
}

static ps_scroll_snapshot capture_active_scroll(void) {
    ps_scroll_snapshot snap;
    memset(&snap, 0, sizeof(snap));
    lv_obj_t *content = ps_shell_content();
    if (!content)
        return snap;
    lv_obj_update_layout(content);
    capture_scrolls(content, &snap);
    return snap;
}

static void refresh_ui_styles(void) {
    lv_obj_report_style_change(NULL);
    lv_obj_t *screen = lv_screen_active();
    if (screen) {
        lv_obj_refresh_style(screen, LV_PART_ANY, LV_STYLE_PROP_ANY);
        lv_obj_invalidate(screen);
    }
    if (s_layer) {
        lv_obj_refresh_style(s_layer, LV_PART_ANY, LV_STYLE_PROP_ANY);
        lv_obj_invalidate(s_layer);
    }
}

static void apply_motion(const ps_ui_model *m) {
    int32_t level = m ? m->motion_level : 0;
    const ps_tier_budget *tier = ps_tier_current();
    int32_t cap = tier ? (int32_t)tier->motion : (int32_t)PS_MOTION_EXPRESSIVE;
    int32_t speed = m ? m->motion_speed : 0;
    if (level < 0)
        level = 0;
    if (level > 2)
        level = 2;
    if (level > cap)
        level = cap;
    if (speed <= 0)
        speed = 100;
    m3e_motion_set_speed((uint32_t)speed);
    switch (level) {
    case 0:
        m3e_motion_set_mode(M3E_MOTION_OFF);
        break;
    case 1:
        m3e_motion_set_mode(M3E_MOTION_ESSENTIAL);
        break;
    default:
        m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
        break;
    }
}

static ps_breakpoint resolve_breakpoint(void) {
    lv_display_t *disp = lv_display_get_default();
    if (!disp)
        return s_ctx.bp;
    return ps_breakpoint_resolve(lv_display_get_horizontal_resolution(disp),
                                 lv_display_get_vertical_resolution(disp));
}

/* Provided by the Home graph screen when present; weak no-op keeps linking. */
void ps_home_graph_tick(void) __attribute__((weak));
void ps_home_graph_tick(void) {}
void ps_home_graph_set_paused(bool paused) __attribute__((weak));
void ps_home_graph_set_paused(bool paused) {
    (void)paused;
}

static bool s_display_dark;

void ps_ui_set_display_dark(bool dark) {
    if (s_display_dark == dark)
        return;
    s_display_dark = dark;
    ps_home_graph_set_paused(dark);
}

static void history_push(const ps_ui_model *model) {
    ps_temp_sample_t sample;
    size_t last;
    if (model == NULL) {
        return;
    }
    sample.at_ms = model->snap.updated_monotonic_ms;
    sample.hotend_c = model->snap.hotend.current_c;
    sample.bed_c = model->snap.bed.current_c;
    sample.chamber_c = model->snap.chamber.current_c;
    sample.mcu_c = model->mcu_temp_valid ? model->mcu_temp_c : -1.0f;
    sample.host_c = model->host_temp_valid ? model->host_temp_c : -1.0f;
    if (s_history_count > 0) {
        last = (s_history_head + PS_UI_TEMP_HISTORY_MAX - 1) % PS_UI_TEMP_HISTORY_MAX;
        if (s_history[last].at_ms == sample.at_ms && s_history[last].hotend_c == sample.hotend_c &&
            s_history[last].bed_c == sample.bed_c &&
            s_history[last].chamber_c == sample.chamber_c &&
            s_history[last].mcu_c == sample.mcu_c && s_history[last].host_c == sample.host_c) {
            return;
        }
    }
    s_history[s_history_head] = sample;
    s_history_head = (s_history_head + 1) % PS_UI_TEMP_HISTORY_MAX;
    if (s_history_count < PS_UI_TEMP_HISTORY_MAX) {
        s_history_count++;
    }
}

size_t ps_ui_temp_history(ps_temp_sample_t *out, size_t max) {
    size_t count;
    size_t index;
    if (out == NULL || max == 0) {
        return 0;
    }
    count = s_history_count < max ? s_history_count : max;
    for (index = 0; index < count; index++) {
        size_t slot = (s_history_head + PS_UI_TEMP_HISTORY_MAX - s_history_count + index) %
                      PS_UI_TEMP_HISTORY_MAX;
        out[index] = s_history[slot];
    }
    return count;
}

static lv_obj_t *(*const k_factories[])(lv_obj_t *, const ps_ui_ctx *) = {
#define X(id, icon, title, symbol, guard, tier) ps_screen_##id,
#include "ui/screens.def"
#undef X
};

static void update_status_banner(void) {
    const char *text = "";
    if (s_model.klippy_shutdown)
        text = "Klipper shutdown - tap to open Reliability & Recovery";
    else if (s_model.link_state == PS_LINK_DISCONNECTED || s_model.link_state == PS_LINK_CONNECTING)
        text = "Moonraker disconnected - tap to open Reliability & Recovery";
    else if (s_model.link_state == PS_LINK_STALE)
        text = "Moonraker connection stale - tap to open Reliability & Recovery";
    ps_shell_status_banner(text);
}

static void rebuild(void) {
    if (!s_parent)
        return;
    if (s_model.active_screen == PS_SCREEN_ID_dev && !s_model.dev_mode)
        s_model.active_screen = PS_SCREEN_ID_system;
    if (s_reset_scroll_on_rebuild) {
        memset(&s_pending_scroll, 0, sizeof(s_pending_scroll));
        s_pending_scroll_valid = false;
        s_reset_scroll_on_rebuild = false;
    } else {
        s_pending_scroll = capture_active_scroll();
        s_pending_scroll_valid = true;
    }
    lv_obj_clean(s_parent);
    ps_shell_build(s_parent, &s_model, s_ctx.bp, ps_ui_show_screen);
    s_built_dev_mode = s_model.dev_mode;
    ps_ui_show_screen(s_model.active_screen);
    update_status_banner();
    ps_usb_banner_attach();
    ps_overlays_update(&s_model);
}

void ps_ui_set_layout_path(const char *path) {
    if (path == NULL || path[0] == '\0') {
        path = PS_LAYOUT_DEFAULT_PATH;
    }
    snprintf(s_layout_path, sizeof(s_layout_path), "%s", path);
}

void ps_ui_init(void) {
    ps_subjects_init();
    m3e_motion_set_speed(100);
    const ps_tier_budget *tier = ps_tier_current();
    if (tier) {
        if (tier->motion == PS_MOTION_OFF)
            m3e_motion_set_mode(M3E_MOTION_OFF);
        else if (tier->motion == PS_MOTION_ESSENTIAL)
            m3e_motion_set_mode(M3E_MOTION_ESSENTIAL);
        else
            m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
    }
    memset(&s_model, 0, sizeof(s_model));
    s_usb_prev = false;
    ps_layout_load(&s_layout, s_layout_path);
    s_ctx.layout = &s_layout;
    s_ctx.model = &s_model;
}

void ps_ui_build(lv_obj_t *parent, const ps_ui_model *model) {
    s_parent = parent;
    if (model)
        s_model = *model;
    if (s_model.active_screen == PS_SCREEN_ID_dev && !s_model.dev_mode)
        s_model.active_screen = PS_SCREEN_ID_system;
    ps_ui_events_observe(&s_model);
    m3e_tokens_init(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
    apply_motion(&s_model);
    lv_obj_t *screen = lv_screen_active();
    if (parent) {
        lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_COLOR, 0);
        lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_OPA, 0);
        m3e_style_apply_fill(parent, M3E_ROLE_SURFACE);
    }
    if (screen && screen != parent) {
        lv_obj_remove_local_style_prop(screen, LV_STYLE_BG_COLOR, 0);
        lv_obj_remove_local_style_prop(screen, LV_STYLE_BG_OPA, 0);
        m3e_style_apply_fill(screen, M3E_ROLE_SURFACE);
    }
    s_layer = lv_layer_top();
    ps_overlays_attach(s_layer);
    ps_usb_banner_reset();
    s_usb_prev = s_model.usb_present;
    refresh_ui_styles();
    ps_ui_apply();
    s_ctx.bp = resolve_breakpoint();
    s_reset_scroll_on_rebuild = true;
    rebuild();
    ps_overlays_update(&s_model);
}

static bool usb_differ(const ps_ui_model *model) {
    uint16_t index;
    if (model->usb_present != s_model.usb_present ||
        model->usb_file_count != s_model.usb_file_count ||
        strcmp(model->usb_mount, s_model.usb_mount) != 0) {
        return true;
    }
    for (index = 0; index < model->usb_file_count && index < PS_UI_USB_FILES_MAX; index++) {
        const ps_ui_file *a = &model->usb_files[index];
        const ps_ui_file *b = &s_model.usb_files[index];
        if (a->size != b->size || a->modified != b->modified || a->minutes != b->minutes ||
            a->grams != b->grams || strcmp(a->name, b->name) != 0 ||
            strcmp(a->path, b->path) != 0 || strcmp(a->filament_type, b->filament_type) != 0) {
            return true;
        }
    }
    return false;
}

static bool files_differ(const ps_ui_model *model) {
    uint16_t index;
    if (usb_differ(model) || model->file_count != s_model.file_count ||
        model->queue_count != s_model.queue_count ||
        model->history_count != s_model.history_count) {
        return true;
    }
    for (index = 0; index < model->file_count; index++) {
        const ps_ui_file *a = &model->files[index];
        const ps_ui_file *b = &s_model.files[index];
        if (a->size != b->size || a->modified != b->modified || a->minutes != b->minutes ||
            a->grams != b->grams || strcmp(a->name, b->name) != 0 ||
            strcmp(a->path, b->path) != 0 || strcmp(a->thumbnail, b->thumbnail) != 0) {
            return true;
        }
    }
    for (index = 0; index < model->queue_count; index++) {
        if (model->queue[index].minutes != s_model.queue[index].minutes ||
            strcmp(model->queue[index].name, s_model.queue[index].name) != 0) {
            return true;
        }
    }
    for (index = 0; index < model->history_count; index++) {
        const ps_ui_history_item *a = &model->history[index];
        const ps_ui_history_item *b = &s_model.history[index];
        if (a->minutes != b->minutes || a->grams != b->grams || strcmp(a->name, b->name) != 0 ||
            strcmp(a->status, b->status) != 0) {
            return true;
        }
    }
    return false;
}

void ps_ui_set_model(const ps_ui_model *model) {
    if (!model)
        return;
    int32_t active = s_model.active_screen;
    bool theme_changed = model->theme != s_model.theme;
    bool seed_changed = model->seed != s_model.seed;
    bool dev_changed = model->dev_mode != s_model.dev_mode || model->dev_mode != s_built_dev_mode;
    bool reflow = theme_changed || seed_changed || dev_changed ||
                  model->snap.state != s_model.snap.state ||
                  model->caps.flags != s_model.caps.flags || model->firmware != s_model.firmware ||
                  model->toolheads != s_model.toolheads || model->modules != s_model.modules ||
                  files_differ(model);
    s_model = *model;
    if (active == PS_SCREEN_ID_dev && !s_model.dev_mode)
        active = PS_SCREEN_ID_system;
    s_model.active_screen = active;
    ps_ui_events_observe(&s_model);
    if (theme_changed || seed_changed) {
        m3e_tokens_retheme(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
        refresh_ui_styles();
    }
    apply_motion(&s_model);
    ps_ui_apply();
    if (reflow)
        rebuild();
}

void ps_ui_apply(void) {
    s_ctx.guard.caps = s_model.caps.flags;
    s_ctx.guard.toolheads = s_model.toolheads ? s_model.toolheads : 1;
    s_ctx.guard.firmware = s_model.firmware;
    history_push(&s_model);
    ps_subjects_update(&s_model);
    update_status_banner();
    if (s_usb_prev != s_model.usb_present) {
        s_usb_prev = s_model.usb_present;
        ps_usb_banner_update(s_model.usb_present);
    }
    ps_overlays_update(&s_model);
    ps_home_graph_tick();
}

void ps_ui_show_screen(int32_t index) {
    if (!s_parent || index < 0 || index >= ps_ui_screen_count())
        return;
    if (index == PS_SCREEN_ID_dev && !s_model.dev_mode)
        index = PS_SCREEN_ID_system;
    int32_t previous = s_model.active_screen;
    ps_scroll_snapshot saved;
    memset(&saved, 0, sizeof(saved));
    if (s_pending_scroll_valid) {
        saved = s_pending_scroll;
        s_pending_scroll_valid = false;
    } else if (index == previous) {
        saved = capture_active_scroll();
    }
    s_model.active_screen = index;
    lv_subject_set_int(ps_subj_screen, index);
    ps_shell_set_selected(index);
    lv_obj_t *content = ps_shell_content();
    if (!content)
        return;
    /* Keep status/transient at 0..1 and the optional USB strip slot at 2. */
    uint32_t keep = 0;
    uint32_t fixed = ps_shell_usb_slot() ? 3u : 2u;
    while (lv_obj_get_child_count(content) > fixed) {
        lv_obj_t *child = lv_obj_get_child(content, (int32_t)fixed);
        lv_obj_delete(child);
        if (++keep > 8)
            break;
    }
    lv_obj_t *page = k_factories[index](content, &s_ctx);
    if (page) {
        lv_obj_set_width(page, LV_PCT(100));
        lv_obj_set_flex_grow(page, 1);
    }
    if (saved.count > 0) {
        lv_obj_update_layout(content);
        int32_t scroll_index = 0;
        restore_scrolls(content, &saved, &scroll_index);
    }
}

void ps_ui_rebuild(void) {
    s_ctx.bp = resolve_breakpoint();
    rebuild();
}

void ps_ui_refresh_screen(void) {
    /* Re-runs only the active screen inside the shell content. Shell, nav rail,
     * banner and E-STOP stay alive, so tab/page switches cost one screen build
     * instead of a full tree teardown. */
    s_ctx.bp = resolve_breakpoint();
    ps_ui_show_screen(s_model.active_screen);
}

void ps_ui_set_theme_observer(ps_ui_theme_observer observer, void *user) {
    s_theme_observer = observer;
    s_theme_user = user;
}

void ps_ui_set_setting_observer(ps_ui_setting_observer observer, void *user) {
    s_setting_observer = observer;
    s_setting_user = user;
}

void ps_ui_set_action_observer(ps_ui_action_observer observer, void *user) {
    s_action_observer = observer;
    s_action_user = user;
}

void ps_ui_set_cfg_preview_provider(ps_ui_cfg_preview_cb cb, void *user) {
    s_cfg_preview_cb = cb;
    s_cfg_preview_user = user;
}

size_t ps_ui_cfg_preview(char *out, size_t cap) {
    size_t len;
    if (out == NULL || cap == 0 || s_cfg_preview_cb == NULL)
        return 0;
    len = s_cfg_preview_cb(out, cap, s_cfg_preview_user);
    if (len == 0 || len >= cap) {
        out[0] = '\0';
        return 0;
    }
    out[len] = '\0';
    return len;
}

void ps_ui_set_cfg_io(ps_ui_cfg_get_cb get, ps_ui_cfg_set_cb set, void *user) {
    s_cfg_get_cb = get;
    s_cfg_set_cb = set;
    s_cfg_io_user = user;
}

bool ps_ui_cfg_get(const char *key, char *out, size_t cap) {
    if (key == NULL || out == NULL || cap == 0 || s_cfg_get_cb == NULL)
        return false;
    return s_cfg_get_cb(key, out, cap, s_cfg_io_user);
}

bool ps_ui_cfg_set(const char *key, const char *value) {
    if (key == NULL || value == NULL || s_cfg_set_cb == NULL)
        return false;
    return s_cfg_set_cb(key, value, s_cfg_io_user);
}

void ps_ui_set_cfg_reset_provider(ps_ui_cfg_reset_cb cb, void *user) {
    s_cfg_reset_cb = cb;
    s_cfg_reset_user = user;
}

bool ps_ui_cfg_reset(const char *key) {
    if (key == NULL || s_cfg_reset_cb == NULL)
        return false;
    return s_cfg_reset_cb(key, s_cfg_reset_user);
}

bool ps_ui_request_action(ps_ui_action action, int32_t arg) {
    if (s_action_observer == NULL)
        return false;
    s_action_observer(action, arg, s_action_user);
    return true;
}

void ps_ui_notify_setting(ps_ui_setting_kind kind, int32_t value) {
    switch (kind) {
    case PS_UI_SETTING_BACKLIGHT:
        if (value < 0)
            value = 0;
        if (value > 100)
            value = 100;
        s_model.backlight = value;
        break;
    case PS_UI_SETTING_ROTATION:
        if (value != 0 && value != 90 && value != 180 && value != 270)
            return;
        s_model.rotation = value;
        break;
    case PS_UI_SETTING_AUTO_SLEEP:
        if (value < 0)
            value = 0;
        if (value > 3600)
            value = 3600;
        s_model.auto_sleep = value;
        break;
    case PS_UI_SETTING_MOTION_LEVEL:
        if (value < 0)
            value = 0;
        if (value > 2)
            value = 2;
        s_model.motion_level = value;
        apply_motion(&s_model);
        break;
    case PS_UI_SETTING_FONT:
        if (value < 0)
            value = 0;
        if (value > 4)
            value = 4;
        s_model.font = value;
        break;
    case PS_UI_SETTING_MOTION_SPEED:
        if (value < 50)
            value = 50;
        if (value > 200)
            value = 200;
        s_model.motion_speed = value;
        apply_motion(&s_model);
        break;
    case PS_UI_SETTING_SLEEP_DURING_PRINT:
        value = value ? 1 : 0;
        s_model.sleep_during_print = value != 0;
        break;
    case PS_UI_SETTING_AMBIENT_MODE:
        if (value < 0)
            value = 0;
        if (value > 2)
            value = 2;
        s_model.ambient_mode = value;
        break;
    case PS_UI_SETTING_AMBIENT_BRIGHTNESS:
        if (value < 10)
            value = 10;
        if (value > 100)
            value = 100;
        s_model.ambient_brightness = value;
        break;
    case PS_UI_SETTING_AMBIENT_CONTENT:
        if (value < 0)
            value = 0;
        if (value > 1)
            value = 1;
        s_model.ambient_content = value;
        break;
    case PS_UI_SETTING_AMBIENT_PIXEL_SHIFT:
        value = value ? 1 : 0;
        s_model.ambient_pixel_shift = value != 0;
        break;
    case PS_UI_SETTING_ESTOP_MODE:
        if (value < 0)
            value = 0;
        if (value > 2)
            value = 2;
        s_model.estop_mode = value;
        break;
    case PS_UI_SETTING_FIRST_RUN_COMPLETE:
        value = value ? 1 : 0;
        s_model.first_run_complete = value != 0;
        break;
    case PS_UI_SETTING_DEV_MODE:
        value = value ? 1 : 0;
        s_model.dev_mode = value != 0;
        break;
    case PS_UI_SETTING_PROFILE:
        if (value < 0)
            value = 0;
        if (value > 3)
            value = 3;
        s_model.profile = value;
        break;
    case PS_UI_SETTING_SHOW_GRAPH:
        value = value ? 1 : 0;
        s_model.show_graph = value != 0;
        break;
    case PS_UI_SETTING_OVERVIEW_MODE:
        if (value < 0)
            value = 0;
        if (value > 3)
            value = 3;
        s_model.overview_mode = value;
        break;
    case PS_UI_SETTING_GRAPH_HISTORY_PTS:
        if (value < 10)
            value = 10;
        if (value > 600)
            value = 600;
        s_model.graph_history_pts = value;
        break;
    case PS_UI_SETTING_THUMBNAILS:
        value = value ? 1 : 0;
        s_model.thumbnails = value != 0;
        break;
    case PS_UI_SETTING_ANIMATIONS:
        value = value ? 1 : 0;
        s_model.animations = value != 0;
        break;
    case PS_UI_SETTING_POLL_RATE_HZ:
        if (value < 1)
            value = 1;
        if (value > 30)
            value = 30;
        s_model.poll_rate_hz = value;
        break;
    case PS_UI_SETTING_CHANGED_ONLY:
        value = value ? 1 : 0;
        s_model.changed_only = value != 0;
        break;
    case PS_UI_SETTING_CONSOLE_LIMIT:
        if (value < 0)
            value = 0;
        if (value > 1000)
            value = 1000;
        s_model.console_limit = value;
        break;
    case PS_UI_SETTING_DEBUG_OVERLAY:
        value = value ? 1 : 0;
        s_model.debug_overlay = value != 0;
        break;
    case PS_UI_SETTING_TOUCH_TARGETS:
        value = value ? 1 : 0;
        s_model.touch_targets = value != 0;
        break;
    case PS_UI_SETTING_TOUCH_LOCK_HOLD:
        if (value < 100)
            value = 100;
        if (value > 5000)
            value = 5000;
        s_model.touch_lock_hold_ms = value;
        break;
    case PS_UI_SETTING_FAULT_ATTENTION:
        if (value < 0)
            value = 0;
        if (value > 3)
            value = 3;
        s_model.fault_attention = value;
        break;
    case PS_UI_SETTING_LOG_LEVEL:
        if (value < 0)
            value = 0;
        if (value > 4)
            value = 4;
        s_model.log_level = value;
        break;
    case PS_UI_SETTING_LANGUAGE:
        if (value < 0)
            value = 0;
        if (value > 4)
            value = 4;
        s_model.language = value;
        break;
    case PS_UI_SETTING_AUTO_RECONNECT:
        value = value ? 1 : 0;
        s_model.auto_reconnect = value != 0;
        break;
    case PS_UI_SETTING_RETRY_DELAY:
        if (value < 1)
            value = 1;
        if (value > 120)
            value = 120;
        s_model.network_timeout = value;
        break;
    case PS_UI_SETTING_MARK_SERVICED:
        if (value < 0)
            value = 0;
        if (value > 2)
            value = 2;
        if (value == 0)
            s_model.maint_carbon_h = 0;
        else if (value == 1)
            s_model.maint_nozzle_h = 0;
        else
            s_model.maint_lube_h = 0;
        break;
    case PS_UI_SETTING_ACK_EVENTS:
        ps_ui_events_acknowledge_all();
        break;
    case PS_UI_SETTING_RECONNECT:
    case PS_UI_SETTING_EXPORT_CONFIG:
    case PS_UI_SETTING_RESTORE_CONFIG:
    case PS_UI_SETTING_RESET_CONFIG:
        break;
    default:
        return;
    }
    if (s_setting_observer != NULL)
        s_setting_observer(kind, value, s_setting_user);
}

void ps_ui_theme_toggle(void) {
    s_model.theme = s_model.theme == M3E_MODE_DARK ? M3E_MODE_LIGHT : M3E_MODE_DARK;
    m3e_tokens_retheme(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
    refresh_ui_styles();
    lv_subject_set_int(ps_subj_theme, (int32_t)s_model.theme);
    if (s_theme_observer != NULL)
        s_theme_observer(s_model.theme, s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED,
                         s_theme_user);
    rebuild();
}

void ps_ui_set_seed(uint32_t seed) {
    s_model.seed = seed ? seed : PS_UI_DEFAULT_SEED;
    m3e_tokens_retheme(s_model.seed, s_model.theme);
    refresh_ui_styles();
    if (s_theme_observer != NULL)
        s_theme_observer(s_model.theme, s_model.seed, s_theme_user);
    rebuild();
}

int32_t ps_ui_screen_count(void) {
    return ps_shell_screen_count();
}

const ps_ui_model *ps_ui_model_get(void) {
    return &s_model;
}

ps_breakpoint ps_ui_breakpoint(void) {
    return s_ctx.bp;
}

lv_obj_t *ps_ui_layer(void) {
    return s_layer ? s_layer : lv_layer_top();
}

const ps_ui_ctx *ps_ui_ctx_get(void) {
    return &s_ctx;
}
