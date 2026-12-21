/*
 * Purpose: Preheat modal with material presets and custom toolhead/bed sliders.
 * Ownership: Creates one modal subtree; per-dialog state is heap-owned by the dialog.
 * Threading: Single UI thread; callbacks submit intents through ps_ui_intent_submit.
 * Lifetime: preheat_state freed on LV_EVENT_DELETE of the dialog.
 * Related: ui/screens/ps_modals_actions.c, ui/screens/ps_modals.h
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *sliders[2];
    lv_obj_t *values[2];
    lv_obj_t *presets[4];
    uint8_t preset;
    bool custom;
} preheat_state;

static void preheat_paint(preheat_state *st) {
    char text[16];
    for (int i = 0; i < 4; i++) {
        if (st->presets[i])
            m3e_button_set_checked(st->presets[i], !st->custom && i == st->preset);
    }
    if (st->custom)
        return;
    const ps_material_preset *p = ps_intent_preset(st->preset);
    if (!p)
        return;
    int temps[2] = {(int)p->toolhead_c, (int)p->bed_c};
    for (int i = 0; i < 2; i++) {
        if (!st->sliders[i])
            continue;
        m3e_slider_set_value(st->sliders[i], temps[i]);
        snprintf(text, sizeof(text), "%d°C", temps[i]);
        lv_label_set_text(st->values[i], text);
    }
}

static void preheat_chip(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    st->preset = (uint8_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    st->custom = false;
    preheat_paint(st);
}

static void preheat_custom(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    st->custom = true;
    for (int i = 0; i < 4; i++) {
        if (st->presets[i])
            m3e_button_set_checked(st->presets[i], false);
    }
}

static void preheat_apply(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    if (st->custom) {
        (void)ps_ui_intent_submit(
            ps_intent_heater(PS_HEATER_TOOLHEAD, (float)m3e_slider_get_target(st->sliders[0])));
        if (st->sliders[1])
            (void)ps_ui_intent_submit(
                ps_intent_heater(PS_HEATER_BED, (float)m3e_slider_get_target(st->sliders[1])));
    } else {
        (void)ps_ui_intent_submit(ps_intent_preheat(st->preset));
    }
    m3e_modal_close(st->dialog);
}

static void preheat_delete(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static void preheat_slider_cb(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    preheat_custom(e);
    for (int i = 0; i < 2; i++) {
        if (!st->values[i])
            continue;
        char text[10];
        snprintf(text, sizeof(text), "%d°C", m3e_slider_get_value(st->sliders[i]));
        lv_label_set_text(st->values[i], text);
    }
}

void ps_modal_preheat(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx ? ctx->model : NULL;
    lv_obj_t *dialog = ps_modal_open(parent, "Preheat");
    if (!dialog)
        return;
    preheat_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    lv_obj_add_event_cb(dialog, preheat_delete, LV_EVENT_DELETE, st);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));

    lv_obj_t *presets = ps_ui_col(body);
    lv_obj_set_width(presets, LV_PCT(100));
    lv_obj_set_flex_flow(presets, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(presets, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(presets, 0, m3e_space(1), 0);
    for (int i = 0; i < 4; i++) {
        const ps_material_preset *p = ps_intent_preset((uint8_t)i);
        if (!p)
            continue;
        char label[32];
        snprintf(label, sizeof(label), "%s %d/%d", p->name, (int)p->toolhead_c, (int)p->bed_c);
        lv_obj_t *btn = m3e_button_create(presets, label, M3E_BUTTON_OUTLINED);
        lv_obj_set_width(btn, LV_PCT(49));
        ps_ui_dense(btn);
        lv_obj_set_height(btn, ps_modal_action_height());
        ps_ui_button_fit(btn);
        lv_obj_set_user_data(btn, (void *)(uintptr_t)i);
        lv_obj_add_event_cb(btn, preheat_chip, LV_EVENT_CLICKED, st);
        st->presets[i] = btn;
    }
    lv_obj_t *caption = ps_ui_caption(body, "CUSTOM", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    st->sliders[0] =
        ps_modal_slider_block(body, "Toolhead", 0, PS_INTENT_MAX_TOOLHEAD_C,
                              model ? (int)model->snap.hotend.target_c : 0, "°C", &st->values[0]);
    lv_obj_add_event_cb(st->sliders[0], preheat_slider_cb, LV_EVENT_VALUE_CHANGED, st);
    if (!model || (model->caps.flags & PS_CAP_HEATER_BED)) {
        st->sliders[1] =
            ps_modal_slider_block(body, "Bed", 0, PS_INTENT_MAX_BED_C,
                                  model ? (int)model->snap.bed.target_c : 0, "°C", &st->values[1]);
        lv_obj_add_event_cb(st->sliders[1], preheat_slider_cb, LV_EVENT_VALUE_CHANGED, st);
    }
    lv_obj_t *apply = ps_modal_footer_button(dialog, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(apply, preheat_apply, LV_EVENT_CLICKED, st);
    preheat_paint(st);
    ps_modal_finish(dialog);
}
