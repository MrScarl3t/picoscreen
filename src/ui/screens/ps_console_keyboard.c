/*
 * Purpose: Console on-screen touch keyboard for G-code entry.
 * Ownership: Creates buttons under the caller's parent; writes into the textarea.
 * Threading: Single UI thread only.
 * Lifetime: Buttons are LVGL-owned; textarea pointer is borrowed.
 * Related: ui/screens/ps_console.c
 */
#include "ui/screens/ps_console_keyboard.h"

#include <stdio.h>

#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

#define PS_KEY_BACKSPACE "\x08"

static lv_obj_t *s_textarea;

static void key_pressed(lv_event_t *e) {
    const char *text = (const char *)lv_event_get_user_data(e);
    if (!s_textarea || !text)
        return;
    if (text[0] == '\x08')
        lv_textarea_delete_char(s_textarea);
    else
        lv_textarea_add_text(s_textarea, text);
    lv_textarea_set_cursor_pos(s_textarea, LV_TEXTAREA_CURSOR_LAST);
    lv_obj_add_state(s_textarea, LV_STATE_FOCUSED);
}

static const char *s_row1[] = {"G", "M", "X", "Y", "Z", "E", "S", "F"};
static const char *s_row2[] = {"0", "1", "2", "3", "4", "5", "6", "7"};
static const char *s_row3[] = {"8", "9", "/", ".", "-", "_", " ", PS_KEY_BACKSPACE};

static void key_row(lv_obj_t *parent, const char *const *keys, uint32_t count) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    for (uint32_t i = 0; i < count; i++) {
        const char *label = strcmp(keys[i], PS_KEY_BACKSPACE) == 0 ? LV_SYMBOL_BACKSPACE : keys[i];
        lv_obj_t *button = m3e_button_create(row, label, M3E_BUTTON_OUTLINED);
        lv_obj_set_size(button, 52, 28);
        ps_ui_compact_button(button, 28);
        lv_obj_set_width(button, 52);
        ps_ui_dense(button);
        ps_ui_button_fit(button);
        lv_obj_set_ext_click_area(button, 8);
        lv_obj_add_event_cb(button, key_pressed, LV_EVENT_CLICKED, (void *)keys[i]);
    }
}

lv_obj_t *ps_console_keyboard(lv_obj_t *parent, lv_obj_t *textarea, const ps_ui_ctx *ctx) {
    (void)ctx;
    s_textarea = textarea;
    lv_obj_t *pad = ps_ui_col(parent);
    lv_obj_set_width(pad, LV_PCT(100));
    ps_ui_pad(pad, 0, 2, 0);
    key_row(pad, s_row1, 8);
    key_row(pad, s_row2, 8);
    key_row(pad, s_row3, 8);
    return pad;
}

static const char *const *s_names;
static int s_count;
static lv_obj_t *s_macro_dialog;

static void macro_close(lv_event_t *e) {
    (void)e;
    if (s_macro_dialog) {
        m3e_modal_close(s_macro_dialog);
        s_macro_dialog = NULL;
    }
}

static void macro_deleted(lv_event_t *e) {
    (void)e;
    s_macro_dialog = NULL;
}

static void macro_run(lv_event_t *e) {
    const char *name = (const char *)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_gcode(name));
    macro_close(e);
}

static void macros_pressed(lv_event_t *e) {
    lv_obj_t *body;
    lv_obj_t *footer;
    (void)e;
    if (s_macro_dialog)
        return;
    s_macro_dialog = m3e_modal_create(ps_ui_layer(), "Macros");
    lv_obj_add_event_cb(s_macro_dialog, macro_deleted, LV_EVENT_DELETE, NULL);
    body = m3e_modal_body(s_macro_dialog);
    lv_obj_set_height(body, 150);
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    for (int i = 0; i < s_count && s_names; i++) {
        char label[40];
        snprintf(label, sizeof(label), "Run %s", s_names[i]);
        lv_obj_t *item = m3e_button_create(body, label, M3E_BUTTON_TONAL);
        lv_obj_set_width(item, LV_PCT(100));
        lv_obj_set_height(item, 34);
        ps_ui_dense(item);
        lv_obj_add_event_cb(item, macro_run, LV_EVENT_CLICKED, (void *)s_names[i]);
    }
    footer = m3e_modal_footer(s_macro_dialog);
    lv_obj_t *close = m3e_button_create(footer, "Close", M3E_BUTTON_TEXT);
    lv_obj_add_event_cb(close, macro_close, LV_EVENT_CLICKED, NULL);
}

lv_obj_t *ps_console_macros_button(lv_obj_t *parent, const char *const *names, int count) {
    lv_obj_t *button = m3e_button_create(parent, "Macros", M3E_BUTTON_OUTLINED);
    s_names = names;
    s_count = count;
    lv_obj_set_size(button, 76, 26);
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    ps_ui_text_font(button, &lv_font_montserrat_10);
    ps_ui_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(button, 8);
    lv_obj_add_event_cb(button, macros_pressed, LV_EVENT_CLICKED, NULL);
    return button;
}
