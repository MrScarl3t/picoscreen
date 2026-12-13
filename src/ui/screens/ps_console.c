/*
 * Purpose: Composes Console with Terminal, Tune and Calibrate panes plus macro chips.
 * Ownership: Creates widgets under the shell content parent; pane pointers are static.
 * Threading: Single UI thread; intents are queued, never sent from here.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation.
 * Related: ui/screens/ps_console_tune.c, ps_console_calibrate.c, ps_console_keyboard.c
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_console_calibrate.h"
#include "ui/screens/ps_console_keyboard.h"

#define PS_CONSOLE_LOG_MAX 640

static lv_obj_t *s_panes[3];
static lv_obj_t *s_log;
static lv_obj_t *s_input;
static lv_obj_t *s_keyboard;
static lv_obj_t *s_log_card;
static char s_log_buf[PS_CONSOLE_LOG_MAX];
static int32_t s_initial_tab;
static int s_macro_count;
static const char *s_macros[8];

void ps_console_show_tab(int32_t index) {
    s_initial_tab = index < 0 ? 0 : (index > 2 ? 2 : index);
}

static void console_deleted(lv_event_t *e) {
    (void)e;
    s_panes[0] = s_panes[1] = s_panes[2] = NULL;
    s_log = NULL;
    s_input = NULL;
    s_keyboard = NULL;
    s_log_card = NULL;
    s_log_buf[0] = '\0';
}

static void tab_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    for (int i = 0; i < 3; i++) {
        if (s_panes[i])
            lv_obj_set_hidden(s_panes[i], i != index);
    }
}

static void macro_pressed(lv_event_t *e) {
    const char *name = (const char *)lv_event_get_user_data(e);
    if (s_input && name)
        lv_textarea_set_text(s_input, name);
}

/* Bounded copy of each macro name so chips never point into the model caps. */
static char s_macro_store[8][24];

static void macro_copy(char *dst, size_t cap, const char *src) {
    size_t n = src ? strlen(src) : 0;
    if (n >= cap)
        n = cap - 1;
    if (n)
        memcpy(dst, src, n);
    dst[n] = '\0';
}

/* Real gcode_macro objects discovered from Moonraker, or a stable fallback set. */
static int macro_names(const ps_ui_ctx *ctx, const char **out, int max) {
    int found = 0;
    if (max > 8)
        max = 8;
    for (uint16_t i = 0; i < ctx->model->caps.object_count && found < max; i++) {
        const char *name = ctx->model->caps.objects[i];
        if (strncmp(name, "gcode_macro ", 12) != 0)
            continue;
        macro_copy(s_macro_store[found], sizeof(s_macro_store[found]), name + 12);
        out[found] = s_macro_store[found];
        found++;
    }
    static const char *fallback[] = {"STATUS", "M105", "GET_POSITION", "QUERY_ENDSTOPS"};
    for (int i = 0; found < max && i < 4; i++) {
        macro_copy(s_macro_store[found], sizeof(s_macro_store[found]), fallback[i]);
        out[found] = s_macro_store[found];
        found++;
    }
    return found;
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
    if (s_log) {
        lv_label_set_text(s_log, s_log_buf);
        lv_obj_scroll_to_y(lv_obj_get_parent(s_log), LV_COORD_MAX, LV_ANIM_OFF);
    }
}

static void send_pressed(lv_event_t *e) {
    lv_obj_t *input = lv_event_get_user_data(e);
    const char *text = input ? lv_textarea_get_text(input) : NULL;
    char line[140];
    ps_err_t error;
    if (!input || !text || !text[0])
        return;
    snprintf(line, sizeof(line), "\n> %s", text);
    log_append(line);
    error = ps_ui_intent_submit(ps_intent_gcode(text));
    if (error == PS_OK) {
        lv_textarea_set_text(input, "");
        log_append("queued to Moonraker");
    } else {
        snprintf(line, sizeof(line), "blocked: %s", ps_err_name(error));
        log_append(line);
    }
}

static void keyboard_toggled(lv_event_t *e) {
    (void)e;
    if (!s_keyboard)
        return;
    bool visible = lv_obj_is_visible(s_keyboard);
    lv_obj_set_hidden(s_keyboard, visible);
    if (s_log_card)
        lv_obj_set_hidden(s_log_card, !visible);
    if (!visible && s_input)
        lv_textarea_set_cursor_pos(s_input, LV_TEXTAREA_CURSOR_LAST);
}

static lv_obj_t *terminal_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(1), 0);

    lv_obj_t *log_card = m3e_card_create(pane, M3E_CARD_OUTLINED);
    lv_obj_set_width(log_card, LV_PCT(100));
    lv_obj_set_flex_grow(log_card, 1);
    lv_obj_t *log_body = m3e_card_body(log_card);
    lv_obj_set_flex_grow(log_body, 1);
    lv_obj_set_scrollable(log_body, true);
    lv_obj_set_scroll_dir(log_body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(log_body, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(log_body, m3e_space(2), 0, 0);
    s_log_card = log_card;

    s_log_buf[0] = '\0';
    for (uint8_t i = 0; i < ctx->model->console_count && i < PS_UI_CONSOLE_LINES; i++)
        log_append(ctx->model->console[i]);
    if (s_log_buf[0] == '\0')
        log_append("PicoScreen console - no Moonraker log yet");
    s_log = ps_ui_label(log_body, s_log_buf, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(s_log, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_log, LV_PCT(100));

    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    lv_obj_t *input = lv_textarea_create(row);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_placeholder_text(input, "Send G-code (G28, M105, PID_CALIBRATE)");
    lv_obj_set_flex_grow(input, 1);
    ps_ui_input_style(input);
    s_input = input;
    lv_obj_t *kb = m3e_button_create(row, LV_SYMBOL_KEYBOARD, M3E_BUTTON_OUTLINED);
    lv_obj_set_size(kb, 34, 34);
    ps_ui_dense(kb);
    lv_obj_add_event_cb(kb, keyboard_toggled, LV_EVENT_CLICKED, NULL);
    lv_obj_t *send = m3e_button_create(row, "Send", M3E_BUTTON_FILLED);
    lv_obj_set_size(send, 64, 34);
    ps_ui_dense(send);
    lv_obj_add_event_cb(send, send_pressed, LV_EVENT_CLICKED, input);
    lv_obj_add_event_cb(input, send_pressed, LV_EVENT_READY, input);

    s_keyboard = ps_console_keyboard(pane, input, ctx);
    lv_obj_set_width(s_keyboard, LV_PCT(100));
    lv_obj_set_hidden(s_keyboard, true);
    return pane;
}

static const char *motion_name(const ps_ui_ctx *ctx) {
    for (uint16_t i = 0; i < ctx->model->caps.object_count; i++) {
        if (strstr(ctx->model->caps.objects[i], "corexy") != NULL)
            return "CoreXY";
        if (strstr(ctx->model->caps.objects[i], "cartesian") != NULL)
            return "Cartesian";
    }
    return "Unknown";
}

lv_obj_t *ps_screen_console(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root;
    s_macro_count = macro_names(ctx, s_macros, 8);
    root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);

    lv_obj_t *top = ps_ui_row(root);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    bool wide = lv_display_get_horizontal_resolution(NULL) >= 640;
    lv_obj_t *meta = top;
    const char *tabs[] = {"Terminal", "Tune", "Calibrate"};
    lv_obj_t *seg = ps_ui_segment(top, tabs, 3, (uint32_t)s_initial_tab, tab_selected);
    if (wide) {
        lv_obj_set_width(seg, LV_SIZE_CONTENT);
    } else {
        lv_obj_set_flex_grow(seg, 1);
        meta = ps_ui_row(root);
        lv_obj_set_width(meta, LV_PCT(100));
        lv_obj_set_flex_align(meta, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
    }
    char badge[48];
    snprintf(badge, sizeof(badge), "%s - %s", ps_firmware_name(ctx->model->firmware),
             motion_name(ctx));
    lv_obj_t *group = ps_ui_row(meta);
    lv_obj_set_width(group, LV_SIZE_CONTENT);
    ps_ui_pad(group, 2, 0, 4);
    m3e_style_apply_bg(group, M3E_ROLE_SURFACE_CONTAINER_HIGH);
    m3e_style_apply_shape(group, M3E_SHAPE_FULL);
    m3e_style_apply_outline(group, M3E_ROLE_OUTLINE_VARIANT);
    (void)ps_ui_dot(group, M3E_ROLE_SUCCESS, 6);
    lv_obj_t *badge_label = ps_ui_label(group, badge, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(badge_label, &lv_font_montserrat_10);
    (void)ps_console_macros_button(meta, s_macros, s_macro_count);

    lv_obj_t *chips = m3e_chip_bar_create(root);
    lv_obj_set_width(chips, LV_PCT(100));
    lv_obj_set_height(chips, 32);
    lv_obj_set_flex_flow(chips, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(chips, true);
    lv_obj_set_scroll_dir(chips, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(chips, LV_SCROLLBAR_MODE_OFF);
    int count = s_macro_count > 8 ? 8 : s_macro_count;
    for (int i = 0; i < count; i++) {
        lv_obj_t *chip =
            m3e_chip_bar_add(chips, s_macros[i], false, macro_pressed, (void *)s_macros[i]);
        if (chip) {
            ps_ui_dense(chip);
            lv_obj_set_height(chip, 28);
            lv_obj_set_ext_click_area(chip, 8);
        }
    }

    s_panes[0] = terminal_pane(root, ctx);
    s_panes[1] = ps_console_tune_pane(root, ctx);
    s_panes[2] = ps_console_calibrate_pane(root, ctx);
    for (int i = 0; i < 3; i++) {
        lv_obj_set_flex_grow(s_panes[i], 1);
        lv_obj_set_hidden(s_panes[i], i != s_initial_tab);
    }
    lv_obj_add_event_cb(root, console_deleted, LV_EVENT_DELETE, NULL);
    return root;
}
