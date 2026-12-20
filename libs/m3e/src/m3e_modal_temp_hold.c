#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"
#include "m3e_modal_temp_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void m3e__temp_update_display(temp_state_t *st) {
    st->value = (float)atof(st->buf);
    if (!isfinite(st->value))
        st->value = 0.0f;
    if (st->value < 0.0f)
        st->value = 0.0f;
    if (st->value > 300.0f) {
        st->value = 300.0f;
        strcpy(st->buf, "300");
    }
    char out[24];
    snprintf(out, sizeof(out), "%.0f °C", (double)st->value);
    lv_label_set_text(st->display, out);
    if (st->value != st->saved) {
        lv_label_set_text(st->state, "Unsaved target");
        snprintf(out, sizeof(out), "Apply %.0f°C", (double)st->value);
        m3e_button_set_label(st->apply, out);
    } else {
        lv_label_set_text(st->state, st->value > 0.0f ? "Target set" : "Heater off");
        m3e_button_set_label(st->apply, "Done");
    }
}

void m3e__temp_set_value(temp_state_t *st, float value) {
    if (!isfinite(value))
        value = 0;
    if (value < 0)
        value = 0;
    if (value > 300)
        value = 300;
    snprintf(st->buf, sizeof(st->buf), "%.3f", (double)value);
    size_t len = strlen(st->buf);
    while (len > 0 && st->buf[len - 1] == '0')
        st->buf[--len] = '\0';
    if (len > 0 && st->buf[len - 1] == '.')
        st->buf[--len] = '\0';
    m3e__temp_update_display(st);
}

void m3e__temp_release_hold(temp_state_t *st) {
    if (st->hold) {
        lv_timer_delete(st->hold);
        st->hold = NULL;
    }
}

static void hold_tick(lv_timer_t *timer) {
    temp_state_t *st = lv_timer_get_user_data(timer);
    if (st)
        m3e__temp_set_value(st, st->value + st->hold_delta);
}

void m3e__temp_stepper_pressed(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    int delta = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    if (!st)
        return;
    m3e__temp_release_hold(st);
    st->hold_delta = delta * st->step;
    m3e__temp_set_value(st, st->value + st->hold_delta);
    st->hold = lv_timer_create(hold_tick, 85, st);
}

void m3e__temp_stepper_released(lv_event_t *e) {
    m3e__temp_release_hold(lv_event_get_user_data(e));
}

void m3e__temp_key_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    if (!st || !lbl)
        return;
    const char *txt = lv_label_get_text(lbl);
    size_t len = strlen(st->buf);
    if (txt[0] == '<') {
        if (len > 0)
            st->buf[len - 1] = '\0';
        if (st->buf[0] == '\0')
            strcpy(st->buf, "0");
    } else if (txt[0] == '.') {
        if (!strchr(st->buf, '.') && len < sizeof(st->buf) - 1)
            strcat(st->buf, ".");
    } else if (txt[0] >= '0' && txt[0] <= '9') {
        if (len < sizeof(st->buf) - 1) {
            if (len == 1 && st->buf[0] == '0')
                st->buf[0] = '\0';
            strncat(st->buf, txt, 1);
        }
    }
    m3e__temp_update_display(st);
}

void m3e__temp_preset_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    if (!st)
        return;
    m3e__temp_set_value(st, (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e)));
}

void m3e__temp_step_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *pill = lv_event_get_target(e);
    if (!st)
        return;
    st->step = (int)(intptr_t)lv_obj_get_user_data(pill);
    lv_obj_t *row = lv_obj_get_parent(pill);
    for (uint32_t i = 0; i < lv_obj_get_child_count(row); i++) {
        lv_obj_t *child = lv_obj_get_child(row, (int32_t)i);
        m3e_style_apply_bg(child,
                           child == pill ? M3E_ROLE_SECONDARY_CONTAINER : M3E_ROLE_SURFACE_LOW);
    }
}
