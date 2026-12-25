/*
 * Purpose: Full-screen hold-to-unlock screen-lock overlay with ring progress.
 * Ownership: Static widget/timer pointers owned by this module; LVGL-owned trees.
 * Threading: Single UI thread only; input and timers run on the UI loop.
 * Allocation/lifetime: LVGL objects/timers; delete callback clears static pointers.
 * Related: ui/ps_overlays.c, ui/ps_ui_intent.c, ui/ps_ui.c
 */
#include "ui/ps_overlay_fault_internal.h"
#include "ui/ps_overlays.h"

#include <stdio.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#define LOCK_HOLD_DEFAULT_MS 2000
#define LOCK_HOLD_MIN_MS 100
#define LOCK_HOLD_MAX_MS 5000
#define LOCK_TIMER_MS 25

static lv_obj_t *s_layer;
static lv_obj_t *s_root;
static lv_obj_t *s_arc;
static lv_obj_t *s_hint;
static lv_obj_t *s_button;
static lv_timer_t *s_timer;
static bool s_locked;
static bool s_pressed;
static bool s_dark;
static uint32_t s_press_start;
static int32_t s_hold_ms = LOCK_HOLD_DEFAULT_MS;

static void refresh_async(void *user) {
    (void)user;
    ps_ui_refresh_screen();
}

static void hint_update(void) {
    char text[64];
    if (!s_hint)
        return;
    snprintf(text, sizeof(text), "Press & hold for %.1fs to unlock", (double)s_hold_ms / 1000.0);
    lv_label_set_text(s_hint, text);
}

static void rollback_root(void) {
    ps_overlay_stop_timer(&s_timer);
    s_root = NULL;
    s_arc = NULL;
    s_hint = NULL;
    s_button = NULL;
    s_pressed = false;
    s_locked = false;
    ps_overlays_sync_motion();
}

static void lock_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_root)
        return;
    rollback_root();
}

static void finish_unlock(void) {
    ps_overlay_stop_timer(&s_timer);
    s_pressed = false;
    s_locked = false;
    ps_overlays_sync_motion();
    if (s_arc)
        lv_arc_set_value(s_arc, 0);
    if (s_root) {
        lv_obj_t *root = s_root;
        lv_obj_delete(root);
    }
    ps_ui_toast_show("Touchscreen Unlocked", 2400, false);
    lv_async_call(refresh_async, NULL);
}

static void lock_timer_cb(lv_timer_t *timer) {
    uint32_t elapsed;
    int32_t hold;
    int32_t percent;
    (void)timer;
    if (!s_pressed || !s_locked || !s_root) {
        ps_overlay_stop_timer(&s_timer);
        return;
    }
    elapsed = lv_tick_elaps(s_press_start);
    hold = s_hold_ms > 0 ? s_hold_ms : LOCK_HOLD_DEFAULT_MS;
    percent = (int32_t)((uint64_t)elapsed * 100u / (uint64_t)hold);
    if (percent > 100)
        percent = 100;
    if (s_arc)
        lv_arc_set_value(s_arc, percent);
    if (elapsed >= (uint32_t)hold)
        finish_unlock();
}

static void press_cb(lv_event_t *e) {
    (void)e;
    if (s_dark || !s_locked || !s_root)
        return;
    s_pressed = true;
    s_press_start = lv_tick_get();
    if (s_arc)
        lv_arc_set_value(s_arc, 0);
    if (!s_timer)
        s_timer = ps_ui_timer_create(lock_timer_cb, LOCK_TIMER_MS, NULL);
}

static void cancel_cb(lv_event_t *e) {
    (void)e;
    if (!s_pressed && !s_timer)
        return;
    s_pressed = false;
    ps_overlay_stop_timer(&s_timer);
    if (s_arc)
        lv_arc_set_value(s_arc, 0);
}

void ps_overlay_lock_set_display_dark(bool dark) {
    s_dark = dark;
    if (dark)
        cancel_cb(NULL);
}

static int32_t sanise_hold(int32_t value) {
    if (value <= 0)
        return LOCK_HOLD_DEFAULT_MS;
    if (value < LOCK_HOLD_MIN_MS)
        return LOCK_HOLD_MIN_MS;
    if (value > LOCK_HOLD_MAX_MS)
        return LOCK_HOLD_MAX_MS;
    return value;
}

static bool create_root(void) {
    const ps_ui_model *model;
    lv_obj_t *title;
    lv_obj_t *center;
    lv_obj_t *label;
    if (!s_layer)
        return false;
    if (s_root) {
        s_locked = true;
        return true;
    }
    model = ps_ui_model_get();
    if (model)
        s_hold_ms = sanise_hold(model->touch_lock_hold_ms);
    s_root = ps_overlay_create_root(s_layer);
    if (!s_root) {
        rollback_root();
        return false;
    }
    ps_ui_m3_color(s_root, LV_STYLE_BG_COLOR, lv_color_black(), 0);
    ps_ui_m3_num(s_root, LV_STYLE_BG_OPA, 230, 0);
    ps_ui_m3_num(s_root, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_RADIUS, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_LEFT, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_RIGHT, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_TOP, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_BOTTOM, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_ROW, ps_ui_m3_space(2), 0);
    lv_obj_set_flex_flow(s_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (!lv_obj_add_event_cb(s_root, lock_deleted, LV_EVENT_DELETE, NULL)) {
        lv_obj_t *root = s_root;
        s_root = NULL;
        lv_obj_delete(root);
        rollback_root();
        return false;
    }

    title = ps_ui_m3_label_create(s_root, "TOUCHSCREEN LOCKED", PS_UI_M3_TEXT_TITLE,
                                  PS_UI_M3_ROLE_ON_SURFACE);
    if (!title) {
        lv_obj_delete(s_root);
        rollback_root();
        return false;
    }
    ps_ui_m3_color(title, LV_STYLE_TEXT_COLOR, lv_color_white(), 0);
    ps_ui_m3_num(title, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);

    center = lv_obj_create(s_root);
    if (!center) {
        lv_obj_delete(s_root);
        rollback_root();
        return false;
    }
    lv_obj_set_size(center, 132, 132);
    lv_obj_set_scrollable(center, false);
    lv_obj_set_clickable(center, false);
    ps_ui_transparent(center);

    s_arc = lv_arc_create(center);
    if (!s_arc) {
        lv_obj_delete(s_root);
        rollback_root();
        return false;
    }
    lv_obj_set_size(s_arc, 132, 132);
    lv_obj_center(s_arc);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    ps_ui_m3_num(s_arc, LV_STYLE_ARC_WIDTH, 10, LV_PART_MAIN);
    ps_ui_m3_num(s_arc, LV_STYLE_ARC_WIDTH, 10, LV_PART_INDICATOR);
    ps_ui_m3_num(s_arc, LV_STYLE_ARC_ROUNDED, true, LV_PART_MAIN);
    ps_ui_m3_num(s_arc, LV_STYLE_ARC_ROUNDED, true, LV_PART_INDICATOR);
    ps_ui_m3_role(s_arc, LV_STYLE_ARC_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, LV_PART_MAIN);
    ps_ui_m3_role(s_arc, LV_STYLE_ARC_COLOR, PS_UI_M3_ROLE_PRIMARY, LV_PART_INDICATOR);
    lv_arc_set_rotation(s_arc, 0);
    lv_arc_set_bg_angles(s_arc, 0, 359);
    lv_arc_set_range(s_arc, 0, 100);
    lv_arc_set_value(s_arc, 0);
    lv_obj_set_clickable(s_arc, false);

    s_button = ps_ui_m3_button_create(center, "LOCK", PS_UI_M3_BUTTON_FILLED);
    if (!s_button) {
        lv_obj_delete(s_root);
        rollback_root();
        return false;
    }
    lv_obj_set_size(s_button, 104, 104);
    lv_obj_center(s_button);
    ps_ui_m3_num(s_button, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
    ps_ui_m3_style_apply_bg(s_button, PS_UI_M3_ROLE_SECONDARY_CONTAINER);
    ps_ui_m3_num(s_button, LV_STYLE_BORDER_WIDTH, 0, 0);
    lv_obj_set_flex_flow(s_button, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *icon = ps_ui_m3_icon_create(s_button, PS_UI_M3_ICON_LOCK, 24,
                                          PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
    if (icon)
        lv_obj_move_to_index(icon, 0);
    label = lv_obj_get_child(s_button, 1);
    if (label) {
        ps_ui_m3_style_apply_fg(label, PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
        ps_ui_text_font(label, ps_ui_m3_font_base(16));
        ps_ui_m3_num(label, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_obj_set_ext_click_area(s_button, 4);
    lv_obj_add_event_cb(s_button, press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_button, cancel_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(s_button, cancel_cb, LV_EVENT_PRESS_LOST, NULL);

    s_hint = ps_ui_m3_label_create(s_root, "", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    if (!s_hint) {
        lv_obj_delete(s_root);
        rollback_root();
        return false;
    }
    ps_ui_m3_color(s_hint, LV_STYLE_TEXT_COLOR, lv_color_white(), 0);
    ps_ui_text_font(s_hint, ps_ui_m3_font_base(12));
    ps_ui_m3_num(s_hint, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    hint_update();

    s_locked = true;
    lv_obj_move_foreground(s_root);
    if (ps_overlay_fault_is_active())
        ps_overlay_fault_front();
    return true;
}

void ps_overlay_lock_attach(lv_obj_t *layer) {
    if (!layer)
        return;
    s_layer = layer;
    if (s_locked && !s_root)
        (void)create_root();
}

void ps_overlay_lock_update(const ps_ui_model *model) {
    int32_t hold;
    if (!model)
        return;
    hold = sanise_hold(model->touch_lock_hold_ms);
    if (hold != s_hold_ms) {
        s_hold_ms = hold;
        hint_update();
    }
}

void ps_overlay_lock_set(bool locked) {
    if (!locked) {
        if (!s_locked && !s_root)
            return;
        s_locked = false;
        ps_overlays_sync_motion();
        s_pressed = false;
        ps_overlay_stop_timer(&s_timer);
        if (s_arc)
            lv_arc_set_value(s_arc, 0);
        if (s_root) {
            lv_obj_t *root = s_root;
            lv_obj_delete(root);
        }
        return;
    }
    if (s_locked && s_root)
        return;
    if (!s_layer) {
        s_locked = true;
        return;
    }
    (void)create_root();
}

bool ps_overlay_lock_is_locked(void) {
    return s_locked;
}
