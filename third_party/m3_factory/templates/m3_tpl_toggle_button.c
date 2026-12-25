#include "m3_tpl_toggle_button.h"

typedef struct {
    float height, icon, inset, gap, square, pressed;
    m3_type_role_t text;
} size_tokens_t;

static const size_tokens_t sizes[] = {
    [M3_TOGGLE_BUTTON_XS] = {32, 20, 16, 8, 12, 8, M3_LABEL_LARGE},
    [M3_TOGGLE_BUTTON_S] = {40, 20, 16, 8, 12, 8, M3_LABEL_LARGE},
    [M3_TOGGLE_BUTTON_M] = {56, 24, 24, 8, 16, 12, M3_BODY_LARGE},
    [M3_TOGGLE_BUTTON_L] = {96, 32, 48, 12, 28, 16, M3_HEADLINE_SMALL},
    [M3_TOGGLE_BUTTON_XL] = {136, 40, 64, 16, 28, 16, M3_HEADLINE_LARGE},
};

static const size_tokens_t *tokens(m3_toggle_button_size_t size) {
    unsigned index = (unsigned)size;
    return index < sizeof(sizes) / sizeof(sizes[0]) ? &sizes[index] : &sizes[M3_TOGGLE_BUTTON_M];
}

static float target_corner(const m3_tpl_toggle_button_state_t *state) {
    const size_tokens_t *size = tokens(state->cfg.size);
    if (state->pressed) {
        return size->pressed;
    }
    return state->cfg.square ? size->square : size->height * 0.5f;
}

static void apply_corner(m3_tpl_toggle_button_state_t *state) {
    float radius = state->corner.position;
    float limit = tokens(state->cfg.size)->height * 0.5f;
    if (radius < 0.0f) {
        radius = 0.0f;
    } else if (radius > limit) {
        radius = limit;
    }
    lv_obj_set_style_radius(state->face, m3_dp(state->ctx->density, radius), 0);
}

static bool animating(const m3_tpl_toggle_button_state_t *state) {
    return state->corner.position != state->corner.target || state->corner.velocity != 0.0f ||
           state->ripple.active;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_toggle_button_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    if (elapsed > 0) {
        (void)m3_spring_step(&state->corner, (float)elapsed * 0.001f);
        apply_corner(state);
    }
    (void)m3_ripple_tick(&state->ripple, now, state->ink, state->ctx->motion == M3_REDUCED);
    if (!animating(state)) {
        state->running = false;
        lv_timer_pause(timer);
    }
}

static void update_corner(m3_tpl_toggle_button_state_t *state) {
    float target = target_corner(state);
    if (state->corner.target != target) {
        m3_spring_target(&state->corner, target, state->ctx->motion, M3_FAST_SPATIAL);
    }
    if (state->ctx->motion == M3_REDUCED || state->clock == NULL) {
        state->corner.position = target;
        state->corner.velocity = 0.0f;
    }
    apply_corner(state);
    if (state->clock != NULL && !state->running && animating(state)) {
        state->last_tick = lv_tick_get();
        state->running = true;
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void paint(m3_tpl_toggle_button_state_t *state) {
    const m3_tpl_toggle_button_cfg_t *cfg = &state->cfg;
    const m3_colors_t *colors = &state->ctx->colors;
    m3_density_t d = state->ctx->density;
    bool filled = true;
    bool outlined = false;
    bool elevated = false;
    lv_color_t fill = cfg->checked ? colors->primary : colors->surface_container;
    lv_color_t ink = cfg->checked ? colors->on_primary : colors->on_surface_variant;

    switch (cfg->variant) {
    case M3_TOGGLE_BUTTON_TONAL:
        fill = cfg->checked ? colors->secondary : colors->secondary_container;
        ink = cfg->checked ? colors->on_secondary : colors->on_secondary_container;
        break;
    case M3_TOGGLE_BUTTON_OUTLINED:
        filled = cfg->checked;
        outlined = !cfg->checked;
        fill = colors->inverse_surface;
        ink = cfg->checked ? colors->inverse_on_surface : colors->on_surface_variant;
        break;
    case M3_TOGGLE_BUTTON_ELEVATED:
        elevated = !cfg->disabled;
        if (!cfg->checked) {
            fill = colors->surface_container_low;
            ink = colors->primary;
        }
        break;
    case M3_TOGGLE_BUTTON_TEXT:
        filled = false;
        ink = cfg->checked ? colors->primary : colors->on_surface_variant;
        break;
    case M3_TOGGLE_BUTTON_FILLED:
    default:
        break;
    }

    lv_opa_t fill_opa = filled ? LV_OPA_COVER : LV_OPA_TRANSP;
    lv_opa_t ink_opa = LV_OPA_COVER;
    lv_opa_t border_opa = LV_OPA_COVER;
    lv_color_t border = colors->outline;
    if (cfg->disabled) {
        fill = colors->on_surface;
        ink = colors->on_surface;
        border = colors->on_surface;
        fill_opa = filled ? M3_DISABLED_CONTAINER : LV_OPA_TRANSP;
        ink_opa = M3_DISABLED_CONTENT;
        border_opa = M3_DISABLED_CONTAINER;
    } else if (state->focused || state->hover) {
        lv_opa_t layer = m3_state_alpha(state->focused ? M3_FOCUS : M3_HOVER);
        if (filled) {
            fill = lv_color_mix(ink, fill, layer);
        } else {
            fill = ink;
            fill_opa = layer;
        }
    }

    int32_t border_width = outlined ? m3_dp(d, 1) : 0;
    int32_t inset = m3_dp(d, tokens(cfg->size)->inset) - border_width;
    state->ink = ink;
    lv_obj_set_style_bg_color(state->face, fill, 0);
    lv_obj_set_style_bg_opa(state->face, fill_opa, 0);
    lv_obj_set_style_border_width(state->face, border_width, 0);
    lv_obj_set_style_border_color(state->face, border, 0);
    lv_obj_set_style_border_opa(state->face, border_opa, 0);
    lv_obj_set_style_pad_left(state->face, inset, 0);
    lv_obj_set_style_pad_right(state->face, inset, 0);
    m3_elevation_apply(state->face, d, colors->shadow, M3_ELEVATION_1, !elevated);
    lv_obj_set_style_text_color(state->label, ink, 0);
    lv_obj_set_style_text_opa(state->label, ink_opa, 0);
    lv_obj_set_style_text_color(state->icon, ink, 0);
    lv_obj_set_style_image_recolor(state->icon, ink, 0);
    lv_obj_set_style_image_recolor_opa(state->icon, LV_OPA_COVER, 0);
    lv_obj_set_style_image_opa(state->icon, ink_opa, 0);
    m3_focus_ring(state->face, d, colors->primary, state->focused && !cfg->disabled);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_refresh_ext_draw_size(state->root);
}

static void set_pressed(m3_tpl_toggle_button_state_t *state, bool pressed) {
    if (state->pressed == pressed) {
        return;
    }
    state->pressed = pressed;
    if (pressed) {
        m3_ripple_press(&state->ripple, lv_tick_get());
    } else {
        m3_ripple_release(&state->ripple, lv_tick_get());
    }
    update_corner(state);
}

static void handle_event(lv_event_t *event) {
    m3_tpl_toggle_button_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->root) {
        return;
    }

    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        if (state->clock != NULL) {
            lv_timer_delete(state->clock);
        }
        *state = (m3_tpl_toggle_button_state_t){0};
        return;
    }

    switch (code) {
    case LV_EVENT_REFR_EXT_DRAW_SIZE: {
        int32_t *extent = lv_event_get_param(event);
        const int32_t required = m3_dp(state->ctx->density, 4);
        if (state->cfg.variant == M3_TOGGLE_BUTTON_ELEVATED && !state->cfg.disabled &&
            *extent < required) {
            *extent = required;
        }
        break;
    }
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
        if (!state->cfg.disabled) {
            state->cfg.checked = !state->cfg.checked;
            paint(state);
            update_corner(state);
            if (state->cfg.change != NULL) {
                state->cfg.change(state->cfg.checked, state->cfg.user);
            }
        }
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = code == LV_EVENT_FOCUSED;
        if (!state->focused) {
            set_pressed(state, false);
        }
        paint(state);
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        state->hover = code == LV_EVENT_HOVER_OVER && !state->cfg.disabled;
        paint(state);
        break;
    default:
        break;
    }
}

void m3_tpl_toggle_button_sync(m3_tpl_toggle_button_state_t *state,
                               const m3_tpl_toggle_button_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    state->cfg = *cfg;
    const size_tokens_t *size = tokens(cfg->size);
    m3_density_t d = state->ctx->density;
    lv_obj_set_size(state->root, LV_SIZE_CONTENT,
                    m3_dp(d, size->height < 48.0f ? 48.0f : size->height));
    lv_obj_set_style_min_width(state->root, m3_dp(d, 48), 0);
    lv_obj_set_size(state->face, LV_SIZE_CONTENT, m3_dp(d, size->height));
    lv_obj_set_style_pad_column(state->row, m3_dp(d, size->gap), 0);
    lv_obj_set_size(state->icon, m3_dp(d, size->icon), m3_dp(d, size->icon));
    if (cfg->icon != NULL) {
        lv_image_set_src(state->icon, cfg->icon);
    }
    lv_obj_set_hidden(state->icon, cfg->icon == NULL);
    lv_label_set_text(state->label, cfg->label != NULL ? cfg->label : "");
    lv_obj_set_hidden(state->label, cfg->label == NULL || cfg->label[0] == '\0');
    m3_type_apply(state->label, d, size->text, false);

    lv_obj_set_clickable(state->root, !cfg->disabled);
    lv_obj_set_click_focusable(state->root, !cfg->disabled);
    if (cfg->disabled) {
        state->pressed = false;
        state->hover = false;
        state->ripple.active = false;
        state->ripple.lifting = false;
        lv_obj_set_hidden(state->ripple.dot, true);
        lv_obj_add_state(state->root, LV_STATE_DISABLED);
    } else {
        lv_obj_remove_state(state->root, LV_STATE_DISABLED);
    }
    update_corner(state);
    paint(state);
}

lv_obj_t *m3_tpl_toggle_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                      m3_tpl_toggle_button_state_t *state,
                                      const m3_tpl_toggle_button_cfg_t *cfg) {
    m3_tpl_toggle_button_cfg_t initial = *cfg;
    *state = (m3_tpl_toggle_button_state_t){.ctx = ctx, .cfg = initial};
    state->root = m3_box(parent);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    state->face = m3_box(state->root);
    lv_obj_set_scrollable(state->face, false);
    lv_obj_set_overflow_visible(state->face, true);
    lv_obj_set_clickable(state->face, false);
    lv_obj_set_style_clip_corner(state->face, true, 0);
    lv_obj_set_flex_flow(state->face, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->face, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    m3_ripple_init(&state->ripple, state->face);
    lv_obj_set_floating(state->ripple.dot, true);
    lv_obj_set_clickable(state->ripple.dot, false);

    state->row = m3_box(state->face);
    lv_obj_set_scrollable(state->row, false);
    lv_obj_set_clickable(state->row, false);
    lv_obj_set_size(state->row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    state->icon = lv_image_create(state->row);
    lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_clickable(state->icon, false);
    state->label = lv_label_create(state->row);
    lv_obj_set_clickable(state->label, false);

    float radius = target_corner(state);
    state->corner.position = radius;
    m3_spring_target(&state->corner, radius, ctx->motion, M3_FAST_SPATIAL);
    state->clock = lv_timer_create(tick, 16, state);
    if (state->clock != NULL) {
        lv_timer_pause(state->clock);
    }
    lv_obj_add_event_cb(state->root, handle_event, LV_EVENT_ALL, state);
    m3_tpl_toggle_button_sync(state, &initial);

    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->root);
    }
    return state->root;
}

void m3_tpl_toggle_button_destroy(m3_tpl_toggle_button_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

typedef struct {
    m3_tpl_toggle_button_cfg_t cfg;
    bool check;
} toggle_demo_item_t;

void m3_tpl_toggle_button_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const toggle_demo_item_t previews[] = {
        {.cfg = {.variant = M3_TOGGLE_BUTTON_FILLED, .size = M3_TOGGLE_BUTTON_XS, .label = "Bold"}},
        {.cfg = {.variant = M3_TOGGLE_BUTTON_TONAL,
                 .size = M3_TOGGLE_BUTTON_S,
                 .label = "Filter",
                 .checked = true},
         .check = true},
        {.cfg = {.variant = M3_TOGGLE_BUTTON_OUTLINED,
                 .size = M3_TOGGLE_BUTTON_M,
                 .label = "Mute",
                 .square = true}},
        {.cfg = {.variant = M3_TOGGLE_BUTTON_ELEVATED,
                 .size = M3_TOGGLE_BUTTON_L,
                 .label = "Pin",
                 .square = true,
                 .checked = true}},
        {.cfg = {.variant = M3_TOGGLE_BUTTON_TEXT,
                 .size = M3_TOGGLE_BUTTON_XL,
                 .label = "Follow",
                 .checked = true}},
        {.cfg = {.variant = M3_TOGGLE_BUTTON_TONAL,
                 .size = M3_TOGGLE_BUTTON_S,
                 .label = "Unavailable",
                 .disabled = true}},
    };

    lv_obj_t *wrap = m3_box(stage);
    lv_obj_set_width(wrap, lv_pct(100));
    lv_obj_set_height(wrap, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wrap, m3_dp(ctx->density, 8), 0);
    lv_obj_set_style_pad_row(wrap, m3_dp(ctx->density, 8), 0);
    for (size_t i = 0; i < sizeof(previews) / sizeof(previews[0]); ++i) {
        m3_tpl_toggle_button_state_t *state = lv_malloc(sizeof(*state));
        if (state != NULL) {
            lv_obj_t *root = m3_tpl_toggle_button_create(wrap, ctx, state, &previews[i].cfg);
            if (previews[i].check) {
                (void)m3_material_symbol_apply_sized(state->icon, M3_MATERIAL_SYMBOL_CHECK,
                                                     ctx->density, state->ink, 20.0f);
                lv_obj_set_hidden(state->icon, false);
            }
            lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, state);
        }
    }
}
