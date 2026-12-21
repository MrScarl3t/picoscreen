/*
 * Purpose: implements the explicit hold-to-confirm button.
 * Ownership: returned objects belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: hold state allocated at create and freed on delete.
 * Related: m3e_tokens, m3e_motion.
 */
#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#define M3E_HOLD_MS 450U

typedef struct {
    lv_event_cb_t cb;
    uint32_t pressed_at;
    bool suppress_click;
} hold_state_t;

static void hold_apply_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    bool held = st && st->cb && lv_tick_elaps(st->pressed_at) >= M3E_HOLD_MS;
    /* Stop the wobble before invoking caller code: the callback may delete the
     * button. */
    lv_event_cb_t cb = held ? st->cb : NULL;
    if (held && st)
        st->suppress_click = true;
    if (cb)
        cb(e);
}

static void hold_click_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    if (!st || !st->suppress_click)
        return;
    lv_event_stop_processing(e);
}

static void hold_press_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    if (st) {
        st->pressed_at = lv_tick_get();
        st->suppress_click = false;
    }
}

static void hold_delete_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

static hold_state_t *hold_state(lv_obj_t *btn) {
    hold_state_t *st = NULL;
    for (uint32_t i = 0; i < lv_obj_get_event_count(btn); i++) {
        lv_event_dsc_t *event = lv_obj_get_event_dsc(btn, i);
        if (lv_event_dsc_get_cb(event) == hold_delete_cb) {
            st = lv_event_dsc_get_user_data(event);
            break;
        }
    }
    if (!st) {
        st = lv_malloc(sizeof(*st));
        if (!st)
            return NULL;
        st->cb = NULL;
        st->pressed_at = 0;
        st->suppress_click = false;
        lv_obj_add_event_cb(btn, hold_delete_cb, LV_EVENT_DELETE, st);
        lv_obj_add_event_cb(btn, hold_press_cb, LV_EVENT_PRESSED, st);
        lv_obj_add_event_cb(btn, hold_apply_cb, LV_EVENT_RELEASED, st);
        lv_obj_add_event_cb(btn, hold_click_cb, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, st);
        lv_obj_add_event_cb(btn, hold_click_cb, LV_EVENT_SHORT_CLICKED | LV_EVENT_PREPROCESS, st);
    }
    return st;
}

lv_obj_t *m3e_hold_button_create(lv_obj_t *parent, const char *label, lv_event_cb_t on_complete) {
    lv_obj_t *btn = m3e_button_create(parent, label, M3E_BUTTON_FILLED);
    hold_state_t *st = hold_state(btn);
    if (st)
        st->cb = on_complete;
    return btn;
}

void m3e_hold_button_set_cb(lv_obj_t *button, lv_event_cb_t on_complete) {
    if (!button)
        return;
    hold_state_t *st = hold_state(button);
    if (st)
        st->cb = on_complete;
}
