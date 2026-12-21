/*
 * Purpose: Builds the Console terminal pane with scrollable log, input, and keyboard toggle.
 * Ownership: Creates widgets under caller's parent; terminal widget refs are module-static.
 * Threading: Single UI thread; intents are queued, never sent from here.
 * Lifetime: Widgets are LVGL-owned; fixed static log buffer, no heap.
 * Related: ui/screens/ps_console_terminal.h, ps_console.c, ps_console_autocomplete.h
 */
#include "ui/screens/ps_console_terminal.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_subjects.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_console_macros.h"
#include "ui/screens/ps_text_keyboard.h"

#define PS_CONSOLE_LOG_MAX 2048

static lv_obj_t *s_log;
static lv_obj_t *s_log_box;
static lv_obj_t *s_input;
static lv_obj_t *s_keyboard;
static lv_obj_t *s_send;
static bool s_auto_scroll = true;
static char s_log_buf[PS_CONSOLE_LOG_MAX];

void ps_console_terminal_reset(void) {
    s_log = s_log_box = s_input = s_keyboard = s_send = NULL;
    s_log_buf[0] = '\0';
}

/* Ring buffer: drop whole oldest lines instead of freezing when full. */
static void log_append(const char *line) {
    size_t add = strlen(line);
    size_t used = strlen(s_log_buf);
    if (add + 2 >= sizeof(s_log_buf))
        return;
    while (used + add + 2 > sizeof(s_log_buf)) {
        char *nl = strchr(s_log_buf, '\n');
        size_t drop;
        if (!nl) {
            s_log_buf[0] = '\0';
            used = 0;
            break;
        }
        drop = (size_t)(nl - s_log_buf) + 1;
        memmove(s_log_buf, s_log_buf + drop, used - drop + 1);
        used -= drop;
    }
    memcpy(s_log_buf + used, line, add);
    s_log_buf[used + add] = '\n';
    s_log_buf[used + add + 1] = '\0';
}

static void log_render(void) {
    if (s_log) {
        lv_label_set_text(s_log, s_log_buf);
        if (s_log_box && s_auto_scroll)
            lv_obj_scroll_to_y(s_log_box, LV_COORD_MAX, LV_ANIM_OFF);
    }
}

static bool send_available(const char *text) {
    while (text && isspace((unsigned char)*text))
        text++;
    return text && *text && ps_policy_allow_terminal() && ps_ui_intent_control() &&
           ps_ui_model_get()->link_state == PS_LINK_LIVE;
}

static void sync_send(void) {
    if (s_send && s_input)
        lv_obj_set_state(s_send, LV_STATE_DISABLED, !send_available(lv_textarea_get_text(s_input)));
}

static void input_changed(lv_event_t *e) {
    (void)e;
    sync_send();
}

static void link_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    sync_send();
}

static void clear_pressed(lv_event_t *e) {
    (void)e;
    s_log_buf[0] = '\0';
    log_render();
}

static void scroll_caption(char *out, size_t capacity, bool enabled) {
    snprintf(out, capacity, "%s: %s", PS_UI_TR(console_auto_scroll),
             enabled ? PS_UI_TR(on) : PS_UI_TR(off));
}

static int32_t scroll_width(void) {
    char text[64];
    lv_point_t on, off;
    const lv_font_t *font = m3e_font_resolve(&lv_font_montserrat_10);
    scroll_caption(text, sizeof(text), true);
    lv_text_get_size(&on, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    scroll_caption(text, sizeof(text), false);
    lv_text_get_size(&off, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return LV_MAX(on.x, off.x) + m3e_scale_px(16);
}

static void scroll_pressed(lv_event_t *e) {
    s_auto_scroll = !s_auto_scroll;
    lv_obj_t *toggle = lv_event_get_current_target(e);
    char text[64];
    scroll_caption(text, sizeof(text), s_auto_scroll);
    m3e_button_set_label(toggle, text);
    m3e_button_set_checked(toggle, s_auto_scroll);
    log_render();
}

void ps_console_terminal_tools(lv_obj_t *parent) {
    lv_obj_t *clear = m3e_button_create(parent, PS_UI_TR(clear), M3E_BUTTON_OUTLINED);
    char text[64];
    scroll_caption(text, sizeof(text), s_auto_scroll);
    lv_obj_t *scroll = m3e_button_create(parent, text, M3E_BUTTON_TONAL);
    lv_obj_set_width(scroll, scroll_width());
    lv_obj_t *const tools[] = {clear, scroll};
    for (size_t i = 0; i < sizeof(tools) / sizeof(tools[0]); ++i) {
        ps_ui_dense(tools[i]);
        lv_obj_set_height(tools[i], m3e_scale_px(28));
        ps_ui_text_font(lv_obj_get_child(tools[i], 0), &lv_font_montserrat_10);
    }
    m3e_button_set_checked(scroll, s_auto_scroll);
    lv_obj_add_event_cb(clear, clear_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(scroll, scroll_pressed, LV_EVENT_CLICKED, NULL);
}

static void send_pressed(lv_event_t *e) {
    lv_obj_t *input = lv_event_get_user_data(e);
    const char *text = input ? lv_textarea_get_text(input) : NULL;
    char line[PS_UI_CONSOLE_WIDTH + 4];
    ps_err_t error;
    if (!send_available(text))
        return;
    snprintf(line, sizeof(line), "> %s", text);
    log_append(line);
    error = ps_ui_intent_submit(ps_intent_gcode(text));
    if (error == PS_OK) {
        lv_textarea_set_text(input, "");
        log_append("queued to Moonraker");
    } else {
        snprintf(line, sizeof(line), "blocked: %s", ps_err_name(error));
        log_append(line);
    }
    log_render();
}

static void keyboard_toggled(lv_event_t *e) {
    (void)e;
    if (!s_keyboard)
        return;
    bool visible = lv_obj_is_visible(s_keyboard);
    lv_obj_set_hidden(s_keyboard, visible);
    if (s_log_box)
        lv_obj_set_hidden(s_log_box, !visible);
    if (!visible && s_input)
        lv_textarea_set_cursor_pos(s_input, LV_TEXTAREA_CURSOR_LAST);
}

static lv_obj_t *log_box(lv_obj_t *parent) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_scrollable(box, true);
    lv_obj_set_scroll_dir(box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(box, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    m3e_style_apply_bg(box, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(box, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(box, M3E_SHAPE_MD);
    ps_ui_pad(box, m3e_space(3), 0, 0);
    return box;
}

static void fill_log(const ps_ui_model *model) {
    uint8_t count = model->console_count;
    if (count > PS_UI_CONSOLE_LINES)
        count = PS_UI_CONSOLE_LINES;
    s_log_buf[0] = '\0';
    for (uint8_t i = 0; i < count; i++)
        log_append(model->console[i]);
    if (count == 0)
        log_append(model->link_state == PS_LINK_LIVE ? "No console output yet."
                                                     : "Waiting for Moonraker...");
}

static void console_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    fill_log(ps_ui_model_get());
    log_render();
}

lv_obj_t *ps_console_terminal_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(2), 0);

    s_log_box = log_box(pane);
    fill_log(ctx->model);
    s_log = ps_ui_label(s_log_box, s_log_buf, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(s_log, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_log, LV_PCT(100));
    lv_subject_add_observer_obj(ps_subj_console, console_changed, s_log, NULL);

    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, m3e_scale_px(30));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, m3e_space(1));
    /* Wrapper carries the SURFACE_LOW fill; the textarea stays transparent so its
     * 48 px token height/padding cannot clip the 12 px input inside a 30 px bar. */
    lv_obj_t *field = lv_obj_create(row);
    lv_obj_set_flex_grow(field, 1);
    lv_obj_set_height(field, m3e_scale_px(30));
    lv_obj_set_scrollable(field, false);
    lv_obj_set_flex_flow(field, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(field, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(field, m3e_space(1), 0, 0);
    m3e_style_apply_bg(field, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(field, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(field, M3E_SHAPE_SM);
    lv_obj_t *input = lv_textarea_create(field);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_placeholder_text(input, "Send G-code (G28, M105, PID_CALIBRATE)");
    lv_obj_set_width(input, LV_PCT(100));
    ps_ui_input_style(input);
    ps_ui_transparent(input);
    lv_obj_set_height(input, LV_PCT(100));
    ps_ui_text_font(input, &lv_font_montserrat_12);
    s_input = input;
    lv_obj_t *kb = m3e_button_create(row, LV_SYMBOL_KEYBOARD, M3E_BUTTON_OUTLINED);
    ps_ui_dense(kb);
    ps_ui_compact_button(kb, m3e_scale_px(30));
    lv_obj_set_width(kb, m3e_scale_px(40));
    lv_obj_set_ext_click_area(kb, 8);
    lv_obj_add_event_cb(kb, keyboard_toggled, LV_EVENT_CLICKED, NULL);
    lv_obj_t *send = m3e_button_create(row, PS_UI_TR(console_send), M3E_BUTTON_PILL);
    ps_ui_dense(send);
    lv_obj_set_height(send, m3e_scale_px(30));
    lv_obj_set_ext_click_area(send, 6);
    lv_obj_add_event_cb(send, send_pressed, LV_EVENT_CLICKED, input);
    lv_obj_add_event_cb(input, send_pressed, LV_EVENT_READY, input);
    s_send = send;
    lv_obj_add_event_cb(input, input_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_subject_add_observer_obj(ps_subj_link, link_changed, send, NULL);
    sync_send();
    lv_obj_t *quick = ps_console_quick_row(pane, input);
    lv_obj_move_to_index(quick, 1);
    lv_obj_t *suggest = ps_console_autocomplete_create(pane, input);
    lv_obj_move_to_index(suggest, 2);

    s_keyboard = ps_text_keyboard(pane, input);
    lv_obj_set_width(s_keyboard, LV_PCT(100));
    lv_obj_set_hidden(s_keyboard, true);
    return pane;
}
