/*
 * Purpose: Material 3 linear wavy job progress and reduced-motion fallback.
 * Ownership: the parent owns the indicator and its child objects.
 * Thread/reentrancy: single LVGL thread only.
 * Allocation/lifetime: points and timer are owned by the indicator.
 * Related: m3e_progress.h, m3e_motion.
 */
#include "m3e/m3e_progress.h"

#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"

#include <math.h>

#define POINTS 128
#define FRAME_MS 16

typedef struct {
    lv_obj_t *root;
    lv_obj_t *inactive;
    lv_obj_t *stop;
    lv_obj_t *line;
    lv_timer_t *timer;
    lv_point_precise_t points[POINTS];
    float phase;
    int32_t value;
    int32_t active_width;
    bool paused;
    bool timer_running;
} wavy_state_t;

static bool can_run(const wavy_state_t *state) {
    return !state->paused && state->active_width > 0 &&
           m3e_motion_mode() == M3E_MOTION_EXPRESSIVE && lv_obj_is_visible(state->root);
}

static void points_update(wavy_state_t *state, bool wave) {
    const float center = (float)m3e_scale_px(10);
    const float amp = wave ? (float)m3e_scale_px(3) : 0.0f;
    const float freq = 6.283185307f / (float)m3e_scale_px(44);
    const int32_t radius = m3e_scale_px(2);
    const int32_t span = LV_MAX(0, state->active_width - 2 * radius);
    unsigned count = wave ? POINTS : 2;
    for (unsigned i = 0; i < count; ++i) {
        float x = (float)span * (float)i / (float)(count - 1);
        state->points[i].x = x + radius;
        state->points[i].y = center + amp * sinf(x * freq - state->phase);
    }
    lv_line_set_points_mutable(state->line, state->points, count);
}

static void timer_cb(lv_timer_t *timer) {
    wavy_state_t *state = lv_timer_get_user_data(timer);
    if (!can_run(state)) {
        lv_timer_pause(timer);
        state->timer_running = false;
        points_update(state, false);
        return;
    }
    state->phase += 0.11f;
    if (state->phase >= 6.283185307f)
        state->phase -= 6.283185307f;
    points_update(state, true);
}

static void geometry(wavy_state_t *state) {
    int32_t width = lv_obj_get_content_width(state->root);
    int32_t split = (int32_t)((int64_t)width * state->value / 100);
    int32_t gap = state->value > 0 && state->value < 100 ? m3e_scale_px(8) : 0;
    state->active_width = LV_MAX(0, split - gap);
    lv_obj_set_hidden(state->line, state->active_width < m3e_scale_px(4));
    lv_obj_set_width(state->inactive, width - split);
    lv_obj_set_hidden(state->stop, state->value == 100);
    points_update(state, can_run(state));
}

static void draw_cb(lv_event_t *event) {
    wavy_state_t *state = lv_event_get_user_data(event);
    if (!can_run(state) || state->timer_running)
        return;
    if (state->timer)
        lv_timer_resume(state->timer);
    else
        state->timer = lv_timer_create(timer_cb, FRAME_MS, state);
    state->timer_running = state->timer != NULL;
}

static void size_cb(lv_event_t *event) {
    geometry(lv_event_get_user_data(event));
}

static void delete_cb(lv_event_t *event) {
    wavy_state_t *state = lv_event_get_user_data(event);
    if (state->timer)
        lv_timer_delete(state->timer);
    lv_free(state);
}

static lv_obj_t *track_part(lv_obj_t *parent, m3e_role_t color) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_size(obj, m3e_scale_px(4), m3e_scale_px(4));
    lv_obj_set_style_bg_color(obj, m3e_color(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(obj, LV_ALIGN_RIGHT_MID, 0, 0);
    return obj;
}

lv_obj_t *m3e_wavy_progress_create(lv_obj_t *parent, int32_t percent) {
    wavy_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    lv_obj_t *root = lv_obj_create(parent);
    state->root = root;
    lv_obj_set_user_data(root, state);
    lv_obj_remove_style_all(root);
    lv_obj_set_scrollable(root, false);
    lv_obj_set_clickable(root, false);
    lv_obj_set_size(root, LV_PCT(100), m3e_scale_px(20));
    state->inactive = track_part(root, M3E_ROLE_SECONDARY_CONTAINER);
    state->stop = track_part(root, M3E_ROLE_PRIMARY);
    state->line = lv_line_create(root);
    lv_obj_set_style_line_width(state->line, m3e_scale_px(4), 0);
    lv_obj_set_style_line_color(state->line, m3e_color(M3E_ROLE_PRIMARY), 0);
    lv_obj_set_style_line_rounded(state->line, true, 0);
    lv_obj_add_event_cb(root, draw_cb, LV_EVENT_DRAW_MAIN, state);
    lv_obj_add_event_cb(root, size_cb, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(root, delete_cb, LV_EVENT_DELETE, state);
    m3e_wavy_progress_set_value(root, percent);
    return root;
}

void m3e_wavy_progress_set_value(lv_obj_t *obj, int32_t percent) {
    wavy_state_t *state = obj ? lv_obj_get_user_data(obj) : NULL;
    if (!state)
        return;
    state->value = LV_CLAMP(0, percent, 100);
    geometry(state);
}

void m3e_wavy_progress_set_paused(lv_obj_t *obj, bool paused) {
    wavy_state_t *state = obj ? lv_obj_get_user_data(obj) : NULL;
    if (!state || state->paused == paused)
        return;
    state->paused = paused;
    if (paused && state->timer) {
        lv_timer_pause(state->timer);
        state->timer_running = false;
    }
    points_update(state, can_run(state));
    lv_obj_invalidate(obj);
}

static void bound_value(lv_observer_t *observer, lv_subject_t *subject) {
    m3e_wavy_progress_set_value(lv_observer_get_target(observer), lv_subject_get_int(subject));
}

void m3e_wavy_progress_bind_value(lv_obj_t *obj, lv_subject_t *subject) {
    if (obj && subject)
        lv_subject_add_observer_obj(subject, bound_value, obj, NULL);
}
