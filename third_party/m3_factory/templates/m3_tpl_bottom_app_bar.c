#include "m3_tpl_bottom_app_bar.h"

#include <math.h>

enum {
    BAR_HEIGHT = 80,
    ACTION_SIZE = 48,
    FAB_SIZE = 56,
    ICON_SIZE = 24,
    START_INSET = 4,
    END_INSET = 16,
    FAB_GAP = 8,
    FRAME_MS = 16
};

static const m3_bottom_app_bar_action_t *target_cfg(const m3_bottom_app_bar_target_t *target) {
    const m3_tpl_bottom_app_bar_cfg_t *cfg = &target->owner->cfg;
    return target->fab ? &cfg->fab : &cfg->actions[target->index];
}

static lv_color_t target_ink(const m3_bottom_app_bar_target_t *target) {
    const m3_colors_t *colors = &target->owner->ctx->colors;
    if (target_cfg(target)->disabled) {
        return colors->on_surface;
    }
    return target->fab ? colors->on_primary_container : colors->on_surface_variant;
}

static void wake_clock(m3_tpl_bottom_app_bar_state_t *state) {
    if (state->clock) {
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void draw_icon(lv_event_t *event, const m3_bottom_app_bar_target_t *target) {
    const m3_bottom_app_bar_action_t *cfg = target_cfg(target);
    if (cfg->has_symbol || !cfg->draw_icon) {
        return;
    }
    const m3_density_t density = target->owner->ctx->density;
    const int32_t size = m3_dp(density, ICON_SIZE);
    lv_area_t bounds;
    lv_obj_get_coords(target->obj, &bounds);
    bounds.x1 += (lv_area_get_width(&bounds) - size) / 2;
    bounds.y1 += (lv_area_get_height(&bounds) - size) / 2;
    bounds.x2 = bounds.x1 + size - 1;
    bounds.y2 = bounds.y1 + size - 1;

    cfg->draw_icon(lv_event_get_layer(event), &bounds, density, target_ink(target));
}

static void target_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        return;
    }
    m3_bottom_app_bar_target_t *target = lv_event_get_user_data(event);
    m3_tpl_bottom_app_bar_state_t *state = target->owner;
    lv_obj_t *obj = target->obj;
    const m3_bottom_app_bar_action_t *cfg = target_cfg(target);
    const bool interactive = lv_obj_is_clickable(obj);
    switch (code) {
    case LV_EVENT_DRAW_POST:
        draw_icon(event, target);
        break;
    case LV_EVENT_PRESSED:
        if (interactive) {
            m3_ripple_press(&target->ripple, lv_tick_get());
            wake_clock(state);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (target->ripple.active) {
            m3_ripple_release(&target->ripple, lv_tick_get());
            wake_clock(state);
        }
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        m3_focus_ring(obj, state->ctx->density, state->ctx->colors.secondary,
                      interactive && code == LV_EVENT_FOCUSED);
        break;
    case LV_EVENT_CLICKED:
        if (interactive && cfg->activate) {
            cfg->activate(cfg->user);
        }
        break;
    default:
        break;
    }
}

static void sync_target_icon(m3_tpl_bottom_app_bar_state_t *state,
                             m3_bottom_app_bar_target_t *target) {
    const m3_bottom_app_bar_action_t *cfg = target_cfg(target);
    if (target->icon == NULL) {
        return;
    }
    if (!cfg->has_symbol) {
        lv_obj_set_hidden(target->icon, true);
        return;
    }
    const bool applied = m3_material_symbol_apply(target->icon, cfg->symbol, state->ctx->density,
                                                  target_ink(target));
    if (applied) {
        lv_obj_center(target->icon);
    }
    lv_obj_set_hidden(target->icon, !applied);
    lv_obj_set_style_opa(target->icon,
                         target->fab && cfg->disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
    lv_obj_invalidate(target->icon);
}

static void place_target(m3_bottom_app_bar_target_t *target, bool visible, bool interactive,
                         int32_t x, int32_t y) {
    lv_obj_t *obj = target->obj;
    const m3_context_t *ctx = target->owner->ctx;
    const bool enabled = visible && interactive && !target_cfg(target)->disabled;
    lv_obj_set_hidden(obj, !visible);
    lv_obj_set_clickable(obj, enabled);
    lv_obj_set_click_focusable(obj, enabled);
    m3_focus_ring(obj, ctx->density, ctx->colors.secondary,
                  enabled && lv_obj_has_state(obj, LV_STATE_FOCUSED));
    if (visible) {
        lv_obj_set_pos(obj, x, y);
    }
    if (!enabled && target->ripple.active) {
        target->ripple.active = false;
        target->ripple.lifting = false;
        lv_obj_set_hidden(target->ripple.dot, true);
    }
}

static void layout_targets(m3_tpl_bottom_app_bar_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const int32_t width = lv_obj_get_width(state->root);
    const int32_t start = m3_dp(d, START_INSET);
    const int32_t action_size = m3_dp(d, ACTION_SIZE);
    const int32_t fab_x = width - m3_dp(d, END_INSET) - m3_dp(d, FAB_SIZE);
    const bool fab_visible = state->cfg.has_fab && fab_x >= start;
    const int32_t preferred_gap = m3_dp(d, FAB_GAP);
    const int32_t gap = LV_CLAMP(0, fab_x - start - action_size, preferred_gap);
    const int32_t limit = fab_visible ? fab_x - gap : width - start;
    const bool interactive = state->offset.target < (float)BAR_HEIGHT;

    for (unsigned i = 0; i < M3_BOTTOM_APP_BAR_MAX_ACTIONS; ++i) {
        const int32_t x = start + (int32_t)i * action_size;
        const bool visible = i < state->cfg.action_count && x + action_size <= limit;
        place_target(&state->actions[i], visible, interactive, x,
                     m3_dp(d, (BAR_HEIGHT - ACTION_SIZE) / 2));
    }
    place_target(&state->fab, fab_visible, interactive, fab_x,
                 m3_dp(d, (BAR_HEIGHT - FAB_SIZE) / 2));
}

static void apply_offset(m3_tpl_bottom_app_bar_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const float offset = fminf((float)BAR_HEIGHT, fmaxf(0.0f, state->offset.position));
    const int32_t position = m3_dp(d, offset);
    lv_obj_set_y(state->surface, position);
    lv_obj_set_hidden(state->surface, position >= m3_dp(d, BAR_HEIGHT));
    lv_obj_set_overflow_visible(state->root,
                                position == 0 && (state->cfg.elevated || state->cfg.has_fab));
}

static void set_offset(m3_tpl_bottom_app_bar_state_t *state, float offset) {
    m3_spring_target(&state->offset, offset, state->ctx->motion, M3_DEFAULT_SPATIAL);
    if (state->ctx->motion == M3_REDUCED || !state->clock) {
        state->offset.position = offset;
        state->offset.velocity = 0.0f;
    } else {
        wake_clock(state);
    }
    apply_offset(state);
    layout_targets(state);
}

static bool tick_ripple(m3_bottom_app_bar_target_t *target, uint32_t now) {
    if (target->ripple.active) {
        const bool reduced = target->owner->ctx->motion == M3_REDUCED;
        (void)m3_ripple_tick(&target->ripple, now, target_ink(target), reduced);
    }
    return target->ripple.active;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_bottom_app_bar_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;
    if (state->offset.position != state->offset.target || state->offset.velocity != 0.0f) {
        (void)m3_spring_step(&state->offset, seconds);
        if (fabsf(state->offset.position - state->offset.target) < 0.1f &&
            fabsf(state->offset.velocity) < 0.5f) {
            state->offset.position = state->offset.target;
            state->offset.velocity = 0.0f;
        }
        apply_offset(state);
    }

    bool active = tick_ripple(&state->fab, now);
    for (unsigned i = 0; i < M3_BOTTOM_APP_BAR_MAX_ACTIONS; ++i) {
        active = tick_ripple(&state->actions[i], now) || active;
    }
    if (!active && state->offset.position == state->offset.target &&
        state->offset.velocity == 0.0f) {
        lv_timer_pause(timer);
    }
}

static void root_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    m3_tpl_bottom_app_bar_state_t *state = lv_event_get_user_data(event);
    if (code == LV_EVENT_SIZE_CHANGED) {
        layout_targets(state);
    } else if (code == LV_EVENT_DELETE) {
        if (state->clock) {
            lv_timer_delete(state->clock);
        }
        for (unsigned i = 0; i < M3_BOTTOM_APP_BAR_MAX_ACTIONS; ++i) {
            lv_obj_remove_event_cb(state->actions[i].obj, target_event);
        }
        lv_obj_remove_event_cb(state->fab.obj, target_event);
        *state = (m3_tpl_bottom_app_bar_state_t){0};
    }
}

static void create_target(m3_tpl_bottom_app_bar_state_t *state, m3_bottom_app_bar_target_t *target,
                          unsigned index, bool fab) {
    const m3_density_t d = state->ctx->density;
    const int32_t size = m3_dp(d, fab ? FAB_SIZE : ACTION_SIZE);
    target->owner = state;
    target->index = index;
    target->fab = fab;
    target->obj = m3_box(state->surface);
    lv_obj_set_size(target->obj, size, size);
    lv_obj_set_style_radius(target->obj, m3_dp(d, fab ? 16 : ACTION_SIZE / 2), 0);
    lv_obj_set_scrollable(target->obj, false);
    lv_obj_set_overflow_visible(target->obj, false);
    m3_ripple_init(&target->ripple, target->obj);
    lv_obj_set_clickable(target->ripple.dot, false);
    lv_obj_set_click_focusable(target->ripple.dot, false);
    target->icon = lv_image_create(target->obj);
    if (target->icon != NULL) {
        lv_obj_set_hidden(target->icon, true);
        lv_obj_set_clickable(target->icon, false);
    }
    lv_obj_add_event_cb(target->obj, target_event, LV_EVENT_ALL, target);
}

lv_obj_t *m3_tpl_bottom_app_bar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                       m3_tpl_bottom_app_bar_state_t *state,
                                       const m3_tpl_bottom_app_bar_cfg_t *cfg) {
    *state = (m3_tpl_bottom_app_bar_state_t){.ctx = ctx};
    const m3_density_t d = ctx->density;
    state->root = m3_box(parent);
    lv_obj_set_size(state->root, lv_pct(100), m3_dp(d, BAR_HEIGHT));
    lv_obj_set_style_pad_all(state->root, 0, 0);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_click_focusable(state->root, false);
    state->surface = m3_box(state->root);
    lv_obj_set_size(state->surface, lv_pct(100), m3_dp(d, BAR_HEIGHT));
    lv_obj_set_style_pad_all(state->surface, 0, 0);
    lv_obj_set_scrollable(state->surface, false);
    lv_obj_set_clickable(state->surface, false);
    lv_obj_set_click_focusable(state->surface, false);
    for (unsigned i = 0; i < M3_BOTTOM_APP_BAR_MAX_ACTIONS; ++i) {
        create_target(state, &state->actions[i], i, false);
    }
    create_target(state, &state->fab, 0, true);
    state->clock = lv_timer_create(tick, FRAME_MS, state);
    if (state->clock) {
        lv_timer_pause(state->clock);
    }
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_DELETE, state);
    m3_tpl_bottom_app_bar_sync(state, cfg);
    return state->root;
}

void m3_tpl_bottom_app_bar_sync(m3_tpl_bottom_app_bar_state_t *state,
                                const m3_tpl_bottom_app_bar_cfg_t *cfg) {
    if (!state->root) {
        return;
    }
    state->cfg = *cfg;
    const m3_context_t *ctx = state->ctx;
    const m3_colors_t *colors = &ctx->colors;
    const bool elevated = state->cfg.elevated;
    lv_obj_set_style_bg_color(
        state->surface, elevated ? colors->surface_container_high : colors->surface_container, 0);
    lv_obj_set_style_bg_opa(state->surface, LV_OPA_COVER, 0);
    m3_elevation_apply_dp(state->surface, ctx->density, colors->shadow, 6.0f, -2.0f, !elevated);
    lv_obj_set_style_bg_color(
        state->fab.obj, state->cfg.fab.disabled ? colors->on_surface : colors->primary_container,
        0);
    lv_obj_set_style_bg_opa(state->fab.obj,
                            state->cfg.fab.disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER, 0);
    m3_elevation_apply(state->fab.obj, ctx->density, colors->shadow, M3_ELEVATION_6,
                       !state->cfg.has_fab || state->cfg.fab.disabled);
    for (unsigned i = 0; i < M3_BOTTOM_APP_BAR_MAX_ACTIONS; ++i) {
        lv_obj_set_style_opa(state->actions[i].obj,
                             state->cfg.actions[i].disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER,
                             0);
        sync_target_icon(state, &state->actions[i]);
        lv_obj_invalidate(state->actions[i].obj);
    }
    sync_target_icon(state, &state->fab);
    lv_obj_invalidate(state->fab.obj);
    if (state->cfg.behavior == M3_BOTTOM_APP_BAR_FIXED && state->offset.target != 0.0f) {
        set_offset(state, 0.0f);
    } else {
        apply_offset(state);
        layout_targets(state);
    }
}

void m3_tpl_bottom_app_bar_scroll(m3_tpl_bottom_app_bar_state_t *state, float delta_dp) {
    if (!state->root || state->cfg.behavior != M3_BOTTOM_APP_BAR_ENTER_ALWAYS || isnan(delta_dp)) {
        return;
    }
    const float offset = fminf((float)BAR_HEIGHT, fmaxf(0.0f, state->offset.target + delta_dp));
    if (offset != state->offset.target) {
        set_offset(state, offset);
    }
}

void m3_tpl_bottom_app_bar_destroy(m3_tpl_bottom_app_bar_state_t *state) {
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void demo_collapse(void *user) {
    m3_tpl_bottom_app_bar_state_t *state = user;
    m3_tpl_bottom_app_bar_scroll(state, 20.0f - state->offset.target);
}

static void demo_expand(void *user) {
    m3_tpl_bottom_app_bar_scroll(user, -(float)BAR_HEIGHT);
}

static void demo_delete(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_preview(lv_obj_t *stage, const m3_context_t *ctx, bool enter_always) {
    m3_density_t d = ctx->density;
    m3_tpl_bottom_app_bar_state_t *state = lv_malloc(sizeof(*state));
    if (!state) {
        return;
    }
    lv_obj_t *section = m3_box(stage);
    if (section == NULL) {
        lv_free(state);
        return;
    }
    lv_obj_set_size(section, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(section, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(section, m3_dp(d, 8), 0);
    lv_obj_set_overflow_visible(section, true);
    if (enter_always) {
        lv_obj_set_style_pad_top(section, m3_dp(d, 12), 0);
    }
    lv_obj_t *title = lv_label_create(section);
    lv_label_set_text(title, enter_always ? "Enter always" : "Fixed");
    m3_type_apply(title, d, M3_TITLE_SMALL, false);
    lv_obj_set_style_text_color(title, ctx->colors.on_surface, 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(title, lv_pct(100));
    lv_obj_set_clickable(title, false);

    m3_tpl_bottom_app_bar_cfg_t cfg = {
        .behavior = enter_always ? M3_BOTTOM_APP_BAR_ENTER_ALWAYS : M3_BOTTOM_APP_BAR_FIXED,
        .action_count = 2,
        .has_fab = !enter_always,
        .elevated = enter_always,
        .fab = {.symbol = M3_MATERIAL_SYMBOL_ADD, .has_symbol = true},
    };
    if (enter_always) {
        cfg.actions[0] = (m3_bottom_app_bar_action_t){
            .symbol = M3_MATERIAL_SYMBOL_EXPAND_MORE,
            .has_symbol = true,
            .activate = demo_expand,
            .user = state,
        };
        cfg.actions[1] = (m3_bottom_app_bar_action_t){
            .symbol = M3_MATERIAL_SYMBOL_EXPAND_LESS,
            .has_symbol = true,
            .activate = demo_collapse,
            .user = state,
        };
    } else {
        cfg.actions[0] =
            (m3_bottom_app_bar_action_t){.symbol = M3_MATERIAL_SYMBOL_MENU, .has_symbol = true};
        cfg.actions[1] = (m3_bottom_app_bar_action_t){
            .symbol = M3_MATERIAL_SYMBOL_CHECK, .has_symbol = true, .disabled = true};
    }
    lv_obj_t *bar = m3_tpl_bottom_app_bar_create(section, ctx, state, &cfg);
    lv_obj_add_event_cb(bar, demo_delete, LV_EVENT_DELETE, state);
}

void m3_tpl_bottom_app_bar_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    lv_obj_set_style_pad_left(stage, 0, 0);
    lv_obj_set_style_pad_right(stage, 0, 0);
    demo_preview(stage, ctx, false);
    demo_preview(stage, ctx, true);
}
