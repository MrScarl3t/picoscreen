#include "m3_tpl_split_button.h"

typedef struct {
    float height, outer_pad, inner_pad, icon, inset;
    float joint, pressed_joint;
    m3_type_role_t text;
} split_metrics_t;

static const split_metrics_t sizes[] = {
    [M3_SPLIT_BUTTON_XS] = {32, 12, 10, 22, 13, 4, 8, M3_LABEL_LARGE},
    [M3_SPLIT_BUTTON_S] = {40, 16, 12, 22, 13, 4, 8, M3_LABEL_LARGE},
    [M3_SPLIT_BUTTON_M] = {56, 24, 24, 26, 15, 4, 12, M3_BODY_LARGE},
    [M3_SPLIT_BUTTON_L] = {96, 48, 48, 38, 29, 8, 16, M3_HEADLINE_SMALL},
    [M3_SPLIT_BUTTON_XL] = {136, 64, 64, 50, 43, 12, 20, M3_HEADLINE_LARGE},
};

static const split_metrics_t *metrics(const m3_tpl_split_button_state_t *state) {
    return &sizes[state->cfg.size];
}

static void resolve_colors(m3_tpl_split_button_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    switch (state->cfg.variant) {
    case M3_SPLIT_BUTTON_TONAL:
        state->fill = colors->secondary_container;
        state->ink = colors->on_secondary_container;
        break;
    case M3_SPLIT_BUTTON_OUTLINED:
        state->fill = colors->surface;
        state->ink = colors->primary;
        break;
    case M3_SPLIT_BUTTON_ELEVATED:
        state->fill = colors->surface_container_low;
        state->ink = colors->primary;
        break;
    case M3_SPLIT_BUTTON_FILLED:
    default:
        state->fill = colors->primary;
        state->ink = colors->on_primary;
        break;
    }
    if (state->cfg.disabled) {
        state->fill = colors->surface;
        if (state->cfg.variant != M3_SPLIT_BUTTON_OUTLINED) {
            state->fill = lv_color_mix(colors->on_surface, state->fill, M3_DISABLED_CONTAINER);
        }
        state->ink = lv_color_mix(colors->on_surface, state->fill, M3_DISABLED_CONTENT);
    }
}

static void draw_shape(lv_layer_t *layer, const lv_area_t *bounds, int32_t outer, int32_t joint,
                       bool leading, lv_color_t color) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = color;
    rect.radius = outer;
    lv_draw_rect(layer, &rect, bounds);
    if (outer == joint) {
        return;
    }

    /* The second rectangle shares the top and bottom tangents of the outer corners. */
    lv_area_t inner = *bounds;
    if (leading) {
        inner.x1 += outer - joint;
    } else {
        inner.x2 -= outer - joint;
    }
    rect.radius = joint;
    lv_draw_rect(layer, &rect, &inner);
}

static m3_interaction_t interaction(const m3_split_button_side_t *side) {
    if (side->pressed) {
        return M3_PRESS;
    }
    if (side->focused) {
        return M3_FOCUS;
    }
    return side->hovered ? M3_HOVER : M3_REST;
}

static void draw_face(lv_event_t *event, const m3_tpl_split_button_state_t *state,
                      const m3_split_button_side_t *side) {
    const m3_density_t density = state->ctx->density;
    const split_metrics_t *size = metrics(state);
    const bool leading = side == &state->leading;
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t bounds;
    lv_obj_get_coords(side->face, &bounds);
    const int32_t width = lv_area_get_width(&bounds);
    const int32_t height = lv_area_get_height(&bounds);
    const int32_t outer = (width < height ? width : height) / 2;
    const int32_t rest = m3_dp(density, size->joint);
    const int32_t pressed = m3_dp(density, size->pressed_joint);
    float position = side->joint.position;
    if (position < 0.0f) {
        position = 0.0f;
    } else if (position > 1.0f) {
        position = 1.0f;
    }
    const int32_t target = !leading && state->cfg.expanded ? outer : pressed;
    int32_t joint = (int32_t)m3_lerp((float)rest, (float)target, position);
    if (joint > outer) {
        joint = outer;
    }

    const lv_color_t fill =
        lv_color_mix(state->ink, state->fill, m3_state_alpha(interaction(side)));
    if (state->cfg.variant == M3_SPLIT_BUTTON_OUTLINED) {
        const int32_t stroke = m3_dp(density, 1);
        const lv_color_t outline =
            state->cfg.disabled
                ? lv_color_mix(state->ctx->colors.on_surface, state->fill, M3_DISABLED_CONTAINER)
                : state->ctx->colors.outline;
        draw_shape(layer, &bounds, outer, joint, leading, outline);
        bounds.x1 += stroke;
        bounds.y1 += stroke;
        bounds.x2 -= stroke;
        bounds.y2 -= stroke;
        if (bounds.x1 > bounds.x2 || bounds.y1 > bounds.y2) {
            return;
        }
        draw_shape(layer, &bounds, outer > stroke ? outer - stroke : 0,
                   joint > stroke ? joint - stroke : 0, leading, fill);
        return;
    }
    draw_shape(layer, &bounds, outer, joint, leading, fill);
}

static void update_chevron(m3_tpl_split_button_state_t *state) {
    const m3_material_symbol_t glyph = state->cfg.expanded ? M3_MATERIAL_SYMBOL_KEYBOARD_ARROW_UP
                                                           : M3_MATERIAL_SYMBOL_KEYBOARD_ARROW_DOWN;
    const float icon = metrics(state)->icon;
    (void)m3_material_symbol_apply_sized(state->chevron, glyph, state->ctx->density, state->ink,
                                         icon);
    lv_obj_center(state->chevron);
    lv_obj_invalidate(state->chevron);
}

static void update_joint(m3_tpl_split_button_state_t *state, m3_split_button_side_t *side) {
    const bool expanded = side == &state->trailing && state->cfg.expanded;
    const float target = side->pressed || expanded ? 1.0f : 0.0f;
    m3_spring_target(&side->joint, target, state->ctx->motion, M3_FAST_SPATIAL);
    if (state->ctx->motion == M3_REDUCED) {
        side->joint.position = target;
        side->joint.velocity = 0.0f;
    }
}

static void wake_clock(m3_tpl_split_button_state_t *state) {
    state->last_tick = lv_tick_get();
    lv_timer_resume(state->clock);
}

static bool tick_side(m3_tpl_split_button_state_t *state, m3_split_button_side_t *side,
                      float elapsed, uint32_t now) {
    const float previous = side->joint.position;
    const bool moving = side->joint.position != side->joint.target || side->joint.velocity != 0.0f;
    if (moving) {
        (void)m3_spring_step(&side->joint, elapsed);
    }
    if (previous != side->joint.position) {
        lv_obj_invalidate(side->face);
    }
    if (side->ripple.active) {
        (void)m3_ripple_tick(&side->ripple, now, state->ink, state->ctx->motion == M3_REDUCED);
    }
    return side->ripple.active || side->joint.position != side->joint.target ||
           side->joint.velocity != 0.0f;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_split_button_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float elapsed = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;
    const bool leading_active = tick_side(state, &state->leading, elapsed, now);
    const bool trailing_active = tick_side(state, &state->trailing, elapsed, now);
    if (!leading_active && !trailing_active) {
        lv_timer_pause(timer);
    }
}

static void update_focus(const m3_tpl_split_button_state_t *state,
                         const m3_split_button_side_t *side) {
    m3_focus_ring(side->face, state->ctx->density, state->ctx->colors.secondary,
                  side->focused && !state->cfg.disabled);
}

static void extent_event(lv_event_t *event) {
    m3_tpl_split_button_state_t *state = lv_event_get_user_data(event);
    if (state->cfg.variant != M3_SPLIT_BUTTON_ELEVATED || state->cfg.disabled) {
        return;
    }
    int32_t *extent = lv_event_get_param(event);
    const int32_t required = m3_dp(state->ctx->density, 4);
    if (*extent < required) {
        *extent = required;
    }
}

static void side_event(lv_event_t *event) {
    m3_tpl_split_button_state_t *state = lv_event_get_user_data(event);
    m3_split_button_side_t *side = lv_event_get_current_target(event) == state->leading.face
                                       ? &state->leading
                                       : &state->trailing;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DRAW_MAIN) {
        draw_face(event, state, side);
        return;
    }
    if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t *extent = lv_event_get_param(event);
        const int32_t required = m3_dp(state->ctx->density, 4);
        if (state->cfg.variant == M3_SPLIT_BUTTON_ELEVATED && *extent < required) {
            *extent = required;
        }
        return;
    }
    if (state->cfg.disabled) {
        return;
    }

    switch (code) {
    case LV_EVENT_PRESSED:
        side->pressed = true;
        m3_ripple_press(&side->ripple, lv_tick_get());
        update_joint(state, side);
        wake_clock(state);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        side->pressed = false;
        m3_ripple_release(&side->ripple, lv_tick_get());
        update_joint(state, side);
        wake_clock(state);
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        side->hovered = code == LV_EVENT_HOVER_OVER;
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        side->focused = code == LV_EVENT_FOCUSED;
        update_focus(state, side);
        break;
    case LV_EVENT_CLICKED:
        if (side == &state->leading) {
            if (state->cfg.activate != NULL) {
                state->cfg.activate(state->cfg.user);
            }
        } else {
            const bool expanded = !state->cfg.expanded;
            state->cfg.expanded = expanded;
            update_chevron(state);
            update_joint(state, side);
            wake_clock(state);
            lv_obj_invalidate(side->face);
            if (state->cfg.toggle != NULL) {
                state->cfg.toggle(state->cfg.user, expanded);
            }
        }
        return;
    default:
        return;
    }
    lv_obj_invalidate(side->face);
}

static void create_side(m3_tpl_split_button_state_t *state, m3_split_button_side_t *side) {
    side->face = m3_box(state->root);
    lv_obj_set_clickable(side->face, true);
    lv_obj_set_click_focusable(side->face, true);
    lv_obj_set_scrollable(side->face, false);
    lv_obj_set_overflow_visible(side->face, true);
    lv_obj_set_style_bg_opa(side->face, LV_OPA_TRANSP, 0);
    side->clip = m3_box(side->face);
    lv_obj_set_ignore_layout(side->clip, true);
    lv_obj_set_clickable(side->clip, false);
    lv_obj_set_scrollable(side->clip, false);
    lv_obj_set_size(side->clip, lv_pct(100), lv_pct(100));
    lv_obj_set_style_clip_corner(side->clip, true, 0);
    lv_obj_set_style_bg_opa(side->clip, LV_OPA_TRANSP, 0);
    m3_ripple_init(&side->ripple, side->clip);
}

static void release_state(lv_event_t *event) {
    m3_tpl_split_button_state_t *state = lv_event_get_user_data(event);
    lv_timer_delete(state->clock);
    lv_obj_remove_event_cb(state->leading.face, side_event);
    lv_obj_remove_event_cb(state->trailing.face, side_event);
    *state = (m3_tpl_split_button_state_t){0};
}

lv_obj_t *m3_tpl_split_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_split_button_state_t *state,
                                     const m3_tpl_split_button_cfg_t *cfg) {
    const m3_tpl_split_button_cfg_t initial = *cfg;
    *state = (m3_tpl_split_button_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    lv_obj_set_size(state->root, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(state->root, m3_dp(ctx->density, 2), 0);

    create_side(state, &state->leading);
    create_side(state, &state->trailing);
    lv_obj_set_flex_flow(state->leading.face, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->leading.face, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    state->content = m3_box(state->leading.face);
    lv_obj_set_clickable(state->content, false);
    lv_obj_set_scrollable(state->content, false);
    lv_obj_set_size(state->content, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->content, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(state->content, m3_dp(ctx->density, 8), 0);
    state->icon = lv_image_create(state->content);
    lv_obj_set_clickable(state->icon, false);
    state->label = lv_label_create(state->content);
    lv_obj_set_clickable(state->label, false);
    state->chevron = lv_image_create(state->trailing.face);
    lv_obj_set_clickable(state->chevron, false);
    lv_obj_set_scrollable(state->chevron, false);
    lv_obj_center(state->chevron);

    state->clock = lv_timer_create(tick, 16, state);
    lv_timer_pause(state->clock);
    lv_obj_add_event_cb(state->root, release_state, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(state->root, extent_event, LV_EVENT_REFR_EXT_DRAW_SIZE, state);
    lv_obj_add_event_cb(state->leading.face, side_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(state->trailing.face, side_event, LV_EVENT_ALL, state);
    m3_tpl_split_button_sync(state, &initial);

    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->leading.face);
        lv_group_add_obj(group, state->trailing.face);
    }
    return state->root;
}

static void sync_side(m3_tpl_split_button_state_t *state, m3_split_button_side_t *side,
                      int32_t height) {
    const int32_t radius = height / 2;
    lv_obj_set_height(side->face, height);
    lv_obj_set_style_radius(side->face, radius, 0);
    lv_obj_set_style_radius(side->clip, radius, 0);
    const bool shadowed = state->cfg.variant == M3_SPLIT_BUTTON_ELEVATED && !state->cfg.disabled;
    m3_elevation_apply(side->face, state->ctx->density, state->ctx->colors.shadow, M3_ELEVATION_1,
                       !shadowed);
    lv_obj_set_clickable(side->face, !state->cfg.disabled);
    lv_obj_set_click_focusable(side->face, !state->cfg.disabled);
    if (state->cfg.disabled) {
        lv_obj_add_state(side->face, LV_STATE_DISABLED);
        side->hovered = false;
        if (side->pressed) {
            side->pressed = false;
            m3_ripple_release(&side->ripple, lv_tick_get());
        }
    } else {
        lv_obj_remove_state(side->face, LV_STATE_DISABLED);
    }
    side->focused = lv_obj_has_state(side->face, LV_STATE_FOCUSED);
    update_focus(state, side);
    update_joint(state, side);
    lv_obj_refresh_ext_draw_size(side->face);
    lv_obj_invalidate(side->face);
}

void m3_tpl_split_button_sync(m3_tpl_split_button_state_t *state,
                              const m3_tpl_split_button_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    state->cfg = *cfg;
    if ((unsigned)state->cfg.size > (unsigned)M3_SPLIT_BUTTON_XL) {
        state->cfg.size = M3_SPLIT_BUTTON_S;
    }
    resolve_colors(state);
    const split_metrics_t *size = metrics(state);
    const m3_density_t density = state->ctx->density;
    const int32_t height = m3_dp(density, size->height);
    const int32_t icon = m3_dp(density, size->icon);
    const int32_t trailing_width = icon + 2 * m3_dp(density, size->inset);
    lv_obj_set_width(state->leading.face, LV_SIZE_CONTENT);
    lv_obj_set_width(state->trailing.face, trailing_width);
    lv_obj_set_style_pad_left(state->content, m3_dp(density, size->outer_pad), 0);
    lv_obj_set_style_pad_right(state->content, m3_dp(density, size->inner_pad), 0);
    lv_label_set_text(state->label, cfg->label != NULL ? cfg->label : "");
    m3_type_apply(state->label, density, size->text, false);
    lv_obj_set_style_text_color(state->label, state->ink, 0);
    lv_obj_set_hidden(state->icon, cfg->icon == NULL);
    if (cfg->icon != NULL) {
        lv_image_set_src(state->icon, cfg->icon);
        lv_obj_set_style_image_recolor(state->icon, state->ink, 0);
        lv_obj_set_style_image_recolor_opa(state->icon, LV_OPA_COVER, 0);
    }
    update_chevron(state);
    sync_side(state, &state->leading, height);
    sync_side(state, &state->trailing, height);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_refresh_ext_draw_size(state->root);
    wake_clock(state);
}

void m3_tpl_split_button_destroy(m3_tpl_split_button_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_demo_state(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_split_button_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tpl_split_button_cfg_t examples[] = {
        {.variant = M3_SPLIT_BUTTON_TONAL, .size = M3_SPLIT_BUTTON_XL, .label = "Go"},
        {.variant = M3_SPLIT_BUTTON_TONAL, .size = M3_SPLIT_BUTTON_S, .label = "Save"},
        {.variant = M3_SPLIT_BUTTON_FILLED, .size = M3_SPLIT_BUTTON_XS, .label = "Add"},
        {.variant = M3_SPLIT_BUTTON_ELEVATED, .size = M3_SPLIT_BUTTON_M, .label = "Share"},
        {.variant = M3_SPLIT_BUTTON_OUTLINED,
         .size = M3_SPLIT_BUTTON_L,
         .label = "Send",
         .expanded = true},
    };
    lv_obj_t *wrap = m3_box(stage);
    lv_obj_set_width(wrap, lv_pct(100));
    lv_obj_set_height(wrap, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wrap, m3_dp(ctx->density, 4), 0);
    lv_obj_set_style_pad_row(wrap, m3_dp(ctx->density, 4), 0);
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        m3_tpl_split_button_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL) {
            return;
        }
        lv_obj_t *root = m3_tpl_split_button_create(wrap, ctx, state, &examples[i]);
        lv_obj_add_event_cb(root, free_demo_state, LV_EVENT_DELETE, state);
    }
}
