/*
 * Purpose: Composes Console with Terminal, Tune and Calibrate panes plus macro chips.
 * Ownership: Creates widgets under the shell content parent; pane pointers are static.
 * Threading: Single UI thread; intents are queued, never sent from here.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation.
 * Related: ui/screens/ps_console_tune.c, ps_console_calibrate.c, ps_console_keyboard.c,
 * ps_text_keyboard.c
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_console_calibrate.h"
#include "ui/screens/ps_console_keyboard.h"
#include "ui/screens/ps_console_macros.h"
#include "ui/screens/ps_text_keyboard.h"

#define PS_CONSOLE_LOG_MAX 2048

static lv_obj_t *s_root;
static lv_obj_t *s_pane;
static int32_t s_pane_tab = -1;
static lv_obj_t *s_log;
static lv_obj_t *s_log_box;
static lv_obj_t *s_input;
static lv_obj_t *s_keyboard;
static char s_log_buf[PS_CONSOLE_LOG_MAX];

static void console_mount(lv_obj_t *root, int32_t tab);

static int32_t console_tab(void) {
    int32_t tab = ps_ui_screen_subtab(PS_SCREEN_ID_console);
    return tab < 0 ? 0 : (tab > 3 ? 3 : tab);
}

void ps_console_show_tab(int32_t index) {
    index = index < 0 ? 0 : (index > 3 ? 3 : index);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_console, index);
}

static void console_deleted(lv_event_t *e) {
    (void)e;
    s_root = NULL;
    s_pane = NULL;
    s_pane_tab = -1;
    s_log = s_log_box = s_input = s_keyboard = NULL;
    ps_console_autocomplete_reset();
    s_log_buf[0] = '\0';
}

static void exclusive_chip(lv_event_t *e) {
    lv_obj_t *chip = lv_event_get_current_target(e);
    lv_obj_t *bar = lv_obj_get_parent(chip);
    if (!bar)
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
        lv_obj_t *child = lv_obj_get_child(bar, (int32_t)i);
        lv_obj_t *label = lv_obj_get_child(child, 0);
        if (child == chip) {
            lv_obj_add_state(child, LV_STATE_CHECKED);
            if (label)
                lv_obj_add_state(label, LV_STATE_CHECKED);
        } else {
            lv_obj_remove_state(child, LV_STATE_CHECKED);
            if (label)
                lv_obj_remove_state(label, LV_STATE_CHECKED);
        }
    }
}

static void tab_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (ps_ui_subtab_pressed(PS_SCREEN_ID_console, index))
        return;
    exclusive_chip(e);
    ps_console_show_tab(index);
    if (s_root && index != s_pane_tab)
        console_mount(s_root, index);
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
        if (s_log_box)
            lv_obj_scroll_to_y(s_log_box, LV_COORD_MAX, LV_ANIM_OFF);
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
    ps_ui_pad(box, m3e_space(2), 0, 0);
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
        log_append("Waiting for Moonraker...");
}

static lv_obj_t *terminal_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(1), 0);

    s_log_box = log_box(pane);
    fill_log(ctx->model);
    s_log = ps_ui_label(s_log_box, s_log_buf, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(s_log, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_log, LV_PCT(100));

    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, 30);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, m3e_space(1));
    /* Wrapper carries the SURFACE_LOW fill; the textarea stays transparent so its
     * 48 px token height/padding cannot clip the 12 px input inside a 30 px bar. */
    lv_obj_t *field = lv_obj_create(row);
    lv_obj_set_flex_grow(field, 1);
    lv_obj_set_height(field, 30);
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
    ps_ui_compact_button(kb, 30);
    lv_obj_set_ext_click_area(kb, 8);
    lv_obj_add_event_cb(kb, keyboard_toggled, LV_EVENT_CLICKED, NULL);
    lv_obj_t *send = m3e_button_create(row, "Send", M3E_BUTTON_PILL);
    lv_obj_set_height(send, 30);
    lv_obj_set_ext_click_area(send, 6);
    lv_obj_add_event_cb(send, send_pressed, LV_EVENT_CLICKED, input);
    lv_obj_add_event_cb(input, send_pressed, LV_EVENT_READY, input);
    lv_obj_t *quick = ps_console_quick_row(pane, input);
    lv_obj_move_to_index(quick, 1);
    lv_obj_t *suggest = ps_console_autocomplete_create(pane, input);
    lv_obj_move_to_index(suggest, 2);

    s_keyboard = ps_text_keyboard(pane, input);
    lv_obj_set_width(s_keyboard, LV_PCT(100));
    lv_obj_set_hidden(s_keyboard, true);
    return pane;
}

static lv_obj_t *(*const k_console_panes[4])(lv_obj_t *, const ps_ui_ctx *) = {
    terminal_pane, ps_console_tune_pane, ps_console_calibrate_pane, ps_console_macros_pane};
static void console_mount(lv_obj_t *root, int32_t tab) {
    if (s_pane)
        lv_obj_delete(s_pane);
    s_log = s_log_box = s_input = s_keyboard = NULL;
    ps_console_autocomplete_reset();
    s_pane = k_console_panes[tab](root, ps_ui_ctx_get());
    if (s_pane)
        lv_obj_set_flex_grow(s_pane, 1);
    s_pane_tab = tab;
}

static void tiny(lv_obj_t *obj) {
    ps_ui_text_font(obj, &lv_font_montserrat_10);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        ps_ui_text_font(lv_obj_get_child(obj, (int32_t)i), &lv_font_montserrat_10);
}

/* High dot is U+2022: the bundled Montserrat subsets have no U+00B7 glyph. */
static void badge_text(const ps_ui_model *model, char *out, size_t cap) {
    const char *fw = ps_firmware_name(model->firmware);
    if (model->firmware == PS_FIRMWARE_UNKNOWN)
        fw = "Klipper";
    if (model->kinematics[0])
        snprintf(out, cap, "%s \xE2\x80\xA2 %s", fw, model->kinematics);
    else
        snprintf(out, cap, "%s", fw);
}

lv_obj_t *ps_screen_console(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root;
    char badge[48];
    lv_obj_t *seg;
    lv_obj_t *right;
    (void)ps_console_macros_load(ctx);
    root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);

    lv_obj_t *top = ps_ui_row(root);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_height(top, 38);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    const char *tabs[] = {"Terminal", "Tune", "Calibrate", "Macros"};
    int32_t tab = console_tab();
    seg = ps_ui_segment(top, tabs, 4, (uint32_t)tab, tab_selected);
    lv_obj_set_width(seg, LV_SIZE_CONTENT);
    lv_obj_set_height(seg, 38);
    lv_obj_set_flex_flow(seg, LV_FLEX_FLOW_ROW);
    for (uint32_t i = 0; i < lv_obj_get_child_count(seg); i++)
        tiny(lv_obj_get_child(seg, (int32_t)i));

    right = ps_ui_row(top);
    lv_obj_set_width(right, LV_SIZE_CONTENT);
    ps_ui_pad(right, 0, 0, m3e_space(1));
    badge_text(ctx->model, badge, sizeof(badge));
    lv_obj_t *pill =
        ps_ui_chip(right, badge, M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_ROLE_ON_SURFACE_VARIANT);
    m3e_style_apply_outline(pill, M3E_ROLE_OUTLINE_VARIANT);
    ps_ui_text_font(pill, &lv_font_montserrat_10);

    s_root = root;
    s_pane = NULL;
    s_pane_tab = -1;
    console_mount(root, tab);
    lv_obj_add_event_cb(root, console_deleted, LV_EVENT_DELETE, NULL);
    return root;
}
