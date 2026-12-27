/*
 * Purpose: Shared compact alphanumeric keyboard with shift, symbols and page toggle.
 * Ownership: Creates key buttons under caller's parent; state is module-static.
 * Threading: Single UI thread only; callbacks mutate the bound textarea.
 * Lifetime: Widgets are LVGL-owned; key text pointers are static literals.
 * Related: ui/screens/ps_text_keyboard.h, ps_console_terminal.c
 */
#include "ui/screens/ps_text_keyboard.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#define KB_ROWS 4
#define KB_COLS 8
#define KB_KEYS (KB_ROWS * KB_COLS)

enum { K_TEXT = 0, K_SHIFT, K_BACK, K_PAGE, K_NONE };
enum { L_SHIFT = 128, L_BACK, L_PAGE, L_SPACE };

static const char *const s_letters[2][26] = {
    {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m",
     "n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z"},
    {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
     "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z"}};
static const uint8_t s_letter_page[KB_KEYS] = {
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', 'a',     's',    'd',    'f',     'g', 'h',
    'j', 'k', 'l', 'z', 'x', 'c', 'v', 'b', 'n', 'm', L_SHIFT, L_BACK, L_PAGE, L_SPACE, '.', '@'};
static const char *const s_symbol_page[28] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
                                              "-", "_", ":", "/", "!", "#", "$", "%", "^", "&",
                                              "*", "(", ")", "+", "=", "?", ",", ";"};

static lv_obj_t *s_textarea;
static lv_obj_t *s_pad;
static lv_obj_t *s_buttons[KB_KEYS];
static uint8_t s_actions[KB_KEYS];
static const char *s_texts[KB_KEYS];
static bool s_shift;
static int s_page;

static void textarea_deleted(lv_event_t *e) {
    (void)e;
    s_textarea = NULL;
    memset(s_buttons, 0, sizeof(s_buttons));
}

static void keyboard_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_pad)
        return;
    if (s_textarea)
        lv_obj_remove_event_cb_with_user_data(s_textarea, textarea_deleted, NULL);
    s_textarea = NULL;
    s_pad = NULL;
}

static void focus_last(void) {
    if (!s_textarea)
        return;
    lv_textarea_set_cursor_pos(s_textarea, LV_TEXTAREA_CURSOR_LAST);
    lv_obj_add_state(s_textarea, LV_STATE_FOCUSED);
}
static void append_text(const char *text) {
    if (!s_textarea || !text)
        return;
    lv_textarea_add_text(s_textarea, text);
    focus_last();
}
static void set_key(int index, const char *label, const char *text, uint8_t action, bool hidden) {
    lv_obj_t *button = s_buttons[index];
    if (!button)
        return;
    s_actions[index] = action;
    s_texts[index] = text;
    ps_ui_m3_button_set_label(button, label ? label : "");
    lv_obj_set_hidden(button, hidden);
}
static void apply_letters(void) {
    const char *const *letters = s_letters[s_shift ? 1 : 0];
    for (int i = 0; i < KB_KEYS; i++) {
        uint8_t value = s_letter_page[i];
        if (value >= 'a' && value <= 'z') {
            const char *text = letters[value - 'a'];
            set_key(i, text, text, K_TEXT, false);
            continue;
        }
        switch (value) {
        case L_SHIFT:
            set_key(i, s_shift ? PS_UI_TR(key_shift_caps) : PS_UI_TR(key_shift), NULL, K_SHIFT,
                    false);
            break;
        case L_BACK:
            set_key(i, LV_SYMBOL_BACKSPACE, NULL, K_BACK, false);
            break;
        case L_PAGE:
            set_key(i, "123#", NULL, K_PAGE, false);
            break;
        case L_SPACE:
            set_key(i, PS_UI_TR(key_space), " ", K_TEXT, false);
            break;
        case '.':
            set_key(i, ".", ".", K_TEXT, false);
            break;
        default:
            set_key(i, "@", "@", K_TEXT, false);
            break;
        }
    }
}
static void apply_symbols(void) {
    for (int i = 0; i < 28; i++)
        set_key(i, s_symbol_page[i], s_symbol_page[i], K_TEXT, false);
    set_key(28, PS_UI_TR(key_abc), NULL, K_PAGE, false);
    set_key(29, PS_UI_TR(key_space), " ", K_TEXT, false);
    set_key(30, LV_SYMBOL_BACKSPACE, NULL, K_BACK, false);
    set_key(31, "", NULL, K_NONE, true);
}
static void apply_page(void) {
    if (s_page == 0)
        apply_letters();
    else
        apply_symbols();
}
static void key_pressed(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index >= KB_KEYS)
        return;
    switch (s_actions[index]) {
    case K_TEXT:
        append_text(s_texts[index]);
        break;
    case K_SHIFT:
        s_shift = !s_shift;
        apply_page();
        break;
    case K_BACK:
        if (s_textarea) {
            lv_textarea_delete_char(s_textarea);
            focus_last();
        }
        break;
    case K_PAGE:
        s_page = s_page ? 0 : 1;
        apply_page();
        break;
    default:
        break;
    }
}
lv_obj_t *ps_text_keyboard(lv_obj_t *parent, lv_obj_t *textarea) {
    if (!parent || !textarea || s_pad)
        return NULL;
    s_shift = false;
    s_page = 0;
    for (int i = 0; i < KB_KEYS; i++) {
        s_buttons[i] = NULL;
        s_actions[i] = K_NONE;
        s_texts[i] = NULL;
    }
    s_textarea = textarea;
    if (!lv_obj_add_event_cb(textarea, textarea_deleted, LV_EVENT_DELETE, NULL)) {
        s_textarea = NULL;
        return NULL;
    }
    lv_obj_t *pad = ps_ui_col(parent);
    if (!pad) {
        lv_obj_remove_event_cb_with_user_data(textarea, textarea_deleted, NULL);
        s_textarea = NULL;
        return NULL;
    }
    s_pad = pad;
    if (!lv_obj_add_event_cb(pad, keyboard_deleted, LV_EVENT_DELETE, NULL)) {
        lv_obj_remove_event_cb_with_user_data(textarea, textarea_deleted, NULL);
        lv_obj_delete(pad);
        s_pad = NULL;
        s_textarea = NULL;
        memset(s_buttons, 0, sizeof(s_buttons));
        return NULL;
    }
    lv_obj_set_width(pad, LV_PCT(100));
    ps_ui_pad(pad, 0, 4, 0);
    for (int row_index = 0; row_index < KB_ROWS; row_index++) {
        lv_obj_t *row = ps_ui_row(pad);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_pad(row, 0, 0, 4);
        for (int col = 0; col < KB_COLS; col++) {
            int index = row_index * KB_COLS + col;
            lv_obj_t *button = lv_obj_create(row);
            if (!button)
                continue;
            lv_obj_set_scrollable(button, false);
            lv_obj_set_clickable(button, true);
            lv_obj_set_height(button, 30);
            lv_obj_set_width(button, 0);
            lv_obj_set_flex_grow(button, 1);
            lv_obj_set_flex_flow(button, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            ps_ui_pad(button, 0, 0, 0);
            ps_ui_m3_num(button, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
            ps_ui_m3_num(button, LV_STYLE_BG_OPA, LV_OPA_20, LV_STATE_PRESSED);
            ps_ui_m3_role(button, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_PRIMARY, LV_STATE_PRESSED);
            ps_ui_m3_num(button, LV_STYLE_BORDER_WIDTH, 1, 0);
            ps_ui_m3_num(button, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
            ps_ui_m3_role(button, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE, 0);
            ps_ui_m3_num(button, LV_STYLE_RADIUS, ps_ui_m3_scale_px(8), 0);
            lv_obj_t *label = lv_label_create(button);
            if (label) {
                lv_obj_set_clickable(label, false);
                lv_label_set_text(label, "");
                ps_ui_m3_role(label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE, 0);
                ps_ui_text_font(label, ps_ui_m3_font_base(12));
            }
            lv_obj_set_ext_click_area(button, 9);
            lv_obj_add_event_cb(button, key_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)index);
            s_buttons[index] = button;
        }
    }
    apply_page();
    return pad;
}

static void toggle_keyboard(lv_event_t *event) {
    lv_obj_t *slot = lv_event_get_user_data(event);
    lv_obj_t *pad = lv_obj_get_child(slot, 0);
    if (pad) {
        lv_obj_delete(pad);
        lv_obj_set_hidden(slot, true);
        return;
    }
    lv_obj_t *textarea = lv_obj_get_user_data(slot);
    pad = ps_text_keyboard(slot, textarea);
    if (pad) {
        lv_obj_set_hidden(slot, false);
        lv_obj_scroll_to_view_recursive(pad, LV_ANIM_OFF);
    }
}

lv_obj_t *ps_text_keyboard_toggle_button(lv_obj_t *parent, lv_obj_t *host, lv_obj_t *textarea) {
    if (!parent || !host || !textarea)
        return NULL;
    lv_obj_t *button = ps_ui_m3_button_create(parent, LV_SYMBOL_KEYBOARD, PS_UI_M3_BUTTON_OUTLINED);
    if (!button)
        return NULL;
    lv_obj_t *slot = ps_ui_col(host);
    lv_obj_set_width(slot, LV_PCT(100));
    lv_obj_set_user_data(slot, textarea);
    lv_obj_set_hidden(slot, true);
    ps_ui_compact_button(button, ps_ui_m3_scale_px(36));
    lv_obj_set_ext_click_area(button, ps_ui_m3_space(2));
    lv_obj_add_event_cb(button, toggle_keyboard, LV_EVENT_CLICKED, slot);
    return button;
}
