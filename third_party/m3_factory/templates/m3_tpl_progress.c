#include "m3_tpl_progress.h"

#include <math.h>

static const float full_turn = 6.28318530718f;

typedef struct {
    float x, y, radius, length, wavelength, amplitude, phase, step;
    int32_t stroke;
} progress_path_t;

static float clamp_value(float value) {
    if (!(value > 0.0f))
        return 0.0f;
    return fminf(value, 1.0f);
}

float m3_tpl_progress_offset(float distance, float phase, float wavelength, float amplitude,
                             bool active) {
    if (!active || wavelength <= 0.0f || amplitude <= 0.0f)
        return 0.0f;
    return amplitude * sinf(full_turn * (distance / wavelength - phase));
}

static lv_point_precise_t path_point(const progress_path_t *path, float distance, bool active) {
    float offset =
        m3_tpl_progress_offset(distance, path->phase, path->wavelength, path->amplitude, active);
    float x = path->x + distance;
    float y = path->y + offset;
    if (path->radius > 0.0f) {
        float angle = full_turn * (distance / path->length);
        float radius = path->radius + offset;
        x = path->x + radius * sinf(angle);
        y = path->y - radius * cosf(angle);
    }
    return (lv_point_precise_t){(lv_value_precise_t)roundf(x), (lv_value_precise_t)roundf(y)};
}

static void draw_dot(lv_layer_t *layer, lv_point_precise_t center, int32_t diameter,
                     lv_color_t color) {
    int32_t lead = (diameter - 1) / 2;
    lv_area_t area = {.x1 = (int32_t)center.x - lead, .y1 = (int32_t)center.y - lead};
    area.x2 = area.x1 + diameter - 1;
    area.y2 = area.y1 + diameter - 1;

    lv_draw_rect_dsc_t dot;
    lv_draw_rect_dsc_init(&dot);
    dot.bg_color = color;
    dot.bg_opa = LV_OPA_COVER;
    dot.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &dot, &area);
}

static void draw_segment(lv_layer_t *layer, const progress_path_t *path, float start, float end,
                         lv_color_t color, bool active) {
    if (end <= start)
        return;
    if (end - start < 1.0f) {
        draw_dot(layer, path_point(path, (start + end) * 0.5f, active), path->stroke, color);
        return;
    }

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = color;
    line.opa = LV_OPA_COVER;
    line.width = path->stroke;
    line.round_start = 1;
    line.round_end = 1;

    bool curved = path->radius > 0.0f || (active && path->amplitude > 0.0f);
    float step = curved ? path->step : end - start;
    line.p1 = path_point(path, start, active);
    for (float distance = start; distance < end;) {
        distance = fminf(distance + step, end);
        line.p2 = path_point(path, distance, active);
        if (line.p1.x != line.p2.x || line.p1.y != line.p2.y)
            lv_draw_line(layer, &line);
        line.p1 = line.p2;
    }
}

static void draw_linear(lv_layer_t *layer, const m3_tpl_progress_state_t *state,
                        const progress_path_t *path, float clearance, int32_t stop) {
    const m3_colors_t *colors = &state->ctx->colors;
    float start = 0.0f;
    float end = path->length * clamp_value(state->value.position);
    if (state->cfg.indeterminate) {
        float travel = (1.0f - cosf(full_turn * state->phase)) * 0.5f;
        start = path->length * m3_lerp(0.08f, 0.64f, travel);
        end = start + path->length * 0.28f;
        draw_segment(layer, path, 0.0f, start - clearance, colors->secondary_container, false);
    }

    float track_start = end > 0.0f ? end + clearance : 0.0f;
    draw_segment(layer, path, track_start, path->length, colors->secondary_container, false);
    draw_segment(layer, path, start, end, colors->primary, true);
    if (!state->cfg.indeterminate && track_start < path->length)
        draw_dot(layer, path_point(path, path->length, false), stop, colors->primary);
}

static void draw_circular(lv_layer_t *layer, const m3_tpl_progress_state_t *state,
                          const progress_path_t *path, float clearance) {
    const m3_colors_t *colors = &state->ctx->colors;
    float start = 0.0f;
    float end = path->length * clamp_value(state->value.position);
    if (state->cfg.indeterminate) {
        start = path->length * (state->phase + 0.125f);
        end = start + path->length * 0.28f;
    }

    if (end == start) {
        draw_segment(layer, path, 0.0f, path->length, colors->secondary_container, false);
    } else {
        draw_segment(layer, path, end + clearance, start + path->length - clearance,
                     colors->secondary_container, false);
        draw_segment(layer, path, start, end, colors->primary, true);
    }
}

static void draw_progress(lv_event_t *event) {
    const m3_tpl_progress_state_t *state = lv_event_get_user_data(event);
    m3_density_t density = state->ctx->density;
    int32_t stroke = m3_dp(density, 4);
    int32_t amplitude = state->cfg.wavy ? m3_dp(density, 3) : 0;
    lv_area_t bounds;
    lv_obj_get_coords(state->root, &bounds);

    if (stroke <= 0)
        return;

    progress_path_t path = {
        .stroke = stroke,
        .amplitude = (float)amplitude,
        .phase = state->phase,
        .step = fmaxf(1.0f, (float)m3_dp(density, 2)),
    };
    float width = (float)lv_area_get_width(&bounds);
    float height = (float)lv_area_get_height(&bounds);
    float clearance = (float)(m3_dp(density, 4) + stroke);
    lv_layer_t *layer = lv_event_get_layer(event);
    float inset = (float)(stroke - 1) * 0.5f;

    if (state->cfg.variant == M3_PROGRESS_CIRCULAR) {
        path.x = (float)bounds.x1 + (width - 1.0f) * 0.5f;
        path.y = (float)bounds.y1 + (height - 1.0f) * 0.5f;
        path.radius = (fminf(width, height) - 1.0f) * 0.5f - inset - path.amplitude;
        if (path.radius <= 0.0f)
            return;
        path.length = full_turn * path.radius;
        path.wavelength = path.length / 8.0f;
        draw_circular(layer, state, &path, clearance);
    } else {
        path.x = (float)bounds.x1 + inset;
        path.y = (float)bounds.y1 + (height - 1.0f) * 0.5f;
        path.length = width - (float)stroke;
        path.wavelength = (float)m3_dp(density, state->cfg.indeterminate ? 20 : 40);
        if (path.length > 0.0f)
            draw_linear(layer, state, &path, clearance, m3_dp(density, 4));
    }
}

static void stop_clock(m3_tpl_progress_state_t *state) {
    if (state->clock) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
}

static bool phase_moves(const m3_tpl_progress_state_t *state) {
    return state->cfg.indeterminate || (state->cfg.wavy && state->value.position > 0.0f);
}

static bool value_moves(const m3_tpl_progress_state_t *state) {
    return state->value.position != state->value.target || state->value.velocity != 0.0f;
}

static void settle_value(m3_tpl_progress_state_t *state) {
    state->value.position = state->value.target;
    state->value.velocity = 0.0f;
}

static void tick_progress(lv_timer_t *timer) {
    m3_tpl_progress_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    float elapsed = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;

    if (state->ctx->motion == M3_REDUCED) {
        settle_value(state);
        stop_clock(state);
    } else {
        if (value_moves(state)) {
            (void)m3_spring_step(&state->value, fminf(elapsed, 0.05f));
            if (fabsf(state->value.position - state->value.target) < 0.0001f &&
                fabsf(state->value.velocity) < 0.001f)
                settle_value(state);
        }
        if (phase_moves(state)) {
            state->phase += elapsed * 0.8f;
            state->phase -= floorf(state->phase);
        } else if (!value_moves(state)) {
            stop_clock(state);
        }
    }
    lv_obj_invalidate(state->root);
}

static void delete_progress(lv_event_t *event) {
    m3_tpl_progress_state_t *state = lv_event_get_user_data(event);
    stop_clock(state);
    state->root = NULL;
    state->ctx = NULL;
    if (state->demo_owned)
        lv_free(state);
}

lv_obj_t *m3_tpl_progress_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_progress_state_t *state, const m3_tpl_progress_cfg_t *cfg) {
    if (!parent || !ctx || !state || !cfg)
        return NULL;

    m3_tpl_progress_cfg_t initial = *cfg;
    float value = clamp_value(initial.value);
    *state = (m3_tpl_progress_state_t){
        .ctx = ctx,
        .value = {.position = value, .target = value},
    };
    state->root = m3_box(parent);
    if (!state->root)
        return NULL;

    lv_obj_set_width(state->root, m3_dp(ctx->density, 240));
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, false);
    lv_obj_add_event_cb(state->root, draw_progress, LV_EVENT_DRAW_MAIN, state);
    lv_obj_add_event_cb(state->root, delete_progress, LV_EVENT_DELETE, state);
    m3_tpl_progress_sync(state, &initial);
    return state->root;
}

void m3_tpl_progress_sync(m3_tpl_progress_state_t *state, const m3_tpl_progress_cfg_t *cfg) {
    if (!state || !state->root || !cfg)
        return;

    m3_progress_variant_t previous = state->cfg.variant;
    state->cfg = *cfg;
    state->cfg.value = clamp_value(cfg->value);

    m3_density_t density = state->ctx->density;
    if (state->cfg.variant == M3_PROGRESS_CIRCULAR) {
        int32_t diameter = m3_dp(density, state->cfg.wavy ? 48 : 40);
        lv_obj_set_size(state->root, diameter, diameter);
    } else {
        int32_t amplitude = state->cfg.wavy ? m3_dp(density, 3) : 0;
        const int32_t progress_height = m3_dp(density, 4) + 2 * amplitude;
        lv_obj_set_height(state->root, progress_height);
        if (previous == M3_PROGRESS_CIRCULAR)
            lv_obj_set_width(state->root, m3_dp(density, 240));
    }

    bool reduced = state->ctx->motion == M3_REDUCED;
    if (reduced || state->cfg.indeterminate) {
        state->value.target = state->cfg.value;
        settle_value(state);
    } else if (state->value.target != state->cfg.value) {
        m3_spring_target(&state->value, state->cfg.value, M3_STANDARD, M3_DEFAULT_EFFECTS);
    }

    if (reduced || (!value_moves(state) && !phase_moves(state))) {
        stop_clock(state);
    } else if (!state->clock) {
        state->last_tick = lv_tick_get();
        state->clock = lv_timer_create(tick_progress, 16, state);
        if (!state->clock)
            settle_value(state);
    }
    lv_obj_invalidate(state->root);
}

void m3_tpl_progress_destroy(m3_tpl_progress_state_t *state) {
    if (state && state->root)
        lv_obj_delete(state->root);
}

static void demo_label(lv_obj_t *parent, const m3_context_t *ctx, const char *text,
                       m3_type_role_t role) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    m3_type_apply(label, ctx->density, role, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface, 0);
}

static void demo_variants(lv_obj_t *stage, const m3_context_t *ctx, m3_progress_variant_t variant) {
    static const char *const labels[] = {"Straight", "Wavy", "Loading", "Wavy loading"};
    bool circular = variant == M3_PROGRESS_CIRCULAR;
    lv_obj_t *section = m3_box(stage);
    lv_obj_set_size(section, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(section, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(section, m3_dp(ctx->density, 8), 0);
    demo_label(section, ctx, circular ? "Circular" : "Linear", M3_TITLE_SMALL);

    for (unsigned row_index = 0; row_index < 2; ++row_index) {
        lv_obj_t *row = m3_box(section);
        lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(row, m3_dp(ctx->density, 12), 0);

        for (unsigned column = 0; column < 2; ++column) {
            unsigned index = 2 * row_index + column;
            lv_obj_t *sample = m3_box(row);
            lv_obj_set_size(sample, 0, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(sample, 1);
            lv_obj_set_flex_flow(sample, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(sample, LV_FLEX_ALIGN_START,
                                  circular ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_style_pad_row(sample, m3_dp(ctx->density, 4), 0);
            demo_label(sample, ctx, labels[index], M3_LABEL_SMALL);

            m3_tpl_progress_cfg_t cfg = {
                .variant = variant,
                .value = column == 0 ? 0.38f : 0.72f,
                .indeterminate = row_index != 0,
                .wavy = column != 0,
            };
            m3_tpl_progress_state_t *state = lv_malloc(sizeof(*state));
            if (!state)
                continue;
            lv_obj_t *indicator = m3_tpl_progress_create(sample, ctx, state, &cfg);
            if (!indicator) {
                lv_free(state);
                continue;
            }

            state->demo_owned = true;
            if (!circular)
                lv_obj_set_width(indicator, lv_pct(100));
        }
    }
}

void m3_tpl_progress_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    demo_variants(stage, ctx, M3_PROGRESS_LINEAR);
    demo_variants(stage, ctx, M3_PROGRESS_CIRCULAR);
}
