#include "m3_tpl_fab.h"

#include <math.h>

typedef struct {
    float height, icon, radius, leading, trailing;
} fab_metrics_t;

static const fab_metrics_t fab_metrics[] = {
    [M3_FAB_SMALL] = {40, 24, 12, 12, 16},
    [M3_FAB_STANDARD] = {56, 24, 16, 16, 20},
    [M3_FAB_MEDIUM] = {80, 28, 20, 24, 24},
    [M3_FAB_LARGE] = {96, 32, 28, 28, 28},
};

static float fab_unit(float value) {
    return fminf(1.0f, fmaxf(0.0f, value));
}

static void fab_target(m3_spring_t *spring, float target, m3_motion_t motion,
                       m3_motion_token_t token, bool snap) {
    m3_spring_target(spring, target, motion, token);
    if (snap || motion == M3_REDUCED) {
        spring->position = target;
        spring->velocity = 0.0f;
    }
}

static bool fab_moving(const m3_spring_t *spring) {
    return spring->position != spring->target || spring->velocity != 0.0f;
}

static void fab_step(m3_spring_t *spring, float seconds) {
    if (!fab_moving(spring)) {
        return;
    }
    m3_spring_step(spring, seconds);
    if (fabsf(spring->position - spring->target) < 0.001f && fabsf(spring->velocity) < 0.001f) {
        spring->position = spring->target;
        spring->velocity = 0.0f;
    }
}

static void fab_render(m3_tpl_fab_state_t *state) {
    float expansion = fab_unit(state->expansion.position);
    int32_t width =
        (int32_t)lroundf(m3_lerp((float)state->height, (float)state->expanded_width, expansion));
    int32_t centered = (state->height - state->icon_size) / 2;
    int32_t left = (int32_t)lroundf(m3_lerp((float)centered, (float)state->leading, expansion));
    lv_opa_t label_opa =
        (lv_opa_t)lroundf(fab_unit(state->label_opacity.position) *
                          (float)(state->cfg.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER));
    lv_opa_t wash_opa =
        (lv_opa_t)lroundf(fab_unit(state->wash_opacity.position) * (float)LV_OPA_COVER);

    lv_obj_set_size(state->face, width, state->height);
    lv_obj_align(state->slot, LV_ALIGN_LEFT_MID, left, 0);
    lv_obj_align(state->label, LV_ALIGN_LEFT_MID, left + state->icon_size + state->gap, 0);
    lv_obj_set_hidden(state->label, width == state->height || label_opa == LV_OPA_TRANSP);
    lv_obj_set_style_opa(state->label, label_opa, 0);
    lv_obj_set_style_bg_opa(state->wash, wash_opa, 0);
}

static bool fab_animating(const m3_tpl_fab_state_t *state) {
    return fab_moving(&state->expansion) || fab_moving(&state->label_opacity) ||
           fab_moving(&state->wash_opacity);
}

static void fab_wake(m3_tpl_fab_state_t *state) {
    if (!state->ticking && (fab_animating(state) || state->ripple.active)) {
        state->ticking = true;
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void fab_tick(lv_timer_t *timer) {
    m3_tpl_fab_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    float seconds = fminf((float)(now - state->last_tick) / 1000.0f, 0.05f);
    state->last_tick = now;
    if (fab_animating(state)) {
        fab_step(&state->expansion, seconds);
        fab_step(&state->label_opacity, seconds);
        fab_step(&state->wash_opacity, seconds);
        fab_render(state);
    }
    if (state->ripple.active) {
        m3_ripple_tick(&state->ripple, now, state->ink, state->ctx->motion == M3_REDUCED);
    }
    if (!fab_animating(state) && !state->ripple.active) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void fab_interaction(m3_tpl_fab_state_t *state) {
    m3_interaction_t interaction = M3_REST;
    if (!state->cfg.disabled) {
        if (state->pressed) {
            interaction = M3_PRESS;
        } else if (state->focused) {
            interaction = M3_FOCUS;
        } else if (state->hover) {
            interaction = M3_HOVER;
        }
    }
    float alpha = (float)m3_state_alpha(interaction) / (float)LV_OPA_COVER;
    fab_target(&state->wash_opacity, alpha, state->ctx->motion, M3_FAST_EFFECTS, false);
    m3_focus_ring(state->face, state->ctx->density, state->ink,
                  state->focused && !state->cfg.disabled);
    if (state->ctx->motion == M3_REDUCED) {
        fab_render(state);
    }
    fab_wake(state);
}

static void fab_event(lv_event_t *event) {
    m3_tpl_fab_state_t *state = lv_event_get_user_data(event);
    lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_PRESSED:
        if (!state->cfg.disabled && !state->pressed) {
            state->pressed = true;
            m3_ripple_press(&state->ripple, lv_tick_get());
        }
        break;
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_RELEASED:
        if (state->pressed) {
            state->pressed = false;
            m3_ripple_release(&state->ripple, lv_tick_get());
        }
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        state->hover = code == LV_EVENT_HOVER_OVER;
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = code == LV_EVENT_FOCUSED;
        break;
    case LV_EVENT_CLICKED:
        if (!state->cfg.disabled && state->cfg.activate != NULL) {
            state->cfg.activate(state->cfg.user);
        }
        return;
    default:
        return;
    }
    fab_interaction(state);
}

static void fab_deleted(lv_event_t *event) {
    m3_tpl_fab_state_t *state = lv_event_get_user_data(event);
    lv_obj_remove_event_cb(state->face, fab_event);
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
    }
    *state = (m3_tpl_fab_state_t){0};
}

static lv_color_t fab_colors(m3_tpl_fab_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    if (state->cfg.disabled) {
        state->ink = colors->on_surface;
        return lv_color_mix(colors->on_surface, colors->surface, M3_DISABLED_CONTAINER);
    }
    switch (state->cfg.variant) {
    case M3_FAB_SECONDARY:
        state->ink = colors->on_secondary_container;
        return colors->secondary_container;
    case M3_FAB_TERTIARY:
        state->ink = colors->on_tertiary_container;
        return colors->tertiary_container;
    default:
        state->ink = colors->on_primary_container;
        return colors->primary_container;
    }
}

void m3_tpl_fab_sync(m3_tpl_fab_state_t *state, const m3_tpl_fab_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }
    m3_density_t density = state->ctx->density;
    m3_motion_t motion = state->ctx->motion;
    m3_fab_size_t size = (unsigned)cfg->size <= M3_FAB_LARGE ? cfg->size : M3_FAB_STANDARD;
    const fab_metrics_t *metrics = &fab_metrics[size];
    bool first = state->height == 0;
    bool extended = cfg->extended && cfg->label != NULL && cfg->label[0] != '\0';
    if (first || state->cfg.size != size) {
        state->expanded_width = m3_dp(density, metrics->height);
        state->envelope_width = state->expanded_width;
    }
    state->cfg = *cfg;
    state->cfg.size = size;
    state->height = m3_dp(density, metrics->height);
    state->icon_size = m3_dp(density, metrics->icon);
    state->leading = m3_dp(density, metrics->leading);
    state->trailing = m3_dp(density, metrics->trailing);
    state->gap = m3_dp(density, 8);
    lv_color_t fill = fab_colors(state);

    m3_type_role_t role = M3_LABEL_LARGE;
    if (size == M3_FAB_MEDIUM) {
        role = M3_TITLE_MEDIUM;
    } else if (size == M3_FAB_LARGE) {
        role = M3_TITLE_LARGE;
    }
    m3_type_apply(state->label, density, role, false);
    if (extended || (first && cfg->label != NULL)) {
        lv_label_set_text(state->label, cfg->label);
        lv_point_t text_size;
        lv_text_get_size(&text_size, lv_label_get_text(state->label),
                         lv_obj_get_style_text_font(state->label, LV_PART_MAIN),
                         lv_obj_get_style_text_letter_space(state->label, LV_PART_MAIN),
                         lv_obj_get_style_text_line_space(state->label, LV_PART_MAIN), LV_COORD_MAX,
                         LV_TEXT_FLAG_NONE);
        state->expanded_width =
            state->leading + state->icon_size + state->gap + text_size.x + state->trailing;
        if (state->expanded_width > state->envelope_width) {
            state->envelope_width = state->expanded_width;
        }
    }

    lv_obj_set_size(state->root, state->envelope_width, state->height);
    lv_obj_set_size(state->slot, state->icon_size, state->icon_size);
    lv_obj_set_size(state->icon, state->icon_size, state->icon_size);
    if (cfg->icon != NULL) {
        lv_image_set_src(state->icon, cfg->icon);
        lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
    } else {
        (void)m3_material_symbol_apply_sized(state->icon, M3_MATERIAL_SYMBOL_ADD, density,
                                             state->ink, metrics->icon);
    }
    lv_obj_set_hidden(state->icon, false);
    lv_obj_set_style_radius(state->face, m3_dp(density, metrics->radius), 0);
    lv_obj_set_style_bg_color(state->face, fill, 0);
    lv_obj_set_style_bg_color(state->wash, state->ink, 0);
    lv_obj_set_style_text_color(state->label, state->ink, 0);
    lv_obj_set_style_image_recolor(state->icon, state->ink, 0);
    lv_obj_set_style_image_opa(state->icon, cfg->disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(state->face, cfg->disabled ? 0 : m3_dp(density, 12), 0);
    lv_obj_set_clickable(state->face, !cfg->disabled);
    lv_obj_set_click_focusable(state->face, !cfg->disabled);
    lv_obj_set_state(state->face, LV_STATE_DISABLED, cfg->disabled);
    if (cfg->disabled && state->pressed) {
        state->pressed = false;
        m3_ripple_release(&state->ripple, lv_tick_get());
    }
    float target = extended ? 1.0f : 0.0f;
    fab_target(&state->expansion, target, motion, M3_DEFAULT_SPATIAL, first);
    fab_target(&state->label_opacity, target, motion, M3_FAST_EFFECTS, first);
    fab_interaction(state);
    fab_render(state);
    lv_obj_invalidate(state->slot);
}

lv_obj_t *m3_tpl_fab_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_fab_state_t *state,
                            const m3_tpl_fab_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL) {
        return NULL;
    }
    *state = (m3_tpl_fab_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    state->face = m3_box(state->root);
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_style_align(state->face, LV_ALIGN_RIGHT_MID, 0);
    lv_obj_set_style_bg_opa(state->face, LV_OPA_COVER, 0);
    lv_obj_set_style_clip_corner(state->face, true, 0);
    lv_obj_set_style_shadow_color(state->face, ctx->colors.shadow, 0);
    lv_obj_set_style_shadow_opa(state->face, LV_OPA_30, 0);
    lv_obj_set_style_shadow_offset_y(state->face, m3_dp(ctx->density, 3), 0);

    state->wash = m3_box(state->face);
    lv_obj_set_clickable(state->wash, false);
    lv_obj_set_size(state->wash, lv_pct(100), lv_pct(100));
    m3_ripple_init(&state->ripple, state->face);
    if (state->ripple.dot != NULL) {
        lv_obj_set_clickable(state->ripple.dot, false);
    }
    state->slot = m3_box(state->face);
    lv_obj_set_clickable(state->slot, false);
    state->icon = lv_image_create(state->slot);
    lv_obj_set_clickable(state->icon, false);
    lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_style_image_recolor_opa(state->icon, LV_OPA_COVER, 0);
    state->label = lv_label_create(state->face);
    lv_obj_set_clickable(state->label, false);
    lv_obj_set_size(state->label, LV_SIZE_CONTENT, LV_SIZE_CONTENT);

    lv_obj_add_event_cb(state->root, fab_deleted, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(state->face, fab_event, LV_EVENT_ALL, state);
    state->clock = lv_timer_create(fab_tick, 16, state);
    if (state->clock == NULL) {
        m3_tpl_fab_destroy(state);
        return NULL;
    }
    lv_timer_pause(state->clock);
    m3_tpl_fab_sync(state, cfg);
    return state->root;
}

void m3_tpl_fab_destroy(m3_tpl_fab_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void fab_demo_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void fab_demo_toggle(void *user) {
    m3_tpl_fab_state_t *state = user;
    m3_tpl_fab_cfg_t cfg = state->cfg;
    cfg.extended = !cfg.extended;
    m3_tpl_fab_sync(state, &cfg);
}

typedef struct {
    m3_tpl_fab_cfg_t cfg;
    const char *caption;
} fab_demo_sample_t;

static lv_obj_t *fab_demo_row(lv_obj_t *stage, const m3_context_t *ctx) {
    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(row, m3_dp(ctx->density, 24), 0);
    return row;
}

static bool fab_demo_sample(lv_obj_t *row, const m3_context_t *ctx,
                            const fab_demo_sample_t *sample) {
    m3_tpl_fab_state_t *state = lv_malloc(sizeof(*state));
    if (state == NULL) {
        return false;
    }
    lv_obj_t *item = m3_box(row);
    lv_obj_set_size(item, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(item, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(item, m3_dp(ctx->density, 8), 0);
    m3_tpl_fab_cfg_t cfg = sample->cfg;
    if (cfg.extended) {
        cfg.activate = fab_demo_toggle;
        cfg.user = state;
    }
    lv_obj_t *root = m3_tpl_fab_create(item, ctx, state, &cfg);
    if (root == NULL) {
        lv_obj_delete(item);
        lv_free(state);
        return false;
    }
    lv_obj_add_event_cb(root, fab_demo_deleted, LV_EVENT_DELETE, state);
    lv_obj_t *caption = lv_label_create(item);
    lv_obj_set_clickable(caption, false);
    m3_type_apply(caption, ctx->density, M3_LABEL_MEDIUM, false);
    lv_obj_set_style_text_color(caption, ctx->colors.on_surface_variant, 0);
    lv_label_set_text(caption, sample->caption);
    return true;
}

void m3_tpl_fab_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const fab_demo_sample_t samples[] = {
        {.cfg = {.size = M3_FAB_SMALL, .variant = M3_FAB_SECONDARY},
         .caption = "Small · Secondary"},
        {.cfg = {.size = M3_FAB_STANDARD, .label = "Create note", .extended = true},
         .caption = "Standard · Primary"},
        {.cfg = {.size = M3_FAB_MEDIUM, .variant = M3_FAB_TERTIARY},
         .caption = "Medium · Tertiary"},
        {.cfg = {.size = M3_FAB_LARGE,
                 .variant = M3_FAB_SECONDARY,
                 .label = "New project",
                 .extended = true},
         .caption = "Large · Secondary"},
        {.cfg = {.size = M3_FAB_STANDARD, .variant = M3_FAB_TERTIARY, .disabled = true},
         .caption = "Standard · Disabled"},
    };
    lv_obj_t *first_row = fab_demo_row(stage, ctx);
    bool ok = fab_demo_sample(first_row, ctx, &samples[0]) &&
              fab_demo_sample(first_row, ctx, &samples[1]) &&
              fab_demo_sample(first_row, ctx, &samples[2]);
    if (!ok) {
        return;
    }
    lv_obj_t *second_row = fab_demo_row(stage, ctx);
    (void)fab_demo_sample(second_row, ctx, &samples[3]);
    (void)fab_demo_sample(second_row, ctx, &samples[4]);
}
