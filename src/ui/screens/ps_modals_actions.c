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
#include "ui/ps_shell.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/widgets/ps_ui_widgets.h"

#define ALERTS_EVENT_ROWS 24

static ps_ui_event s_alert_events[ALERTS_EVENT_ROWS];
static lv_obj_t *s_alert_dialog;
static const ps_ui_ctx *s_alert_ctx;

static void close_modal(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

void ps_toast(lv_obj_t *parent, const char *text) {
    (void)parent;
    ps_ui_toast_show(text, 2200, false);
}

int32_t ps_modal_action_height(void) {
    return ps_ui_m3_tokens_compact() ? 32 : 36;
}

lv_obj_t *ps_modal_action_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb,
                                 uintptr_t code, ps_ui_m3_button_variant_t variant) {
    lv_obj_t *button = ps_ui_m3_button_create(parent, text, variant);
    ps_ui_dense(button);
    lv_obj_set_height(button, ps_modal_action_height());
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_width(button, 0);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, ps_ui_m3_tokens_compact() ? 8 : 6);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, (void *)code);
    return button;
}

void ps_modal_slider_label_cb(lv_event_t *e) {
    lv_obj_t *label = lv_event_get_user_data(e);
    char text[10];
    snprintf(text, sizeof(text), "%d%%", ps_ui_m3_slider_get_value(lv_event_get_target(e)));
    lv_label_set_text(label, text);
}

lv_obj_t *ps_modal_slider_block(lv_obj_t *parent, const char *name, int32_t min, int32_t max,
                                int32_t value, const char *suffix, lv_obj_t **out_label) {
    lv_obj_t *head = ps_ui_row(parent);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_t *label = ps_ui_label(head, name, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(label, 1);
    char text[12];
    snprintf(text, sizeof(text), "%d%s", (int)value, suffix);
    lv_obj_t *val =
        ps_ui_m3_label_create(head, text, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    if (out_label)
        *out_label = val;
    lv_obj_t *slider = ps_ui_m3_slider_safe_create(parent, min, max, value);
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
    if (lv_obj_has_state(lv_event_get_current_target(e), LV_STATE_DISABLED))
        return;
    ps_ui_notify_setting(PS_UI_SETTING_ACK_EVENTS, 1);
    if (s_alert_dialog)
        ps_ui_m3_modal_close(s_alert_dialog);
    ps_ui_toast_show(PS_UI_TR(notifications_acknowledged), 2400, false);
}

static void alerts_history(lv_event_t *e) {
    (void)e;
    const ps_ui_ctx *ctx = s_alert_ctx ? s_alert_ctx : ps_ui_ctx_get();
    if (s_alert_dialog)
        ps_ui_m3_modal_close(s_alert_dialog);
    ps_system_open_section(ps_ui_layer(), ctx, PS_SYS_RELIABILITY);
}

static void format_event_age(int64_t at_ms, char *out, size_t cap) {
    int64_t now = ps_now_ms();
    if (at_ms <= 0 || now < at_ms) {
        snprintf(out, cap, "%s", PS_UI_TR(time_just_now));
        return;
    }
    int64_t seconds = (now - at_ms) / 1000;
    if (seconds < 60)
        snprintf(out, cap, PS_UI_TR(time_seconds_ago), (long long)seconds);
    else if (seconds < 3600)
        snprintf(out, cap, PS_UI_TR(time_minutes_ago), (long long)(seconds / 60));
    else if (seconds < 86400)
        snprintf(out, cap, PS_UI_TR(time_hours_ago), (long long)(seconds / 3600));
    else
        snprintf(out, cap, PS_UI_TR(time_days_ago), (long long)(seconds / 86400));
}

static void alerts_section_caption(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_caption(body, text, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, ps_ui_m3_font_base(10));
}

static void alerts_active_section(lv_obj_t *body, const ps_ui_model *model) {
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_pad_horizontal(head, ps_ui_m3_space(2));
    lv_obj_t *cap =
        ps_ui_caption(head, PS_UI_TR(alerts_active_title), PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_flex_grow(cap, 1);
    ps_ui_text_font(cap, ps_ui_m3_font_base(10));
    char count[12];
    snprintf(count, sizeof(count), "%u", (unsigned)model->alert_count);
    bool active = model->alert_count > 0;
    ps_ui_chip(head, count,
               active ? PS_UI_M3_ROLE_ERROR_CONTAINER : PS_UI_M3_ROLE_SURFACE_CONTAINER,
               active ? PS_UI_M3_ROLE_ON_ERROR_CONTAINER : PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    if (!active) {
        lv_obj_t *empty = ps_ui_label(body, PS_UI_TR(alerts_empty), PS_UI_M3_TEXT_BODY,
                                      PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
        return;
    }
    for (uint8_t i = 0; i < model->alert_count && i < PS_UI_ALERTS_MAX; i++) {
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        ps_ui_dot(row, PS_UI_M3_ROLE_ERROR, 8);
        lv_obj_t *label =
            ps_ui_label(row, model->alerts[i], PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE);
        lv_obj_set_flex_grow(label, 1);
        lv_obj_set_width(label, 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        ps_ui_text_font(label, ps_ui_m3_font_base(12));
    }
}

static void alerts_event_row(lv_obj_t *body, const ps_ui_event *event) {
    lv_obj_t *row = ps_ui_col(body);
    ps_ui_m3_style_apply_bg(row, PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_style_apply_shape(row, PS_UI_M3_SHAPE_SM);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, ps_ui_m3_space(2), ps_ui_m3_space(1), 0);
    lv_obj_t *title =
        ps_ui_label(row, event->title[0] ? event->title : PS_UI_TR(alerts_event_fallback),
                    PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_fit(title);
    ps_ui_text_font(title, ps_ui_m3_font_base(12));
    if (event->detail[0]) {
        lv_obj_t *detail = ps_ui_caption(row, event->detail, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(detail, LV_PCT(100));
        lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
        ps_ui_text_font(detail, ps_ui_m3_font_base(10));
    }
    char age[24];
    char meta[64];
    format_event_age(event->at_ms, age, sizeof(age));
    snprintf(meta, sizeof(meta), "%s • %s", age,
             event->acknowledged ? PS_UI_TR(status_acknowledged) : PS_UI_TR(status_new));
    lv_obj_t *label = ps_ui_caption(
        row, meta, event->acknowledged ? PS_UI_M3_ROLE_ON_SURFACE_VARIANT : PS_UI_M3_ROLE_PRIMARY);
    ps_ui_text_font(label, ps_ui_m3_font_base(10));
}

void ps_modal_alerts(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || !ctx || !ctx->model || s_alert_dialog)
        return;
    bool compact = ps_ui_m3_tokens_compact();
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(alerts_modal_title));
    if (!dialog)
        return;
    if (!lv_obj_add_event_cb(dialog, alerts_deleted, LV_EVENT_DELETE, NULL)) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    s_alert_dialog = dialog;
    s_alert_ctx = ctx;

    /* Leave a margin inside the content area while the scrim covers the full layer. */
    int32_t margin = ps_ui_m3_scale_px(16);
    int32_t left = margin;
    lv_obj_t *content = parent == ps_ui_layer() ? ps_shell_content() : NULL;
    if (content) {
        lv_obj_update_layout(content);
        lv_area_t content_area, parent_area;
        lv_obj_get_coords(content, &content_area);
        lv_obj_get_coords(parent, &parent_area);
        left += LV_MAX(0, content_area.x1 - parent_area.x1);
    }
    lv_obj_t *viewport = lv_obj_get_parent(dialog);
    ps_ui_m3_num(viewport, LV_STYLE_PAD_LEFT, left, 0);
    ps_ui_m3_num(viewport, LV_STYLE_PAD_RIGHT, margin, 0);
    ps_ui_m3_num(dialog, LV_STYLE_MAX_WIDTH, LV_PCT(100), 0);

    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_scroll_elastic(body, false);
    /* Reserve a small gutter so the scrollbar cannot cover the alert-count chip. */
    ps_ui_pad(body, ps_ui_m3_space(2), compact ? ps_ui_m3_space(2) : ps_ui_m3_space(3), 0);
    ps_ui_scrollbar_gutter(body);

    alerts_active_section(body, ctx->model);
    alerts_section_caption(body, PS_UI_TR(alerts_recent_title));
    size_t count = ps_ui_events_snapshot(s_alert_events, ALERTS_EVENT_ROWS);
    if (count == 0) {
        lv_obj_t *empty = ps_ui_label(body, PS_UI_TR(alerts_no_events), PS_UI_M3_TEXT_BODY,
                                      PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
    }
    for (size_t i = 0; i < count; i++)
        alerts_event_row(body, &s_alert_events[i]);

    lv_obj_t *footer = ps_ui_m3_modal_footer(dialog);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(footer, 0, ps_ui_m3_space(2), ps_ui_m3_space(2));
    ps_ui_m3_apply_bg(footer, PS_UI_M3_ROLE_SURFACE_CONTAINER);
    ps_ui_m3_num(footer, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_role(footer, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    ps_ui_m3_num(footer, LV_STYLE_BORDER_WIDTH, 1, 0);
    ps_ui_m3_num(footer, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(footer, LV_STYLE_BORDER_SIDE, LV_BORDER_SIDE_TOP, 0);
    lv_obj_t *ack =
        ps_modal_footer_button(dialog, PS_UI_TR(alerts_acknowledge), PS_UI_M3_BUTTON_TONAL);
    lv_obj_t *history =
        ps_modal_footer_button(dialog, PS_UI_TR(alerts_event_history), PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), PS_UI_M3_BUTTON_TEXT);
    if (ack) {
        lv_obj_add_event_cb(ack, alerts_ack, LV_EVENT_CLICKED, NULL);
        if (ctx->model->alert_count == 0 || !ps_ui_events_has_unread())
            lv_obj_add_state(ack, LV_STATE_DISABLED);
    }
    if (history) {
        lv_obj_add_event_cb(history, alerts_history, LV_EVENT_CLICKED, NULL);
    }
    if (close) {
        lv_obj_add_event_cb(close, close_modal, LV_EVENT_CLICKED, dialog);
    }
    ps_ui_pad(dialog, margin, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(footer, LV_STYLE_MARGIN_TOP, 0, 0);
    /* Measure the footer before assigning the remaining height to the scrollable body. */
    ps_modal_finish(dialog);
}

void ps_modal_estop_offline(lv_obj_t *parent) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(estop_not_sent_title));
    if (!dialog)
        return;
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    if (!body) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(1), 0);

    lv_obj_t *notice = lv_obj_create(body);
    if (notice) {
        lv_obj_set_width(notice, LV_PCT(100));
        lv_obj_set_height(notice, LV_SIZE_CONTENT);
        lv_obj_set_scrollable(notice, false);
        lv_obj_set_flex_flow(notice, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(notice, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        ps_ui_m3_style_apply_fill(notice, PS_UI_M3_ROLE_ERROR_CONTAINER);
        ps_ui_m3_style_apply_outline(notice, PS_UI_M3_ROLE_ERROR);
        ps_ui_m3_style_apply_shape(notice, PS_UI_M3_SHAPE_MD);
        ps_ui_pad(notice, ps_ui_m3_space(2), ps_ui_m3_space(1), 0);

        lv_obj_t *badge = ps_ui_chip(notice, PS_UI_TR(estop_offline_chip), PS_UI_M3_ROLE_ERROR,
                                     PS_UI_M3_ROLE_ON_ERROR);
        if (badge)
            lv_obj_set_clickable(badge, false);
        lv_obj_t *message =
            ps_ui_m3_label_create(notice, PS_UI_TR(estop_offline_body), PS_UI_M3_TEXT_BODY,
                                  PS_UI_M3_ROLE_ON_ERROR_CONTAINER);
        lv_obj_set_width(message, LV_PCT(100));
        lv_label_set_long_mode(message, LV_LABEL_LONG_WRAP);
    }

    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), PS_UI_M3_BUTTON_FILLED);
    if (close) {
        lv_obj_add_event_cb(close, close_modal, LV_EVENT_CLICKED, dialog);
    }
    ps_modal_finish(dialog);
}
