/*
 * Purpose: Shared action-modal chrome (footer buttons, labelled sliders), alerts dialog, and
 * offline E-STOP notice.
 * Ownership: Creates one modal subtree under the given layer parent; helpers style rows.
 * Threading: Single UI thread; callbacks fire in the LVGL loop.
 * Lifetime: Modal objects self-delete on close; no heap state survives the dialog.
 * Related: ui/screens/ps_modals_motion.c, ps_modals_preheat.c, ps_modals_light_fans.c
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>

#include "core/ps_time.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages.h"

#define ALERTS_EVENT_ROWS 24

static ps_ui_event s_alert_events[ALERTS_EVENT_ROWS];
static lv_obj_t *s_alert_dialog;
static const ps_ui_ctx *s_alert_ctx;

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
    lv_obj_t *slider = m3e_slider_safe_create(parent, min, max, value);
    lv_obj_set_width(slider, LV_PCT(100));
    return slider;
}

static void alerts_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) == s_alert_dialog) {
        s_alert_dialog = NULL;
        s_alert_ctx = NULL;
    }
}

static void alerts_ack(lv_event_t *e) {
    (void)e;
    ps_ui_notify_setting(PS_UI_SETTING_ACK_EVENTS, 1);
    if (s_alert_dialog)
        m3e_modal_close(s_alert_dialog);
    ps_ui_toast_show("Notifications acknowledged", 2400, false);
}

static void alerts_history(lv_event_t *e) {
    (void)e;
    const ps_ui_ctx *ctx = s_alert_ctx ? s_alert_ctx : ps_ui_ctx_get();
    if (s_alert_dialog)
        m3e_modal_close(s_alert_dialog);
    ps_system_open_section(ps_ui_layer(), ctx, PS_SYS_RELIABILITY);
}

static void format_event_age(int64_t at_ms, char *out, size_t cap) {
    int64_t now = ps_now_ms();
    if (at_ms <= 0 || now < at_ms) {
        snprintf(out, cap, "just now");
        return;
    }
    int64_t seconds = (now - at_ms) / 1000;
    if (seconds < 60)
        snprintf(out, cap, "%llds ago", (long long)seconds);
    else if (seconds < 3600)
        snprintf(out, cap, "%lldm ago", (long long)(seconds / 60));
    else if (seconds < 86400)
        snprintf(out, cap, "%lldh ago", (long long)(seconds / 3600));
    else
        snprintf(out, cap, "%lldd ago", (long long)(seconds / 86400));
}

static void alerts_section_caption(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_caption(body, text, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, &lv_font_montserrat_10);
}

static void alerts_active_section(lv_obj_t *body, const ps_ui_model *model) {
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_pad_horizontal(head, m3e_space(2));
    lv_obj_t *cap = ps_ui_caption(head, "ACTIVE ALERTS", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_flex_grow(cap, 1);
    ps_ui_text_font(cap, &lv_font_montserrat_10);
    char count[12];
    snprintf(count, sizeof(count), "%u", (unsigned)model->alert_count);
    lv_obj_t *chip = ps_ui_chip(head, count, M3E_ROLE_ERROR_CONTAINER, M3E_ROLE_ON_ERROR_CONTAINER);
    ps_ui_text_font(chip, &lv_font_montserrat_10);
    if (model->alert_count == 0) {
        lv_obj_t *empty =
            ps_ui_label(body, "No active alerts", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
        return;
    }
    for (uint8_t i = 0; i < model->alert_count && i < PS_UI_ALERTS_MAX; i++) {
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        ps_ui_dot(row, M3E_ROLE_ERROR, 8);
        lv_obj_t *label = ps_ui_label(row, model->alerts[i], M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_obj_set_flex_grow(label, 1);
        lv_obj_set_width(label, 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        ps_ui_text_font(label, &lv_font_montserrat_12);
    }
}

static void alerts_event_row(lv_obj_t *body, const ps_ui_event *event) {
    lv_obj_t *row = ps_ui_col(body);
    m3e_style_apply_bg(row, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_shape(row, M3E_SHAPE_SM);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, m3e_space(2), m3e_space(1), 0);
    lv_obj_t *title = ps_ui_label(row, event->title[0] ? event->title : "Event", M3E_TEXT_LABEL,
                                  M3E_ROLE_ON_SURFACE);
    ps_ui_fit(title);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    if (event->detail[0]) {
        lv_obj_t *detail = ps_ui_caption(row, event->detail, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(detail, LV_PCT(100));
        lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
        ps_ui_text_font(detail, &lv_font_montserrat_10);
    }
    char age[24];
    char meta[64];
    format_event_age(event->at_ms, age, sizeof(age));
    snprintf(meta, sizeof(meta), "%s • %s", age, event->acknowledged ? "Acknowledged" : "New");
    lv_obj_t *label = ps_ui_caption(
        row, meta, event->acknowledged ? M3E_ROLE_ON_SURFACE_VARIANT : M3E_ROLE_PRIMARY);
    ps_ui_text_font(label, &lv_font_montserrat_10);
}

void ps_modal_alerts(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || !ctx || !ctx->model || s_alert_dialog)
        return;
    bool compact = m3e_tokens_compact();
    lv_obj_t *dialog = ps_modal_open(parent, "System Alerts & Notifications");
    if (!dialog)
        return;
    s_alert_dialog = dialog;
    s_alert_ctx = ctx;
    lv_obj_add_event_cb(dialog, alerts_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    /* Reserve a small gutter so the scrollbar cannot cover the alert-count chip. */
    ps_ui_pad(body, m3e_space(2), compact ? m3e_space(2) : m3e_space(3), 0);
    ps_ui_scrollbar_gutter(body);

    alerts_active_section(body, ctx->model);
    alerts_section_caption(body, "RECENT EVENTS");
    size_t count = ps_ui_events_snapshot(s_alert_events, ALERTS_EVENT_ROWS);
    if (count == 0) {
        lv_obj_t *empty =
            ps_ui_label(body, "No events yet", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
    }
    for (size_t i = 0; i < count; i++)
        alerts_event_row(body, &s_alert_events[i]);

    lv_obj_t *ack = ps_modal_footer_button(dialog, "Acknowledge", M3E_BUTTON_TONAL);
    lv_obj_t *history = ps_modal_footer_button(dialog, "Event history", M3E_BUTTON_OUTLINED);
    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), M3E_BUTTON_TEXT);
    if (ack) {
        lv_obj_set_ext_click_area(ack, 8);
        lv_obj_add_event_cb(ack, alerts_ack, LV_EVENT_CLICKED, NULL);
    }
    if (history) {
        lv_obj_set_ext_click_area(history, 8);
        lv_obj_add_event_cb(history, alerts_history, LV_EVENT_CLICKED, NULL);
    }
    if (close) {
        lv_obj_set_ext_click_area(close, 8);
        lv_obj_add_event_cb(close, close_modal, LV_EVENT_CLICKED, dialog);
    }
    ps_modal_finish(dialog);
}

void ps_modal_estop_offline(lv_obj_t *parent) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, "E-STOP Not Sent");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    if (!body) {
        m3e_modal_close(dialog);
        return;
    }
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), 0);

    lv_obj_t *notice = lv_obj_create(body);
    if (notice) {
        lv_obj_set_width(notice, LV_PCT(100));
        lv_obj_set_height(notice, LV_SIZE_CONTENT);
        lv_obj_set_scrollable(notice, false);
        lv_obj_set_flex_flow(notice, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(notice, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        m3e_style_apply_fill(notice, M3E_ROLE_ERROR_CONTAINER);
        m3e_style_apply_outline(notice, M3E_ROLE_ERROR);
        m3e_style_apply_shape(notice, M3E_SHAPE_MD);
        ps_ui_pad(notice, m3e_space(2), m3e_space(1), 0);

        lv_obj_t *badge = ps_ui_chip(notice, "OFFLINE", M3E_ROLE_ERROR, M3E_ROLE_ON_ERROR);
        if (badge) {
            ps_ui_text_font(badge, &lv_font_montserrat_10);
            lv_obj_set_clickable(badge, false);
        }
        lv_obj_t *headline = m3e_label_create(notice, "E-STOP Not Sent", M3E_TEXT_LABEL,
                                              M3E_ROLE_ON_ERROR_CONTAINER);
        lv_obj_set_width(headline, LV_PCT(100));
        lv_label_set_long_mode(headline, LV_LABEL_LONG_CLIP);
        lv_obj_t *message = m3e_label_create(
            notice, "Printer offline - E-STOP not sent. Use physical power switch.", M3E_TEXT_BODY,
            M3E_ROLE_ON_ERROR_CONTAINER);
        lv_obj_set_width(message, LV_PCT(100));
        lv_label_set_long_mode(message, LV_LABEL_LONG_WRAP);
    }

    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), M3E_BUTTON_FILLED);
    if (close) {
        lv_obj_set_ext_click_area(close, 8);
        lv_obj_add_event_cb(close, close_modal, LV_EVENT_CLICKED, dialog);
    }
    ps_modal_finish(dialog);
}
