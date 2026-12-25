#include "m3_tpl_segmented_button.h"

#include <math.h>

static uint32_t item_bit(size_t index) {
    return UINT32_C(1) << index;
}

static uint32_t normalize_selection(const m3_tpl_segmented_button_cfg_t *cfg) {
    const uint32_t selected = cfg->selected & (item_bit(cfg->count) - UINT32_C(1));
    if (cfg->multiple || cfg->count == 0) {
        return selected;
    }
    if (selected != 0) {
        return selected & (UINT32_C(0) - selected);
    }
    for (size_t i = 0; i < cfg->count; ++i) {
        if (!cfg->items[i].disabled) {
            return item_bit(i);
        }
    }
    return item_bit(0);
}

static bool is_last(const m3_segmented_button_segment_t *segment) {
    return segment->index + 1 == segment->owner->cfg.count;
}

static int32_t face_radius(const m3_segmented_button_segment_t *segment) {
    const float radius = fminf(20.0f, fmaxf(0.0f, segment->corner.position));
    return m3_dp(segment->owner->ctx->density, radius);
}

static void draw_shape(lv_layer_t *layer, const lv_area_t *area, lv_color_t color, int32_t radius,
                       bool first, bool last) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = color;
    rect.bg_opa = LV_OPA_COVER;
    rect.radius = radius;
    lv_draw_rect(layer, &rect, area);

    if (radius > 0 && first != last) {
        lv_area_t square = *area;
        const int32_t middle = area->x1 + lv_area_get_width(area) / 2;
        if (first) {
            square.x1 = middle;
        } else {
            square.x2 = middle;
        }
        rect.radius = 0;
        lv_draw_rect(layer, &rect, &square);
    }
}

static void draw_face(lv_event_t *event) {
    const m3_segmented_button_segment_t *segment = lv_event_get_user_data(event);
    const int32_t outline = segment->owner->outline;
    const bool first = segment->index == 0;
    const bool last = is_last(segment);
    const int32_t radius = face_radius(segment);
    const float alpha = fminf(255.0f, fmaxf(0.0f, segment->effects.position));
    const lv_color_t fill = lv_color_mix(segment->ink, segment->fill, (lv_opa_t)(alpha + 0.5f));
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(segment->face, &area);
    draw_shape(layer, &area, segment->stroke, radius, first, last);

    /* Each segment owns its trailing outline. Only the first owns a leading outline. */
    area.y1 += outline;
    area.y2 -= outline;
    if ((segment->border_sides & LV_BORDER_SIDE_LEFT) != 0) {
        area.x1 += outline;
    }
    if ((segment->border_sides & LV_BORDER_SIDE_RIGHT) != 0) {
        area.x2 -= outline;
    }
    draw_shape(layer, &area, fill, radius > outline ? radius - outline : 0, first, last);
}

static bool spring_is_moving(const m3_spring_t *spring) {
    return fabsf(spring->target - spring->position) > 0.001f || fabsf(spring->velocity) > 0.001f;
}

static void set_target(m3_spring_t *spring, float target, m3_motion_t motion,
                       m3_motion_token_t token) {
    m3_spring_target(spring, target, motion, token);
    if (motion == M3_REDUCED) {
        spring->position = target;
        spring->velocity = 0.0f;
    }
}

static bool step_spring(m3_spring_t *spring, float seconds) {
    (void)m3_spring_step(spring, seconds);
    if (spring_is_moving(spring)) {
        return true;
    }
    spring->position = spring->target;
    spring->velocity = 0.0f;
    return false;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_segmented_button_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = fminf((float)(now - state->last_tick) / 1000.0f, 0.032f);
    state->last_tick = now;
    bool busy = false;

    for (size_t i = 0; i < state->cfg.count; ++i) {
        m3_segmented_button_segment_t *segment = &state->segments[i];
        const float corner = segment->corner.position;
        const float effects = segment->effects.position;
        const bool corner_moving = step_spring(&segment->corner, seconds);
        const bool effects_moving = step_spring(&segment->effects, seconds);
        if (corner != segment->corner.position) {
            lv_obj_set_style_radius(segment->clip, face_radius(segment), LV_PART_MAIN);
        }
        if (corner != segment->corner.position || effects != segment->effects.position) {
            lv_obj_invalidate(segment->face);
        }
        if (segment->ripple.active) {
            (void)m3_ripple_tick(&segment->ripple, now, segment->ink,
                                 state->ctx->motion == M3_REDUCED);
        }
        busy = busy || corner_moving || effects_moving || segment->ripple.active;
    }

    if (!busy) {
        state->running = false;
        lv_timer_pause(timer);
    }
}

static void wake_clock(m3_tpl_segmented_button_state_t *state) {
    if (!state->running) {
        state->running = true;
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void update_interaction(m3_segmented_button_segment_t *segment) {
    m3_tpl_segmented_button_state_t *state = segment->owner;
    const bool disabled = state->cfg.items[segment->index].disabled;
    m3_interaction_t interaction = M3_REST;
    if (!disabled) {
        if (segment->pressed) {
            interaction = M3_PRESS;
        } else if (segment->focused) {
            interaction = M3_FOCUS;
        } else if (segment->hovered) {
            interaction = M3_HOVER;
        }
    }

    const float corner =
        segment->index == 0 || is_last(segment) ? (interaction == M3_PRESS ? 12.0f : 20.0f) : 0.0f;
    set_target(&segment->corner, corner, state->ctx->motion, M3_FAST_SPATIAL);
    set_target(&segment->effects, (float)m3_state_alpha(interaction), state->ctx->motion,
               M3_FAST_EFFECTS);
    lv_obj_set_style_radius(segment->clip, face_radius(segment), LV_PART_MAIN);
    m3_focus_ring(segment->focus, state->ctx->density, state->ctx->colors.secondary,
                  segment->focused && !disabled);
    lv_obj_invalidate(segment->face);
    if (spring_is_moving(&segment->corner) || spring_is_moving(&segment->effects) ||
        segment->ripple.active) {
        wake_clock(state);
    }
}

static void update_colors(m3_segmented_button_segment_t *segment) {
    const m3_tpl_segmented_button_state_t *state = segment->owner;
    const m3_colors_t *colors = &state->ctx->colors;
    const m3_density_t d = state->ctx->density;
    const bool disabled = state->cfg.items[segment->index].disabled;
    const bool selected = (state->cfg.selected & item_bit(segment->index)) != 0;
    const bool has_icon = state->cfg.items[segment->index].icon != NULL;
    const bool disabled_edge =
        disabled && (is_last(segment) || state->cfg.items[segment->index + 1].disabled);
    const lv_opa_t content_opa = disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    segment->fill = colors->surface;
    segment->ink = colors->on_surface;
    segment->stroke = disabled_edge
                          ? lv_color_mix(colors->on_surface, colors->surface, M3_DISABLED_CONTAINER)
                          : colors->outline;
    if (selected) {
        segment->fill =
            disabled ? lv_color_mix(colors->on_surface, colors->surface, M3_DISABLED_CONTAINER)
                     : colors->secondary_container;
        segment->ink = disabled ? colors->on_surface : colors->on_secondary_container;
    }
    lv_obj_set_style_text_color(segment->label, segment->ink, LV_PART_MAIN);
    lv_obj_set_style_text_opa(segment->label, content_opa, LV_PART_MAIN);
    lv_obj_set_style_text_color(segment->icon, segment->ink, LV_PART_MAIN);
    lv_obj_set_style_image_recolor(segment->icon, segment->ink, LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(segment->icon, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_image_opa(segment->icon, content_opa, LV_PART_MAIN);
    lv_obj_set_style_image_recolor(segment->mark, segment->ink, LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(segment->mark, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_image_opa(segment->mark, content_opa, LV_PART_MAIN);
    lv_obj_set_hidden(segment->slot, !selected && !has_icon);
    lv_obj_set_hidden(segment->icon, selected || !has_icon);
    lv_obj_set_hidden(segment->mark, !selected);
    const int32_t reserve = m3_dp(d, selected || has_icon ? 24.0f : 0.0f);
    lv_obj_set_style_max_width(segment->label, segment->width - reserve - m3_dp(d, 16.0f),
                               LV_PART_MAIN);
    lv_obj_invalidate(segment->mark);
    lv_obj_invalidate(segment->face);
}

static void activate(m3_segmented_button_segment_t *segment) {
    m3_tpl_segmented_button_state_t *state = segment->owner;
    const uint32_t bit = item_bit(segment->index);
    const uint32_t next = state->cfg.multiple ? state->cfg.selected ^ bit : bit;
    if (next != state->cfg.selected) {
        state->cfg.selected = next;
        for (size_t i = 0; i < state->cfg.count; ++i) {
            update_colors(&state->segments[i]);
        }
        if (state->cfg.change != NULL) {
            state->cfg.change(next, state->cfg.user);
        }
    }
}

static void move_focus(m3_segmented_button_segment_t *segment, int32_t direction) {
    const m3_tpl_segmented_button_state_t *state = segment->owner;
    for (int32_t i = (int32_t)segment->index + direction; i >= 0 && (size_t)i < state->cfg.count;
         i += direction) {
        if (!state->cfg.items[(size_t)i].disabled) {
            lv_group_focus_obj(state->segments[(size_t)i].touch);
            return;
        }
    }
}

static void segment_event(lv_event_t *event) {
    m3_segmented_button_segment_t *segment = lv_event_get_user_data(event);
    const bool disabled = segment->owner->cfg.items[segment->index].disabled;
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        if (!disabled) {
            segment->pressed = true;
            m3_ripple_press(&segment->ripple, lv_tick_get());
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (segment->pressed) {
            segment->pressed = false;
            m3_ripple_release(&segment->ripple, lv_tick_get());
        }
        break;
    case LV_EVENT_HOVER_OVER:
        segment->hovered = !disabled;
        break;
    case LV_EVENT_HOVER_LEAVE:
        segment->hovered = false;
        break;
    case LV_EVENT_FOCUSED:
        segment->focused = !disabled;
        break;
    case LV_EVENT_DEFOCUSED:
        segment->focused = false;
        break;
    case LV_EVENT_KEY:
        if (!disabled) {
            const uint32_t key = lv_event_get_key(event);
            if (key == LV_KEY_LEFT || key == LV_KEY_RIGHT) {
                move_focus(segment, key == LV_KEY_LEFT ? -1 : 1);
            } else if (key == ' ') {
                activate(segment);
            }
        }
        return;
    case LV_EVENT_CLICKED:
        if (!disabled) {
            activate(segment);
        }
        return;
    default:
        return;
    }
    update_interaction(segment);
}

static void make_segment(m3_tpl_segmented_button_state_t *state, size_t index) {
    const m3_density_t d = state->ctx->density;
    m3_segmented_button_segment_t *segment = &state->segments[index];
    *segment = (m3_segmented_button_segment_t){
        .owner = state,
        .index = index,
        .corner = {.position = index == 0 || index + 1 == state->cfg.count ? 20.0f : 0.0f},
    };
    segment->touch = m3_box(state->root);
    segment->face = m3_box(segment->touch);
    lv_obj_set_click_focusable(segment->touch, false);
    lv_obj_set_clickable(segment->face, false);
    lv_obj_set_overflow_visible(segment->touch, true);
    lv_obj_center(segment->face);
    lv_obj_add_event_cb(segment->face, draw_face, LV_EVENT_DRAW_MAIN, segment);

    segment->clip = m3_box(segment->face);
    lv_obj_set_clickable(segment->clip, false);
    lv_obj_set_style_clip_corner(segment->clip, true, LV_PART_MAIN);
    lv_obj_center(segment->clip);
    m3_ripple_init(&segment->ripple, segment->clip);
    lv_obj_set_clickable(segment->ripple.dot, false);

    lv_obj_t *row = m3_box(segment->face);
    lv_obj_set_clickable(row, false);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, m3_dp(d, 6.0f), LV_PART_MAIN);
    lv_obj_center(row);

    segment->slot = m3_box(row);
    lv_obj_set_clickable(segment->slot, false);
    lv_obj_set_size(segment->slot, m3_dp(d, 18.0f), m3_dp(d, 18.0f));
    segment->icon = lv_image_create(segment->slot);
    lv_obj_set_clickable(segment->icon, false);
    lv_obj_set_size(segment->icon, lv_pct(100), lv_pct(100));
    lv_image_set_inner_align(segment->icon, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_center(segment->icon);
    segment->mark = lv_image_create(segment->slot);
    (void)m3_material_symbol_apply_sized(segment->mark, M3_MATERIAL_SYMBOL_CHECK, d,
                                         state->ctx->colors.on_secondary_container, 18.0f);
    lv_obj_center(segment->mark);

    segment->label = lv_label_create(row);
    lv_obj_set_clickable(segment->label, false);
    lv_label_set_long_mode(segment->label, LV_LABEL_LONG_DOT);
    m3_type_apply(segment->label, d, M3_LABEL_LARGE, false);

    segment->focus = m3_box(segment->face);
    lv_obj_set_clickable(segment->focus, false);
    lv_obj_set_style_radius(segment->focus, m3_dp(d, 8.0f), LV_PART_MAIN);
    lv_obj_center(segment->focus);
    lv_obj_add_event_cb(segment->touch, segment_event, LV_EVENT_ALL, segment);
}

static void sync_segment(m3_segmented_button_segment_t *segment, int32_t width) {
    m3_tpl_segmented_button_state_t *state = segment->owner;
    const m3_segmented_button_item_t *item = &state->cfg.items[segment->index];
    const m3_density_t d = state->ctx->density;
    const int32_t height = m3_dp(d, 40.0f);
    const int32_t outline = state->outline;
    const int32_t focus_inset = m3_dp(d, 5.0f);
    segment->border_sides = LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_BOTTOM | LV_BORDER_SIDE_RIGHT;
    if (segment->index == 0) {
        segment->border_sides |= LV_BORDER_SIDE_LEFT;
    }

    lv_obj_set_size(segment->touch, width, m3_dp(d, 48.0f));
    lv_obj_set_size(segment->face, width, height);
    lv_obj_set_size(segment->clip, width - outline - outline, height - outline - outline);
    lv_obj_set_size(segment->focus, width - focus_inset - focus_inset,
                    height - focus_inset - focus_inset);
    segment->width = width;
    lv_label_set_text(segment->label, item->label != NULL ? item->label : "");
    lv_image_set_src(segment->icon, item->icon);
    lv_obj_set_clickable(segment->touch, !item->disabled);
    lv_obj_set_hidden(segment->clip, item->disabled);
    if (item->disabled) {
        lv_obj_add_state(segment->touch, LV_STATE_DISABLED);
        segment->hovered = false;
        if (segment->pressed) {
            segment->pressed = false;
            m3_ripple_release(&segment->ripple, lv_tick_get());
        }
    } else {
        lv_obj_remove_state(segment->touch, LV_STATE_DISABLED);
    }
    segment->focused = !item->disabled && lv_obj_has_state(segment->touch, LV_STATE_FOCUSED);
    update_colors(segment);
    update_interaction(segment);
}

static void detach_segment(m3_segmented_button_segment_t *segment) {
    lv_obj_remove_event_cb(segment->touch, segment_event);
    lv_obj_remove_event_cb(segment->face, draw_face);
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_segmented_button_state_t *state = lv_event_get_user_data(event);
    lv_timer_delete(state->clock);
    for (size_t i = 0; i < state->cfg.count; ++i) {
        detach_segment(&state->segments[i]);
    }
    *state = (m3_tpl_segmented_button_state_t){0};
}

lv_obj_t *m3_tpl_segmented_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                         m3_tpl_segmented_button_state_t *state,
                                         const m3_tpl_segmented_button_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL) {
        return NULL;
    }
    *state = (m3_tpl_segmented_button_state_t){
        .ctx = ctx,
        .outline = m3_dp(ctx->density, 1.0f),
    };
    state->root = m3_box(parent);
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_size(state->root, LV_SIZE_CONTENT, m3_dp(ctx->density, 48.0f));
    lv_obj_set_style_pad_all(state->root, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(state->root, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    state->clock = lv_timer_create(tick, 16, state);
    lv_timer_pause(state->clock);
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);
    m3_tpl_segmented_button_sync(state, cfg);
    return state->root;
}

void m3_tpl_segmented_button_sync(m3_tpl_segmented_button_state_t *state,
                                  const m3_tpl_segmented_button_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }
    m3_tpl_segmented_button_cfg_t next = *cfg;
    if (next.count > M3_SEGMENTED_BUTTON_MAX_ITEMS) {
        next.count = M3_SEGMENTED_BUTTON_MAX_ITEMS;
    }
    next.selected = normalize_selection(&next);
    while (state->cfg.count > next.count) {
        m3_segmented_button_segment_t *segment = &state->segments[--state->cfg.count];
        detach_segment(segment);
        lv_obj_delete(segment->touch);
        *segment = (m3_segmented_button_segment_t){0};
    }

    const size_t previous_count = state->cfg.count;
    state->cfg = next;
    for (size_t i = previous_count; i < next.count; ++i) {
        make_segment(state, i);
    }
    const float width_dp =
        next.segment_width_dp == 0 ? 96.0f : fmaxf(48.0f, (float)next.segment_width_dp);
    const int32_t width = m3_dp(state->ctx->density, width_dp);
    for (size_t i = 0; i < next.count; ++i) {
        sync_segment(&state->segments[i], width);
    }

    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        for (size_t i = previous_count; i < next.count; ++i) {
            lv_group_add_obj(group, state->segments[i].touch);
        }
    }
}

void m3_tpl_segmented_button_destroy(m3_tpl_segmented_button_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void demo_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_segmented_button_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const m3_tpl_segmented_button_cfg_t examples[] = {
        {
            .items = {{.label = "Day"}, {.label = "Week"}, {.label = "Month"}},
            .count = 3,
            .selected = 2,
            .segment_width_dp = 96,
        },
        {
            .items = {{.label = "Notes"}, {.label = "Tasks"}, {.label = "Files", .disabled = true}},
            .count = 3,
            .selected = 5,
            .segment_width_dp = 96,
            .multiple = true,
        },
    };
    const char *const captions[] = {"Single selection", "Multiple selection"};
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        m3_tpl_segmented_button_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL) {
            return;
        }
        lv_obj_t *caption = lv_label_create(stage);
        lv_label_set_text(caption, captions[i]);
        lv_obj_set_style_text_color(caption, ctx->colors.on_surface_variant, LV_PART_MAIN);
        m3_type_apply(caption, ctx->density, M3_TITLE_SMALL, false);
        lv_obj_t *root = m3_tpl_segmented_button_create(stage, ctx, state, &examples[i]);
        lv_obj_add_event_cb(root, demo_deleted, LV_EVENT_DELETE, state);
    }
}
