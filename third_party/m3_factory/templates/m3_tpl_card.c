#include "m3_tpl_card.h"

static bool card_interactive(const m3_tpl_card_state_t *state) {
    return state->cfg.activate != NULL && !state->cfg.disabled;
}

static void card_apply_effect(m3_tpl_card_state_t *state) {
    float position = state->effect.position;
    if (position < 0.0f) {
        position = 0.0f;
    }
    if (position > 1.0f) {
        position = 1.0f;
    }
    lv_obj_set_style_bg_opa(state->layer, (lv_opa_t)(position * (float)LV_OPA_COVER + 0.5f), 0);
}

static void card_tick(lv_timer_t *timer) {
    m3_tpl_card_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    if (elapsed > 50U) {
        elapsed = 50U;
    }

    bool moving = state->effect.position != state->effect.target || state->effect.velocity != 0.0f;
    if (moving) {
        m3_spring_step(&state->effect, (float)elapsed / 1000.0f);
        float offset = state->effect.position - state->effect.target;
        if (offset > -0.001f && offset < 0.001f && state->effect.velocity > -0.01f &&
            state->effect.velocity < 0.01f) {
            state->effect.position = state->effect.target;
            state->effect.velocity = 0.0f;
            moving = false;
        }
        card_apply_effect(state);
    }
    if (state->ripple.active) {
        m3_ripple_tick(&state->ripple, now, state->ctx->colors.on_surface, false);
    }
    if (!moving && !state->ripple.active) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void card_update_interaction(m3_tpl_card_state_t *state) {
    const m3_context_t *ctx = state->ctx;
    bool interactive = card_interactive(state);
    m3_interaction_t interaction = M3_REST;
    if (interactive) {
        if (state->pressed) {
            interaction = M3_PRESS;
        } else if (state->focused) {
            interaction = M3_FOCUS;
        } else if (state->hover) {
            interaction = M3_HOVER;
        }
    }

    float target = (float)m3_state_alpha(interaction) / (float)LV_OPA_COVER;
    m3_spring_target(&state->effect, target, ctx->motion, M3_FAST_EFFECTS);
    m3_focus_ring(state->root, ctx->density, ctx->colors.secondary, interactive && state->focused);
    if (!interactive || ctx->motion == M3_REDUCED || state->clock == NULL) {
        state->effect.position = target;
        state->effect.velocity = 0.0f;
        card_apply_effect(state);
    }
    if (state->clock != NULL && !state->ticking &&
        (state->ripple.active || state->effect.position != target ||
         state->effect.velocity != 0.0f)) {
        state->last_tick = lv_tick_get();
        state->ticking = true;
        lv_timer_resume(state->clock);
    }
}

static void card_event(lv_event_t *event) {
    m3_tpl_card_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->root) {
        return;
    }
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        if (state->clock != NULL) {
            lv_timer_delete(state->clock);
        }
        *state = (m3_tpl_card_state_t){0};
        return;
    }
    if (!card_interactive(state)) {
        return;
    }

    switch (code) {
    case LV_EVENT_PRESSED:
        state->pressed = true;
        if (state->clock != NULL && state->ctx->motion != M3_REDUCED) {
            m3_ripple_press(&state->ripple, lv_tick_get());
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        state->pressed = false;
        if (state->ripple.active && !state->ripple.lifting) {
            m3_ripple_release(&state->ripple, lv_tick_get());
        }
        break;
    case LV_EVENT_HOVER_OVER:
        state->hover = true;
        break;
    case LV_EVENT_HOVER_LEAVE:
        state->hover = false;
        break;
    case LV_EVENT_FOCUSED:
        state->focused = true;
        break;
    case LV_EVENT_DEFOCUSED:
        state->focused = false;
        break;
    case LV_EVENT_CLICKED:
        state->cfg.activate(state->cfg.user);
        return;
    default:
        return;
    }
    card_update_interaction(state);
}

static void card_apply_surface(m3_tpl_card_state_t *state) {
    m3_density_t density = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    bool outlined = state->cfg.variant == M3_CARD_OUTLINED;
    bool elevated = state->cfg.variant == M3_CARD_ELEVATED;
    lv_color_t fill = colors->surface_container_highest;
    lv_color_t stroke = colors->outline_variant;
    if (outlined) {
        fill = colors->surface;
    } else if (elevated) {
        fill = colors->surface_container_low;
    }
    if (state->cfg.disabled) {
        lv_color_t disabled =
            lv_color_mix(colors->on_surface, colors->surface, M3_DISABLED_CONTAINER);
        if (outlined) {
            stroke = disabled;
        } else {
            fill = disabled;
        }
    }

    lv_obj_set_style_bg_color(state->root, fill, 0);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(state->root, outlined ? m3_dp(density, 1) : 0, 0);
    lv_obj_set_style_border_color(state->root, stroke, 0);
    lv_obj_set_style_border_opa(state->root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_post(state->root, true, 0);
    lv_obj_set_style_shadow_color(state->root, colors->shadow, 0);
    lv_obj_set_style_shadow_width(state->root, elevated ? m3_dp(density, 1) : 0, 0);
    lv_obj_set_style_shadow_offset_y(state->root, elevated ? m3_dp(density, 1) : 0, 0);
    lv_obj_set_style_shadow_opa(state->root, elevated ? LV_OPA_30 : LV_OPA_TRANSP, 0);
}

void m3_tpl_card_sync(m3_tpl_card_state_t *state, const m3_tpl_card_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }
    state->cfg = *cfg;
    bool interactive = card_interactive(state);
    lv_obj_set_clickable(state->root, interactive);
    lv_obj_set_click_focusable(state->root, interactive);
    if (cfg->disabled) {
        lv_obj_add_state(state->root, LV_STATE_DISABLED);
    } else {
        lv_obj_remove_state(state->root, LV_STATE_DISABLED);
    }
    if (!interactive) {
        state->pressed = false;
        state->hover = false;
        state->focused = false;
        state->ripple.active = false;
        state->ripple.lifting = false;
        lv_obj_set_hidden(state->ripple.dot, true);
    } else {
        state->focused = lv_obj_has_state(state->root, LV_STATE_FOCUSED);
    }

    bool show_label = cfg->label != NULL && cfg->label[0] != '\0';
    bool show_icon = cfg->icon != NULL;
    lv_label_set_text(state->label, show_label ? cfg->label : "");
    if (show_icon) {
        lv_image_set_src(state->icon, cfg->icon);
    } else if (lv_image_get_src(state->icon) != NULL) {
        lv_image_set_src(state->icon, NULL);
    }
    lv_obj_set_hidden(state->label, !show_label);
    lv_obj_set_hidden(state->icon, !show_icon);
    lv_obj_set_hidden(state->header, !show_label && !show_icon);
    lv_obj_set_style_opa(state->content, cfg->disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
    card_apply_surface(state);
    card_update_interaction(state);
}

lv_obj_t *m3_tpl_card_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_card_state_t *state,
                             const m3_tpl_card_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL) {
        return NULL;
    }
    m3_tpl_card_cfg_t initial = *cfg;
    lv_obj_t *root = m3_box(parent);
    *state = (m3_tpl_card_state_t){.root = root, .ctx = ctx};
    if (root == NULL) {
        return NULL;
    }
    m3_density_t density = ctx->density;
    lv_obj_set_size(root, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(root, m3_dp(density, 12), 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_set_scrollable(root, false);
    lv_obj_set_overflow_visible(root, false);

    state->layer = m3_box(root);
    lv_obj_set_floating(state->layer, true);
    lv_obj_set_size(state->layer, lv_pct(100), lv_pct(100));
    lv_obj_set_style_radius(state->layer, m3_dp(density, 12), 0);
    lv_obj_set_style_bg_color(state->layer, ctx->colors.on_surface, 0);
    lv_obj_set_style_bg_opa(state->layer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_clip_corner(state->layer, true, 0);
    lv_obj_set_clickable(state->layer, false);
    lv_obj_set_scrollable(state->layer, false);
    lv_obj_set_overflow_visible(state->layer, false);
    m3_ripple_init(&state->ripple, state->layer);
    lv_obj_set_clickable(state->ripple.dot, false);
    lv_obj_set_click_focusable(state->ripple.dot, false);

    state->content = m3_box(root);
    lv_obj_set_size(state->content, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_bg_opa(state->content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(state->content, m3_dp(density, 16), 0);
    lv_obj_set_style_pad_row(state->content, m3_dp(density, 8), 0);
    lv_obj_set_style_text_color(state->content, ctx->colors.on_surface, 0);
    lv_obj_set_clickable(state->content, false);
    lv_obj_set_scrollable(state->content, false);

    state->header = m3_box(state->content);
    lv_obj_set_size(state->header, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_opa(state->header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_column(state->header, m3_dp(density, 8), 0);
    lv_obj_set_clickable(state->header, false);
    lv_obj_set_scrollable(state->header, false);

    state->icon = lv_image_create(state->header);
    lv_obj_set_size(state->icon, m3_dp(density, 24), m3_dp(density, 24));
    lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_set_style_image_recolor(state->icon, ctx->colors.on_surface_variant, 0);
    lv_obj_set_style_image_recolor_opa(state->icon, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(state->icon, ctx->colors.on_surface_variant, 0);
    lv_obj_set_clickable(state->icon, false);
    state->label = lv_label_create(state->header);
    m3_type_apply(state->label, density, M3_BODY_MEDIUM, false);
    lv_obj_set_style_text_color(state->label, ctx->colors.on_surface, 0);
    lv_obj_set_clickable(state->label, false);

    state->clock = lv_timer_create(card_tick, 16, state);
    if (state->clock != NULL) {
        lv_timer_pause(state->clock);
    }
    lv_obj_add_event_cb(root, card_event, LV_EVENT_ALL, state);
    m3_tpl_card_sync(state, &initial);
    return root;
}

void m3_tpl_card_destroy(m3_tpl_card_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void card_demo_activate(void *user) {
    m3_tpl_card_state_t *state = user;
    lv_obj_t *description = lv_obj_get_child(state->content, 1);
    if (description != NULL) {
        lv_label_set_text(description, "Card activated");
    }
    if (state->icon != NULL) {
        if (m3_material_symbol_apply(state->icon, M3_MATERIAL_SYMBOL_CHECK, state->ctx->density,
                                     state->ctx->colors.on_surface_variant)) {
            lv_obj_set_hidden(state->icon, false);
            lv_obj_invalidate(state->root);
        }
    }
}

static void card_demo_delete(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_card_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const struct {
        m3_card_variant_t variant;
        const char *label;
        const char *description;
        bool interactive, disabled;
    } samples[] = {
        {M3_CARD_FILLED, "Filled", "Passive content", false, false},
        {M3_CARD_OUTLINED, "Outlined", "Select this card", true, false},
        {M3_CARD_ELEVATED, "Elevated", "Select this card", true, false},
        {M3_CARD_FILLED, "Disabled", "Selection unavailable", true, true},
    };

    const m3_density_t density = ctx->density;
    lv_display_t *display = lv_obj_get_display(stage);
    const int32_t resolution = display != NULL ? lv_display_get_horizontal_resolution(display) : 0;
    const bool compact = m3_window_class(density, resolution) == M3_COMPACT;
    lv_obj_t *grid = m3_box(stage);
    if (grid == NULL) {
        return;
    }
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, LV_SIZE_CONTENT);
    if (compact) {
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_column(grid, m3_dp(density, 8), 0);
        lv_obj_set_style_pad_row(grid, m3_dp(density, 8), 0);
    } else {
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_row(grid, m3_dp(density, 4), 0);
    }

    for (size_t i = 0; i < sizeof samples / sizeof samples[0]; ++i) {
        m3_tpl_card_state_t *state = lv_malloc(sizeof *state);
        if (state == NULL) {
            return;
        }
        m3_tpl_card_cfg_t cfg = {
            .variant = samples[i].variant,
            .label = samples[i].label,
            .disabled = samples[i].disabled,
        };
        lv_obj_t *card = m3_tpl_card_create(grid, ctx, state, &cfg);
        if (card == NULL) {
            lv_free(state);
            return;
        }
        if (compact) {
            lv_obj_set_width(card, m3_dp(density, 248));
        } else {
            lv_obj_set_width(card, lv_pct(100));
        }
        lv_obj_add_event_cb(card, card_demo_delete, LV_EVENT_DELETE, state);
        lv_obj_t *description = lv_label_create(state->content);
        m3_type_apply(description, density, M3_BODY_MEDIUM, false);
        lv_obj_set_style_text_color(description, ctx->colors.on_surface_variant, 0);
        lv_label_set_text(description, samples[i].description);
        if (samples[i].interactive) {
            cfg.activate = card_demo_activate;
            cfg.user = state;
            m3_tpl_card_sync(state, &cfg);
        }
    }
}
