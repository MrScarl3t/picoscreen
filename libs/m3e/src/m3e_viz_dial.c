/*
 * Purpose: rotary temperature dial: 270-degree arc, integer steps, centred value and unit.
 * Ownership: LVGL-owned; created under the caller's parent and deleted with it.
 * Threading: Single UI thread only; no shared state between dials.
 * Lifetime: one state block per dial, freed on LV_EVENT_DELETE; no per-update allocation.
 * Related: m3e_viz_graph.c, m3e_tokens, ui/screens/ps_modal_temp.c
 */
#include "m3e/m3e_viz.h"

#include <stdio.h>

#include "m3e/m3e_tokens.h"

#define M3E_DIAL_COMPACT 96
#define M3E_DIAL_LARGE 120
#define M3E_DIAL_STROKE 8

typedef struct {
    lv_obj_t *arc;
    lv_obj_t *value;
    int32_t min, max;
    m3e_dial_changed_cb_t cb;
    void *user;
    bool syncing;
} dial_state_t;

static dial_state_t *dial_state(lv_obj_t *dial) {
    return dial ? lv_obj_get_user_data(dial) : NULL;
}

static void paint_value(dial_state_t *st) {
    if (!st || !st->value)
        return;
    char text[8];
    snprintf(text, sizeof(text), "%d", (int)lv_arc_get_value(st->arc));
    lv_label_set_text(st->value, text);
}

static void dial_changed(lv_event_t *e) {
    dial_state_t *st = lv_event_get_user_data(e);
    if (!st)
        return;
    paint_value(st);
    if (!st->syncing && st->cb)
        st->cb(st->user, lv_arc_get_value(st->arc));
}

static void dial_delete(lv_event_t *e) {
    dial_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

lv_obj_t *m3e_temp_dial_create(lv_obj_t *parent, int32_t min, int32_t max) {
    int32_t size = m3e_scale_px(m3e_tokens_compact() ? M3E_DIAL_COMPACT : M3E_DIAL_LARGE);
    if (max <= min)
        max = min + 1;

    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_scrollable(arc, false);
    lv_obj_set_size(arc, size, size);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(arc, 0, 0);
    lv_obj_set_style_pad_all(arc, 0, 0);
    lv_obj_set_style_arc_width(arc, m3e_scale_px(M3E_DIAL_STROKE), LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, m3e_scale_px(M3E_DIAL_STROKE), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, m3e_color(M3E_ROLE_SURFACE_CONTAINER_HIGH), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, m3e_color(M3E_ROLE_PRIMARY), LV_PART_INDICATOR);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, 0, 270);
    lv_arc_set_mode(arc, LV_ARC_MODE_NORMAL);
    lv_arc_set_range(arc, min, max);
    lv_arc_set_value(arc, min);

    dial_state_t *st = lv_malloc(sizeof(*st));
    if (st) {
        lv_memset(st, 0, sizeof(*st));
        st->arc = arc;
        st->min = min;
        st->max = max;
        lv_obj_set_user_data(arc, st);
        lv_obj_add_event_cb(arc, dial_delete, LV_EVENT_DELETE, st);
        lv_obj_add_event_cb(arc, dial_changed, LV_EVENT_VALUE_CHANGED, st);
    }

    lv_obj_t *value = m3e_label_create(arc, "0", M3E_TEXT_HEADLINE, M3E_ROLE_ON_SURFACE);
    lv_obj_set_style_text_font(value, m3e_font_resolve(&lv_font_montserrat_28), 0);
    lv_obj_align(value, LV_ALIGN_CENTER, 0, -m3e_scale_px(6));
    lv_obj_t *unit = m3e_label_create(arc, "°C", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_align(unit, LV_ALIGN_CENTER, 0, m3e_scale_px(18));
    if (st)
        st->value = value;
    paint_value(st);
    return arc;
}

void m3e_temp_dial_set_size(lv_obj_t *dial, int32_t size) {
    dial_state_t *st = dial_state(dial);
    if (!st || size < 56)
        return;
    lv_obj_set_size(st->arc, size, size);
}

void m3e_temp_dial_set_value(lv_obj_t *dial, int32_t value) {
    dial_state_t *st = dial_state(dial);
    if (!st)
        return;
    st->syncing = true;
    lv_arc_set_value(st->arc, value);
    paint_value(st);
    st->syncing = false;
}

int32_t m3e_temp_dial_get_value(lv_obj_t *dial) {
    dial_state_t *st = dial_state(dial);
    return st ? lv_arc_get_value(st->arc) : 0;
}

void m3e_temp_dial_set_range(lv_obj_t *dial, int32_t min, int32_t max) {
    dial_state_t *st = dial_state(dial);
    if (!st)
        return;
    if (max <= min)
        max = min + 1;
    st->min = min;
    st->max = max;
    st->syncing = true;
    lv_arc_set_range(st->arc, min, max);
    lv_arc_set_value(st->arc, lv_arc_get_value(st->arc));
    paint_value(st);
    st->syncing = false;
}

int32_t m3e_temp_dial_step(lv_obj_t *dial, int32_t delta) {
    dial_state_t *st = dial_state(dial);
    if (!st)
        return 0;
    int32_t value = lv_arc_get_value(st->arc) + delta;
    if (value < st->min)
        value = st->min;
    if (value > st->max)
        value = st->max;
    m3e_temp_dial_set_value(dial, value);
    return value;
}

void m3e_temp_dial_set_changed_cb(lv_obj_t *dial, m3e_dial_changed_cb_t cb, void *user) {
    dial_state_t *st = dial_state(dial);
    if (!st)
        return;
    st->cb = cb;
    st->user = user;
}
