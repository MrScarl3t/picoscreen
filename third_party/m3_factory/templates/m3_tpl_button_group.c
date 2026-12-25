#include "m3_tpl_button_group.h"

#include <math.h>

static void wake_clock(m3_tpl_button_group_state_t *state) {
    if (state->clock && !state->clock_running) {
        state->clock_running = true;
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void update_corners(m3_button_group_segment_state_t *segment) {
    const m3_tpl_button_group_state_t *state = segment->group;
    const m3_density_t density = state->ctx->density;
    const bool connected = state->cfg.variant == M3_BUTTON_GROUP_CONNECTED;
    const float inner = connected ? 8.0f : 12.0f;
    const float left = connected && segment->index == 0 ? 20.0f : inner;
    const float right = connected && segment->index + 1 == state->cfg.count ? 20.0f : inner;
    const float amount = fminf(1.0f, fmaxf(0.0f, segment->selection.position));
    const int32_t half_height = m3_dp(density, 40.0f) / 2;
    const int32_t left_px = m3_dp(density, m3_lerp(left, 20.0f, amount));
    const int32_t right_px = m3_dp(density, m3_lerp(right, 20.0f, amount));

    segment->left_radius = left_px < half_height ? left_px : half_height;
    segment->right_radius = right_px < half_height ? right_px : half_height;
    const int32_t clip_radius =
        segment->left_radius > segment->right_radius ? segment->left_radius : segment->right_radius;
    lv_obj_set_style_radius(segment->face, clip_radius, 0);
    lv_obj_set_style_radius(segment->clip, clip_radius, 0);
    lv_obj_invalidate(segment->face);
}

static bool is_selected(const m3_button_group_segment_state_t *segment) {
    return (segment->group->cfg.selected_mask & (UINT32_C(1) << segment->index)) != 0;
}

static void update_appearance(m3_button_group_segment_state_t *segment) {
    const m3_tpl_button_group_state_t *state = segment->group;
    const m3_colors_t *colors = &state->ctx->colors;
    const bool disabled = state->cfg.segments[segment->index].disabled;
    const bool selected = is_selected(segment);
    segment->fill = selected ? colors->secondary : colors->secondary_container;
    segment->ink = selected ? colors->on_secondary : colors->on_secondary_container;

    if (disabled) {
        segment->fill = lv_color_mix(colors->on_surface, colors->surface, M3_DISABLED_CONTAINER);
        segment->ink = colors->on_surface;
    } else {
        const m3_interaction_t interaction = segment->pressed   ? M3_PRESS
                                             : segment->focused ? M3_FOCUS
                                             : segment->hovered ? M3_HOVER
                                                                : M3_REST;
        segment->fill = lv_color_mix(segment->ink, segment->fill, m3_state_alpha(interaction));
    }

    lv_obj_set_style_text_color(segment->label, segment->ink, 0);
    lv_obj_set_style_text_opa(segment->label, disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
    m3_focus_ring(segment->face, state->ctx->density, colors->primary,
                  segment->focused && !disabled);
    lv_obj_invalidate(segment->face);
}

static void update_selection(m3_button_group_segment_state_t *segment, bool immediate) {
    m3_tpl_button_group_state_t *state = segment->group;
    const float target = is_selected(segment) ? 1.0f : 0.0f;
    if (immediate || state->ctx->motion == M3_REDUCED || !state->clock) {
        segment->selection.position = target;
        segment->selection.target = target;
        segment->selection.velocity = 0.0f;
    } else if (segment->selection.target != target) {
        m3_spring_target(&segment->selection, target, state->ctx->motion, M3_FAST_SPATIAL);
        wake_clock(state);
    }
    update_corners(segment);
    update_appearance(segment);
}

static bool spring_moving(const m3_spring_t *spring) {
    return spring->position != spring->target || spring->velocity != 0.0f;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_button_group_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)(now - state->last_tick) / 1000.0f;
    const bool reduced = state->ctx->motion == M3_REDUCED;
    bool active = false;
    state->last_tick = now;

    for (unsigned i = 0; i < state->cfg.count; ++i) {
        m3_button_group_segment_state_t *segment = &state->segments[i];
        m3_spring_t *spring = &segment->selection;
        if (spring_moving(spring)) {
            m3_spring_step(spring, seconds);
            if (fabsf(spring->position - spring->target) < 0.001f &&
                fabsf(spring->velocity) < 0.01f) {
                spring->position = spring->target;
                spring->velocity = 0.0f;
            }
            update_corners(segment);
        }
        if (segment->ripple.active) {
            m3_ripple_tick(&segment->ripple, now, segment->ink, reduced);
        }
        active = active || spring_moving(spring) || segment->ripple.active;
    }

    if (!active) {
        state->clock_running = false;
        lv_timer_pause(timer);
    }
}

static void draw_face(lv_event_t *event) {
    const m3_button_group_segment_state_t *segment = lv_event_get_user_data(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t bounds;
    lv_obj_get_coords(segment->face, &bounds);

    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = segment->fill;
    rect.bg_opa = LV_OPA_COVER;
    const int32_t half_width = lv_area_get_width(&bounds) / 2;
    const int32_t left = LV_MIN(segment->left_radius, half_width);
    const int32_t right = LV_MIN(segment->right_radius, half_width);

    if (left == right) {
        rect.radius = left;
        lv_draw_rect(layer, &rect, &bounds);
        return;
    }

    /* The rounded strips meet the full-height center at their tangent points. */
    lv_area_t piece = bounds;
    if (left > 0) {
        rect.radius = left;
        piece.x2 = bounds.x1 + 2 * left - 1;
        lv_draw_rect(layer, &rect, &piece);
    }
    if (right > 0) {
        rect.radius = right;
        piece = bounds;
        piece.x1 = bounds.x2 - 2 * right + 1;
        lv_draw_rect(layer, &rect, &piece);
    }
    rect.radius = 0;
    piece = bounds;
    piece.x1 += left;
    piece.x2 -= right;
    if (piece.x1 <= piece.x2) {
        lv_draw_rect(layer, &rect, &piece);
    }
}

static void choose_segment(m3_button_group_segment_state_t *segment) {
    m3_tpl_button_group_state_t *state = segment->group;
    const uint32_t bit = UINT32_C(1) << segment->index;
    const uint32_t selected = state->cfg.multi_select ? state->cfg.selected_mask ^ bit : bit;
    if (selected == state->cfg.selected_mask) {
        return;
    }

    state->cfg.selected_mask = selected;
    for (unsigned i = 0; i < state->cfg.count; ++i) {
        update_selection(&state->segments[i], false);
    }
    if (state->cfg.changed) {
        state->cfg.changed(selected, state->cfg.user);
    }
}

static void segment_event(lv_event_t *event) {
    m3_button_group_segment_state_t *segment = lv_event_get_user_data(event);
    m3_tpl_button_group_state_t *state = segment->group;
    if (!state->root || !segment->visible || state->cfg.segments[segment->index].disabled) {
        return;
    }

    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        segment->pressed = true;
        if (state->clock) {
            m3_ripple_press(&segment->ripple, lv_tick_get());
            wake_clock(state);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        segment->pressed = false;
        if (segment->ripple.active) {
            m3_ripple_release(&segment->ripple, lv_tick_get());
            wake_clock(state);
        }
        break;
    case LV_EVENT_FOCUSED:
        segment->focused = true;
        break;
    case LV_EVENT_DEFOCUSED:
        segment->focused = false;
        break;
    case LV_EVENT_HOVER_OVER:
        segment->hovered = true;
        break;
    case LV_EVENT_HOVER_LEAVE:
        segment->hovered = false;
        break;
    case LV_EVENT_CLICKED:
        choose_segment(segment);
        return;
    default:
        return;
    }
    update_appearance(segment);
}

static void create_segment(m3_tpl_button_group_state_t *state, unsigned index) {
    m3_button_group_segment_state_t *segment = &state->segments[index];
    segment->group = state;
    segment->index = index;
    segment->touch = m3_box(state->root);
    segment->face = m3_box(segment->touch);
    lv_obj_set_overflow_visible(segment->touch, true);
    lv_obj_set_clickable(segment->face, false);
    lv_obj_set_click_focusable(segment->face, false);
    lv_obj_set_size(segment->face, lv_pct(100), m3_dp(state->ctx->density, 40.0f));
    lv_obj_center(segment->face);

    segment->clip = m3_box(segment->face);
    lv_obj_set_clickable(segment->clip, false);
    lv_obj_set_click_focusable(segment->clip, false);
    lv_obj_set_overflow_visible(segment->clip, false);
    lv_obj_set_style_clip_corner(segment->clip, true, 0);
    lv_obj_set_size(segment->clip, lv_pct(100), lv_pct(100));
    m3_ripple_init(&segment->ripple, segment->clip);
    segment->label = lv_label_create(segment->clip);
    lv_obj_set_clickable(segment->label, false);
    lv_obj_set_click_focusable(segment->label, false);
    lv_obj_center(segment->label);

    lv_obj_add_event_cb(segment->face, draw_face, LV_EVENT_DRAW_MAIN, segment);
    lv_obj_add_event_cb(segment->touch, segment_event, LV_EVENT_ALL, segment);
    lv_group_t *group = lv_group_get_default();
    if (group) {
        lv_group_add_obj(group, segment->touch);
    }
}

static void clear_interaction(m3_button_group_segment_state_t *segment) {
    segment->pressed = false;
    segment->hovered = false;
    segment->focused = false;
    segment->ripple.active = false;
    segment->ripple.lifting = false;
    lv_obj_set_hidden(segment->ripple.dot, true);
}

static void group_deleted(lv_event_t *event) {
    m3_tpl_button_group_state_t *state = lv_event_get_user_data(event);
    state->root = NULL;
    if (state->clock) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
    state->clock_running = false;

    for (unsigned i = 0; i < M3_BUTTON_GROUP_MAX_SEGMENTS; ++i) {
        m3_button_group_segment_state_t *segment = &state->segments[i];
        if (segment->touch) {
            lv_obj_remove_event_cb(segment->touch, segment_event);
            lv_obj_remove_event_cb(segment->face, draw_face);
            *segment = (m3_button_group_segment_state_t){0};
        }
    }
}

static void measure_slots(const m3_tpl_button_group_cfg_t *cfg, int32_t available, int32_t minimum,
                          int32_t widths[M3_BUTTON_GROUP_MAX_SEGMENTS]) {
    uint32_t weights[M3_BUTTON_GROUP_MAX_SEGMENTS];
    uint32_t total = 0;
    for (unsigned i = 0; i < cfg->count; ++i) {
        const uint16_t weight = cfg->segments[i].weight;
        weights[i] = cfg->weighted && weight ? weight : 1U;
        total += weights[i];
    }

    /* Reserve the touch minimum for slots whose weighted share is too small. */
    bool clamped;
    do {
        clamped = false;
        for (unsigned i = 0; i < cfg->count; ++i) {
            if (weights[i] && (int64_t)available * weights[i] < (int64_t)minimum * total) {
                widths[i] = minimum;
                available -= minimum;
                total -= weights[i];
                weights[i] = 0;
                clamped = true;
            }
        }
    } while (clamped);

    uint32_t prefix = 0;
    int32_t previous = 0;
    for (unsigned i = 0; i < cfg->count; ++i) {
        if (weights[i]) {
            prefix += weights[i];
            const int32_t edge = (int32_t)((int64_t)available * prefix / total);
            widths[i] = edge - previous;
            previous = edge;
        }
    }
}

lv_obj_t *m3_tpl_button_group_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_button_group_state_t *state,
                                     const m3_tpl_button_group_cfg_t *cfg) {
    if (!parent || !ctx || !state || !cfg) {
        return NULL;
    }
    *state = (m3_tpl_button_group_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    if (!state->root) {
        return NULL;
    }
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_add_event_cb(state->root, group_deleted, LV_EVENT_DELETE, state);
    state->clock = lv_timer_create(tick, 16, state);
    if (state->clock) {
        lv_timer_pause(state->clock);
    }
    m3_tpl_button_group_sync(state, cfg);
    return state->root;
}

void m3_tpl_button_group_sync(m3_tpl_button_group_state_t *state,
                              const m3_tpl_button_group_cfg_t *cfg) {
    if (!state || !state->root || !cfg) {
        return;
    }

    state->cfg = *cfg;
    state->cfg.count = LV_MIN(state->cfg.count, (unsigned)M3_BUTTON_GROUP_MAX_SEGMENTS);
    const unsigned count = state->cfg.count;
    state->cfg.selected_mask &= (UINT32_C(1) << count) - 1U;
    if (!state->cfg.multi_select) {
        /* Retain the lowest selected index when switching to exclusive selection. */
        const uint32_t selected = state->cfg.selected_mask;
        state->cfg.selected_mask = selected & (0U - selected);
    }

    const m3_density_t density = state->ctx->density;
    const int32_t minimum = m3_dp(density, 48.0f);
    const int32_t gap =
        m3_dp(density, state->cfg.variant == M3_BUTTON_GROUP_CONNECTED ? 2.0f : 8.0f);
    const int32_t gaps = count > 0 ? ((int32_t)count - 1) * gap : 0;
    const float width_dp = state->cfg.width_dp ? (float)state->cfg.width_dp : 288.0f;
    const int32_t width = LV_MAX(m3_dp(density, width_dp), (int32_t)count * minimum + gaps);
    lv_obj_set_size(state->root, width, minimum);

    int32_t widths[M3_BUTTON_GROUP_MAX_SEGMENTS] = {0};
    measure_slots(&state->cfg, width - gaps, minimum, widths);
    int32_t x = 0;
    for (unsigned i = 0; i < count; ++i) {
        m3_button_group_segment_state_t *segment = &state->segments[i];
        const m3_button_group_segment_cfg_t *item = &state->cfg.segments[i];
        const bool first_sync = !segment->visible;
        if (!segment->touch) {
            create_segment(state, i);
        }
        segment->visible = true;
        lv_obj_set_hidden(segment->touch, false);
        lv_obj_set_pos(segment->touch, x, 0);
        lv_obj_set_size(segment->touch, widths[i], minimum);
        lv_obj_set_clickable(segment->touch, !item->disabled);
        lv_obj_set_click_focusable(segment->touch, !item->disabled);
        if (item->disabled) {
            lv_obj_add_state(segment->touch, LV_STATE_DISABLED);
            clear_interaction(segment);
        } else {
            lv_obj_remove_state(segment->touch, LV_STATE_DISABLED);
            segment->focused = lv_obj_has_state(segment->touch, LV_STATE_FOCUSED);
        }
        lv_label_set_text(segment->label, item->label ? item->label : "");
        m3_type_apply(segment->label, density, M3_LABEL_LARGE, false);
        update_selection(segment, first_sync);
        x += widths[i] + gap;
    }
    for (unsigned i = count; i < M3_BUTTON_GROUP_MAX_SEGMENTS; ++i) {
        m3_button_group_segment_state_t *segment = &state->segments[i];
        if (segment->visible) {
            segment->visible = false;
            clear_interaction(segment);
            lv_obj_set_hidden(segment->touch, true);
        }
    }
}

void m3_tpl_button_group_destroy(m3_tpl_button_group_state_t *state) {
    if (state && state->root) {
        lv_obj_delete(state->root);
    }
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void preview(lv_obj_t *stage, const m3_context_t *ctx, const char *caption,
                    const m3_tpl_button_group_cfg_t *cfg) {
    m3_tpl_button_group_state_t *state = lv_malloc(sizeof(*state));
    if (!state) {
        return;
    }

    lv_obj_t *label = lv_label_create(stage);
    lv_label_set_text(label, caption);
    m3_type_apply(label, ctx->density, M3_TITLE_SMALL, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface, 0);
    lv_obj_t *root = m3_tpl_button_group_create(stage, ctx, state, cfg);
    if (root) {
        lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, state);
    } else {
        lv_free(state);
        lv_obj_delete(label);
    }
}

void m3_tpl_button_group_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const m3_tpl_button_group_cfg_t connected = {
        .variant = M3_BUTTON_GROUP_CONNECTED,
        .width_dp = 272,
        .count = 3,
        .segments = {{.label = "Day"}, {.label = "Week"}, {.label = "Month"}},
        .selected_mask = 2,
    };
    const m3_tpl_button_group_cfg_t spaced = {
        .variant = M3_BUTTON_GROUP_SPACED,
        .width_dp = 272,
        .count = 4,
        .segments = {{.label = "Grid", .weight = 1},
                     {.label = "Timeline", .weight = 2},
                     {.label = "Map", .weight = 1},
                     {.label = "List", .weight = 1, .disabled = true}},
        .selected_mask = 5,
        .weighted = true,
        .multi_select = true,
    };
    preview(stage, ctx, "Connected · Single selection", &connected);
    preview(stage, ctx, "Spaced · Multiple selection", &spaced);
}
