#include "m3_tpl_switch.h"

#include <math.h>

enum {
    TRACK_WIDTH = 52,
    TRACK_HEIGHT = 32,
    TRACK_STROKE = 2,
    TOUCH_HEIGHT = 48,
    OFF_CENTER = 16,
    ON_CENTER = 36,
    OFF_THUMB = 16,
    ON_THUMB = 24,
    PRESSED_THUMB = 28,
    ICON_SIZE = 16,
    STATE_LAYER_SIZE = 40,
    DRAG_SLOP = 2
};

static float clamp(float value, float low, float high) {
    return fminf(fmaxf(value, low), high);
}

static lv_opa_t opacity(float value) {
    return (lv_opa_t)(clamp(value, 0.0f, (float)LV_OPA_COVER) + 0.5f);
}

static float progress(const m3_tpl_switch_state_t *state) {
    return clamp(state->position.position, 0.0f, 1.0f);
}

static bool on_side(const m3_tpl_switch_state_t *state) {
    return progress(state) >= 0.5f;
}

static lv_color_t layer_color(const m3_tpl_switch_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    return on_side(state) ? colors->primary : colors->on_surface;
}

static void render(m3_tpl_switch_state_t *state) {
    const m3_density_t density = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    const float amount = progress(state);
    const lv_opa_t mix = opacity(amount * (float)LV_OPA_COVER);
    const int32_t start = m3_dp(density, OFF_CENTER);
    const int32_t end = m3_dp(density, ON_CENTER);
    const int32_t center = start + (int32_t)lroundf((float)(end - start) * amount);
    const int32_t size = m3_dp(density, clamp(state->diameter.position, OFF_THUMB, PRESSED_THUMB));
    const int32_t effect_size = m3_dp(density, STATE_LAYER_SIZE);
    const bool disabled = state->cfg.disabled;
    const lv_color_t track_fill =
        lv_color_mix(colors->primary, colors->surface_container_highest, mix);
    const lv_color_t thumb_fill = lv_color_mix(colors->on_primary, colors->outline, mix);
    const lv_color_t disabled_thumb = state->cfg.checked ? colors->surface : colors->on_surface;
    const float stroke = (1.0f - amount) * (float)(disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER);

    lv_obj_set_style_bg_color(state->track, disabled ? colors->on_surface : track_fill, 0);
    lv_obj_set_style_bg_opa(state->track, disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(state->track, disabled ? colors->on_surface : colors->outline, 0);
    lv_obj_set_style_border_opa(state->track, opacity(stroke), 0);
    lv_obj_set_style_bg_color(state->effect, layer_color(state), 0);
    lv_obj_set_style_bg_opa(state->effect, opacity(state->layer.position), 0);
    const int32_t effect_x_offset = center - effect_size / 2;
    lv_obj_align(state->effect, LV_ALIGN_LEFT_MID, effect_x_offset, 0);
    lv_obj_set_style_bg_color(state->thumb, disabled ? disabled_thumb : thumb_fill, 0);
    lv_obj_set_style_bg_opa(
        state->thumb, disabled && !state->cfg.checked ? M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
    lv_obj_set_size(state->thumb, size, size);
    const int32_t thumb_x_offset = center - size / 2;
    lv_obj_align(state->thumb, LV_ALIGN_LEFT_MID, thumb_x_offset, 0);
    lv_obj_invalidate(state->thumb);
}

static void snap(m3_spring_t *spring, float target) {
    spring->target = target;
    spring->position = target;
    spring->velocity = 0.0f;
}

static void target(m3_spring_t *spring, float value, m3_motion_t motion, m3_motion_token_t token) {
    m3_spring_target(spring, value, motion, token);
    if (motion == M3_REDUCED) {
        snap(spring, value);
    }
}

static bool advance(m3_spring_t *spring, float seconds) {
    if (spring->position == spring->target && spring->velocity == 0.0f) {
        return false;
    }
    m3_spring_step(spring, seconds);
    if (fabsf(spring->position - spring->target) < 0.001f && fabsf(spring->velocity) < 0.01f) {
        snap(spring, spring->target);
        return false;
    }
    return true;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_switch_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = clamp((float)(now - state->last_tick) / 1000.0f, 0.0f, 0.032f);
    state->last_tick = now;

    const bool moving = advance(&state->position, seconds);
    const bool resizing = advance(&state->diameter, seconds);
    const bool fading = advance(&state->layer, seconds);
    m3_ripple_tick(&state->ripple, now, layer_color(state), state->ctx->motion == M3_REDUCED);
    render(state);

    if (!moving && !resizing && !fading && !state->ripple.active) {
        lv_timer_pause(timer);
    }
}

static void retarget(m3_tpl_switch_state_t *state) {
    const m3_motion_t motion = state->ctx->motion;
    m3_interaction_t interaction = M3_REST;
    if (state->dragging) {
        interaction = M3_DRAG;
    } else if (state->pressed) {
        interaction = M3_PRESS;
    } else if (state->focused && !state->cfg.disabled) {
        interaction = M3_FOCUS;
    }

    if (!state->dragging) {
        target(&state->position, state->cfg.checked ? 1.0f : 0.0f, motion, M3_FAST_SPATIAL);
    }
    const float size = state->pressed ? PRESSED_THUMB : (state->cfg.checked ? ON_THUMB : OFF_THUMB);
    target(&state->diameter, size, motion, M3_FAST_SPATIAL);
    target(&state->layer, (float)m3_state_alpha(interaction), motion, M3_FAST_EFFECTS);
    m3_focus_ring(state->track, state->ctx->density, state->ctx->colors.secondary,
                  state->focused && !state->cfg.disabled);
    lv_obj_set_hidden(state->effect, state->cfg.disabled);
    render(state);
    state->last_tick = lv_tick_get();
    lv_timer_resume(state->clock);
}

static bool pointer_x(lv_event_t *event, int32_t *x) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == NULL || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) {
        return false;
    }
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    *x = point.x;
    return true;
}

static void drag(m3_tpl_switch_state_t *state, int32_t x) {
    const m3_density_t density = state->ctx->density;
    const float distance = (float)x - (float)state->press_x;
    if (!state->dragging && fabsf(distance) < (float)m3_dp(density, DRAG_SLOP)) {
        return;
    }
    const float span = (float)(m3_dp(density, ON_CENTER) - m3_dp(density, OFF_CENTER));
    const float amount = clamp(state->press_position + distance / fmaxf(span, 1.0f), 0.0f, 1.0f);
    snap(&state->position, amount);
    if (!state->dragging) {
        state->dragging = true;
        retarget(state);
    } else {
        render(state);
    }
}

static void end_press(m3_tpl_switch_state_t *state) {
    state->pressed = false;
    state->dragging = false;
    m3_ripple_release(&state->ripple, lv_tick_get());
}

static void release(m3_tpl_switch_state_t *state) {
    const bool next = state->dragging ? on_side(state) : !state->cfg.checked;
    const bool changed = next != state->cfg.checked;
    end_press(state);
    state->cfg.checked = next;
    retarget(state);
    if (changed && state->cfg.change != NULL) {
        state->cfg.change(next, state->cfg.user);
    }
}

static void on_root_event(lv_event_t *event) {
    m3_tpl_switch_state_t *state = lv_event_get_user_data(event);
    int32_t x = 0;
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        if (!state->cfg.disabled && !state->pressed) {
            pointer_x(event, &x);
            state->press_x = x;
            state->press_position = progress(state);
            state->pressed = true;
            m3_ripple_press(&state->ripple, lv_tick_get());
            retarget(state);
        }
        break;
    case LV_EVENT_PRESSING:
        if (state->pressed && pointer_x(event, &x)) {
            drag(state, x);
        }
        break;
    case LV_EVENT_RELEASED:
        if (state->pressed) {
            release(state);
        }
        break;
    case LV_EVENT_PRESS_LOST:
        if (state->pressed) {
            end_press(state);
            retarget(state);
        }
        break;
    case LV_EVENT_FOCUSED:
        state->focused = true;
        retarget(state);
        break;
    case LV_EVENT_DEFOCUSED:
        state->focused = false;
        if (state->pressed) {
            end_press(state);
        }
        retarget(state);
        break;
    case LV_EVENT_DELETE:
        if (state->clock != NULL) {
            lv_timer_delete(state->clock);
        }
        state->clock = NULL;
        state->root = NULL;
        state->track = NULL;
        state->effect = NULL;
        state->thumb = NULL;
        state->ripple = (m3_ripple_t){0};
        break;
    default:
        break;
    }
}

static lv_point_precise_t icon_point(const m3_tpl_switch_state_t *state, int32_t left, int32_t top,
                                     float x, float y) {
    const m3_density_t density = state->ctx->density;
    return (lv_point_precise_t){.x = (lv_value_precise_t)(left + m3_dp(density, x)),
                                .y = (lv_value_precise_t)(top + m3_dp(density, y))};
}

static void draw_icon(lv_event_t *event) {
    const m3_tpl_switch_state_t *state = lv_event_get_user_data(event);
    if (!state->cfg.show_icon) {
        return;
    }

    lv_area_t bounds;
    lv_obj_get_coords(state->thumb, &bounds);
    const m3_density_t density = state->ctx->density;
    const int32_t size = m3_dp(density, ICON_SIZE);
    const int32_t left = bounds.x1 + (lv_area_get_width(&bounds) - size) / 2;
    const int32_t top = bounds.y1 + (lv_area_get_height(&bounds) - size) / 2;
    const m3_colors_t *colors = &state->ctx->colors;
    const bool checked = state->cfg.disabled ? state->cfg.checked : on_side(state);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = m3_dp(density, 2);
    line.round_start = true;
    line.round_end = true;
    line.color = checked ? colors->on_primary_container : colors->surface_container_highest;
    if (state->cfg.disabled) {
        line.color = checked ? colors->on_surface : colors->surface;
        line.opa = checked ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    }

    if (checked) {
        line.p1 = icon_point(state, left, top, 3, 8);
        line.p2 = icon_point(state, left, top, 6, 11);
        lv_draw_line(layer, &line);
        line.p1 = line.p2;
        line.p2 = icon_point(state, left, top, 13, 4);
    } else {
        line.p1 = icon_point(state, left, top, 4, 4);
        line.p2 = icon_point(state, left, top, 12, 12);
        lv_draw_line(layer, &line);
        line.p1 = icon_point(state, left, top, 12, 4);
        line.p2 = icon_point(state, left, top, 4, 12);
    }
    lv_draw_line(layer, &line);
}

static lv_obj_t *circle_box(lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    if (obj != NULL) {
        lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_all(obj, 0, 0);
        lv_obj_set_clickable(obj, false);
        lv_obj_set_click_focusable(obj, false);
        lv_obj_set_scrollable(obj, false);
    }
    return obj;
}

lv_obj_t *m3_tpl_switch_create(lv_obj_t *parent, const m3_context_t *ctx,
                               m3_tpl_switch_state_t *state, const m3_tpl_switch_cfg_t *cfg) {
    *state = (m3_tpl_switch_state_t){.ctx = ctx, .cfg = *cfg};
    state->root = m3_box(parent);
    if (state->root == NULL) {
        return NULL;
    }
    lv_obj_add_event_cb(state->root, on_root_event, LV_EVENT_ALL, state);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(state->root, 0, 0);
    lv_obj_set_style_pad_all(state->root, 0, 0);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    const m3_density_t density = ctx->density;
    lv_obj_set_size(state->root, m3_dp(density, TRACK_WIDTH), m3_dp(density, TOUCH_HEIGHT));
    const int32_t focus_extent =
        m3_dp(density, (float)M3_FOCUS_GAP_DP) + m3_dp(density, (float)M3_FOCUS_RING_DP);
    lv_obj_set_ext_draw_size(state->root, focus_extent);
    lv_obj_refresh_ext_draw_size(state->root);
    state->track = circle_box(state->root);
    state->effect = circle_box(state->root);
    state->thumb = circle_box(state->root);
    state->clock = lv_timer_create(tick, 16, state);
    if (state->track == NULL || state->effect == NULL || state->thumb == NULL ||
        state->clock == NULL) {
        m3_tpl_switch_destroy(state);
        return NULL;
    }

    lv_obj_set_size(state->track, m3_dp(density, TRACK_WIDTH), m3_dp(density, TRACK_HEIGHT));
    lv_obj_set_style_border_width(state->track, m3_dp(density, TRACK_STROKE), 0);
    lv_obj_align(state->track, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_size(state->effect, m3_dp(density, STATE_LAYER_SIZE),
                    m3_dp(density, STATE_LAYER_SIZE));
    lv_obj_set_style_clip_corner(state->effect, true, 0);
    m3_ripple_init(&state->ripple, state->effect);
    lv_obj_add_event_cb(state->thumb, draw_icon, LV_EVENT_DRAW_MAIN_END, state);
    snap(&state->position, cfg->checked ? 1.0f : 0.0f);
    snap(&state->diameter, cfg->checked ? ON_THUMB : OFF_THUMB);
    m3_tpl_switch_sync(state, cfg);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->root);
    }
    return state->root;
}

void m3_tpl_switch_sync(m3_tpl_switch_state_t *state, const m3_tpl_switch_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    if (state->pressed && (cfg->disabled || cfg->checked != state->cfg.checked)) {
        end_press(state);
    }
    state->cfg = *cfg;
    lv_obj_set_clickable(state->root, !cfg->disabled);
    lv_obj_set_click_focusable(state->root, !cfg->disabled);
    retarget(state);
}

void m3_tpl_switch_destroy(m3_tpl_switch_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_demo_state(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_switch_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const struct {
        const char *label;
        m3_tpl_switch_cfg_t cfg;
        bool focused;
    } examples[] = {
        {"Off", {0}, false},
        {"On", {.checked = true}, false},
        {"With icon", {.checked = true, .show_icon = true}, false},
        {"Disabled", {.checked = true, .show_icon = true, .disabled = true}, false},
        {"Focused", {.show_icon = true}, true},
    };

    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        m3_tpl_switch_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL) {
            return;
        }
        lv_obj_t *row = m3_box(stage);
        lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, m3_dp(ctx->density, 16), 0);
        lv_obj_set_style_pad_left(row, m3_dp(ctx->density, 8), 0);
        lv_obj_set_overflow_visible(row, true);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, false);
        lv_obj_t *root = m3_tpl_switch_create(row, ctx, state, &examples[i].cfg);
        if (root == NULL) {
            lv_obj_delete(row);
            lv_free(state);
            return;
        }
        lv_obj_add_event_cb(root, free_demo_state, LV_EVENT_DELETE, state);
        if (examples[i].focused) {
            lv_obj_send_event(root, LV_EVENT_FOCUSED, NULL);
        }
        lv_obj_t *label = lv_label_create(row);
        lv_label_set_text(label, examples[i].label);
        m3_type_apply(label, ctx->density, M3_BODY_MEDIUM, false);
        lv_obj_set_style_text_color(label, ctx->colors.on_surface, 0);
    }
}
