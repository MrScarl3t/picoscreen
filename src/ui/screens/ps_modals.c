/*
 * Purpose: Builds the eco modal set with m3e primitives and read-only confirmations.
 * Ownership: Each modal owns its subtree; no module state is retained.
 * Threading: Single UI thread only.
 * Lifetime: Objects delete on close; callbacks use only static strings.
 * Related: ui/screens/ps_modals.h, libs/m3e/m3e_modal.h, libs/m3e/m3e_inputs.h
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_card.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_shell.h"
#include "ui/ps_ui_util.h"

static void applied_float(float value, void *user_data) {
    (void)user_data;
    char msg[64];
    snprintf(msg, sizeof(msg), "Target set to %d C (preview only)", (int)(value + 0.5f));
    ps_shell_banner(msg, false);
}

void ps_toast(lv_obj_t *parent, const char *text) {
    m3e_toast_create(parent, text, 2200);
}

void ps_modal_temp(lv_obj_t *parent, const ps_ui_ctx *ctx, const char *title, int initial) {
    (void)ctx;
    lv_obj_t *dialog = m3e_temp_dialog_create(parent, title ? title : "Temperature", (float)initial,
                                              applied_float, NULL);
    m3e_temp_dialog_set_value(dialog, (float)initial);
}

static void close_modal(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void preheat_apply(lv_event_t *e) {
    (void)e;
    ps_shell_banner("Preheat queued: PLA preset (preview only)", false);
}

void ps_modal_preheat(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = m3e_modal_create(parent, "Preheat");
    lv_obj_t *body = m3e_modal_body(dialog);
    (void)ctx;
    lv_obj_t *caption = ps_ui_caption(body, "MATERIAL PRESET", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    lv_obj_t *chips = m3e_chip_bar_create(body);
    lv_obj_set_width(chips, LV_PCT(100));
    m3e_chip_bar_add(chips, "PLA 205/60", true, NULL, NULL);
    m3e_chip_bar_add(chips, "PETG 240/80", false, NULL, NULL);
    m3e_chip_bar_add(chips, "ABS 260/100", false, NULL, NULL);

    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_t *hot = ps_ui_chip(row, "Hotend 205 C", M3E_ROLE_SECONDARY_CONTAINER,
                               M3E_ROLE_ON_SECONDARY_CONTAINER);
    lv_obj_t *bed =
        ps_ui_chip(row, "Bed 60 C", M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER);
    (void)hot;
    (void)bed;

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, preheat_apply, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
}

void ps_modal_light(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = m3e_modal_create(parent, "Light");
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_t *state = ps_ui_label(body, ctx->model->light_on ? "ON" : "OFF", M3E_TEXT_HEADLINE,
                                  M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(state, LV_PCT(100));
    lv_obj_t *caption = ps_ui_caption(body, "BRIGHTNESS", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    lv_obj_t *slider = m3e_slider_create(body, 0, 100, 80);
    lv_obj_set_width(slider, LV_PCT(100));

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Close", M3E_BUTTON_TEXT);
    lv_obj_t *apply =
        m3e_button_create(footer, ctx->model->light_on ? "Turn Off" : "Turn On", M3E_BUTTON_TONAL);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
}

static void fan_slider(lv_obj_t *body, const char *label, int32_t value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *name = ps_ui_label(row, label, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    (void)name;
    lv_obj_t *pct =
        ps_ui_chip(row, "Auto", M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER);
    (void)pct;
    lv_obj_t *slider = m3e_slider_create(body, 0, 100, value);
    lv_obj_set_width(slider, LV_PCT(100));
}

void ps_modal_fans(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = m3e_modal_create(parent, "Fans");
    lv_obj_t *body = m3e_modal_body(dialog);
    fan_slider(body, "Part cooling", ctx->model->fans[0]);
    fan_slider(body, "Hotend fan", ctx->model->fan_count > 1 ? ctx->model->fans[1] : 100);
    fan_slider(body, "Controller", ctx->model->fan_count > 2 ? ctx->model->fans[2] : 60);
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Close", M3E_BUTTON_TEXT);
    lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
}

void ps_modal_alerts(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = m3e_modal_create(parent, "Alerts");
    lv_obj_t *body = m3e_modal_body(dialog);
    if (ctx->model->alert_count == 0) {
        ps_ui_label(body, "No active alerts", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    }
    for (uint8_t i = 0; i < ctx->model->alert_count && i < PS_UI_ALERTS_MAX; i++) {
        lv_obj_t *card = m3e_card_create(body, M3E_CARD_OUTLINED);
        lv_obj_set_width(card, LV_PCT(100));
        lv_obj_t *label = ps_ui_label(m3e_card_body(card), ctx->model->alerts[i], M3E_TEXT_BODY,
                                      M3E_ROLE_ON_SURFACE);
        (void)label;
    }
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *close = m3e_button_create(footer, "Close", M3E_BUTTON_TONAL);
    lv_obj_add_event_cb(close, close_modal, LV_EVENT_CLICKED, dialog);
}

void ps_modal_confirm(lv_obj_t *parent, const char *title, const char *message,
                      const char *action) {
    (void)action;
    m3e_confirm_dialog(parent, title, message, "Confirm", "Cancel", NULL, NULL);
}

void ps_modal_power(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    lv_obj_t *dialog = m3e_modal_create(parent, "Power");
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_t *text = ps_ui_label(body,
                                 "Reboot or shut down the printer host. Commands are "
                                 "gated until M4.",
                                 M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(text, LV_PCT(100));
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *reboot = m3e_button_create(footer, "Reboot", M3E_BUTTON_OUTLINED);
    lv_obj_t *power_off = m3e_button_create(footer, "Shutdown", M3E_BUTTON_DANGER);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(reboot, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(power_off, close_modal, LV_EVENT_CLICKED, dialog);
}
