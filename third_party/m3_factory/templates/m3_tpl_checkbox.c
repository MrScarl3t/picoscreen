#include "m3_tpl_checkbox.h"

static lv_opa_t opacity(float fraction, lv_opa_t maximum) {
    if (fraction <= 0.0f) {
        return LV_OPA_TRANSP;
    }
    if (fraction >= 1.0f) {
        return maximum;
    }
    return (lv_opa_t)(fraction * (float)maximum + 0.5f);
}

static lv_color_t interaction_ink(const m3_tpl_checkbox_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    return state->cfg.value == M3_CHECKBOX_UNCHECKED ? colors->on_surface : colors->primary;
}

static void refresh_interaction(m3_tpl_checkbox_state_t *state) {
    const bool enabled = !state->cfg.disabled;
    const lv_color_t ink = interaction_ink(state);
    m3_interaction_t interaction = M3_REST;
    if (enabled && !state->pressed) {
        if (state->hover) {
            interaction = M3_HOVER;
        } else if (state->focused) {
            interaction = M3_FOCUS;
        }
    }

    lv_obj_set_style_bg_color(state->layer, ink, 0);
    lv_obj_set_style_bg_opa(state->layer, m3_state_alpha(interaction), 0);
    m3_focus_ring(state->layer, state->ctx->density, state->ctx->colors.secondary,
                  enabled && state->focused);
}

static void refresh_box(m3_tpl_checkbox_state_t *state) {
    const float selected = state->check.position + state->dash.position;
    const m3_colors_t *colors = &state->ctx->colors;
    const bool disabled = state->cfg.disabled;
    const lv_opa_t maximum = disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    lv_obj_set_style_bg_color(state->box, disabled ? colors->on_surface : colors->primary, 0);
    lv_obj_set_style_bg_opa(state->box, opacity(selected, maximum), 0);
    lv_obj_set_style_border_color(state->box,
                                  disabled ? colors->on_surface : colors->on_surface_variant, 0);
    lv_obj_set_style_border_opa(state->box, opacity(1.0f - selected, maximum), 0);
    lv_obj_invalidate(state->box);
}

static void draw_mark(lv_layer_t *layer, const lv_area_t *area, lv_draw_line_dsc_t *line,
                      const lv_point_t *points, unsigned count, float amount) {
    line->opa = opacity(amount, LV_OPA_COVER);
    if (line->opa == LV_OPA_TRANSP) {
        return;
    }

    for (unsigned index = 1; index < count; ++index) {
        line->p1.x = (lv_value_precise_t)(area->x1 + points[index - 1].x);
        line->p1.y = (lv_value_precise_t)(area->y1 + points[index - 1].y);
        line->p2.x = (lv_value_precise_t)(area->x1 + points[index].x);
        line->p2.y = (lv_value_precise_t)(area->y1 + points[index].y);
        lv_draw_line(layer, line);
    }
}

static void draw_marks(lv_event_t *event) {
    const m3_tpl_checkbox_state_t *state = lv_event_get_user_data(event);
    const m3_colors_t *colors = &state->ctx->colors;
    lv_draw_line_dsc_t line;
    lv_area_t area;
    lv_obj_get_coords(state->box, &area);
    lv_draw_line_dsc_init(&line);
    line.color = state->cfg.disabled ? colors->surface : colors->on_primary;
    line.width = m3_dp(state->ctx->density, 2.0f);
    line.round_start = true;
    line.round_end = true;
    lv_layer_t *layer = lv_event_get_layer(event);
    draw_mark(layer, &area, &line, state->check_points, 3, state->check.position);
    draw_mark(layer, &area, &line, state->dash_points, 2, state->dash.position);
}

static void set_mark_target(m3_spring_t *spring, float target,
                            const m3_tpl_checkbox_state_t *state) {
    if (state->ctx->motion == M3_REDUCED || state->clock == NULL) {
        spring->target = target;
        spring->position = target;
        spring->velocity = 0.0f;
    } else if (spring->target != target) {
        m3_spring_target(spring, target, state->ctx->motion, M3_FAST_EFFECTS);
    }
}

static bool mark_moving(const m3_spring_t *spring) {
    return spring->position != spring->target || spring->velocity != 0.0f;
}

static void start_clock(m3_tpl_checkbox_state_t *state) {
    if (state->clock != NULL) {
        state->last_tick = lv_tick_get();
        lv_timer_resume(state->clock);
    }
}

static void tick(lv_timer_t *clock) {
    m3_tpl_checkbox_state_t *state = lv_timer_get_user_data(clock);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;

    if (mark_moving(&state->check) || mark_moving(&state->dash)) {
        if (mark_moving(&state->check)) {
            m3_spring_step(&state->check, seconds);
        }
        if (mark_moving(&state->dash)) {
            m3_spring_step(&state->dash, seconds);
        }
        refresh_box(state);
    }
    if (state->ripple.active && !state->cfg.disabled) {
        m3_ripple_tick(&state->ripple, now, interaction_ink(state),
                       state->ctx->motion == M3_REDUCED);
    }
    if (!mark_moving(&state->check) && !mark_moving(&state->dash) && !state->ripple.active) {
        lv_timer_pause(clock);
    }
}

static void activate(m3_tpl_checkbox_state_t *state) {
    m3_tpl_checkbox_cfg_t cfg = state->cfg;
    switch (cfg.value) {
    case M3_CHECKBOX_CHECKED:
        cfg.value = cfg.tristate ? M3_CHECKBOX_INDETERMINATE : M3_CHECKBOX_UNCHECKED;
        break;
    case M3_CHECKBOX_INDETERMINATE:
        cfg.value = cfg.tristate ? M3_CHECKBOX_UNCHECKED : M3_CHECKBOX_CHECKED;
        break;
    default:
        cfg.value = M3_CHECKBOX_CHECKED;
        break;
    }
    m3_tpl_checkbox_sync(state, &cfg);
    if (cfg.change != NULL) {
        cfg.change(cfg.value, cfg.user);
    }
}

static void root_event(lv_event_t *event) {
    m3_tpl_checkbox_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        if (state->clock != NULL) {
            lv_timer_delete(state->clock);
        }
        *state = (m3_tpl_checkbox_state_t){0};
        return;
    }

    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        state->focused = code == LV_EVENT_FOCUSED;
    } else if (state->cfg.disabled) {
        return;
    } else if (code == LV_EVENT_CLICKED ||
               (code == LV_EVENT_KEY && lv_event_get_key(event) == ' ')) {
        activate(state);
        return;
    } else if (code == LV_EVENT_PRESSED) {
        state->pressed = true;
        if (state->clock != NULL) {
            m3_ripple_press(&state->ripple, lv_tick_get());
            start_clock(state);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        state->pressed = false;
        if (state->ripple.active) {
            m3_ripple_release(&state->ripple, lv_tick_get());
            start_clock(state);
        }
    } else if (code == LV_EVENT_HOVER_OVER || code == LV_EVENT_HOVER_LEAVE) {
        state->hover = code == LV_EVENT_HOVER_OVER;
    } else {
        return;
    }
    refresh_interaction(state);
}

lv_obj_t *m3_tpl_checkbox_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_checkbox_state_t *state, const m3_tpl_checkbox_cfg_t *cfg) {
    const m3_density_t d = ctx->density;
    const float check = cfg->value == M3_CHECKBOX_CHECKED ? 1.0f : 0.0f;
    const float dash = cfg->value == M3_CHECKBOX_INDETERMINATE ? 1.0f : 0.0f;
    *state = (m3_tpl_checkbox_state_t){
        .ctx = ctx,
        .check = {.position = check, .target = check},
        .dash = {.position = dash, .target = dash},
        .check_points = {{m3_dp(d, 4.0f), m3_dp(d, 9.0f)},
                         {m3_dp(d, 7.0f), m3_dp(d, 12.0f)},
                         {m3_dp(d, 14.0f), m3_dp(d, 5.0f)}},
        .dash_points = {{m3_dp(d, 5.0f), m3_dp(d, 9.0f)}, {m3_dp(d, 13.0f), m3_dp(d, 9.0f)}},
    };

    state->root = m3_box(parent);
    if (state->root == NULL) {
        return NULL;
    }
    lv_obj_set_size(state->root, LV_SIZE_CONTENT, m3_dp(d, 48.0f));
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(state->root, 0, 0);
    lv_obj_set_style_pad_column(state->root, m3_dp(d, 4.0f), 0);

    state->target = m3_box(state->root);
    lv_obj_set_size(state->target, m3_dp(d, 48.0f), m3_dp(d, 48.0f));
    lv_obj_set_clickable(state->target, false);
    lv_obj_set_scrollable(state->target, false);
    const int32_t focus_extent =
        m3_dp(d, (float)M3_FOCUS_GAP_DP) + m3_dp(d, (float)M3_FOCUS_RING_DP);
    lv_obj_set_overflow_visible(state->target, true);
    lv_obj_set_ext_draw_size(state->target, focus_extent);
    lv_obj_refresh_ext_draw_size(state->target);
    lv_obj_set_ext_draw_size(state->root, focus_extent);
    lv_obj_refresh_ext_draw_size(state->root);
    state->layer = m3_box(state->target);
    lv_obj_set_size(state->layer, m3_dp(d, 40.0f), m3_dp(d, 40.0f));
    lv_obj_center(state->layer);
    lv_obj_set_style_radius(state->layer, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(state->layer, true, 0);
    lv_obj_set_clickable(state->layer, false);
    lv_obj_set_scrollable(state->layer, false);
    m3_ripple_init(&state->ripple, state->layer);
    if (state->ripple.dot != NULL) {
        lv_obj_set_clickable(state->ripple.dot, false);
    }

    state->box = m3_box(state->target);
    lv_obj_set_size(state->box, m3_dp(d, 18.0f), m3_dp(d, 18.0f));
    lv_obj_center(state->box);
    lv_obj_set_style_radius(state->box, m3_dp(d, 2.0f), 0);
    lv_obj_set_style_border_width(state->box, m3_dp(d, 2.0f), 0);
    lv_obj_set_clickable(state->box, false);
    lv_obj_set_scrollable(state->box, false);
    lv_obj_add_event_cb(state->box, draw_marks, LV_EVENT_DRAW_MAIN_END, state);

    state->label = lv_label_create(state->root);
    lv_obj_set_clickable(state->label, false);
    m3_type_apply(state->label, d, M3_BODY_LARGE, false);

    state->clock = lv_timer_create(tick, 16, state);
    if (state->clock != NULL) {
        lv_timer_pause(state->clock);
    }
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_ALL, state);
    m3_tpl_checkbox_sync(state, cfg);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->root);
    }
    return state->root;
}

void m3_tpl_checkbox_sync(m3_tpl_checkbox_state_t *state, const m3_tpl_checkbox_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }

    state->cfg = *cfg;
    const bool enabled = !cfg->disabled;
    lv_obj_set_clickable(state->root, enabled);
    lv_obj_set_click_focusable(state->root, enabled);
    lv_obj_set_state(state->root, LV_STATE_DISABLED, !enabled);
    if (!enabled) {
        state->pressed = false;
        state->hover = false;
        state->ripple.active = false;
        state->ripple.lifting = false;
        if (state->ripple.dot != NULL) {
            lv_obj_set_hidden(state->ripple.dot, true);
        }
    }

    const char *label = cfg->label != NULL ? cfg->label : "";
    if (label != lv_label_get_text(state->label)) {
        lv_label_set_text(state->label, label);
    }
    state->cfg.label = lv_label_get_text(state->label);
    lv_obj_set_hidden(state->label, label[0] == '\0');
    lv_obj_set_style_text_color(state->label, state->ctx->colors.on_surface, 0);
    lv_obj_set_style_text_opa(state->label, enabled ? LV_OPA_COVER : M3_DISABLED_CONTENT, 0);
    set_mark_target(&state->check, cfg->value == M3_CHECKBOX_CHECKED ? 1.0f : 0.0f, state);
    set_mark_target(&state->dash, cfg->value == M3_CHECKBOX_INDETERMINATE ? 1.0f : 0.0f, state);
    refresh_box(state);
    refresh_interaction(state);
    if (mark_moving(&state->check) || mark_moving(&state->dash)) {
        start_clock(state);
    }
}

void m3_tpl_checkbox_destroy(m3_tpl_checkbox_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_demo_state(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_checkbox_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const m3_tpl_checkbox_cfg_t examples[] = {
        {.label = "Unchecked", .value = M3_CHECKBOX_UNCHECKED, .tristate = true},
        {.label = "Checked", .value = M3_CHECKBOX_CHECKED, .tristate = true},
        {.label = "Indeterminate", .value = M3_CHECKBOX_INDETERMINATE, .tristate = true},
        {.label = "Disabled unchecked", .value = M3_CHECKBOX_UNCHECKED, .disabled = true},
        {.label = "Disabled checked", .value = M3_CHECKBOX_CHECKED, .disabled = true},
        {.label = "Focused", .value = M3_CHECKBOX_CHECKED},
    };
    const size_t count = sizeof(examples) / sizeof(examples[0]);
    const m3_density_t d = ctx->density;

    lv_obj_t *grid = m3_box(stage);
    if (grid == NULL) {
        return;
    }
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(grid, m3_dp(d, 24.0f), 0);
    lv_obj_t *columns[2] = {m3_box(grid), m3_box(grid)};
    if (columns[0] == NULL || columns[1] == NULL) {
        return;
    }
    for (unsigned column = 0; column < 2U; ++column) {
        lv_obj_set_size(columns[column], LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(columns[column], LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(columns[column], LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_all(columns[column], m3_dp(d, 4.0f), 0);
        lv_obj_set_style_pad_row(columns[column], m3_dp(d, 4.0f), 0);
    }

    const size_t per_column = (count + 1U) / 2U;
    for (size_t index = 0; index < count; ++index) {
        m3_tpl_checkbox_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL) {
            return;
        }
        lv_obj_t *column = index < per_column ? columns[0] : columns[1];
        lv_obj_t *root = m3_tpl_checkbox_create(column, ctx, state, &examples[index]);
        if (root == NULL) {
            lv_free(state);
            return;
        }
        lv_obj_add_event_cb(root, free_demo_state, LV_EVENT_DELETE, state);
        if (index + 1U == count) {
            lv_obj_send_event(root, LV_EVENT_FOCUSED, NULL);
        }
    }
}
