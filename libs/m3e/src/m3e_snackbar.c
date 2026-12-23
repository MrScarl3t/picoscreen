/*
 * Purpose: opaque RGB565 Snackbar with motion-gated slide and timed dismissal.
 * Ownership: the parent owns the Snackbar; the Snackbar owns its timer.
 * Thread/reentrancy: single UI thread.
 * Allocation/lifetime: timer and action state are released on LV_EVENT_DELETE.
 * Related: m3e_modal.h, m3e_button, m3e_motion.
 */
#include "m3e/m3e_modal.h"

#include "m3e/m3e_button.h"
#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"

#include "m3e_color.h"

typedef struct {
    lv_timer_t *timer;
    m3e_confirm_cb_t action;
    void *user_data;
} snackbar_state_t;

static void slide_exec(void *var, int32_t y) {
    lv_obj_set_style_translate_y(var, y, 0);
}

static void slide(lv_obj_t *bar, int32_t from, int32_t to, uint32_t ms) {
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, bar);
    lv_anim_set_exec_cb(&anim, slide_exec);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, ms);
    lv_anim_set_path_cb(&anim, m3e_motion_path(M3E_SPRING_EFFECTS));
    lv_anim_start(&anim);
}

static int32_t slide_distance(lv_obj_t *bar) {
    return lv_obj_get_height(bar) + m3e_scale_px(16);
}

static void delete_cb(lv_event_t *event) {
    snackbar_state_t *state = lv_event_get_user_data(event);
    if (state->timer)
        lv_timer_delete(state->timer);
    lv_free(state);
}

static void delete_elapsed(lv_timer_t *timer) {
    lv_obj_t *bar = lv_timer_get_user_data(timer);
    snackbar_state_t *state = lv_obj_get_user_data(bar);
    state->timer = NULL;
    lv_obj_delete(bar);
}

static void dismiss_elapsed(lv_timer_t *timer) {
    lv_obj_t *bar = lv_timer_get_user_data(timer);
    snackbar_state_t *state = lv_obj_get_user_data(bar);
    state->timer = NULL;
    uint32_t exit_ms = m3e_motion_duration(M3E_SPRING_EFFECTS, 180);
    if (exit_ms)
        state->timer = lv_timer_create(delete_elapsed, exit_ms, bar);
    if (!state->timer) {
        lv_obj_delete(bar);
        return;
    }
    lv_timer_set_repeat_count(state->timer, 1);
    /* Keep dismissal independent of the animation list being cleared. */
    slide(bar, lv_obj_get_style_translate_y(bar, 0), slide_distance(bar), exit_ms);
}

static void action_clicked(lv_event_t *event) {
    lv_obj_t *bar = lv_event_get_user_data(event);
    snackbar_state_t *state = lv_obj_get_user_data(bar);
    m3e_confirm_cb_t callback = state->action;
    void *user_data = state->user_data;
    lv_obj_delete(bar);
    if (callback)
        callback(user_data);
}

static uint32_t blend(uint32_t base, uint32_t tint, uint32_t percent) {
    uint32_t rgb = 0;
    for (unsigned shift = 0; shift <= 16; shift += 8) {
        uint32_t from = (base >> shift) & 255U;
        uint32_t to = (tint >> shift) & 255U;
        rgb |= ((from * (100U - percent) + to * percent) / 100U) << shift;
    }
    return rgb;
}

lv_obj_t *m3e_snackbar_create(lv_obj_t *parent, const char *text, uint32_t duration_ms,
                              const char *action_label, m3e_confirm_cb_t action, void *user_data) {
    snackbar_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    lv_obj_t *bar = lv_obj_create(parent);
    if (!bar) {
        lv_free(state);
        return NULL;
    }
    state->action = action;
    state->user_data = user_data;
    lv_obj_set_user_data(bar, state);
    lv_obj_add_event_cb(bar, delete_cb, LV_EVENT_DELETE, state);

    bool dark = m3e_tokens_mode() == M3E_MODE_DARK;
    uint32_t seed = m3e_tokens_seed();
    uint32_t bg = blend(dark ? 0xE6E1E5u : 0x313033u, seed, dark ? 14U : 18U);
    uint32_t fg = dark ? 0x1B1B1Fu : 0xF5F3F7u;
    uint32_t accent =
        dark ? m3e_color_hex(M3E_ROLE_PRIMARY_CONTAINER) : blend(seed, 0xFFFFFFu, 42U);
    accent = m3e__ensure_contrast(accent, bg, 4.5);

    lv_obj_set_scrollable(bar, false);
    lv_obj_set_ignore_layout(bar, true);
    lv_obj_set_size(bar, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(bar, LV_PCT(94), 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_radius(bar, m3e_scale_px(10), 0);
    lv_obj_set_style_pad_hor(bar, m3e_scale_px(16), 0);
    lv_obj_set_style_pad_ver(bar, m3e_scale_px(10), 0);
    lv_obj_set_style_pad_column(bar, m3e_space(2), 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -m3e_scale_px(16));

    lv_obj_t *label =
        m3e_label_create(bar, text ? text : "", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    lv_obj_set_style_max_width(
        label, lv_display_get_horizontal_resolution(lv_obj_get_display(bar)) * 6 / 10, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(fg), 0);
    if (action_label) {
        lv_obj_t *button = m3e_button_create(bar, action_label, M3E_BUTTON_TEXT);
        lv_obj_t *button_label = lv_obj_get_child(button, 0);
        /* The shared button offsets its label for optical alignment; here the
         * action must share the message row's vertical center. */
        lv_obj_set_style_translate_y(button_label, 0, 0);
        lv_obj_update_layout(bar);
        lv_area_t message_area, action_area;
        lv_obj_get_coords(label, &message_area);
        lv_obj_get_coords(button_label, &action_area);
        int32_t center_delta =
            (message_area.y1 + message_area.y2) - (action_area.y1 + action_area.y2);
        lv_obj_set_style_translate_y(button, center_delta / 2, 0);
        lv_obj_set_style_text_color(button_label, lv_color_hex(accent), 0);
        lv_obj_add_event_cb(button, action_clicked, LV_EVENT_CLICKED, bar);
    }

    uint32_t enter_ms = m3e_motion_duration(M3E_SPRING_EFFECTS, 240);
    if (duration_ms) {
        uint32_t wait_ms =
            duration_ms > UINT32_MAX - enter_ms ? UINT32_MAX : duration_ms + enter_ms;
        state->timer = lv_timer_create(dismiss_elapsed, wait_ms, bar);
        if (!state->timer) {
            lv_obj_delete(bar);
            return NULL;
        }
        lv_timer_set_repeat_count(state->timer, 1);
    }
    if (enter_ms) {
        lv_obj_update_layout(bar);
        slide(bar, slide_distance(bar), 0, enter_ms);
    }
    return bar;
}

lv_obj_t *m3e_toast_create(lv_obj_t *parent, const char *text, uint32_t duration_ms) {
    return m3e_snackbar_create(parent, text, duration_ms, "OK", NULL, NULL);
}
