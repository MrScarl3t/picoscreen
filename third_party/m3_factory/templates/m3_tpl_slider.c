#include "m3_tpl_slider.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { SLIDER_CENTER_DIVISOR = 2 };

enum { SLIDER_TAP_MS = 240, SLIDER_FRAME_MS = 16 };

typedef struct {
    int32_t width, height, first, last, x, y;
    int32_t track_height, handle_width, handle_height, active_end, inactive_start;
} slider_geometry_t;

static int32_t smaller(int32_t a, int32_t b) {
    return a < b ? a : b;
}

static int32_t within(int32_t value, int32_t high) {
    return value < 0 ? 0 : smaller(value, high);
}

static float snap(const m3_tpl_slider_cfg_t *cfg, double value) {
    if (!(value > cfg->min)) {
        return cfg->min;
    }
    if (value >= cfg->max) {
        return cfg->max;
    }
    if (cfg->step > 0.0f) {
        const double step = cfg->step;
        const double lower = cfg->min + floor((value - cfg->min) / step) * step;
        const double upper = fmin(lower + step, cfg->max);
        value = value - lower < upper - value ? lower : upper;
    }
    return (float)value;
}

static double span(const m3_tpl_slider_cfg_t *cfg) {
    return (double)cfg->max - cfg->min;
}

static float fraction(const m3_tpl_slider_cfg_t *cfg, float value) {
    return (float)(((double)value - cfg->min) / span(cfg));
}

static int32_t font_height(const m3_tpl_slider_state_t *state) {
    const lv_font_t *font = lv_obj_get_style_text_font(state->label, LV_PART_MAIN);
    return lv_font_get_line_height(font);
}

static int32_t indicator_height(const m3_tpl_slider_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const int32_t padded = font_height(state) + m3_dp(d, 8.0f);
    const int32_t minimum = m3_dp(d, 28.0f);
    return padded > minimum ? padded : minimum;
}

static slider_geometry_t slider_geometry(const m3_tpl_slider_state_t *state) {
    const m3_density_t d = state->ctx->density;
    slider_geometry_t g = {
        .width = lv_obj_get_width(state->root),
        .height = lv_obj_get_height(state->root),
    };
    if (g.width <= 0 || g.height <= 0) {
        return (slider_geometry_t){0};
    }

    g.first = smaller(m3_dp(d, 16.0f), (g.width - 1) / 2);
    g.last = g.width - 1 - g.first;
    g.x = g.first + (int32_t)round((double)state->position * (g.last - g.first));
    g.handle_height = smaller(g.height, m3_dp(d, 44.0f));
    g.handle_width =
        smaller(g.width, m3_dp(d, fminf(4.0f, fmaxf(2.0f, state->handle_width.position))));
    g.y = within(g.height - g.handle_height - m3_dp(d, 4.0f), g.height) + g.handle_height / 2;
    g.track_height = smaller(g.handle_height, m3_dp(d, 16.0f));

    const int32_t handle_left = within(g.x - g.handle_width / 2, g.width - g.handle_width);
    const int32_t gap = m3_dp(d, 6.0f);
    g.active_end = within(handle_left - gap, g.width);
    g.inactive_start = within(handle_left + g.handle_width + gap, g.width);
    return g;
}

static void place_stop(lv_obj_t *stop, const slider_geometry_t *g, int32_t x, int32_t size,
                       bool visible) {
    lv_obj_set_hidden(stop, !visible);
    if (visible) {
        lv_obj_set_size(stop, size, size);
        lv_obj_set_pos(stop, x, g->y - size / SLIDER_CENTER_DIVISOR);
    }
}

static void render(m3_tpl_slider_state_t *state) {
    const slider_geometry_t g = slider_geometry(state);
    if (g.width == 0 || g.height == 0) {
        return;
    }
    const m3_density_t d = state->ctx->density;
    const int32_t halo = smaller(m3_dp(d, 40.0f), smaller(g.width, g.height));
    lv_obj_set_size(state->halo, halo, halo);
    lv_obj_set_pos(state->halo, within(g.x - halo / SLIDER_CENTER_DIVISOR, g.width - halo),
                   within(g.y - halo / SLIDER_CENTER_DIVISOR, g.height - halo));
    lv_obj_set_size(state->handle, g.handle_width, g.handle_height);
    lv_obj_set_pos(state->handle,
                   within(g.x - g.handle_width / SLIDER_CENTER_DIVISOR, g.width - g.handle_width),
                   g.y - g.handle_height / SLIDER_CENTER_DIVISOR);

    const int32_t stop = m3_dp(d, 4.0f);
    const int32_t left = m3_dp(d, 2.0f);
    const int32_t right = g.width - left - stop;
    place_stop(state->start_stop, &g, left, stop,
               stop <= g.track_height && left + stop <= g.active_end);
    place_stop(state->end_stop, &g, right, stop,
               stop <= g.track_height && right >= g.inactive_start);

    const int32_t room = g.y - g.handle_height / 2 - m3_dp(d, 6.0f);
    const bool show_value =
        room > 0 && !state->cfg.disabled && (state->pressed || state->focused || state->sliding);
    lv_obj_set_hidden(state->indicator, !show_value);
    if (show_value) {
        char value[24];
        const float displayed =
            snap(&state->cfg, state->cfg.min + span(&state->cfg) * state->position);
        (void)snprintf(value, sizeof(value), "%.6g", (double)displayed);
        if (strcmp(lv_label_get_text(state->label), value) != 0) {
            lv_label_set_text(state->label, value);
        }

        const lv_font_t *font = lv_obj_get_style_text_font(state->label, LV_PART_MAIN);
        const int32_t spacing = lv_obj_get_style_text_letter_space(state->label, LV_PART_MAIN);
        lv_point_t text_size;
        lv_text_get_size(&text_size, value, font, spacing, 0, LV_COORD_MAX, LV_TEXT_FLAG_EXPAND);
        const int32_t width = smaller(g.width, text_size.x + m3_dp(d, 16.0f));
        const int32_t height = smaller(room, indicator_height(state));
        lv_obj_set_size(state->indicator, width, height);
        lv_obj_set_pos(state->indicator,
                       within(g.x - width / SLIDER_CENTER_DIVISOR, g.width - width), room - height);
    }
    lv_obj_invalidate(state->root);
}

static void draw_segment(lv_layer_t *layer, lv_draw_rect_dsc_t *rect, const lv_area_t *bounds,
                         int32_t start, int32_t end, int32_t y, int32_t height) {
    if (end > start && height > 0) {
        const lv_area_t area = {
            .x1 = bounds->x1 + start,
            .y1 = bounds->y1 + y,
            .x2 = bounds->x1 + end - 1,
            .y2 = bounds->y1 + y + height - 1,
        };
        lv_draw_rect(layer, rect, &area);
    }
}

static void draw_tracks(m3_tpl_slider_state_t *state, lv_layer_t *layer) {
    const slider_geometry_t g = slider_geometry(state);
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    const bool disabled = state->cfg.disabled;
    lv_area_t bounds;
    lv_obj_get_coords(state->root, &bounds);

    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.radius = m3_dp(d, 8.0f);
    rect.bg_color = disabled ? colors->on_surface : colors->primary;
    rect.bg_opa = (lv_opa_t)(disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER);
    const int32_t top = g.y - g.track_height / 2;
    draw_segment(layer, &rect, &bounds, 0, g.active_end, top, g.track_height);
    rect.bg_color = disabled ? colors->on_surface : colors->secondary_container;
    rect.bg_opa = (lv_opa_t)(disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER);
    draw_segment(layer, &rect, &bounds, g.inactive_start, g.width, top, g.track_height);

    const double interval = state->cfg.step / span(&state->cfg);
    const int32_t travel = g.last - g.first;
    const int32_t dot = m3_dp(d, 4.0f);
    if (dot <= 0 || dot > g.track_height || interval <= 0.0 || travel <= 0 ||
        interval * travel < m3_dp(d, 8.0f)) {
        return;
    }

    rect.radius = LV_RADIUS_CIRCLE;
    rect.bg_opa = (lv_opa_t)(disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER);
    for (double offset = interval * travel; offset < travel - dot; offset += interval * travel) {
        const int32_t start = g.first + (int32_t)round(offset) - dot / 2;
        const int32_t end = start + dot;
        const bool active = end <= g.active_end;
        if (active || start >= g.inactive_start) {
            rect.bg_color = disabled
                                ? colors->on_surface
                                : (active ? colors->on_primary : colors->on_secondary_container);
            draw_segment(layer, &rect, &bounds, start, end, g.y - dot / 2, dot);
        }
    }
}

static void wake_clock(m3_tpl_slider_state_t *state, uint32_t now) {
    if (!state->ticking) {
        state->last_tick = now;
        state->ticking = true;
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void tick(lv_timer_t *timer) {
    m3_tpl_slider_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = fminf((float)(now - state->last_tick) * 0.001f, 0.032f);
    state->last_tick = now;
    const float old_width = state->handle_width.position;
    if (seconds > 0.0f) {
        (void)m3_spring_step(&state->handle_width, seconds);
    }

    const bool was_sliding = state->sliding;
    if (was_sliding) {
        const uint32_t elapsed = now - state->tap_started;
        if (elapsed >= SLIDER_TAP_MS) {
            state->position = state->tap_target;
            state->sliding = false;
        } else {
            const float remaining = 1.0f - (float)elapsed / (float)SLIDER_TAP_MS;
            const float progress = 1.0f - remaining * remaining * remaining;
            state->position = m3_lerp(state->tap_from, state->tap_target, progress);
        }
    }
    if (was_sliding || state->handle_width.position != old_width) {
        render(state);
    }
    if (state->ripple.active) {
        (void)m3_ripple_tick(&state->ripple, now, state->ctx->colors.primary,
                             state->ctx->motion == M3_REDUCED);
    }
    if (!state->sliding && !state->ripple.active &&
        state->handle_width.position == state->handle_width.target &&
        state->handle_width.velocity == 0.0f) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void press_effect(m3_tpl_slider_state_t *state, bool pressed) {
    if (pressed == state->pressed) {
        return;
    }
    state->pressed = pressed;
    const uint32_t now = lv_tick_get();
    m3_spring_target(&state->handle_width, pressed ? 2.0f : 4.0f, state->ctx->motion,
                     M3_FAST_EFFECTS);
    if (pressed) {
        m3_ripple_press(&state->ripple, now);
    } else {
        m3_ripple_release(&state->ripple, now);
    }
    wake_clock(state, now);
}

static void set_value(m3_tpl_slider_state_t *state, float value, bool animate) {
    const bool changed = state->cfg.value != value;
    const float target = fraction(&state->cfg, value);
    state->cfg.value = value;
    state->sliding = animate && state->position != target;
    if (state->sliding) {
        state->tap_from = state->position;
        state->tap_target = target;
        state->tap_started = lv_tick_get();
        wake_clock(state, state->tap_started);
    } else {
        state->position = target;
    }
    render(state);
    if (changed && state->cfg.change != NULL) {
        state->cfg.change(value, state->cfg.user);
    }
}

static bool pointer_point(lv_point_t *point) {
    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) {
        return false;
    }
    lv_indev_get_point(indev, point);
    return true;
}

static bool beyond_slop(const m3_tpl_slider_state_t *state, int32_t x) {
    const int64_t delta = (int64_t)x - state->press_x;
    const int32_t slop = m3_dp(state->ctx->density, 8.0f);
    return delta >= slop || delta <= -slop;
}

static void move_to_pointer(m3_tpl_slider_state_t *state, int32_t x, bool animate) {
    const slider_geometry_t g = slider_geometry(state);
    lv_area_t bounds;
    lv_obj_get_coords(state->root, &bounds);
    if (g.last == g.first) {
        render(state);
        return;
    }
    const double position = ((double)x - bounds.x1 - g.first) / (g.last - g.first);
    set_value(state, snap(&state->cfg, state->cfg.min + position * span(&state->cfg)), animate);
}

static void key_value(m3_tpl_slider_state_t *state, uint32_t key) {
    const m3_tpl_slider_cfg_t *cfg = &state->cfg;
    const double step = cfg->step > 0.0f ? cfg->step : span(cfg) / 100.0;
    double next = cfg->value;
    switch (key) {
    case LV_KEY_LEFT:
    case LV_KEY_DOWN:
        next -= step;
        if (cfg->step > 0.0f && cfg->value == cfg->max) {
            const double previous = cfg->min + (ceil(span(cfg) / step) - 1.0) * step;
            next = fmax(next, previous);
        }
        break;
    case LV_KEY_RIGHT:
    case LV_KEY_UP:
        next += step;
        break;
    case LV_KEY_HOME:
        next = cfg->min;
        break;
    case LV_KEY_END:
        next = cfg->max;
        break;
    default:
        return;
    }
    set_value(state, snap(cfg, next), false);
}

static void feedback_focus(m3_tpl_slider_state_t *state) {
    m3_focus_ring(state->handle, state->ctx->density, state->ctx->colors.secondary,
                  state->focused && !state->cfg.disabled);
}

static void slider_event(lv_event_t *event) {
    if (lv_event_get_target(event) != lv_event_get_current_target(event)) {
        return;
    }
    m3_tpl_slider_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_DELETE:
        lv_timer_delete(state->clock);
        *state = (m3_tpl_slider_state_t){0};
        return;
    case LV_EVENT_DRAW_MAIN:
        draw_tracks(state, lv_event_get_layer(event));
        return;
    case LV_EVENT_SIZE_CHANGED:
        render(state);
        return;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = code == LV_EVENT_FOCUSED;
        feedback_focus(state);
        render(state);
        return;
    default:
        break;
    }
    if (state->cfg.disabled) {
        return;
    }

    lv_point_t point;
    switch (code) {
    case LV_EVENT_PRESSED:
        if (pointer_point(&point)) {
            state->press_x = point.x;
            state->dragging = false;
            press_effect(state, true);
            render(state);
        }
        break;
    case LV_EVENT_PRESSING:
        if (state->pressed && pointer_point(&point) &&
            (state->dragging || beyond_slop(state, point.x))) {
            state->dragging = true;
            move_to_pointer(state, point.x, false);
        }
        break;
    case LV_EVENT_RELEASED:
        if (state->pressed) {
            press_effect(state, false);
            const bool dragging = state->dragging;
            state->dragging = false;
            if (pointer_point(&point)) {
                move_to_pointer(state, point.x, !dragging && !beyond_slop(state, point.x));
            } else {
                render(state);
            }
        }
        break;
    case LV_EVENT_PRESS_LOST:
        press_effect(state, false);
        state->dragging = false;
        render(state);
        break;
    case LV_EVENT_KEY:
        key_value(state, lv_event_get_key(event));
        break;
    default:
        break;
    }
}

static void tint(lv_obj_t *obj, lv_color_t color, lv_opa_t opacity) {
    lv_obj_set_style_bg_color(obj, color, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, opacity, LV_PART_MAIN);
}

void m3_tpl_slider_sync(m3_tpl_slider_state_t *state, const m3_tpl_slider_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }

    m3_tpl_slider_cfg_t next = *cfg;
    if (!isfinite(next.min) || !isfinite(next.max) || next.max <= next.min) {
        next.min = 0.0f;
        next.max = 1.0f;
    }
    if (!isfinite(next.step) || next.step < 0.0f) {
        next.step = 0.0f;
    }
    next.value = snap(&next, next.value);
    const bool replace_position = next.min != state->cfg.min || next.max != state->cfg.max ||
                                  next.step != state->cfg.step || next.value != state->cfg.value ||
                                  next.disabled;
    state->cfg = next;
    if (replace_position) {
        state->sliding = false;
        state->position = fraction(&next, next.value);
    }
    if (next.disabled) {
        press_effect(state, false);
        state->dragging = false;
        lv_obj_add_state(state->root, LV_STATE_DISABLED);
    } else {
        lv_obj_remove_state(state->root, LV_STATE_DISABLED);
    }
    lv_obj_set_clickable(state->root, !next.disabled);
    lv_obj_set_click_focusable(state->root, !next.disabled);

    const m3_colors_t *colors = &state->ctx->colors;
    const lv_opa_t ink = (lv_opa_t)(next.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER);
    tint(state->handle, next.disabled ? colors->on_surface : colors->primary, ink);
    tint(state->start_stop, next.disabled ? colors->on_surface : colors->on_primary, ink);
    tint(state->end_stop, next.disabled ? colors->on_surface : colors->on_secondary_container, ink);
    feedback_focus(state);
    render(state);
}

static lv_obj_t *part(lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    if (obj != NULL) {
        lv_obj_set_clickable(obj, false);
        lv_obj_set_click_focusable(obj, false);
        lv_obj_set_scroll_dir(obj, LV_DIR_NONE);
        lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    }
    return obj;
}

lv_obj_t *m3_tpl_slider_create(lv_obj_t *parent, const m3_context_t *ctx,
                               m3_tpl_slider_state_t *state, const m3_tpl_slider_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL) {
        return NULL;
    }

    *state = (m3_tpl_slider_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    if (state->root == NULL) {
        return NULL;
    }
    state->start_stop = part(state->root);
    state->end_stop = part(state->root);
    state->halo = part(state->root);
    state->handle = part(state->root);
    state->indicator = part(state->root);
    if (state->indicator != NULL) {
        state->label = lv_label_create(state->indicator);
    }
    if (state->start_stop == NULL || state->end_stop == NULL || state->halo == NULL ||
        state->handle == NULL || state->label == NULL) {
        lv_obj_delete(state->root);
        *state = (m3_tpl_slider_state_t){0};
        return NULL;
    }

    state->clock = lv_timer_create(tick, SLIDER_FRAME_MS, state);
    if (state->clock == NULL) {
        lv_obj_delete(state->root);
        *state = (m3_tpl_slider_state_t){0};
        return NULL;
    }
    lv_timer_pause(state->clock);

    const m3_density_t d = ctx->density;
    lv_obj_set_scroll_dir(state->root, LV_DIR_NONE);
    lv_obj_set_overflow_visible(state->root, false);
    lv_obj_set_overflow_visible(state->halo, false);
    lv_obj_set_overflow_visible(state->indicator, false);
    tint(state->halo, ctx->colors.primary, LV_OPA_TRANSP);
    tint(state->indicator, ctx->colors.inverse_surface, LV_OPA_COVER);
    lv_obj_set_style_text_color(state->label, ctx->colors.inverse_on_surface, LV_PART_MAIN);
    lv_obj_set_clickable(state->label, false);
    m3_type_apply(state->label, d, M3_LABEL_MEDIUM, false);
    lv_obj_center(state->label);
    lv_obj_set_hidden(state->indicator, true);

    const int32_t height =
        indicator_height(state) + m3_dp(d, 6.0f) + m3_dp(d, 44.0f) + m3_dp(d, 4.0f);
    lv_obj_set_size(state->root, lv_pct(100), height);
    lv_obj_set_size(state->halo, m3_dp(d, 40.0f), m3_dp(d, 40.0f));
    m3_ripple_init(&state->ripple, state->halo);
    state->handle_width.position = 4.0f;
    m3_spring_target(&state->handle_width, 4.0f, ctx->motion, M3_FAST_EFFECTS);
    lv_obj_add_event_cb(state->root, slider_event, LV_EVENT_ALL, state);
    m3_tpl_slider_sync(state, cfg);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->root);
    }
    return state->root;
}

void m3_tpl_slider_destroy(m3_tpl_slider_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_slider_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const struct {
        const char *label;
        m3_tpl_slider_cfg_t cfg;
    } samples[] = {
        {"Continuous", {.min = 0.0f, .max = 100.0f, .value = 36.0f}},
        {"Discrete", {.min = 0.0f, .max = 100.0f, .value = 75.0f, .step = 25.0f}},
        {"Disabled", {.min = 0.0f, .max = 100.0f, .value = 60.0f, .disabled = true}},
    };

    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
        m3_tpl_slider_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL) {
            return;
        }
        lv_obj_t *row = m3_box(stage);
        if (row == NULL) {
            lv_free(state);
            return;
        }
        lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scroll_dir(row, LV_DIR_NONE);

        lv_obj_t *label = lv_label_create(row);
        if (label != NULL) {
            lv_label_set_text(label, samples[i].label);
            lv_obj_set_style_text_color(label, ctx->colors.on_surface, LV_PART_MAIN);
            m3_type_apply(label, ctx->density, M3_LABEL_MEDIUM, false);
        }
        lv_obj_t *root = m3_tpl_slider_create(row, ctx, state, &samples[i].cfg);
        if (root == NULL) {
            lv_obj_delete(row);
            lv_free(state);
            return;
        }
        lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, state);
    }
}
