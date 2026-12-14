/*
 * Purpose: Shared action-modal chrome (footer buttons, labelled sliders) and alerts dialog.
 * Ownership: Creates one modal subtree under the given layer parent; helpers style rows.
 * Threading: Single UI thread; callbacks fire in the LVGL loop.
 * Lifetime: Modal objects self-delete on close; no heap state survives the dialog.
 * Related: ui/screens/ps_modals_motion.c, ps_modals_preheat.c, ps_modals_light_fans.c
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static void close_modal(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

void ps_toast(lv_obj_t *parent, const char *text) {
    (void)parent;
    ps_ui_toast_show(text, 2200, false);
}

int32_t ps_modal_action_height(void) {
    return m3e_tokens_compact() ? 30 : 36;
}

lv_obj_t *ps_modal_action_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb,
                                 uintptr_t code, m3e_button_variant_t variant) {
    lv_obj_t *button = m3e_button_create(parent, text, variant);
    ps_ui_dense(button);
    lv_obj_set_height(button, ps_modal_action_height());
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_width(button, 0);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, (void *)code);
    return button;
}

void ps_modal_slider_label_cb(lv_event_t *e) {
    lv_obj_t *label = lv_event_get_user_data(e);
    char text[10];
    snprintf(text, sizeof(text), "%d%%", m3e_slider_get_value(lv_event_get_target(e)));
    lv_label_set_text(label, text);
}

lv_obj_t *ps_modal_slider_block(lv_obj_t *parent, const char *name, int32_t min, int32_t max,
                                int32_t value, const char *suffix, lv_obj_t **out_label) {
    lv_obj_t *head = ps_ui_row(parent);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_t *label = ps_ui_label(head, name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(label, 1);
    char text[12];
    snprintf(text, sizeof(text), "%d%s", (int)value, suffix);
    lv_obj_t *val = m3e_label_create(head, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    if (out_label)
        *out_label = val;
    lv_obj_t *slider = m3e_slider_create(parent, min, max, value);
    lv_obj_set_width(slider, LV_PCT(100));
    return slider;
}

void ps_modal_alerts(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = ps_modal_open(parent, "Alerts");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));
    if (ctx->model->alert_count == 0) {
        lv_obj_t *empty =
            ps_ui_label(body, "No active alerts", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
    }
    for (uint8_t i = 0; i < ctx->model->alert_count && i < PS_UI_ALERTS_MAX; i++) {
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        ps_ui_dot(row, M3E_ROLE_ERROR, 8);
        lv_obj_t *label =
            ps_ui_label(row, ctx->model->alerts[i], M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_obj_set_flex_grow(label, 1);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    }
    lv_obj_t *dismiss = ps_modal_footer_button(dialog, "Dismiss", M3E_BUTTON_TONAL);
    lv_obj_add_event_cb(dismiss, close_modal, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}
