#include "m3_tpl_range_slider.h"

#include <math.h>

enum { LOWER, UPPER, NO_THUMB = -1, TAP_MS = 240 };

static float unit(float value) {
    return value > 0.0f ? fminf(value, 1.0f) : 0.0f;
}

static float snap(float value, uint16_t steps) {
    const float fraction = unit(value);
    return steps == 0 ? fraction : roundf(fraction * (float)steps) / (float)steps;
}

static float endpoint(const m3_tpl_range_slider_state_t *state, int thumb) {
    return thumb == LOWER ? state->cfg.lower : state->cfg.upper;
}

static int32_t track_inset(const m3_tpl_range_slider_state_t *state) {
    const int32_t width = lv_obj_get_width(state->root);
    const int32_t inset = m3_dp(state->ctx->density, 22);
    return width > 1 && inset > (width - 1) / 2 ? (width - 1) / 2 : inset;
}

static int32_t track_span(const m3_tpl_range_slider_state_t *state) {
    const int32_t span = lv_obj_get_width(state->root) - 1 - 2 * track_inset(state);
    return span > 0 ? span : 0;
}

static int32_t track_x(const m3_tpl_range_slider_state_t *state, float fraction) {
    const float physical = state->cfg.rtl ? 1.0f - fraction : fraction;
    return track_inset(state) + (int32_t)roundf(physical * (float)track_span(state));
}

static float pointer_fraction(const m3_tpl_range_slider_state_t *state, int32_t x) {
    lv_area_t bounds;
    lv_obj_get_coords(state->root, &bounds);
    const int32_t span = track_span(state);
    if (span == 0)
        return state->shown[state->focus_thumb];

    const float physical = (float)(x - bounds.x1 - track_inset(state)) / (float)span;
    return state->cfg.rtl ? 1.0f - physical : physical;
}

static int32_t handle_width(const m3_tpl_range_slider_state_t *state, int thumb) {
    const float dp = m3_lerp(4.0f, 2.0f, unit(state->press_width[thumb].position));
    const int32_t width = m3_dp(state->ctx->density, dp);
    return width > 0 ? width : 1;
}

static void paint(m3_tpl_range_slider_state_t *state) {
    const m3_density_t density = state->ctx->density;
    const int32_t center_y = m3_dp(density, 45);
    const int32_t handle_height = m3_dp(density, 44);
    const int32_t clip_size = m3_dp(density, 44);
    for (int thumb = LOWER; thumb <= UPPER; ++thumb) {
        const int32_t width = handle_width(state, thumb);
        const int32_t x = track_x(state, state->shown[thumb]);
        lv_obj_set_width(state->handle[thumb], width);
        const int32_t first_thumb_x = x - width / 2;
        const int32_t first_thumb_y = center_y - handle_height / 2;
        lv_obj_set_pos(state->handle[thumb], first_thumb_x, first_thumb_y);
    }

    const float shown = state->shown[state->focus_thumb];
    const int32_t x = track_x(state, shown);
    const int32_t second_thumb_x = x - clip_size / 2;
    const int32_t second_thumb_y = center_y - clip_size / 2;
    lv_obj_set_pos(state->ripple_clip, second_thumb_x, second_thumb_y);
    const bool show_value = !state->cfg.disabled &&
                            (state->pressed || state->focused || state->slide_thumb != NO_THUMB);
    lv_obj_set_hidden(state->label, !show_value);
    if (show_value) {
        const int value = (int)roundf(shown * 100.0f);
        if (value != state->label_value) {
            lv_label_set_text_fmt(state->label, "%d%%", value);
            state->label_value = value;
        }
        lv_obj_set_pos(state->label, x - m3_dp(density, 22), m3_dp(density, 2));
    }
    lv_obj_invalidate(state->root);
}

static void draw_segment(lv_layer_t *layer, lv_draw_rect_dsc_t *rect, int32_t left, int32_t right,
                         int32_t y, int32_t height) {
    if (left <= right && height > 0) {
        const lv_area_t area = {left, y - height / 2, right, y - height / 2 + height - 1};
        lv_draw_rect(layer, rect, &area);
    }
}

static void draw_track(m3_tpl_range_slider_state_t *state, lv_layer_t *layer) {
    const m3_density_t density = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    lv_area_t bounds;
    lv_obj_get_coords(state->root, &bounds);
    const int32_t span = track_span(state);
    if (span == 0)
        return;

    const int32_t first = bounds.x1 + track_inset(state);
    const int32_t last = first + span;
    const int32_t y = bounds.y1 + m3_dp(density, 45);
    const int32_t gap = m3_dp(density, 6);
    const int32_t height = m3_dp(density, 16);
    const int left_thumb = state->cfg.rtl ? UPPER : LOWER;
    const int right_thumb = 1 - left_thumb;
    const int32_t left = bounds.x1 + track_x(state, state->shown[left_thumb]);
    const int32_t right = bounds.x1 + track_x(state, state->shown[right_thumb]);
    const int32_t left_width = handle_width(state, left_thumb);
    const int32_t right_width = handle_width(state, right_thumb);
    const int32_t left_end = left - left_width / 2 - gap - 1;
    const int32_t active_first = left + (left_width - 1) / 2 + gap + 1;
    const int32_t active_last = right - right_width / 2 - gap - 1;
    const int32_t right_start = right + (right_width - 1) / 2 + gap + 1;

    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.radius = m3_dp(density, 8);
    rect.bg_opa = state->cfg.disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER;
    rect.bg_color = state->cfg.disabled ? colors->on_surface : colors->secondary_container;
    draw_segment(layer, &rect, first, left_end, y, height);
    draw_segment(layer, &rect, right_start, last, y, height);
    rect.bg_color = state->cfg.disabled ? colors->on_surface : colors->primary;
    draw_segment(layer, &rect, active_first, active_last, y, height);

    const int32_t stop = m3_dp(density, 4);
    if (stop <= 0 || span < stop)
        return;

    const int32_t spacing = m3_dp(density, 8);
    const int32_t max_intervals = spacing > 0 ? span / spacing : span;
    const unsigned intervals =
        state->cfg.steps > 0 && state->cfg.steps <= max_intervals ? state->cfg.steps : 1U;
    rect.radius = LV_RADIUS_CIRCLE;
    for (unsigned index = 0; index <= intervals; ++index) {
        const int32_t stop_x =
            first + stop +
            (int32_t)roundf((float)(span - 2 * stop) * (float)index / (float)intervals);
        const int32_t a = stop_x - stop / 2;
        const int32_t b = a + stop - 1;
        const bool active = a >= active_first && b <= active_last;
        const bool inactive = b <= left_end || a >= right_start;
        if (active || inactive) {
            rect.bg_color = state->cfg.disabled ? colors->on_surface
                            : active            ? colors->on_primary
                                                : colors->on_secondary_container;
            draw_segment(layer, &rect, a, b, y, stop);
        }
    }
}

static void wake_clock(m3_tpl_range_slider_state_t *state) {
    if (!state->ticking) {
        state->ticking = true;
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void reset_slide(m3_tpl_range_slider_state_t *state) {
    state->slide_thumb = NO_THUMB;
    state->shown[LOWER] = state->cfg.lower;
    state->shown[UPPER] = state->cfg.upper;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_range_slider_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)(now - state->last_tick) / 1000.0f;
    const bool sliding = state->slide_thumb != NO_THUMB;
    bool changed = sliding;
    bool spring_active = false;
    state->last_tick = now;

    if (sliding) {
        const float fraction = (float)(now - state->slide_started) / (float)TAP_MS;
        if (fraction >= 1.0f) {
            reset_slide(state);
        } else {
            const float remaining = 1.0f - fraction;
            const int thumb = state->slide_thumb;
            state->shown[thumb] = m3_lerp(state->slide_from, endpoint(state, thumb),
                                          1.0f - remaining * remaining * remaining);
        }
    }

    for (int thumb = LOWER; thumb <= UPPER; ++thumb) {
        m3_spring_t *spring = &state->press_width[thumb];
        if (spring->position != spring->target || spring->velocity != 0.0f) {
            m3_spring_step(spring, fminf(seconds, 0.05f));
            if (fabsf(spring->position - spring->target) < 0.001f &&
                fabsf(spring->velocity) < 0.01f) {
                spring->position = spring->target;
                spring->velocity = 0.0f;
            } else {
                spring_active = true;
            }
            changed = true;
        }
    }

    if (changed)
        paint(state);

    if (state->ripple.active)
        m3_ripple_tick(&state->ripple, now, state->ctx->colors.primary,
                       state->ctx->motion == M3_REDUCED);

    if (!spring_active && state->slide_thumb == NO_THUMB && !state->ripple.active) {
        lv_timer_pause(timer);
        state->ticking = false;
    }
}

static void retarget_widths(m3_tpl_range_slider_state_t *state) {
    for (int thumb = LOWER; thumb <= UPPER; ++thumb) {
        const float target = state->pressed && state->active_thumb == thumb ? 1.0f : 0.0f;
        m3_spring_target(&state->press_width[thumb], target, state->ctx->motion, M3_FAST_EFFECTS);
    }
    wake_clock(state);
}

static void finish_press(m3_tpl_range_slider_state_t *state) {
    state->pressed = false;
    state->dragging = false;
    state->active_thumb = NO_THUMB;
    if (state->ripple.active)
        m3_ripple_release(&state->ripple, lv_tick_get());
    retarget_widths(state);
    paint(state);
}

static void set_endpoint(m3_tpl_range_slider_state_t *state, int thumb, float value, bool tap) {
    const float snapped = snap(value, state->cfg.steps);
    const float lower = thumb == LOWER ? fminf(snapped, state->cfg.upper) : state->cfg.lower;
    const float upper = thumb == UPPER ? fmaxf(snapped, state->cfg.lower) : state->cfg.upper;
    if (lower == state->cfg.lower && upper == state->cfg.upper)
        return;

    const float previous = state->shown[thumb];
    state->cfg.lower = lower;
    state->cfg.upper = upper;
    reset_slide(state);
    if (tap && state->ctx->motion != M3_REDUCED) {
        state->slide_from = thumb == LOWER ? fminf(previous, upper) : fmaxf(previous, lower);
        state->shown[thumb] = state->slide_from;
        state->slide_thumb = thumb;
        state->slide_started = lv_tick_get();
        wake_clock(state);
    }
    paint(state);
    if (state->cfg.change != NULL)
        state->cfg.change(lower, upper, state->cfg.user);
}

static int nearest_thumb(const m3_tpl_range_slider_state_t *state, float fraction) {
    const float lower_distance = fabsf(fraction - state->shown[LOWER]);
    const float upper_distance = fabsf(fraction - state->shown[UPPER]);
    if (lower_distance == upper_distance)
        return state->focus_thumb;
    return lower_distance < upper_distance ? LOWER : UPPER;
}

static void begin_press(m3_tpl_range_slider_state_t *state, int32_t x) {
    const float fraction = pointer_fraction(state, x);
    const bool equal = state->cfg.lower == state->cfg.upper;
    state->active_thumb = equal ? NO_THUMB : nearest_thumb(state, fraction);
    if (!equal)
        state->focus_thumb = state->active_thumb;

    const float shown = state->shown[state->focus_thumb];
    const float offset = fraction - shown;
    const float distance = fabsf(offset) * (float)track_span(state);
    state->drag_offset = distance <= (float)m3_dp(state->ctx->density, 12) ? offset : 0.0f;
    state->press_fraction = fraction;
    state->press_x = x;
    state->pressed = true;
    state->focused = false;
    m3_focus_ring(state->root, state->ctx->density, state->ctx->colors.primary, false);
    m3_ripple_press(&state->ripple, lv_tick_get());
    retarget_widths(state);
    paint(state);
}

static void drag_to(m3_tpl_range_slider_state_t *state, int32_t x) {
    const float fraction = pointer_fraction(state, x);
    if (!state->dragging) {
        const int64_t delta = (int64_t)x - state->press_x;
        const int32_t slop = m3_dp(state->ctx->density, 2);
        if (delta == 0 || (delta > -slop && delta < slop))
            return;
        if (state->active_thumb == NO_THUMB) {
            if (fraction == state->press_fraction)
                return;
            state->active_thumb = fraction < state->press_fraction ? LOWER : UPPER;
        }
        state->focus_thumb = state->active_thumb;
        state->dragging = true;
        reset_slide(state);
        retarget_widths(state);
        paint(state);
    }
    set_endpoint(state, state->active_thumb, fraction - state->drag_offset, false);
}

static void release_at(m3_tpl_range_slider_state_t *state, int32_t x) {
    const float fraction = pointer_fraction(state, x);
    int thumb = state->active_thumb;
    if (thumb == NO_THUMB)
        thumb = fraction < state->cfg.lower ? LOWER : UPPER;
    const bool tap = !state->dragging;
    state->focus_thumb = thumb;
    finish_press(state);
    if (tap)
        set_endpoint(state, thumb, fraction, true);
}

static void set_focus(m3_tpl_range_slider_state_t *state, bool focused) {
    state->focused = focused && !state->cfg.disabled;
    m3_focus_ring(state->root, state->ctx->density, state->ctx->colors.primary, state->focused);
    paint(state);
}

static void key_input(m3_tpl_range_slider_state_t *state, uint32_t key) {
    if (key == LV_KEY_UP || key == LV_KEY_DOWN) {
        state->focus_thumb = key == LV_KEY_UP ? UPPER : LOWER;
        set_focus(state, true);
    } else if (key == LV_KEY_LEFT || key == LV_KEY_RIGHT) {
        const bool increase = (key == LV_KEY_RIGHT) != state->cfg.rtl;
        const float increment = state->cfg.steps == 0 ? 0.01f : 1.0f / (float)state->cfg.steps;
        set_focus(state, true);
        set_endpoint(state, state->focus_thumb,
                     endpoint(state, state->focus_thumb) + (increase ? increment : -increment),
                     true);
    }
}

static void event_cb(lv_event_t *event) {
    m3_tpl_range_slider_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
        state->root = NULL;
        state->ticking = false;
        return;
    }
    if (code == LV_EVENT_DRAW_MAIN) {
        draw_track(state, lv_event_get_layer(event));
        return;
    }
    if (code == LV_EVENT_SIZE_CHANGED) {
        paint(state);
        return;
    }
    if (state->cfg.disabled)
        return;

    lv_indev_t *indev = lv_indev_active();
    const bool pointer = indev != NULL && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER;
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        set_focus(state, code == LV_EVENT_FOCUSED && !pointer);
    } else if (code == LV_EVENT_KEY) {
        key_input(state, lv_event_get_key(event));
    } else if (code == LV_EVENT_PRESS_LOST && state->pressed) {
        finish_press(state);
    } else if (pointer) {
        lv_point_t point;
        lv_indev_get_point(indev, &point);
        if (code == LV_EVENT_PRESSED)
            begin_press(state, point.x);
        else if (code == LV_EVENT_PRESSING && state->pressed)
            drag_to(state, point.x);
        else if (code == LV_EVENT_RELEASED && state->pressed)
            release_at(state, point.x);
    }
}

lv_obj_t *m3_tpl_range_slider_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_range_slider_state_t *state,
                                     const m3_tpl_range_slider_cfg_t *cfg) {
    const m3_density_t density = ctx->density;
    *state = (m3_tpl_range_slider_state_t){
        .ctx = ctx, .active_thumb = NO_THUMB, .slide_thumb = NO_THUMB, .label_value = -1};
    state->root = m3_box(parent);
    lv_obj_set_size(state->root, lv_pct(100), m3_dp(density, 72));
    lv_obj_set_style_pad_all(state->root, 0, 0);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);

    state->ripple_clip = m3_box(state->root);
    lv_obj_set_align(state->ripple_clip, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(state->ripple_clip, m3_dp(density, 44), m3_dp(density, 44));
    lv_obj_set_style_radius(state->ripple_clip, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_clickable(state->ripple_clip, false);
    lv_obj_set_scrollable(state->ripple_clip, false);
    m3_ripple_init(&state->ripple, state->ripple_clip);

    for (int thumb = LOWER; thumb <= UPPER; ++thumb) {
        lv_obj_t *handle = m3_box(state->root);
        state->handle[thumb] = handle;
        lv_obj_set_align(handle, LV_ALIGN_TOP_LEFT);
        lv_obj_set_height(handle, m3_dp(density, 44));
        lv_obj_set_style_radius(handle, m3_dp(density, 2), 0);
        lv_obj_set_clickable(handle, false);
        lv_obj_set_scrollable(handle, false);
    }

    state->label = lv_label_create(state->root);
    lv_obj_set_align(state->label, LV_ALIGN_TOP_LEFT);
    lv_obj_set_width(state->label, m3_dp(density, 44));
    lv_obj_set_style_text_align(state->label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(state->label, ctx->colors.on_surface, 0);
    lv_obj_set_clickable(state->label, false);
    m3_type_apply(state->label, density, M3_LABEL_MEDIUM, false);

    state->clock = lv_timer_create(tick, 16, state);
    lv_timer_pause(state->clock);
    lv_obj_add_event_cb(state->root, event_cb, LV_EVENT_ALL, state);
    m3_tpl_range_slider_sync(state, cfg);
    return state->root;
}

void m3_tpl_range_slider_sync(m3_tpl_range_slider_state_t *state,
                              const m3_tpl_range_slider_cfg_t *cfg) {
    m3_tpl_range_slider_cfg_t next = *cfg;
    const float first = snap(next.lower, next.steps);
    const float second = snap(next.upper, next.steps);
    next.lower = fminf(first, second);
    next.upper = fmaxf(first, second);
    const bool remapped = next.rtl != state->cfg.rtl || next.steps != state->cfg.steps;
    const bool moved = next.lower != state->cfg.lower || next.upper != state->cfg.upper;
    state->cfg = next;
    if (remapped || moved || next.disabled)
        reset_slide(state);
    if (state->pressed && (next.disabled || remapped))
        finish_press(state);

    lv_obj_set_clickable(state->root, !next.disabled);
    lv_obj_set_click_focusable(state->root, !next.disabled);
    const m3_colors_t *colors = &state->ctx->colors;
    for (int thumb = LOWER; thumb <= UPPER; ++thumb) {
        lv_obj_set_style_bg_color(state->handle[thumb],
                                  next.disabled ? colors->on_surface : colors->primary, 0);
        lv_obj_set_style_bg_opa(state->handle[thumb],
                                next.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
    }
    set_focus(state, state->focused);
}

void m3_tpl_range_slider_destroy(m3_tpl_range_slider_state_t *state) {
    if (state->root != NULL)
        lv_obj_delete(state->root);
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_range_slider_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const char *const titles[] = {"Continuous", "Discrete RTL", "Disabled"};
    static const m3_tpl_range_slider_cfg_t examples[] = {
        {.lower = 0.17f, .upper = 0.72f},
        {.lower = 0.40f, .upper = 0.80f, .steps = 10, .rtl = true},
        {.lower = 0.30f, .upper = 0.55f, .disabled = true},
    };
    for (unsigned index = 0; index < sizeof(examples) / sizeof(examples[0]); ++index) {
        m3_tpl_range_slider_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL)
            return;

        lv_obj_t *label = lv_label_create(stage);
        lv_label_set_text_static(label, titles[index]);
        lv_obj_set_style_text_color(label, ctx->colors.on_surface, 0);
        m3_type_apply(label, ctx->density, M3_LABEL_MEDIUM, false);
        lv_obj_t *root = m3_tpl_range_slider_create(stage, ctx, state, &examples[index]);
        lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, state);
    }
}
