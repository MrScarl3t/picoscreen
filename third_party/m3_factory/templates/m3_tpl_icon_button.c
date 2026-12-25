#include "m3_tpl_icon_button.h"

typedef struct {
    float height, icon, outline;
    float inset[3];
    float pressed_corner, selected_corner;
} icon_button_metrics_t;

static const icon_button_metrics_t metrics[] = {
    [M3_ICON_BUTTON_XS] = {32, 20, 1, {4, 6, 10}, 4, 12},
    [M3_ICON_BUTTON_S] = {40, 24, 1, {4, 8, 14}, 8, 12},
    [M3_ICON_BUTTON_M] = {56, 24, 1, {12, 16, 24}, 12, 16},
    [M3_ICON_BUTTON_L] = {96, 32, 2, {16, 32, 48}, 16, 28},
    [M3_ICON_BUTTON_XL] = {136, 40, 3, {32, 48, 72}, 28, 32},
};

static bool selected(const m3_tpl_icon_button_state_t *state) {
    return state->cfg.toggle && state->cfg.selected;
}

static const icon_button_metrics_t *button_metrics(const m3_tpl_icon_button_state_t *state) {
    const unsigned index = (unsigned)state->cfg.size;
    return &metrics[index <= M3_ICON_BUTTON_XL ? index : M3_ICON_BUTTON_S];
}

static int32_t face_radius(const m3_tpl_icon_button_state_t *state) {
    const float limit = state->short_edge / 2.0f;
    float corner = state->corner.position;
    if (corner < 0.0f) {
        corner = 0.0f;
    }
    return m3_dp(state->ctx->density, corner < limit ? corner : limit);
}

static void apply_corner(m3_tpl_icon_button_state_t *state) {
    lv_obj_set_style_radius(state->face, face_radius(state), LV_PART_MAIN);
    lv_obj_invalidate(state->face);
}

static void animation_tick(lv_timer_t *timer) {
    m3_tpl_icon_button_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)lv_tick_elaps(state->last_tick) / 1000.0f;
    state->last_tick = now;
    if (state->corner.position != state->corner.target || state->corner.velocity != 0.0f) {
        (void)m3_spring_step(&state->corner, seconds < 0.05f ? seconds : 0.05f);
        apply_corner(state);
    }
    const bool ripple_running =
        m3_ripple_tick(&state->ripple, now, state->ink, state->ctx->motion == M3_REDUCED);
    if (!ripple_running && state->corner.position == state->corner.target &&
        state->corner.velocity == 0.0f) {
        lv_timer_pause(timer);
        state->ticking = false;
    }
}

static void wake_animation(m3_tpl_icon_button_state_t *state) {
    if (!state->clock || state->ticking) {
        return;
    }
    state->last_tick = lv_tick_get();
    state->ticking = true;
    lv_timer_reset(state->clock);
    lv_timer_resume(state->clock);
}

static void update_corner(m3_tpl_icon_button_state_t *state, bool immediate) {
    const float limit = state->short_edge / 2.0f;
    float target = selected(state) ? state->selected_corner : limit;
    if (state->pressed) {
        target = state->pressed_corner;
    }
    if (target > limit) {
        target = limit;
    }
    const bool snap = immediate || !state->clock || state->ctx->motion == M3_REDUCED;
    if (snap || target != state->corner.target) {
        m3_spring_target(&state->corner, target, state->ctx->motion, M3_FAST_SPATIAL);
    }
    if (snap) {
        state->corner.position = target;
        state->corner.velocity = 0.0f;
    } else if (state->corner.position != target || state->corner.velocity != 0.0f) {
        wake_animation(state);
    }
    apply_corner(state);
}

static void apply_colors(m3_tpl_icon_button_state_t *state, const icon_button_metrics_t *size) {
    const m3_colors_t *colors = &state->ctx->colors;
    const bool is_selected = selected(state);
    lv_color_t fill = colors->surface;
    lv_opa_t fill_opa = LV_OPA_TRANSP;
    lv_opa_t outline_opa = LV_OPA_TRANSP;
    state->ink = colors->on_surface_variant;

    switch (state->cfg.variant) {
    case M3_ICON_BUTTON_FILLED:
        fill_opa = LV_OPA_COVER;
        if (state->cfg.toggle && !is_selected) {
            fill = colors->surface_container_highest;
        } else {
            fill = colors->primary;
            state->ink = colors->on_primary;
        }
        break;
    case M3_ICON_BUTTON_TONAL:
        fill_opa = LV_OPA_COVER;
        fill = is_selected ? colors->secondary : colors->secondary_container;
        state->ink = is_selected ? colors->on_secondary : colors->on_secondary_container;
        break;
    case M3_ICON_BUTTON_OUTLINED:
        if (is_selected && !state->cfg.disabled) {
            fill = colors->inverse_surface;
            fill_opa = LV_OPA_COVER;
            state->ink = colors->inverse_on_surface;
        } else {
            outline_opa = LV_OPA_COVER;
        }
        break;
    case M3_ICON_BUTTON_STANDARD:
        if (is_selected) {
            state->ink = colors->primary;
        }
        break;
    }

    lv_color_t border = colors->outline;
    lv_opa_t ink_opa = LV_OPA_COVER;
    if (state->cfg.disabled) {
        state->ink = colors->on_surface;
        fill = colors->on_surface;
        border = colors->on_surface;
        ink_opa = M3_DISABLED_CONTENT;
        if (fill_opa != LV_OPA_TRANSP) {
            fill_opa = M3_DISABLED_CONTAINER;
        }
        if (outline_opa != LV_OPA_TRANSP) {
            outline_opa = M3_DISABLED_CONTAINER;
        }
    }

    lv_obj_set_style_bg_color(state->face, fill, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->face, fill_opa, LV_PART_MAIN);
    lv_obj_set_style_border_color(state->face, border, LV_PART_MAIN);
    lv_obj_set_style_border_width(
        state->face, outline_opa == LV_OPA_TRANSP ? 0 : m3_dp(state->ctx->density, size->outline),
        LV_PART_MAIN);
    lv_obj_set_style_border_opa(state->face, outline_opa, LV_PART_MAIN);
    lv_obj_set_style_image_recolor(state->icon, state->ink, LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(state->icon, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_opa(state->icon, ink_opa, LV_PART_MAIN);
    const m3_material_symbol_t glyph =
        selected(state) ? M3_MATERIAL_SYMBOL_STAR_FILLED : M3_MATERIAL_SYMBOL_STAR;
    (void)m3_material_symbol_apply_sized(state->fallback, glyph, state->ctx->density, state->ink,
                                         size->icon);
    lv_obj_set_style_opa(state->fallback, ink_opa, LV_PART_MAIN);
    lv_obj_invalidate(state->fallback);
}

static void draw_state_layer(lv_event_t *event) {
    const m3_tpl_icon_button_state_t *state = lv_event_get_user_data(event);
    if (state->cfg.disabled || state->pressed || (!state->hover && !state->focused)) {
        return;
    }

    lv_area_t bounds;
    lv_obj_get_coords(state->face, &bounds);
    const int32_t border = lv_obj_get_style_border_width(state->face, LV_PART_MAIN);
    bounds.x1 += border;
    bounds.y1 += border;
    bounds.x2 -= border;
    bounds.y2 -= border;
    const int32_t radius = face_radius(state) - border;
    lv_draw_rect_dsc_t layer;
    lv_draw_rect_dsc_init(&layer);
    layer.radius = radius > 0 ? radius : 0;
    layer.bg_color = state->ink;
    layer.bg_opa = m3_state_alpha(state->focused ? M3_FOCUS : M3_HOVER);
    lv_draw_rect(lv_event_get_layer(event), &layer, &bounds);
}

static void update_focus(m3_tpl_icon_button_state_t *state) {
    m3_focus_ring(state->face, state->ctx->density, state->ctx->colors.secondary,
                  state->focused && !state->cfg.disabled);
    lv_obj_invalidate(state->face);
}

static void set_pressed(m3_tpl_icon_button_state_t *state, bool pressed) {
    if (state->pressed == pressed) {
        return;
    }
    state->pressed = pressed;
    const uint32_t now = lv_tick_get();
    if (pressed) {
        m3_ripple_press(&state->ripple, now);
    } else {
        m3_ripple_release(&state->ripple, now);
    }
    (void)m3_ripple_tick(&state->ripple, now, state->ink, state->ctx->motion == M3_REDUCED);
    update_corner(state, false);
    wake_animation(state);
}

static void handle_event(lv_event_t *event) {
    m3_tpl_icon_button_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->root) {
        return;
    }

    switch (lv_event_get_code(event)) {
    case LV_EVENT_DELETE:
        if (state->clock) {
            lv_timer_delete(state->clock);
            state->clock = NULL;
        }
        state->root = NULL;
        state->face = NULL;
        state->icon = NULL;
        state->fallback = NULL;
        state->ripple = (m3_ripple_t){0};
        state->ticking = false;
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = lv_event_get_code(event) == LV_EVENT_FOCUSED;
        update_focus(state);
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        state->hover = !state->cfg.disabled && lv_event_get_code(event) == LV_EVENT_HOVER_OVER;
        lv_obj_invalidate(state->face);
        break;
    case LV_EVENT_PRESSED:
        if (!state->cfg.disabled) {
            set_pressed(state, true);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        set_pressed(state, false);
        break;
    case LV_EVENT_CLICKED:
        if (state->cfg.disabled) {
            break;
        }
        if (state->cfg.toggle) {
            m3_tpl_icon_button_cfg_t cfg = state->cfg;
            cfg.selected = !cfg.selected;
            m3_tpl_icon_button_sync(state, &cfg);
        }
        if (state->cfg.activate) {
            state->cfg.activate(state->cfg.user);
        }
        break;
    default:
        break;
    }
}

static void set_sizes(m3_tpl_icon_button_state_t *state, const icon_button_metrics_t *size,
                      float width) {
    const m3_density_t d = state->ctx->density;
    const float height = size->height;
    lv_obj_set_size(state->root, m3_dp(d, width < 48.0f ? 48.0f : width),
                    m3_dp(d, height < 48.0f ? 48.0f : height));
    lv_obj_set_size(state->face, m3_dp(d, width), m3_dp(d, height));
    const int32_t icon = m3_dp(d, size->icon);
    lv_obj_set_size(state->icon, icon, icon);
    lv_obj_set_size(state->fallback, icon, icon);
    state->short_edge = width < height ? width : height;
    state->pressed_corner = size->pressed_corner;
    state->selected_corner = size->selected_corner;
}

lv_obj_t *m3_tpl_icon_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_icon_button_state_t *state,
                                    const m3_tpl_icon_button_cfg_t *cfg) {
    if (!parent || !ctx || !state || !cfg) {
        return NULL;
    }
    const m3_tpl_icon_button_cfg_t initial = *cfg;
    *state = (m3_tpl_icon_button_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_add_event_cb(state->root, handle_event, LV_EVENT_ALL, state);

    state->face = m3_box(state->root);
    lv_obj_set_clickable(state->face, false);
    lv_obj_set_scrollable(state->face, false);
    lv_obj_set_style_clip_corner(state->face, true, LV_PART_MAIN);
    lv_obj_center(state->face);
    lv_obj_add_event_cb(state->face, draw_state_layer, LV_EVENT_DRAW_MAIN_END, state);
    m3_ripple_init(&state->ripple, state->face);
    if (state->ripple.dot) {
        lv_obj_set_clickable(state->ripple.dot, false);
    }

    state->icon = lv_image_create(state->face);
    lv_obj_set_clickable(state->icon, false);
    lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_center(state->icon);
    state->fallback = lv_image_create(state->face);
    lv_obj_set_clickable(state->fallback, false);
    lv_obj_set_scrollable(state->fallback, false);
    lv_obj_center(state->fallback);

    state->clock = lv_timer_create(animation_tick, 16, state);
    if (state->clock) {
        lv_timer_pause(state->clock);
    }
    m3_tpl_icon_button_sync(state, &initial);
    lv_group_t *group = lv_group_get_default();
    if (group) {
        lv_group_add_obj(group, state->root);
    }
    return state->root;
}

void m3_tpl_icon_button_sync(m3_tpl_icon_button_state_t *state,
                             const m3_tpl_icon_button_cfg_t *cfg) {
    if (!state || !state->root || !cfg) {
        return;
    }
    const bool initial = state->short_edge == 0.0f;
    state->cfg = *cfg;
    const unsigned width_index = (unsigned)state->cfg.width;
    const icon_button_metrics_t *size = button_metrics(state);
    const float inset =
        size->inset[width_index <= M3_ICON_BUTTON_WIDE ? width_index : M3_ICON_BUTTON_DEFAULT];

    set_sizes(state, size, size->icon + 2.0f * inset);
    apply_colors(state, size);
    const void *icon =
        selected(state) && state->cfg.selected_icon ? state->cfg.selected_icon : state->cfg.icon;
    lv_image_set_src(state->icon, icon);
    lv_obj_set_hidden(state->icon, !icon);
    lv_obj_set_hidden(state->fallback, icon != NULL);
    lv_obj_set_clickable(state->root, !state->cfg.disabled);
    lv_obj_set_click_focusable(state->root, !state->cfg.disabled);
    if (state->cfg.disabled) {
        lv_obj_add_state(state->root, LV_STATE_DISABLED);
        state->hover = false;
        set_pressed(state, false);
    } else {
        lv_obj_remove_state(state->root, LV_STATE_DISABLED);
    }
    update_corner(state, initial);
    update_focus(state);
}

void m3_tpl_icon_button_destroy(m3_tpl_icon_button_state_t *state) {
    if (state && state->root) {
        lv_obj_delete(state->root);
    }
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static lv_obj_t *preview_row(lv_obj_t *stage, const m3_context_t *ctx, const char *title) {
    lv_obj_t *label = lv_label_create(stage);
    lv_obj_set_width(label, lv_pct(100));
    lv_obj_set_style_pad_left(label, m3_dp(ctx->density, 6), LV_PART_MAIN);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_label_set_text(label, title);
    m3_type_apply(label, ctx->density, M3_TITLE_SMALL, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface, LV_PART_MAIN);
    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_overflow_visible(row, true);
    lv_obj_set_style_pad_all(row, m3_dp(ctx->density, 6), LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, m3_dp(ctx->density, 12), LV_PART_MAIN);
    lv_obj_set_style_pad_row(row, m3_dp(ctx->density, 12), LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    return row;
}

static void preview_button(lv_obj_t *row, const m3_context_t *ctx,
                           const m3_tpl_icon_button_cfg_t *cfg) {
    m3_tpl_icon_button_state_t *state = lv_malloc(sizeof(*state));
    if (state) {
        lv_obj_t *root = m3_tpl_icon_button_create(row, ctx, state, cfg);
        lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, state);
    }
}

void m3_tpl_icon_button_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    lv_obj_t *variants = preview_row(stage, ctx, "Standard, filled, tonal and outlined");
    const m3_tpl_icon_button_cfg_t examples[] = {
        {.variant = M3_ICON_BUTTON_STANDARD,
         .size = M3_ICON_BUTTON_M,
         .width = M3_ICON_BUTTON_DEFAULT},
        {.variant = M3_ICON_BUTTON_FILLED,
         .size = M3_ICON_BUTTON_M,
         .width = M3_ICON_BUTTON_DEFAULT},
        {.variant = M3_ICON_BUTTON_TONAL,
         .size = M3_ICON_BUTTON_M,
         .width = M3_ICON_BUTTON_DEFAULT},
        {.variant = M3_ICON_BUTTON_OUTLINED,
         .size = M3_ICON_BUTTON_M,
         .width = M3_ICON_BUTTON_DEFAULT},
    };
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        preview_button(variants, ctx, &examples[i]);
    }

    lv_obj_t *sizes = preview_row(stage, ctx, "Sizes XS to XL");
    for (unsigned i = M3_ICON_BUTTON_XS; i <= M3_ICON_BUTTON_XL; ++i) {
        const m3_tpl_icon_button_cfg_t cfg = {
            .variant = M3_ICON_BUTTON_TONAL,
            .size = (m3_icon_button_size_t)i,
            .width = M3_ICON_BUTTON_DEFAULT,
        };
        preview_button(sizes, ctx, &cfg);
    }

    lv_obj_t *widths = preview_row(stage, ctx, "Toggle widths and disabled");
    for (unsigned i = M3_ICON_BUTTON_NARROW; i <= M3_ICON_BUTTON_WIDE; ++i) {
        const m3_tpl_icon_button_cfg_t cfg = {
            .variant = M3_ICON_BUTTON_FILLED,
            .size = M3_ICON_BUTTON_S,
            .width = (m3_icon_button_width_t)i,
            .toggle = true,
            .selected = i == M3_ICON_BUTTON_DEFAULT,
        };
        preview_button(widths, ctx, &cfg);
    }
    const m3_tpl_icon_button_cfg_t disabled = {
        .variant = M3_ICON_BUTTON_OUTLINED,
        .size = M3_ICON_BUTTON_S,
        .width = M3_ICON_BUTTON_DEFAULT,
        .disabled = true,
        .toggle = true,
    };
    preview_button(widths, ctx, &disabled);
}
