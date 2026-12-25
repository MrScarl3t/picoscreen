#include "m3_tpl_chip.h"

#include <math.h>

static bool chip_selected(const m3_tpl_chip_state_t *state) {
    return state->cfg.selected &&
           (state->cfg.variant == M3_CHIP_FILTER || state->cfg.variant == M3_CHIP_INPUT);
}

static lv_opa_t chip_alpha(float amount) {
    if (amount <= 0.0f)
        return LV_OPA_TRANSP;
    if (amount >= 1.0f)
        return LV_OPA_COVER;
    return (lv_opa_t)(amount * (float)LV_OPA_COVER + 0.5f);
}

static lv_color_t chip_border_color(const m3_tpl_chip_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    if (state->cfg.disabled) {
        return colors->on_surface;
    }
    if (state->cfg.variant == M3_CHIP_ASSIST || state->cfg.variant == M3_CHIP_INPUT) {
        return colors->outline;
    }
    return colors->outline_variant;
}

static void chip_paint(m3_tpl_chip_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    m3_density_t d = state->ctx->density;
    bool disabled = state->cfg.disabled;
    bool elevated = state->cfg.elevated && state->cfg.variant != M3_CHIP_INPUT;
    lv_opa_t selection = chip_alpha(state->selection.position);
    lv_color_t base = elevated ? colors->surface_container_low : colors->surface;
    lv_color_t fill = lv_color_mix(colors->secondary_container, base, selection);
    lv_color_t normal_ink =
        state->cfg.variant == M3_CHIP_INPUT ? colors->on_surface : colors->on_surface_variant;
    state->ink = lv_color_mix(colors->on_secondary_container, normal_ink, selection);
    if (disabled) {
        fill = lv_color_mix(colors->on_surface, colors->surface, (lv_opa_t)M3_DISABLED_CONTAINER);
        state->ink = lv_color_mix(colors->on_surface, fill, (lv_opa_t)M3_DISABLED_CONTENT);
    }

    lv_opa_t layer = disabled ? LV_OPA_TRANSP : chip_alpha(state->effects.position);
    float shape = (float)selection / (float)LV_OPA_COVER;
    lv_obj_set_style_bg_color(state->face, lv_color_mix(state->ink, fill, layer), LV_PART_MAIN);
    lv_obj_set_style_radius(state->face, m3_dp(d, m3_lerp(8.0f, 16.0f, shape)), LV_PART_MAIN);
    const bool borderless = disabled || elevated;
    lv_obj_set_style_border_width(state->face, borderless ? 0 : m3_dp(d, 1), LV_PART_MAIN);
    lv_obj_set_style_border_color(state->face, chip_border_color(state), LV_PART_MAIN);
    lv_obj_set_style_border_opa(state->face, borderless ? LV_OPA_TRANSP : chip_alpha(1.0f - shape),
                                LV_PART_MAIN);
    lv_obj_set_style_shadow_width(state->face, elevated && !disabled ? m3_dp(d, 3) : 0,
                                  LV_PART_MAIN);
    lv_obj_set_style_shadow_color(state->face, colors->shadow, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(state->face, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->label, state->ink, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->icon, state->ink, LV_PART_MAIN);
    lv_obj_set_style_image_recolor(state->icon, state->ink, LV_PART_MAIN);
    m3_focus_ring(state->face, d, colors->primary, !disabled && state->focused == state->action);
    m3_focus_ring(state->remove_target, d, colors->primary,
                  !disabled && state->focused == state->remove_target);
    lv_obj_invalidate(state->remove_icon);
}

static bool chip_spring_step(m3_spring_t *spring, float seconds) {
    (void)m3_spring_step(spring, seconds);
    if (fabsf(spring->position - spring->target) > 0.001f || fabsf(spring->velocity) > 0.01f)
        return true;
    spring->position = spring->target;
    spring->velocity = 0.0f;
    return false;
}

static void chip_tick(lv_timer_t *timer) {
    m3_tpl_chip_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    float seconds = fminf((float)(now - state->last_tick) * 0.001f, 0.05f);
    state->last_tick = now;
    bool selecting = chip_spring_step(&state->selection, seconds);
    bool changing_layer = chip_spring_step(&state->effects, seconds);
    chip_paint(state);
    bool rippling = m3_ripple_tick(&state->ripple, now, state->ink,
                                   state->cfg.disabled || state->ctx->motion == M3_REDUCED);
    if (!selecting && !changing_layer && !rippling) {
        state->running = false;
        lv_timer_pause(timer);
    }
}

static void chip_update_motion(m3_tpl_chip_state_t *state) {
    m3_interaction_t interaction = M3_REST;
    if (!state->cfg.disabled) {
        if (state->pressed != NULL)
            interaction = M3_PRESS;
        else if (state->focused != NULL)
            interaction = M3_FOCUS;
        else if (state->hovered != NULL)
            interaction = M3_HOVER;
    }
    m3_motion_t motion = state->ctx->motion;
    m3_spring_target(&state->selection, chip_selected(state) ? 1.0f : 0.0f, motion,
                     M3_FAST_SPATIAL);
    float opacity = (float)m3_state_alpha(interaction) / (float)LV_OPA_COVER;
    m3_spring_target(&state->effects, opacity, motion, M3_FAST_EFFECTS);
    chip_paint(state);
    if (!state->running) {
        state->last_tick = lv_tick_get();
        state->running = true;
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void chip_draw_remove(lv_event_t *event) {
    lv_obj_t *glyph = lv_event_get_target(event);
    lv_obj_t *target = lv_obj_get_parent(glyph);
    m3_tpl_chip_state_t *state = lv_obj_get_user_data(lv_obj_get_parent(target));
    if (state == NULL)
        return;

    lv_area_t bounds;
    lv_obj_get_coords(glyph, &bounds);
    int32_t x = bounds.x1 + lv_area_get_width(&bounds) / 2;
    int32_t y = bounds.y1 + lv_area_get_height(&bounds) / 2;
    m3_density_t d = state->ctx->density;
    int32_t half = m3_dp(d, 5);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = state->ink;
    line.width = m3_dp(d, 2);
    line.p1.x = (lv_value_precise_t)(x - half);
    line.p1.y = (lv_value_precise_t)(y - half);
    line.p2.x = (lv_value_precise_t)(x + half);
    line.p2.y = (lv_value_precise_t)(y + half);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_draw_line(layer, &line);
    line.p1.y = (lv_value_precise_t)(y + half);
    line.p2.y = (lv_value_precise_t)(y - half);
    lv_draw_line(layer, &line);
}

static void chip_target_event(lv_event_t *event) {
    lv_obj_t *target = lv_event_get_target(event);
    m3_tpl_chip_state_t *state = lv_obj_get_user_data(lv_obj_get_parent(target));
    if (state == NULL || state->cfg.disabled)
        return;

    bool removing = target == state->remove_target;
    if (removing && !state->cfg.removable)
        return;

    switch (lv_event_get_code(event)) {
    case LV_EVENT_CLICKED: {
        void (*callback)(void *) = removing ? state->cfg.remove : state->cfg.activate;
        if (!removing && state->cfg.variant == M3_CHIP_FILTER) {
            state->cfg.selected = !state->cfg.selected;
            chip_update_motion(state);
        }
        if (callback != NULL)
            callback(state->cfg.user);
        return;
    }
    case LV_EVENT_PRESSED:
        state->pressed = target;
        m3_ripple_press(&state->ripple, lv_tick_get());
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (state->pressed == target) {
            state->pressed = NULL;
            m3_ripple_release(&state->ripple, lv_tick_get());
        }
        break;
    case LV_EVENT_HOVER_OVER:
        state->hovered = target;
        break;
    case LV_EVENT_HOVER_LEAVE:
        if (state->hovered == target)
            state->hovered = NULL;
        break;
    case LV_EVENT_FOCUSED:
        state->focused = target;
        break;
    case LV_EVENT_DEFOCUSED:
        if (state->focused == target)
            state->focused = NULL;
        break;
    default:
        return;
    }
    chip_update_motion(state);
}

static void chip_delete(lv_event_t *event) {
    m3_tpl_chip_state_t *state = lv_event_get_user_data(event);
    lv_obj_set_user_data(state->root, NULL);
    if (state->clock != NULL)
        lv_timer_delete(state->clock);
    *state = (m3_tpl_chip_state_t){0};
}

static void chip_target_enable(lv_obj_t *target, bool enabled) {
    lv_obj_set_clickable(target, enabled);
    lv_obj_set_click_focusable(target, enabled);
    if (enabled)
        lv_obj_remove_state(target, LV_STATE_DISABLED);
    else
        lv_obj_add_state(target, LV_STATE_DISABLED);
}

void m3_tpl_chip_sync(m3_tpl_chip_state_t *state, const m3_tpl_chip_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL)
        return;

    state->cfg = *cfg;
    if (cfg->disabled || (!cfg->removable && state->pressed == state->remove_target)) {
        if (state->pressed != NULL)
            m3_ripple_release(&state->ripple, lv_tick_get());
        state->pressed = NULL;
    }
    if (cfg->disabled || (!cfg->removable && state->hovered == state->remove_target))
        state->hovered = NULL;
    if (!cfg->removable && state->focused == state->remove_target)
        state->focused = NULL;

    m3_density_t d = state->ctx->density;
    int32_t hit = m3_dp(d, 48);
    int32_t icon = m3_dp(d, 18);
    int32_t gap = m3_dp(d, 8);
    bool has_icon = cfg->icon != NULL;
    lv_label_set_text(state->label, cfg->label != NULL ? cfg->label : "");
    lv_obj_set_hidden(state->icon, !has_icon);
    lv_image_set_src(state->icon, cfg->icon);

    int32_t label_left = m3_dp(d, 16);
    if (has_icon)
        label_left = gap + icon + gap;
    int32_t label_width = lv_obj_get_self_width(state->label);
    int32_t width = label_left + label_width + m3_dp(d, 16);
    if (width < hit)
        width = hit;
    int32_t remove_overhang = 0;
    if (cfg->removable) {
        width = label_left + label_width + gap + icon + gap;
        if (width < hit)
            width = hit;
        remove_overhang = hit / 2 - (gap + icon / 2);
        if (remove_overhang < 0)
            remove_overhang = 0;
    }

    lv_obj_set_size(state->root, width, hit);
    lv_obj_set_size(state->face, width, m3_dp(d, 32));
    lv_obj_set_size(state->action, width, hit);
    lv_obj_set_size(state->remove_target, hit, hit);
    lv_obj_set_size(state->icon, icon, icon);
    lv_obj_set_size(state->remove_icon, icon, icon);
    lv_obj_center(state->face);
    lv_obj_align(state->action, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(state->remove_target, LV_ALIGN_RIGHT_MID, remove_overhang, 0);
    lv_obj_align(state->icon, LV_ALIGN_LEFT_MID, gap, 0);
    lv_obj_align(state->label, LV_ALIGN_LEFT_MID, label_left, 0);
    lv_obj_center(state->remove_icon);

    lv_obj_set_hidden(state->remove_target, !cfg->removable);
    chip_target_enable(state->action, !cfg->disabled);
    chip_target_enable(state->remove_target, cfg->removable && !cfg->disabled);
    chip_update_motion(state);
}

lv_obj_t *m3_tpl_chip_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_chip_state_t *state,
                             const m3_tpl_chip_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL)
        return NULL;

    m3_tpl_chip_cfg_t initial = *cfg;
    *state = (m3_tpl_chip_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    lv_obj_set_user_data(state->root, state);
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    const int32_t hit = m3_dp(ctx->density, 48);
    const int32_t icon = m3_dp(ctx->density, 18);
    int32_t remove_overhang = hit / 2 - (m3_dp(ctx->density, 8) + icon / 2);
    if (remove_overhang < 0) {
        remove_overhang = 0;
    }
    const int32_t focus_extent = m3_dp(ctx->density, (float)M3_FOCUS_GAP_DP) +
                                 m3_dp(ctx->density, (float)M3_FOCUS_RING_DP) + remove_overhang;
    lv_obj_set_ext_draw_size(state->root, focus_extent);
    lv_obj_refresh_ext_draw_size(state->root);
    lv_obj_add_event_cb(state->root, chip_delete, LV_EVENT_DELETE, state);

    state->face = m3_box(state->root);
    lv_obj_set_clickable(state->face, false);
    lv_obj_set_style_bg_opa(state->face, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(state->face, true, LV_PART_MAIN);
    m3_ripple_init(&state->ripple, state->face);

    state->action = m3_box(state->root);
    state->icon = lv_image_create(state->action);
    lv_obj_set_clickable(state->icon, false);
    lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_style_image_recolor_opa(state->icon, LV_OPA_COVER, LV_PART_MAIN);
    m3_type_apply(state->icon, ctx->density, M3_TITLE_MEDIUM, false);
    state->label = lv_label_create(state->action);
    lv_obj_set_clickable(state->label, false);
    m3_type_apply(state->label, ctx->density, M3_LABEL_LARGE, false);

    state->remove_target = m3_box(state->root);
    lv_obj_set_style_radius(state->remove_target, m3_dp(ctx->density, 8), LV_PART_MAIN);
    state->remove_icon = m3_box(state->remove_target);
    lv_obj_set_clickable(state->remove_icon, false);
    lv_obj_add_event_cb(state->remove_icon, chip_draw_remove, LV_EVENT_DRAW_MAIN, NULL);
    state->clock = lv_timer_create(chip_tick, 16, state);
    if (state->clock == NULL) {
        m3_tpl_chip_destroy(state);
        return NULL;
    }
    state->cfg = initial;
    state->selection.position = chip_selected(state) ? 1.0f : 0.0f;
    m3_tpl_chip_sync(state, &initial);

    lv_obj_add_event_cb(state->action, chip_target_event, LV_EVENT_ALL, NULL);
    lv_obj_add_event_cb(state->remove_target, chip_target_event, LV_EVENT_ALL, NULL);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->action);
        lv_group_add_obj(group, state->remove_target);
    }
    return state->root;
}

void m3_tpl_chip_destroy(m3_tpl_chip_state_t *state) {
    if (state != NULL && state->root != NULL)
        lv_obj_delete(state->root);
}

static void chip_demo_delete(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void chip_demo_remove(void *user) {
    m3_tpl_chip_destroy(user);
}

void m3_tpl_chip_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const m3_tpl_chip_cfg_t examples[] = {
        {.variant = M3_CHIP_ASSIST, .label = "Add preset", .icon = LV_SYMBOL_PLUS},
        {.variant = M3_CHIP_FILTER, .label = "Ready", .selected = true},
        {.variant = M3_CHIP_FILTER, .label = "Printing", .elevated = true},
        {.variant = M3_CHIP_INPUT, .label = "PLA", .selected = true, .removable = true},
        {.variant = M3_CHIP_SUGGESTION, .label = "Recent files", .elevated = true},
        {.variant = M3_CHIP_SUGGESTION, .label = "Favorites", .disabled = true},
    };
    const m3_density_t d = ctx->density;
    lv_obj_t *wrap = m3_box(stage);
    if (wrap == NULL) {
        return;
    }
    lv_obj_set_width(wrap, lv_pct(100));
    lv_obj_set_height(wrap, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(wrap, m3_dp(d, 8), LV_PART_MAIN);
    lv_obj_set_style_pad_row(wrap, m3_dp(d, 8), LV_PART_MAIN);
    lv_obj_set_style_pad_column(wrap, m3_dp(d, 8), LV_PART_MAIN);
    lv_obj_set_overflow_visible(wrap, true);
    lv_obj_set_ext_draw_size(wrap, m3_dp(d, 16));
    lv_obj_refresh_ext_draw_size(wrap);
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        m3_tpl_chip_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL)
            return;

        m3_tpl_chip_cfg_t cfg = examples[i];
        if (cfg.removable) {
            cfg.remove = chip_demo_remove;
            cfg.user = state;
        }
        lv_obj_t *root = m3_tpl_chip_create(wrap, ctx, state, &cfg);
        if (root == NULL) {
            lv_free(state);
            return;
        }
        lv_obj_add_event_cb(root, chip_demo_delete, LV_EVENT_DELETE, state);
    }
}
