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

#include "core/ps_files.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static uint8_t s_preheat_preset;
static lv_obj_t *s_fan_sliders[PS_UI_FANS_MAX];
static uint8_t s_fan_sliders_count;

static void temp_applied(float value, void *user_data) {
    ps_heater_target target = (ps_heater_target)(uintptr_t)user_data;
    (void)ps_ui_intent_submit(ps_intent_heater(target, value));
}

void ps_toast(lv_obj_t *parent, const char *text) {
    m3e_toast_create(parent, text, 2200);
}

void ps_modal_temp(lv_obj_t *parent, const ps_ui_ctx *ctx, const char *title, int initial) {
    ps_heater_target target = PS_HEATER_TOOLHEAD;
    (void)ctx;
    if (title != NULL && strcmp(title, "Bed") == 0) {
        target = PS_HEATER_BED;
    } else if (title != NULL && strstr(title, "hamber") != NULL) {
        target = PS_HEATER_CHAMBER;
    }
    lv_obj_t *dialog = m3e_temp_dialog_create(parent, title ? title : "Temperature", (float)initial,
                                              temp_applied, (void *)(uintptr_t)target);
    m3e_temp_dialog_set_value(dialog, (float)initial);
}

static void close_modal(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void preheat_chip(lv_event_t *e) {
    s_preheat_preset = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
}

static void preheat_apply(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_preheat(s_preheat_preset));
}

void ps_modal_preheat(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = m3e_modal_create(parent, "Preheat");
    lv_obj_t *body = m3e_modal_body(dialog);
    (void)ctx;
    s_preheat_preset = 0;
    lv_obj_t *caption = ps_ui_caption(body, "MATERIAL PRESET", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    lv_obj_t *chips = m3e_chip_bar_create(body);
    lv_obj_set_width(chips, LV_PCT(100));
    m3e_chip_bar_add(chips, "PLA 205/60", true, preheat_chip, (void *)(uintptr_t)0);
    m3e_chip_bar_add(chips, "PETG 240/80", false, preheat_chip, (void *)(uintptr_t)1);
    m3e_chip_bar_add(chips, "ABS 260/100", false, preheat_chip, (void *)(uintptr_t)2);
    m3e_chip_bar_add(chips, "TPU 230/50", false, preheat_chip, (void *)(uintptr_t)3);

    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_t *hot = ps_ui_chip(row, "Toolhead + bed", M3E_ROLE_SECONDARY_CONTAINER,
                               M3E_ROLE_ON_SECONDARY_CONTAINER);
    (void)hot;

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, preheat_apply, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
}

static void light_apply(lv_event_t *e) {
    lv_obj_t *slider = lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_light(0, (uint8_t)m3e_slider_get_value(slider)));
}

void ps_modal_light(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = m3e_modal_create(parent, "Light");
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_t *state = ps_ui_label(body, ctx->model->light_on ? "ON" : "OFF", M3E_TEXT_HEADLINE,
                                  M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(state, LV_PCT(100));
    lv_obj_t *caption = ps_ui_caption(body, "BRIGHTNESS", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    lv_obj_t *slider = m3e_slider_create(body, 0, 100, ctx->model->light_on ? 80 : 0);
    lv_obj_set_width(slider, LV_PCT(100));

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Close", M3E_BUTTON_TEXT);
    lv_obj_t *apply =
        m3e_button_create(footer, ctx->model->light_on ? "Set" : "Turn On", M3E_BUTTON_TONAL);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, light_apply, LV_EVENT_CLICKED, slider);
    lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
}

static lv_obj_t *fan_slider(lv_obj_t *body, const char *label, int32_t value) {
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
    return slider;
}

static void fans_apply(lv_event_t *e) {
    uint8_t index;
    (void)e;
    for (index = 0; index < s_fan_sliders_count; index++) {
        (void)ps_ui_intent_submit(
            ps_intent_fan(index, (uint8_t)m3e_slider_get_value(s_fan_sliders[index])));
    }
}

void ps_modal_fans(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = m3e_modal_create(parent, "Fans");
    lv_obj_t *body = m3e_modal_body(dialog);
    uint8_t active_fans = ctx->model->fan_count;
    s_fan_sliders_count = 0;
    s_fan_sliders[0] = fan_slider(body, "Part cooling", ctx->model->fans[0]);
    s_fan_sliders[1] =
        fan_slider(body, "Hotend fan", ctx->model->fan_count > 1 ? ctx->model->fans[1] : 100);
    s_fan_sliders[2] =
        fan_slider(body, "Controller", ctx->model->fan_count > 2 ? ctx->model->fans[2] : 60);
    if (active_fans == 0 || active_fans > PS_UI_FANS_MAX) {
        active_fans = 1;
    }
    s_fan_sliders_count = active_fans;
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Close", M3E_BUTTON_TEXT);
    lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, fans_apply, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
}

static void motion_jog(lv_event_t *e) {
    uintptr_t code = (uintptr_t)lv_event_get_user_data(e);
    char axis = (char)('X' + (int)(code >> 1));
    float delta = (code & 1u) != 0 ? 10.0f : -10.0f;
    uint32_t feedrate = axis == 'Z' ? 600u : 3000u;
    (void)ps_ui_intent_submit(ps_intent_jog(axis, delta, feedrate));
}

static void motion_home(lv_event_t *e) {
    (void)ps_ui_intent_submit(ps_intent_home((ps_home_axes)(uintptr_t)lv_event_get_user_data(e)));
}

static void motion_motors_off(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_motors_off());
}

static void motion_extrude(lv_event_t *e) {
    (void)ps_ui_intent_submit(
        ps_intent_extrude(0, (float)(intptr_t)lv_event_get_user_data(e), 5.0f));
}

static void motion_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, uintptr_t code) {
    lv_obj_t *button = m3e_button_create(parent, text, M3E_BUTTON_OUTLINED);
    ps_ui_dense(button);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 44);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, (void *)code);
}

void ps_modal_motion(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    static const char AXES[] = "XYZ";
    lv_obj_t *dialog = m3e_modal_create(parent, "Move / Extrude");
    lv_obj_t *body = m3e_modal_body(dialog);
    int axis;
    (void)ctx;
    lv_obj_t *home_caption = ps_ui_caption(body, "HOME", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(home_caption, LV_PCT(100));
    lv_obj_t *home_row = ps_ui_row(body);
    lv_obj_set_width(home_row, LV_PCT(100));
    motion_button(home_row, "X", motion_home, (uintptr_t)PS_HOME_X);
    motion_button(home_row, "Y", motion_home, (uintptr_t)PS_HOME_Y);
    motion_button(home_row, "Z", motion_home, (uintptr_t)PS_HOME_Z);
    motion_button(home_row, "All", motion_home, (uintptr_t)PS_HOME_ALL);
    motion_button(home_row, "Off", motion_motors_off, 0);

    lv_obj_t *jog_caption = ps_ui_caption(body, "JOG 10 MM", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(jog_caption, LV_PCT(100));
    for (axis = 0; axis < 3; axis++) {
        char label[4];
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        snprintf(label, sizeof(label), "%c", AXES[axis]);
        lv_obj_t *name = ps_ui_label(row, label, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_obj_set_width(name, 32);
        motion_button(row, "-", motion_jog, (uintptr_t)(axis << 1));
        motion_button(row, "+", motion_jog, (uintptr_t)((axis << 1) | 1));
    }

    lv_obj_t *extrude_caption = ps_ui_caption(body, "EXTRUDER", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(extrude_caption, LV_PCT(100));
    lv_obj_t *extrude_row = ps_ui_row(body);
    lv_obj_set_width(extrude_row, LV_PCT(100));
    motion_button(extrude_row, "Extrude 10", motion_extrude, (uintptr_t)10);
    motion_button(extrude_row, "Retract 10", motion_extrude, (uintptr_t)-10);

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *close = m3e_button_create(footer, "Close", M3E_BUTTON_TONAL);
    lv_obj_add_event_cb(close, close_modal, LV_EVENT_CLICKED, dialog);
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

static char s_print_name[PS_FILE_PATH_MAX];

static void print_confirmed(void *user_data) {
    (void)user_data;
    if (s_print_name[0] != '\0')
        (void)ps_ui_intent_submit(ps_intent_print_start(s_print_name));
}

void ps_modal_print(lv_obj_t *parent, const char *filename) {
    if (!parent || !filename || filename[0] == '\0')
        return;
    size_t n = strlen(filename);
    if (n >= sizeof(s_print_name))
        n = sizeof(s_print_name) - 1;
    memcpy(s_print_name, filename, n);
    s_print_name[n] = '\0';
    char message[PS_FILE_PATH_MAX + 32];
    snprintf(message, sizeof(message), "Start printing %s?", s_print_name);
    m3e_confirm_dialog(parent, "Start print", message, "Print", "Cancel", print_confirmed, NULL);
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
