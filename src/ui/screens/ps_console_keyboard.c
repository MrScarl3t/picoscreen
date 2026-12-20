/*
 * Purpose: Console keyboard plus the macro registry and Macros modal.
 * Ownership: Creates buttons under the caller's parent; registry storage is static here.
 * Threading: Single UI thread only.
 * Lifetime: Macro names stay valid until the next ps_console_macros_load; widgets LVGL-owned.
 * Related: ui/screens/ps_console.c
 */
#include "ui/screens/ps_console_keyboard.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

#define PS_KEY_BACKSPACE "\x08"
#define PS_MACRO_MAX 24
#define PS_MACRO_LEN 32
#define PS_QUICK_MAX 12

static lv_obj_t *s_textarea;
static lv_obj_t *s_pad;

static void textarea_deleted(lv_event_t *e) {
    (void)e;
    s_textarea = NULL;
}

static void keyboard_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_pad)
        return;
    if (s_textarea)
        lv_obj_remove_event_cb_with_user_data(s_textarea, textarea_deleted, NULL);
    s_textarea = NULL;
    s_pad = NULL;
}

static char s_macros[PS_MACRO_MAX][PS_MACRO_LEN];
static const char *s_ptrs[PS_MACRO_MAX];
static bool s_internal[PS_MACRO_MAX];
static uint8_t s_count;
static uint8_t s_quick[PS_QUICK_MAX];
static uint8_t s_quick_count;

static void macro_copy(char *dst, const char *src) {
    size_t n = src ? strlen(src) : 0;
    if (n >= PS_MACRO_LEN)
        n = PS_MACRO_LEN - 1;
    if (n)
        memcpy(dst, src, n);
    dst[n] = '\0';
}

static int macro_find(const char *name) {
    for (uint8_t i = 0; i < s_count; i++) {
        if (strcmp(s_macros[i], name) == 0)
            return i;
    }
    return -1;
}

static int macro_add(const char *name) {
    int index;
    if (!name || !name[0] || s_count >= PS_MACRO_MAX || macro_find(name) >= 0)
        return -1;
    index = s_count;
    macro_copy(s_macros[index], name);
    s_internal[index] = name[0] == '_';
    s_ptrs[index] = s_macros[index];
    s_count++;
    return index;
}

/* Canonical six first, then discovered clean user macros; internals stay modal-only. */
int ps_console_macros_load(const ps_ui_ctx *ctx) {
    static const char *canonical[] = {"STATUS",         "M105",        "GET_POSITION",
                                      "QUERY_ENDSTOPS", "QUERY_PROBE", "HELP"};
    s_count = 0;
    s_quick_count = 0;
    for (int i = 0; i < 6; i++) {
        if (macro_add(canonical[i]) >= 0)
            s_quick[s_quick_count++] = (uint8_t)(s_count - 1);
    }
    for (uint16_t i = 0; i < ctx->model->caps.object_count; i++) {
        const char *name = ctx->model->caps.objects[i];
        if (strncmp(name, "gcode_macro ", 12) == 0)
            (void)macro_add(name + 12);
    }
    for (uint8_t i = 6; i < s_count && s_quick_count < PS_QUICK_MAX; i++) {
        if (!s_internal[i])
            s_quick[s_quick_count++] = i;
    }
    return s_quick_count;
}

const char *ps_console_macro_quick(int index) {
    if (index < 0 || index >= s_quick_count)
        return NULL;
    return s_macros[s_quick[index]];
}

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
        lv_obj_set_width(button, m3e_scale_px(52));
        ps_ui_dense(button);
        ps_ui_button_fit(button);
        lv_obj_set_ext_click_area(button, 8);
        lv_obj_add_event_cb(button, key_pressed, LV_EVENT_CLICKED, (void *)keys[i]);
    }
}

lv_obj_t *ps_console_keyboard(lv_obj_t *parent, lv_obj_t *textarea, const ps_ui_ctx *ctx) {
    (void)ctx;
    if (!parent || !textarea || s_pad)
        return NULL;
    s_textarea = textarea;
    lv_obj_add_event_cb(textarea, textarea_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *pad = ps_ui_col(parent);
    if (!pad) {
        lv_obj_remove_event_cb_with_user_data(textarea, textarea_deleted, NULL);
        s_textarea = NULL;
        return NULL;
    }
    s_pad = pad;
    lv_obj_add_event_cb(pad, keyboard_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_set_width(pad, LV_PCT(100));
    ps_ui_pad(pad, 0, 2, 0);
    key_row(pad, s_row1, 8);
    key_row(pad, s_row2, 8);
    key_row(pad, s_row3, 8);
    return pad;
}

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
    if (!ps_policy_allow_terminal())
        return;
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
    lv_obj_set_height(body, m3e_scale_px(150));
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    for (int i = 0; i < s_count; i++) {
        char label[64];
        snprintf(label, sizeof(label), "%s%s", s_macros[i], s_internal[i] ? "  (internal)" : "");
        lv_obj_t *item = m3e_button_create(body, label, M3E_BUTTON_TONAL);
        lv_obj_set_width(item, LV_PCT(100));
        lv_obj_set_height(item, m3e_scale_px(34));
        ps_ui_dense(item);
        lv_obj_add_event_cb(item, macro_run, LV_EVENT_CLICKED, (void *)s_ptrs[i]);
    }
    footer = m3e_modal_footer(s_macro_dialog);
    lv_obj_t *close = m3e_button_create(footer, "Close", M3E_BUTTON_TEXT);
    lv_obj_add_event_cb(close, macro_close, LV_EVENT_CLICKED, NULL);
}

lv_obj_t *ps_console_macros_button(lv_obj_t *parent) {
    lv_obj_t *button = m3e_button_create(parent, "Macros", M3E_BUTTON_TONAL);
    lv_obj_set_height(button, m3e_scale_px(30));
    lv_obj_set_ext_click_area(button, 8);
    lv_obj_add_event_cb(button, macros_pressed, LV_EVENT_CLICKED, NULL);
    return button;
}
