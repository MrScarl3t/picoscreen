#include "m3_tpl_fab_menu.h"

#include <stddef.h>
#include <stdint.h>

static bool fab_menu_intersect(lv_area_t *result, const lv_area_t *first, const lv_area_t *second) {
    const lv_area_t overlap = {
        .x1 = first->x1 > second->x1 ? first->x1 : second->x1,
        .y1 = first->y1 > second->y1 ? first->y1 : second->y1,
        .x2 = first->x2 < second->x2 ? first->x2 : second->x2,
        .y2 = first->y2 < second->y2 ? first->y2 : second->y2,
    };
    *result = overlap;
    return overlap.x1 <= overlap.x2 && overlap.y1 <= overlap.y2;
}

struct m3_tpl_fab_menu_row {
    m3_tpl_fab_menu_state_t *menu;
    lv_obj_t *face, *slot, *image, *label;
    m3_ripple_t ripple;
    m3_tpl_fab_menu_action_t action;
};

static float unit_interval(float value) {
    if (value < 0.0f)
        return 0.0f;
    if (value > 1.0f)
        return 1.0f;
    return value;
}

static void set_input(lv_obj_t *obj, lv_group_t *group, bool enabled) {
    lv_obj_set_clickable(obj, enabled);
    lv_obj_set_click_focusable(obj, enabled);
    if (!enabled) {
        if (lv_obj_get_group(obj))
            lv_group_remove_obj(obj);
        lv_obj_remove_state(obj, LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY | LV_STATE_EDITED);
    } else if (group && !lv_obj_get_group(obj)) {
        lv_group_add_obj(group, obj);
    }
}

static void change_open(m3_tpl_fab_menu_state_t *state, bool open) {
    if (state->cfg.open == open)
        return;
    m3_tpl_fab_menu_cfg_t cfg = state->cfg;
    cfg.open = open;
    m3_tpl_fab_menu_sync(state, &cfg);
    if (cfg.open_changed)
        cfg.open_changed(cfg.user, open);
}

static lv_color_t close_ink(const m3_tpl_fab_menu_state_t *state) {
    const lv_opa_t mix = (lv_opa_t)(unit_interval(state->effects.position) * (float)LV_OPA_COVER);
    return lv_color_mix(state->ctx->colors.on_primary, state->ctx->colors.on_primary_container,
                        mix);
}

static void draw_segment(lv_layer_t *layer, lv_draw_line_dsc_t *line, int32_t x1, int32_t y1,
                         int32_t x2, int32_t y2) {
    line->p1.x = (lv_value_precise_t)x1;
    line->p1.y = (lv_value_precise_t)y1;
    line->p2.x = (lv_value_precise_t)x2;
    line->p2.y = (lv_value_precise_t)y2;
    lv_draw_line(layer, line);
}

static void draw_row_icon(lv_event_t *event) {
    const m3_tpl_fab_menu_row_t *row = lv_event_get_user_data(event);
    if (row->action.icon || row->action.has_symbol)
        return;
    const m3_context_t *ctx = row->menu->ctx;
    const m3_density_t d = ctx->density;
    lv_area_t area;
    lv_obj_get_coords(row->slot, &area);
    const int32_t x = area.x1 + lv_area_get_width(&area) / 2;
    const int32_t y = area.y1 + lv_area_get_height(&area) / 2;
    const int32_t reach = m3_dp(d, 8);
    const int32_t wing = m3_dp(d, 5);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = (uint16_t)m3_dp(d, 2);
    line.color = row->action.disabled ? ctx->colors.on_surface : ctx->colors.on_tertiary_container;
    line.opa = row->action.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    line.round_start = 1;
    line.round_end = 1;
    lv_layer_t *layer = lv_event_get_layer(event);
    draw_segment(layer, &line, x - reach, y, x + reach, y);
    draw_segment(layer, &line, x + reach - wing, y - wing, x + reach, y);
    draw_segment(layer, &line, x + reach - wing, y + wing, x + reach, y);
}

static void control_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_PRESSED:
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
    case LV_EVENT_KEY:
    case LV_EVENT_CLICKED:
        break;
    default:
        return;
    }

    m3_tpl_fab_menu_state_t *state = lv_event_get_user_data(event);
    lv_obj_t *face = lv_event_get_current_target(event);
    m3_tpl_fab_menu_row_t *row = lv_obj_get_user_data(face);
    m3_ripple_t *ripple = row ? &row->ripple : &state->close_ripple;
    const m3_context_t *ctx = state->ctx;
    const bool live = lv_obj_is_clickable(face) && !lv_obj_is_hidden(face);

    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        m3_focus_ring(face, ctx->density, ctx->colors.secondary, live && code == LV_EVENT_FOCUSED);
    } else if (code == LV_EVENT_PRESSED && live) {
        m3_ripple_press(ripple, lv_tick_get());
        lv_timer_resume(state->clock);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (ripple->active) {
            m3_ripple_release(ripple, lv_tick_get());
            lv_timer_resume(state->clock);
        }
    } else if (code == LV_EVENT_KEY && lv_event_get_key(event) == LV_KEY_ESC) {
        change_open(state, false);
    } else if (code == LV_EVENT_CLICKED && live) {
        if (!row)
            change_open(state, !state->cfg.open);
        else if (state->cfg.open && !row->action.disabled && row->action.activate)
            row->action.activate(row->action.user);
    }
}

static void outside_event(lv_event_t *event) {
    m3_tpl_fab_menu_state_t *state = lv_event_get_user_data(event);
    change_open(state, false);
}

static void overlay_deleted(lv_event_t *event) {
    m3_tpl_fab_menu_state_t *state = lv_event_get_user_data(event);
    state->overlay = NULL;
    state->overlay_size_event = NULL;
}

static void place_zone(lv_obj_t *zone, int32_t x, int32_t y, int32_t width, int32_t height) {
    const bool visible = width > 0 && height > 0;
    lv_obj_set_hidden(zone, !visible);
    if (visible) {
        lv_obj_set_pos(zone, x, y);
        lv_obj_set_size(zone, width, height);
    }
}

static void update_overlay(m3_tpl_fab_menu_state_t *state) {
    lv_obj_t *overlay = state->overlay;
    if (!overlay)
        return;
    if (!state->cfg.open) {
        lv_obj_set_hidden(overlay, true);
        return;
    }

    lv_obj_update_layout(state->root);
    lv_area_t hole;
    lv_obj_get_coords(state->root, &hole);
    for (lv_obj_t *obj = state->root; obj; obj = lv_obj_get_parent(obj)) {
        lv_area_t bounds;
        lv_obj_get_coords(obj, &bounds);
        if (lv_obj_is_hidden(obj) || !fab_menu_intersect(&hole, &hole, &bounds)) {
            lv_obj_set_hidden(overlay, true);
            return;
        }
    }

    if (lv_obj_is_hidden(overlay)) {
        lv_obj_move_to_index(overlay, -1);
        lv_obj_set_hidden(overlay, false);
        lv_obj_update_layout(overlay);
    }
    lv_area_t area;
    lv_obj_get_coords(overlay, &area);
    const int32_t width = lv_area_get_width(&area);
    const int32_t height = lv_area_get_height(&area);
    if (!fab_menu_intersect(&hole, &hole, &area)) {
        place_zone(state->outside[0], 0, 0, width, height);
        for (size_t i = 1; i < 4; ++i)
            lv_obj_set_hidden(state->outside[i], true);
        return;
    }
    const int32_t left = hole.x1 - area.x1;
    const int32_t right = hole.x2 - area.x1 + 1;
    const int32_t top = hole.y1 - area.y1;
    const int32_t bottom = hole.y2 - area.y1 + 1;
    place_zone(state->outside[0], 0, 0, width, top);
    place_zone(state->outside[1], 0, bottom, width, height - bottom);
    place_zone(state->outside[2], 0, top, left, bottom - top);
    place_zone(state->outside[3], right, top, width - right, bottom - top);
}

static void root_pressed(lv_event_t *event) {
    m3_tpl_fab_menu_state_t *state = lv_event_get_user_data(event);
    if (!state->cfg.open)
        return;
    lv_indev_t *indev = lv_indev_active();
    if (indev) {
        lv_point_t point;
        lv_indev_get_point(indev, &point);
        for (size_t i = 0; i < state->cfg.action_count; ++i) {
            lv_obj_t *face = state->rows[i].face;
            lv_area_t area;
            lv_obj_get_coords(face, &area);
            if (!lv_obj_is_hidden(face) && point.x >= area.x1 && point.x <= area.x2 &&
                point.y >= area.y1 && point.y <= area.y2)
                return;
        }
    }
    change_open(state, false);
}

static void update_menu(m3_tpl_fab_menu_state_t *state) {
    const m3_context_t *ctx = state->ctx;
    const m3_density_t d = ctx->density;
    const lv_align_t align = state->cfg.align_end ? LV_ALIGN_BOTTOM_RIGHT : LV_ALIGN_BOTTOM_LEFT;
    const float space = unit_interval(state->spatial.position);
    const float effect = unit_interval(state->effects.position);
    const lv_opa_t opacity = (lv_opa_t)(effect * (float)LV_OPA_COVER);
    const bool visible = opacity > LV_OPA_TRANSP;
    const bool ready = state->cfg.open && space >= 0.96f && effect >= 0.90f;
    lv_group_t *group = lv_obj_get_group(state->close);
    lv_obj_t *focused = group ? lv_group_get_focused(group) : NULL;
    bool restore_close = false;

    lv_obj_align(state->close, align, 0, 0);
    lv_obj_set_style_radius(state->close, m3_dp(d, m3_lerp(16.0f, 28.0f, space)), 0);
    lv_obj_set_style_bg_color(
        state->close, lv_color_mix(ctx->colors.primary, ctx->colors.primary_container, opacity), 0);
    const lv_color_t ink = close_ink(state);
    const m3_material_symbol_t glyph =
        state->effects.position >= 0.5f ? M3_MATERIAL_SYMBOL_CLOSE : M3_MATERIAL_SYMBOL_ADD;
    if (state->close_symbol != glyph) {
        state->close_symbol = glyph;
        (void)m3_material_symbol_apply_sized(state->close_icon, glyph, d, ink, 24.0f);
        lv_obj_center(state->close_icon);
    } else {
        lv_obj_set_style_image_recolor(state->close_icon, ink, 0);
    }
    lv_obj_invalidate(state->close);
    for (size_t i = 0; i < state->cfg.action_count; ++i) {
        m3_tpl_fab_menu_row_t *row = &state->rows[i];
        const float distance = (float)(state->cfg.action_count - i) * 60.0f;
        const bool enabled = ready && !row->action.disabled;
        restore_close |= focused == row->face && !enabled;
        set_input(row->face, group, enabled);
        lv_obj_set_hidden(row->face, !visible);
        lv_obj_align(row->face, align, 0, -m3_dp(d, distance * space));
        lv_obj_set_style_opa(row->face, opacity, 0);
    }
    if (restore_close)
        lv_group_focus_obj(state->close);
    lv_obj_set_clickable(state->root, state->cfg.open);
    update_overlay(state);
}

static void fab_menu_resized(lv_event_t *event) {
    m3_tpl_fab_menu_state_t *state = lv_event_get_user_data(event);
    if (state == NULL || state->relayouting || state->root == NULL || state->close == NULL ||
        state->close_icon == NULL || state->ctx == NULL) {
        return;
    }
    if (state->cfg.action_count > 0 && state->rows == NULL) {
        return;
    }
    for (size_t i = 0; i < state->cfg.action_count; ++i) {
        if (state->rows[i].face == NULL) {
            return;
        }
    }
    state->relayouting = true;
    update_menu(state);
    state->relayouting = false;
}

static bool spring_moving(const m3_spring_t *spring) {
    return spring->position != spring->target || spring->velocity != 0.0f;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_fab_menu_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    const float seconds = (float)(elapsed > 32 ? 32 : elapsed) / 1000.0f;
    bool moving = spring_moving(&state->spatial) || spring_moving(&state->effects);
    if (moving) {
        (void)m3_spring_step(&state->spatial, seconds);
        (void)m3_spring_step(&state->effects, seconds);
        update_menu(state);
        moving = spring_moving(&state->spatial) || spring_moving(&state->effects);
    } else if (state->cfg.open) {
        update_overlay(state);
    }
    const bool reduced = state->ctx->motion == M3_REDUCED;
    bool rippling = m3_ripple_tick(&state->close_ripple, now, close_ink(state), reduced);
    for (size_t i = 0; i < state->cfg.action_count; ++i) {
        m3_tpl_fab_menu_row_t *row = &state->rows[i];
        if (row->ripple.active && !lv_obj_is_clickable(row->face) && !row->ripple.lifting)
            m3_ripple_release(&row->ripple, now);
        rippling |=
            m3_ripple_tick(&row->ripple, now, state->ctx->colors.on_tertiary_container, reduced);
    }
    if (!state->cfg.open && !moving && !rippling)
        lv_timer_pause(timer);
}

static void init_face(lv_obj_t *face, m3_ripple_t *ripple) {
    lv_obj_set_scrollable(face, false);
    lv_obj_set_style_bg_opa(face, LV_OPA_COVER, 0);
    lv_obj_set_style_clip_corner(face, true, 0);
    m3_ripple_init(ripple, face);
    lv_obj_set_floating(ripple->dot, true);
    lv_obj_set_clickable(ripple->dot, false);
}

static void create_row(m3_tpl_fab_menu_state_t *state, m3_tpl_fab_menu_row_t *row) {
    const m3_density_t d = state->ctx->density;
    *row = (m3_tpl_fab_menu_row_t){.menu = state, .face = m3_box(state->root)};
    init_face(row->face, &row->ripple);
    lv_obj_set_user_data(row->face, row);
    lv_obj_set_size(row->face, LV_SIZE_CONTENT, m3_dp(d, 56));
    lv_obj_set_style_radius(row->face, m3_dp(d, 28), 0);
    lv_obj_set_style_pad_hor(row->face, m3_dp(d, 24), 0);
    lv_obj_set_style_pad_column(row->face, m3_dp(d, 8), 0);
    lv_obj_set_flex_flow(row->face, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row->face, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    row->slot = m3_box(row->face);
    lv_obj_set_size(row->slot, m3_dp(d, 24), m3_dp(d, 24));
    lv_obj_set_clickable(row->slot, false);
    lv_obj_set_scrollable(row->slot, false);
    lv_obj_add_event_cb(row->slot, draw_row_icon, LV_EVENT_DRAW_MAIN, row);
    row->image = lv_image_create(row->slot);
    lv_obj_set_size(row->image, m3_dp(d, 24), m3_dp(d, 24));
    lv_image_set_inner_align(row->image, LV_IMAGE_ALIGN_CONTAIN);
    m3_type_apply(row->image, d, M3_HEADLINE_SMALL, false);
    lv_obj_set_clickable(row->image, false);
    m3_elevation_apply_dp(row->face, d, state->ctx->colors.shadow, 6.0f, 2.0f, false);
    row->label = lv_label_create(row->face);
    m3_type_apply(row->label, d, M3_LABEL_LARGE, false);
    lv_obj_set_clickable(row->label, false);
    lv_obj_add_event_cb(row->face, control_event, LV_EVENT_ALL, state);
}

static void set_action(m3_tpl_fab_menu_row_t *row, const m3_tpl_fab_menu_action_t *action) {
    const m3_colors_t *c = &row->menu->ctx->colors;
    const lv_color_t ink = action->disabled ? c->on_surface : c->on_tertiary_container;
    const lv_opa_t opacity = action->disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    row->action = *action;
    lv_obj_set_style_bg_color(row->face, action->disabled ? c->on_surface : c->tertiary_container,
                              0);
    lv_obj_set_style_bg_opa(row->face, action->disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER, 0);
    lv_label_set_text(row->label, action->label ? action->label : "");
    lv_obj_set_style_text_color(row->label, ink, 0);
    lv_obj_set_style_text_opa(row->label, opacity, 0);
    bool icon_visible = false;
    if (action->has_symbol) {
        icon_visible = m3_material_symbol_apply_sized(row->image, action->symbol,
                                                      row->menu->ctx->density, ink, 24.0f);
    } else if (action->icon != NULL) {
        lv_image_set_src(row->image, action->icon);
        lv_image_set_inner_align(row->image, LV_IMAGE_ALIGN_CONTAIN);
        icon_visible = true;
    }
    lv_obj_set_hidden(row->image, !icon_visible);
    lv_obj_set_style_text_color(row->image, ink, 0);
    lv_obj_set_style_image_recolor(row->image, ink, 0);
    lv_obj_set_style_image_recolor_opa(row->image, LV_OPA_COVER, 0);
    lv_obj_set_style_image_opa(row->image, opacity, 0);
    lv_obj_invalidate(row->slot);
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_fab_menu_state_t *state = lv_event_get_user_data(event);
    lv_obj_t *root = state->root;
    if (state->size_event != NULL && root != NULL) {
        lv_obj_remove_event_dsc(root, state->size_event);
    }
    if (state->overlay_size_event != NULL && state->overlay != NULL) {
        lv_obj_remove_event_dsc(state->overlay, state->overlay_size_event);
    }
    state->size_event = NULL;
    state->overlay_size_event = NULL;
    state->root = NULL;
    if (state->clock) {
        lv_timer_delete(state->clock);
    }
    state->clock = NULL;
    if (state->overlay)
        lv_obj_delete(state->overlay);
    if (state->close)
        lv_obj_remove_event_cb(state->close, control_event);
    for (size_t i = 0; i < state->cfg.action_count; ++i) {
        if (state->rows && state->rows[i].face)
            lv_obj_remove_event_cb(state->rows[i].face, control_event);
    }
    lv_free(state->rows);
    state->rows = NULL;
    state->close = NULL;
    state->close_icon = NULL;
    state->cfg.action_count = 0;
    state->relayouting = false;
}

void m3_tpl_fab_menu_sync(m3_tpl_fab_menu_state_t *state, const m3_tpl_fab_menu_cfg_t *cfg) {
    if (!state->root)
        return;
    m3_tpl_fab_menu_cfg_t next = *cfg;
    if (!next.actions)
        next.action_count = 0;
    if (next.action_count != state->cfg.action_count) {
        m3_tpl_fab_menu_row_t *rows = NULL;
        if (next.action_count) {
            if (next.action_count > SIZE_MAX / sizeof(*rows))
                return;
            rows = lv_malloc(next.action_count * sizeof(*rows));
            if (!rows)
                return;
        }
        for (size_t i = 0; i < state->cfg.action_count; ++i)
            lv_obj_delete(state->rows[i].face);
        lv_free(state->rows);
        state->rows = rows;
        for (size_t i = 0; i < next.action_count; ++i)
            create_row(state, &rows[i]);
        lv_obj_move_to_index(state->close, -1);
    }
    const bool changed = state->cfg.open != next.open;
    state->cfg = next;
    for (size_t i = 0; i < next.action_count; ++i)
        set_action(&state->rows[i], &next.actions[i]);
    if (changed) {
        const float target = next.open ? 1.0f : 0.0f;
        const m3_motion_t motion = state->ctx->motion;
        m3_spring_target(&state->spatial, target, motion, M3_DEFAULT_SPATIAL);
        m3_spring_target(&state->effects, target, motion, M3_FAST_EFFECTS);
        if (motion == M3_REDUCED) {
            state->spatial.position = target;
            state->effects.position = target;
            state->spatial.velocity = 0.0f;
            state->effects.velocity = 0.0f;
        }
        state->last_tick = lv_tick_get();
    }
    const m3_density_t d = state->ctx->density;
    lv_obj_set_height(state->root, m3_dp(d, 56.0f + (float)next.action_count * 60.0f));
    update_menu(state);
    lv_timer_resume(state->clock);
}

lv_obj_t *m3_tpl_fab_menu_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_fab_menu_state_t *state, const m3_tpl_fab_menu_cfg_t *cfg) {
    *state = (m3_tpl_fab_menu_state_t){.ctx = ctx, .last_tick = lv_tick_get()};
    if (cfg->open) {
        state->spatial.position = 1.0f;
        state->effects.position = 1.0f;
    }
    const m3_density_t d = ctx->density;
    state->root = m3_box(parent);
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_style_bg_opa(state->root, LV_OPA_TRANSP, 0);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_click_focusable(state->root, false);
    state->overlay = m3_box(lv_obj_get_screen(parent));
    lv_obj_set_size(state->overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_floating(state->overlay, true);
    lv_obj_set_scrollable(state->overlay, false);
    lv_obj_set_clickable(state->overlay, false);
    lv_obj_set_style_bg_opa(state->overlay, LV_OPA_TRANSP, 0);
    lv_obj_set_hidden(state->overlay, true);
    lv_obj_add_event_cb(state->overlay, overlay_deleted, LV_EVENT_DELETE, state);
    for (size_t i = 0; i < 4; ++i) {
        lv_obj_t *zone = m3_box(state->overlay);
        state->outside[i] = zone;
        lv_obj_set_style_bg_opa(zone, LV_OPA_TRANSP, 0);
        lv_obj_set_scrollable(zone, false);
        lv_obj_set_clickable(zone, true);
        lv_obj_set_click_focusable(zone, false);
        lv_obj_add_event_cb(zone, outside_event, LV_EVENT_PRESSED, state);
    }
    state->close = m3_box(state->root);
    init_face(state->close, &state->close_ripple);
    lv_obj_set_size(state->close, m3_dp(d, 56), m3_dp(d, 56));
    m3_elevation_apply_dp(state->close, d, ctx->colors.shadow, 6.0f, 2.0f, false);
    state->close_icon = lv_image_create(state->close);
    lv_obj_set_clickable(state->close_icon, false);
    lv_obj_set_scrollable(state->close_icon, false);
    lv_obj_set_user_data(state->close, NULL);
    set_input(state->close, lv_group_get_default(), true);
    lv_obj_add_event_cb(state->close, control_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(state->root, root_pressed, LV_EVENT_PRESSED, state);
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);
    state->clock = lv_timer_create(tick, 16, state);
    m3_tpl_fab_menu_sync(state, cfg);
    state->size_event =
        lv_obj_add_event_cb(state->root, fab_menu_resized, LV_EVENT_SIZE_CHANGED, state);
    if (state->size_event == NULL) {
        m3_tpl_fab_menu_destroy(state);
        return NULL;
    }
    if (state->overlay != NULL) {
        state->overlay_size_event =
            lv_obj_add_event_cb(state->overlay, fab_menu_resized, LV_EVENT_SIZE_CHANGED, state);
        if (state->overlay_size_event == NULL) {
            m3_tpl_fab_menu_destroy(state);
            return NULL;
        }
    }
    return state->root;
}

void m3_tpl_fab_menu_destroy(m3_tpl_fab_menu_state_t *state) {
    if (state->root)
        lv_obj_delete(state->root);
}

static void demo_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void fab_menu_preview(lv_obj_t *parent, const m3_context_t *ctx, const char *caption,
                             const m3_tpl_fab_menu_action_t *actions, size_t action_count,
                             bool open, bool align_end) {
    const m3_density_t d = ctx->density;
    lv_obj_t *column = m3_box(parent);
    lv_obj_set_width(column, lv_pct(48));
    lv_obj_set_height(column, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(column, m3_dp(d, 6), 0);
    lv_obj_t *label = lv_label_create(column);
    lv_obj_set_clickable(label, false);
    m3_type_apply(label, d, M3_LABEL_MEDIUM, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface_variant, 0);
    lv_label_set_text(label, caption);
    lv_obj_t *box = m3_box(column);
    lv_obj_set_size(box, lv_pct(100), m3_dp(d, 252));
    lv_obj_set_style_radius(box, m3_dp(d, 20), 0);
    lv_obj_set_style_bg_color(box, ctx->colors.surface_container_low, 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(box, m3_dp(d, 8), 0);
    lv_obj_set_overflow_visible(box, true);
    m3_tpl_fab_menu_state_t *state = lv_malloc(sizeof(*state));
    if (state == NULL) {
        return;
    }
    const m3_tpl_fab_menu_cfg_t cfg = {
        .actions = actions,
        .action_count = action_count,
        .open = open,
        .align_end = align_end,
    };
    lv_obj_t *root = m3_tpl_fab_menu_create(box, ctx, state, &cfg);
    if (root == NULL) {
        lv_free(state);
        return;
    }
    lv_obj_add_event_cb(root, demo_deleted, LV_EVENT_DELETE, state);
    lv_obj_align(root, LV_ALIGN_BOTTOM_MID, 0, 0);
}

void m3_tpl_fab_menu_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tpl_fab_menu_action_t actions[] = {
        {.label = "New folder", .symbol = M3_MATERIAL_SYMBOL_FOLDER, .has_symbol = true},
        {.label = "Upload file", .symbol = M3_MATERIAL_SYMBOL_UPLOAD, .has_symbol = true},
        {.label = "Scan document",
         .symbol = M3_MATERIAL_SYMBOL_DESCRIPTION,
         .has_symbol = true,
         .disabled = true},
    };
    static const m3_tpl_fab_menu_action_t shortcuts[] = {
        {.label = "Add bookmark", .symbol = M3_MATERIAL_SYMBOL_ADD, .has_symbol = true},
    };
    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(row, m3_dp(ctx->density, 8), 0);
    fab_menu_preview(row, ctx, "Closed menu", shortcuts, sizeof(shortcuts) / sizeof(shortcuts[0]),
                     false, false);
    fab_menu_preview(row, ctx, "Open menu", actions, sizeof(actions) / sizeof(actions[0]), true,
                     true);
}
