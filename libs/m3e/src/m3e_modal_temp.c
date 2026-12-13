/*
 * Purpose: split temperature dialog with a numeric keypad, presets and apply callback.
 * Ownership: dialog owns keypad widgets; callback state freed with the dialog.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: one state block per dialog, freed on LV_EVENT_DELETE.
 * Related: m3e_modal.c, m3e_button, m3e_tokens.
 */
#include "m3e/m3e_modal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

typedef struct {
    float value;
    char buf[8];
    lv_obj_t *display;
    m3e_temp_apply_cb_t on_apply;
    void *user_data;
} temp_state_t;

static void update_display(temp_state_t *st) {
    st->value = (float)atof(st->buf);
    if (!isfinite(st->value))
        st->value = 0.0f;
    if (st->value < 0.0f)
        st->value = 0.0f;
    if (st->value > 300.0f)
        st->value = 300.0f;
    char out[16];
    snprintf(out, sizeof(out), "%.1f C", (double)st->value);
    lv_label_set_text(st->display, out);
}

static void key_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    if (!st || !lbl)
        return;
    const char *txt = lv_label_get_text(lbl);
    size_t len = strlen(st->buf);
    if (txt[0] == '<') {
        if (len > 0)
            st->buf[len - 1] = '\0';
        if (st->buf[0] == '\0')
            strcpy(st->buf, "0");
    } else if (txt[0] == '.') {
        if (!strchr(st->buf, '.') && len < sizeof(st->buf) - 1)
            strcat(st->buf, ".");
    } else if (txt[0] >= '0' && txt[0] <= '9') {
        if (len < sizeof(st->buf) - 1) {
            if (len == 1 && st->buf[0] == '0' && txt[0] != '.')
                st->buf[0] = '\0';
            strncat(st->buf, txt, 1);
        }
    }
    update_display(st);
}

static void preset_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    if (!st || !lbl)
        return;
    const char *txt = lv_label_get_text(lbl);
    const char *space = strrchr(txt, ' ');
    int preset = space ? atoi(space + 1) : 0;
    snprintf(st->buf, sizeof(st->buf), "%d", preset);
    update_display(st);
}

static void temp_apply_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *footer = lv_obj_get_parent(btn);
    lv_obj_t *dialog = lv_obj_get_parent(footer);
    if (!st || !dialog)
        return;
    /* Close first: the dialog frees st, and the callback may delete more objects. */
    float value = isfinite(st->value) ? st->value : 0.0f;
    m3e_temp_apply_cb_t cb = st->on_apply;
    void *user_data = st->user_data;
    m3e_modal_close(dialog);
    if (cb)
        cb(value, user_data);
}

static void temp_cancel_cb(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void temp_delete_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

static void add_key(lv_obj_t *pad, const char *text, temp_state_t *st) {
    lv_obj_t *btn = m3e_button_create(pad, text, M3E_BUTTON_TONAL);
    lv_obj_set_width(btn, LV_PCT(30));
    lv_obj_set_style_min_width(btn, 0, 0);
    lv_obj_set_style_min_height(btn, m3e_tokens_compact() ? 30 : 48, 0);
    lv_obj_add_event_cb(btn, key_cb, LV_EVENT_CLICKED, st);
}

lv_obj_t *m3e_temp_dialog_create(lv_obj_t *parent, const char *title, float initial,
                                 m3e_temp_apply_cb_t on_apply, void *user_data) {
    lv_obj_t *dialog = m3e_modal_create(parent, title ? title : "Temperature");
    temp_state_t *st = lv_malloc(sizeof(*st));
    if (!st)
        return dialog;
    memset(st, 0, sizeof(*st));
    st->on_apply = on_apply;
    st->user_data = user_data;
    lv_obj_set_user_data(dialog, st);
    lv_obj_add_event_cb(dialog, temp_delete_cb, LV_EVENT_DELETE, st);

    lv_obj_t *body = m3e_modal_body(dialog);
    st->display = m3e_label_create(body, "", m3e_tokens_compact() ? M3E_TEXT_TITLE : M3E_TEXT_HEADLINE,
                                   M3E_ROLE_PRIMARY);
    lv_obj_set_style_text_align(st->display, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(st->display, LV_PCT(100));

    lv_obj_t *pad = lv_obj_create(body);
    lv_obj_set_scrollable(pad, false);
    lv_obj_set_width(pad, LV_PCT(100));
    lv_obj_set_height(pad, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(pad, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pad, 0, 0);
    lv_obj_set_style_pad_all(pad, 0, 0);
    lv_obj_set_style_pad_gap(pad, m3e_space(1), 0);
    lv_obj_set_flex_flow(pad, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(pad, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    const char *keys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", "<"};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        add_key(pad, keys[i], st);

    lv_obj_t *presets = lv_obj_create(body);
    lv_obj_set_scrollable(presets, false);
    lv_obj_set_width(presets, LV_PCT(100));
    lv_obj_set_height(presets, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(presets, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(presets, 0, 0);
    lv_obj_set_style_pad_all(presets, 0, 0);
    lv_obj_set_style_pad_column(presets, m3e_space(1), 0);
    lv_obj_set_flex_flow(presets, LV_FLEX_FLOW_ROW);
    const char *names[] = {"PLA 210", "PETG 240", "ABS 260"};
    for (size_t i = 0; i < 3; i++) {
        lv_obj_t *chip = m3e_button_create(presets, names[i], M3E_BUTTON_OUTLINED);
        lv_obj_set_flex_grow(chip, 1);
        lv_obj_set_style_min_width(chip, 0, 0);
        lv_obj_add_event_cb(chip, preset_cb, LV_EVENT_CLICKED, st);
    }

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, temp_cancel_cb, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, temp_apply_cb, LV_EVENT_CLICKED, st);

    if (!isfinite(initial))
        initial = 0.0f;
    snprintf(st->buf, sizeof(st->buf), "%.0f", (double)initial);
    update_display(st);
    return dialog;
}

void m3e_temp_dialog_set_value(lv_obj_t *dialog, float value) {
    temp_state_t *st = dialog ? lv_obj_get_user_data(dialog) : NULL;
    if (!st)
        return;
    if (!isfinite(value))
        value = 0.0f;
    snprintf(st->buf, sizeof(st->buf), "%.0f", (double)value);
    update_display(st);
}

float m3e_temp_dialog_get_value(const lv_obj_t *dialog) {
    temp_state_t *st = dialog ? lv_obj_get_user_data((lv_obj_t *)dialog) : NULL;
    return st ? st->value : 0.0f;
}

void m3e_temp_dialog_close(lv_obj_t *dialog) {
    m3e_modal_close(dialog);
}
