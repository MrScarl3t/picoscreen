/*
 * Purpose: Home graph replacement card: printer status, quick actions, host status.
 * Ownership: Creates widgets under the caller's parent; no retained module state.
 * Threading: Single UI thread only; intents are queued, never sent directly.
 * Lifetime: Widgets are LVGL-owned; label values bind to process-lifetime subjects.
 * Related: ui/screens/ps_home.c, ui/ps_subjects.h, ui/screens/ps_system_pages.h
 */
#include "ui/screens/ps_home_overview.h"
#include "core/ps_i18n.h"

#include <stdio.h>

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/widgets/ps_ui_widgets.h"

#define OVERVIEW_DOT " \xE2\x80\xA2 "

static const char *state_text(ps_print_state state) {
    switch (state) {
    case PS_PRINT_STANDBY:
        return "Ready";
    case PS_PRINT_PRINTING:
        return PS_TR(printing, ps_ui_model_get()->language);
    case PS_PRINT_PAUSED:
        return PS_TR(paused, ps_ui_model_get()->language);
    case PS_PRINT_COMPLETE:
        return PS_TR(complete, ps_ui_model_get()->language);
    case PS_PRINT_ERROR:
        return PS_UI_TR(error);
    case PS_PRINT_CANCELLED:
        return "Cancelled";
    case PS_PRINT_UNKNOWN:
    default:
        return PS_UI_TR(unknown);
    }
}

static ps_ui_m3_role_t state_role(ps_print_state state) {
    switch (state) {
    case PS_PRINT_PRINTING:
    case PS_PRINT_COMPLETE:
        return PS_UI_M3_ROLE_SUCCESS;
    case PS_PRINT_PAUSED:
        return PS_UI_M3_ROLE_WARNING;
    case PS_PRINT_ERROR:
        return PS_UI_M3_ROLE_ERROR;
    case PS_PRINT_STANDBY:
        return PS_UI_M3_ROLE_PRIMARY;
    case PS_PRINT_CANCELLED:
        return PS_UI_M3_ROLE_OUTLINE;
    case PS_PRINT_UNKNOWN:
    default:
        return PS_UI_M3_ROLE_OUTLINE;
    }
}

static lv_obj_t *metric_tile(lv_obj_t *parent) {
    lv_obj_t *tile = lv_obj_create(parent);
    lv_obj_set_scrollable(tile, false);
    lv_obj_set_width(tile, 0);
    lv_obj_set_height(tile, LV_PCT(100));
    lv_obj_set_flex_grow(tile, 1);
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_pad(tile, ps_ui_m3_scale_px(1), 0, 0);
    ps_ui_m3_style_apply_bg(tile, PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_style_apply_shape(tile, PS_UI_M3_SHAPE_SM);
    return tile;
}

static void metric_add(lv_obj_t *row, const char *caption, lv_subject_t *subject, const char *fmt,
                       bool compact, bool temp) {
    lv_obj_t *tile = metric_tile(row);
    lv_obj_t *name = ps_ui_caption(tile, caption, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(name, LV_PCT(100));
    ps_ui_single_line(name);
    ps_ui_text_font(name, ps_ui_m3_font_base(10));
    lv_obj_t *value =
        temp ? ps_ui_bind_temp(tile, subject, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE)
             : ps_ui_bind_int(tile, subject, fmt, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(value, LV_PCT(100));
    ps_ui_single_line(value);
    ps_ui_text_font(value, compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(12));
}

static void open_print(lv_event_t *e) {
    (void)e;
    ps_ui_show_screen(PS_SCREEN_ID_print);
}

static void open_console(lv_event_t *e) {
    (void)e;
    ps_ui_show_screen(PS_SCREEN_ID_console);
}

static void motors_off(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_motors_off());
}

static void lock_screen(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_screen_lock(true));
}

static void open_health(lv_event_t *e) {
    ps_system_open_section(ps_ui_layer(), lv_event_get_user_data(e), PS_SYS_HEALTH);
}

static lv_obj_t *action_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *data,
                               bool compact) {
    lv_obj_t *btn = ps_ui_m3_button_create(parent, text, PS_UI_M3_BUTTON_TONAL);
    lv_obj_t *label = lv_obj_get_child(btn, 0);
    lv_obj_set_width(btn, 0);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_height(btn, LV_PCT(100));
    ps_ui_button_fit(btn);
    if (label) {
        ps_ui_text_font(label, compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(12));
        ps_ui_text_center(label);
    }
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, data);
    return btn;
}

static void status_card(lv_obj_t *body, const ps_ui_ctx *ctx, bool compact) {
    const ps_ui_model *m = ctx->model;
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_t *left = ps_ui_row(head);
    lv_obj_t *right;
    lv_obj_t *dot;
    lv_obj_t *state;
    lv_obj_t *detail;
    lv_obj_t *metrics;
    char text[160];

    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(head, 0, 0, ps_ui_m3_space(1));
    lv_obj_set_flex_grow(left, 1);
    lv_obj_set_width(left, 0);
    dot = ps_ui_dot(left, state_role(m->snap.state), ps_ui_m3_scale_px(compact ? 6 : 8));
    (void)dot;
    state =
        ps_ui_label(left, state_text(m->snap.state), PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(state, compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(12));
    ps_ui_single_line(state);
    right = ps_ui_label(head, ps_firmware_name(m->firmware), PS_UI_M3_TEXT_LABEL,
                        PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(right, ps_ui_m3_font_base(10));
    ps_ui_single_line(right);

    if (compact && m->snap.filename[0] != '\0') {
        ps_print_smart_title(m->snap.filename, text, sizeof(text));
        if (text[0] == '\0')
            snprintf(text, sizeof(text), "%s", m->snap.filename);
    } else if (m->snap.filename[0] != '\0') {
        snprintf(text, sizeof(text), "%s", m->snap.filename);
    } else if (compact) {
        snprintf(text, sizeof(text), "%s", m->kinematics[0] ? m->kinematics : PS_UI_TR(printer));
    } else {
        const char *kin = m->kinematics[0] ? m->kinematics : PS_UI_TR(printer);
        unsigned tools = m->toolheads ? m->toolheads : 1u;
        snprintf(text, sizeof(text), "%s%s%u toolhead%s", kin, OVERVIEW_DOT, tools,
                 tools == 1u ? "" : "s");
    }
    detail = ps_ui_label(body, text, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(detail, LV_PCT(100));
    ps_ui_fit(detail);
    ps_ui_text_font(detail, ps_ui_m3_font_base(10));

    if (!compact && ps_print_state_is_active(m->snap.state))
        ps_ui_m3_wavy_progress_bind_value(ps_ui_m3_wavy_progress_create(body, 0), ps_subj_progress);

    metrics = ps_ui_row(body);
    lv_obj_set_width(metrics, LV_PCT(100));
    lv_obj_set_flex_grow(metrics, 1);
    ps_ui_pad(metrics, 0, 0, ps_ui_m3_space(1));
    metric_add(metrics, "Progress", ps_subj_progress, "%d%%", compact, false);
    metric_add(metrics, PS_UI_TR(toolhead), ps_subj_hotend, "%d°", compact, true);
    metric_add(metrics, "ETA", ps_subj_eta_min, "%dm", compact, false);
    metric_add(metrics, PS_UI_TR(host), ps_subj_host_temp, "%d°", compact, true);
    metric_add(metrics, "Queue", ps_subj_queue_count, "%d", compact, false);
}

static void actions_card(lv_obj_t *body, bool compact) {
    lv_obj_t *head =
        ps_ui_label(body, "Quick actions", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_t *grid = ps_ui_col(body);
    lv_obj_t *row1;
    lv_obj_t *row2;
    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_text_font(head, compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(12));
    ps_ui_single_line(head);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    ps_ui_pad(grid, 0, ps_ui_m3_space(1), 0);
    row1 = ps_ui_row(grid);
    row2 = ps_ui_row(grid);
    lv_obj_set_width(row1, LV_PCT(100));
    lv_obj_set_width(row2, LV_PCT(100));
    lv_obj_set_flex_grow(row1, 1);
    lv_obj_set_flex_grow(row2, 1);
    ps_ui_pad(row1, 0, 0, ps_ui_m3_space(1));
    ps_ui_pad(row2, 0, 0, ps_ui_m3_space(1));
    (void)action_button(row1, "Print files", open_print, NULL, compact);
    (void)action_button(row1, PS_UI_TR(nav_console), open_console, NULL, compact);
    (void)action_button(row2, "Motors off", motors_off, NULL, compact);
    (void)action_button(row2, "Lock screen", lock_screen, NULL, compact);
}

static void host_card(lv_obj_t *body, const ps_ui_ctx *ctx, bool compact) {
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_t *dot;
    lv_obj_t *title;
    lv_obj_t *metrics;
    lv_obj_t *health;
    lv_obj_t *label;

    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_pad(head, 0, 0, ps_ui_m3_space(1));
    dot = ps_ui_dot(head, PS_UI_M3_ROLE_PRIMARY, ps_ui_m3_scale_px(compact ? 6 : 8));
    (void)dot;
    title = ps_ui_label(head, "Host status", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(12));
    ps_ui_single_line(title);

    metrics = ps_ui_row(body);
    lv_obj_set_width(metrics, LV_PCT(100));
    lv_obj_set_flex_grow(metrics, 1);
    ps_ui_pad(metrics, 0, 0, ps_ui_m3_space(1));
    metric_add(metrics, PS_UI_TR(host), ps_subj_host_temp, "%d°", compact, true);
    metric_add(metrics, "MCU", ps_subj_mcu_temp, "%d°", compact, true);
    metric_add(metrics, "Queue", ps_subj_queue_count, "%d", compact, false);

    health = ps_ui_m3_button_create(body, "Host health", PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_set_width(health, LV_PCT(100));
    lv_obj_set_height(health, ps_ui_m3_scale_px(compact ? 24 : 32));
    lv_obj_set_ext_click_area(health, ps_ui_m3_scale_px(compact ? 10 : 6));
    label = lv_obj_get_child(health, 0);
    if (label) {
        ps_ui_text_font(label, compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(12));
        ps_ui_text_center(label);
    }
    lv_obj_add_event_cb(health, open_health, LV_EVENT_CLICKED, (void *)ctx);
}

lv_obj_t *ps_home_overview_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card_std(parent, NULL, PS_UI_M3_CARD_STANDARD);
    bool compact = ps_breakpoint_compact(ctx->bp);
    int32_t mode = ctx->model->overview_mode;

    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_card_inset(&card, PS_UI_CARD_HOME);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_pad(card.body, 0, compact ? ps_ui_m3_scale_px(1) : ps_ui_m3_space(1), 0);
    if (mode == 2)
        actions_card(card.body, compact);
    else if (mode == 3)
        host_card(card.body, ctx, compact);
    else
        status_card(card.body, ctx, compact);
    return card.card;
}
