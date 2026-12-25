/*
 * Purpose: Light brightness and fan control modals for the Home grid.
 * Ownership: Creates one modal subtree; fan state is heap-owned by the dialog.
 * Threading: Single UI thread; callbacks submit intents through ps_ui_intent_submit.
 * Lifetime: Light and fan states are freed when their respective dialogs are deleted.
 * Related: ui/screens/ps_modals_actions.c, ui/screens/ps_modals.h
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *slider;
    lv_obj_t *value_label;
} light_state;

static void light_deleted(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static void light_quick(lv_event_t *e) {
    lv_obj_t *btn = lv_event_get_current_target(e);
    light_state *light = lv_event_get_user_data(e);
    int value = (int)(uintptr_t)lv_obj_get_user_data(btn);
    ps_ui_m3_slider_animate_to(light->slider, value, 240);
}

static void light_apply(lv_event_t *e) {
    light_state *light = lv_event_get_user_data(e);
    lv_obj_t *dialog = light->dialog;
    (void)ps_ui_intent_submit(
        ps_intent_light(0, (uint8_t)ps_ui_m3_slider_get_target(light->slider)));
    ps_ui_m3_modal_close(dialog);
}

void ps_modal_light(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    light_state *light = lv_malloc(sizeof(*light));
    if (!light)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(light));
    if (!dialog) {
        lv_free(light);
        return;
    }
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(2), ps_ui_m3_space(1));
    int pct = lv_subject_get_int(ps_subj_light_pct);
    light->dialog = dialog;
    lv_obj_add_event_cb(dialog, light_deleted, LV_EVENT_DELETE, light);
    light->slider =
        ps_modal_slider_block(body, PS_UI_TR(brightness), 0, 100, pct, "%", &light->value_label);
    lv_obj_add_event_cb(light->slider, ps_modal_slider_label_cb, LV_EVENT_VALUE_CHANGED,
                        light->value_label);
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    const char *labels[] = {PS_UI_TR(off), "50%", PS_UI_TR(on)};
    const uintptr_t values[] = {0, 50, 100};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = ps_ui_m3_button_create(row, labels[i], PS_UI_M3_BUTTON_TONAL);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_width(btn, 0);
        ps_ui_dense(btn);
        lv_obj_set_height(btn, ps_modal_action_height());
        lv_obj_set_user_data(btn, (void *)values[i]);
        lv_obj_add_event_cb(btn, light_quick, LV_EVENT_CLICKED, light);
    }
    lv_obj_t *apply = ps_modal_footer_button(dialog, PS_UI_TR(apply), PS_UI_M3_BUTTON_FILLED);
    lv_obj_add_event_cb(apply, light_apply, LV_EVENT_CLICKED, light);
    ps_modal_finish(dialog);
}

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *sliders[PS_UI_FANS_MAX];
    uint8_t count;
} fan_state;

static fan_state *s_fans;

static void fans_delete(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
    s_fans = NULL;
}

static lv_obj_t *fan_block(lv_obj_t *body, const char *name, int32_t value) {
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_t *label = ps_ui_label(head, name, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(label, 1);
    lv_obj_t *val =
        ps_ui_m3_label_create(head, "", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    char text[8];
    snprintf(text, sizeof(text), "%d%%", (int)value);
    lv_label_set_text(val, text);
    lv_obj_t *slider = ps_ui_m3_slider_safe_create(body, 0, 100, value);
    lv_obj_set_width(slider, LV_PCT(100));
    lv_obj_add_event_cb(slider, ps_modal_slider_label_cb, LV_EVENT_VALUE_CHANGED, val);
    return slider;
}

static void fans_apply(lv_event_t *e) {
    fan_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    for (uint8_t i = 0; i < st->count; i++)
        (void)ps_ui_intent_submit(
            ps_intent_fan(i, (uint8_t)ps_ui_m3_slider_get_target(st->sliders[i])));
    ps_ui_m3_modal_close(st->dialog);
}

void ps_modal_fans(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (s_fans)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(fans));
    if (!dialog)
        return;
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(1), 0);
    fan_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->count = ctx->model->fan_count > PS_UI_FANS_MAX ? PS_UI_FANS_MAX : ctx->model->fan_count;
    s_fans = st;
    lv_obj_set_user_data(dialog, st);
    lv_obj_add_event_cb(dialog, fans_delete, LV_EVENT_DELETE, st);
    if (st->count == 0) {
        lv_obj_t *empty = ps_ui_label(body, PS_UI_TR(fans_empty), PS_UI_M3_TEXT_BODY,
                                      PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
    } else {
        const char *NAMES[] = {PS_UI_TR(fan_part_cooling), PS_UI_TR(fan_aux),
                               PS_UI_TR(fan_chamber)};
        const size_t name_count = sizeof(NAMES) / sizeof(NAMES[0]);
        for (uint8_t i = 0; i < st->count; i++) {
            char fallback[16];
            const char *name = NULL;
            if (i < name_count) {
                name = NAMES[i];
            } else {
                snprintf(fallback, sizeof(fallback), PS_UI_TR(fan_fallback_format),
                         (unsigned)(i + 1));
                name = fallback;
            }
            st->sliders[i] = fan_block(body, name, ctx->model->fans[i]);
        }
    }
    if (st->count) {
        lv_obj_t *apply = ps_modal_footer_button(dialog, PS_UI_TR(apply), PS_UI_M3_BUTTON_FILLED);
        lv_obj_add_event_cb(apply, fans_apply, LV_EVENT_CLICKED, st);
    }
    ps_modal_finish(dialog);
}
