#include "m3_tpl_bottom_sheet.h"

#include <math.h>

m3_bottom_sheet_anchors_t m3_bottom_sheet_anchors(int32_t viewport, int32_t sheet_height) {
    if (viewport < 0)
        viewport = 0;
    if (sheet_height < 0)
        sheet_height = 0;

    const int32_t expanded = sheet_height < viewport ? viewport - sheet_height : 0;
    const int32_t midpoint = viewport - viewport / 2;
    const bool has_partial = expanded < midpoint && midpoint < viewport;
    return (m3_bottom_sheet_anchors_t){viewport, has_partial ? midpoint : expanded, expanded,
                                       has_partial};
}

float m3_bottom_sheet_clamp(m3_bottom_sheet_anchors_t anchors, float position) {
    return fminf((float)anchors.hidden, fmaxf((float)anchors.expanded, position));
}

m3_bottom_sheet_anchor_t m3_bottom_sheet_settle(m3_bottom_sheet_anchors_t anchors,
                                                m3_density_t density, float position,
                                                float velocity) {
    const float top = (float)anchors.expanded;
    const float middle = (float)anchors.partial;
    const float bottom = (float)anchors.hidden;
    const float fling = (float)m3_dp(density, 125);
    position = m3_bottom_sheet_clamp(anchors, position);

    if (top == bottom)
        return M3_BOTTOM_SHEET_HIDDEN;
    if (velocity > 0.0f && velocity >= fling)
        return anchors.has_partial && position < middle ? M3_BOTTOM_SHEET_PARTIAL
                                                        : M3_BOTTOM_SHEET_HIDDEN;
    if (velocity < 0.0f && -velocity >= fling)
        return anchors.has_partial && position > middle ? M3_BOTTOM_SHEET_PARTIAL
                                                        : M3_BOTTOM_SHEET_EXPANDED;
    if (anchors.has_partial) {
        if (position < top + (middle - top) * 0.5f)
            return M3_BOTTOM_SHEET_EXPANDED;
        if (position < middle + (bottom - middle) * 0.5f)
            return M3_BOTTOM_SHEET_PARTIAL;
        return M3_BOTTOM_SHEET_HIDDEN;
    }
    return position < top + (bottom - top) * 0.5f ? M3_BOTTOM_SHEET_EXPANDED
                                                  : M3_BOTTOM_SHEET_HIDDEN;
}

static int32_t anchor_position(m3_bottom_sheet_anchors_t anchors, m3_bottom_sheet_anchor_t anchor) {
    switch (anchor) {
    case M3_BOTTOM_SHEET_EXPANDED:
        return anchors.expanded;
    case M3_BOTTOM_SHEET_PARTIAL:
        return anchors.partial;
    case M3_BOTTOM_SHEET_HIDDEN:
    default:
        return anchors.hidden;
    }
}

static void snap(m3_spring_t *spring) {
    spring->position = spring->target;
    spring->velocity = 0.0f;
}

static bool advance(m3_spring_t *spring, float seconds, float tolerance) {
    if (spring->position == spring->target && spring->velocity == 0.0f)
        return false;
    (void)m3_spring_step(spring, seconds);
    if (fabsf(spring->position - spring->target) > tolerance ||
        fabsf(spring->velocity) > tolerance * 10.0f)
        return true;
    snap(spring);
    return false;
}

static void render(m3_tpl_bottom_sheet_state_t *state) {
    const float position = m3_bottom_sheet_clamp(state->anchors, state->slide.position);
    const int32_t y = (int32_t)roundf(position);
    const float alpha = fminf(1.0f, fmaxf(0.0f, state->fade.position));
    const bool panel_visible = state->height > 0 && y < state->anchors.hidden;
    const bool scrim_visible = state->cfg.variant == M3_BOTTOM_SHEET_MODAL &&
                               (panel_visible || alpha > 0.0f || state->fade.target > 0.0f);

    lv_obj_set_y(state->sheet, y);
    lv_obj_set_hidden(state->sheet, !panel_visible);
    lv_obj_set_style_bg_opa(state->scrim, (lv_opa_t)(alpha * 82.0f + 0.5f), 0);
    lv_obj_set_clickable(state->scrim, scrim_visible);
    lv_obj_set_hidden(state->scrim, !scrim_visible);
}

static void wake(m3_tpl_bottom_sheet_state_t *state) {
    if (state->clock != NULL && lv_timer_get_paused(state->clock)) {
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void retarget(m3_tpl_bottom_sheet_state_t *state, float velocity, bool immediate) {
    const float target = (float)anchor_position(state->anchors, state->cfg.anchor);
    const bool dim =
        state->cfg.variant == M3_BOTTOM_SHEET_MODAL && target < (float)state->anchors.hidden;
    state->slide.velocity = velocity;
    m3_spring_target(&state->slide, target, state->ctx->motion, M3_DEFAULT_SPATIAL);
    m3_spring_target(&state->fade, dim ? 1.0f : 0.0f, state->ctx->motion, M3_FAST_EFFECTS);
    if (immediate || state->ctx->motion == M3_REDUCED) {
        snap(&state->slide);
        snap(&state->fade);
    } else {
        wake(state);
    }
    render(state);
}

static void tick(lv_timer_t *timer) {
    m3_tpl_bottom_sheet_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = fminf((float)(now - state->last_tick) / 1000.0f, 0.05f);
    state->last_tick = now;

    const bool sliding = !state->dragging && advance(&state->slide, seconds, 0.1f);
    const bool fading = advance(&state->fade, seconds, 0.001f);
    if (state->ripple.active)
        (void)m3_ripple_tick(&state->ripple, now, state->ctx->colors.on_surface_variant,
                             state->ctx->motion == M3_REDUCED);
    render(state);
    if (!sliding && !fading && !state->ripple.active)
        lv_timer_pause(timer);
}

static void draw_sheet(lv_event_t *event) {
    m3_tpl_bottom_sheet_state_t *state = lv_event_get_user_data(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(state->sheet, &area);
    const int32_t half_width = lv_area_get_width(&area) / 2;
    const int32_t half_height = lv_area_get_height(&area) / 2;
    int32_t radius = m3_dp(state->ctx->density, 22);
    if (radius > half_width)
        radius = half_width;
    if (radius > half_height)
        radius = half_height;

    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = state->cfg.variant == M3_BOTTOM_SHEET_MODAL
                        ? state->ctx->colors.surface_container_high
                        : state->ctx->colors.surface_container_low;
    rect.bg_opa = LV_OPA_COVER;
    rect.radius = radius;
    lv_draw_rect(layer, &rect, &area);
    if (radius > 0) {
        area.y1 += radius;
        rect.radius = 0;
        lv_draw_rect(layer, &rect, &area);
    }
}

static bool layout_sheet(m3_tpl_bottom_sheet_state_t *state) {
    const m3_density_t density = state->ctx->density;
    const int32_t viewport = lv_obj_get_content_height(state->root);
    const int32_t available = lv_obj_get_content_width(state->root);
    const int32_t max_width = m3_dp(density, 640);
    const int32_t width = available < max_width ? available : max_width;
    const float height_dp = state->cfg.height_dp;
    const int32_t requested =
        isfinite(height_dp) && height_dp > 0.0f ? m3_dp(density, height_dp) : 0;
    const int32_t height = requested < viewport ? requested : viewport;
    const int32_t touch_height = m3_dp(density, 48);
    const int32_t handle_height = height < touch_height ? height : touch_height;
    const int32_t target_width = m3_dp(density, 64);
    const bool changed = height != state->height || viewport != state->anchors.hidden;

    state->width = width;
    state->height = height;
    state->handle_height = handle_height;
    state->anchors = m3_bottom_sheet_anchors(viewport, requested);
    const int32_t centered_x = (available - width) / 2;
    lv_obj_set_x(state->sheet, centered_x);
    lv_obj_set_size(state->sheet, width, height);
    lv_obj_set_size(state->handle, width < target_width ? width : target_width, handle_height);
    lv_obj_set_pos(state->content, 0, handle_height);
    lv_obj_set_size(state->content, width, height - handle_height);
    return changed;
}

static void resized(lv_event_t *event) {
    m3_tpl_bottom_sheet_state_t *state = lv_event_get_user_data(event);
    if (layout_sheet(state)) {
        state->dragging = false;
        retarget(state, 0.0f, true);
    }
}

static void drag_to(m3_tpl_bottom_sheet_state_t *state, int32_t y, uint32_t now) {
    if (y == state->last_y)
        return;
    const uint32_t elapsed = now - state->last_sample;
    if (elapsed != 0U) {
        state->drag_velocity = ((float)y - (float)state->last_y) * 1000.0f / (float)elapsed;
        state->last_sample = now;
        state->last_y = y;
    }
    state->slide.position = m3_bottom_sheet_clamp(state->anchors, state->start_position + (float)y -
                                                                      (float)state->start_y);
    if (state->cfg.variant == M3_BOTTOM_SHEET_MODAL) {
        const float span = (float)(state->anchors.hidden - state->anchors.partial);
        const float visible = (float)state->anchors.hidden - state->slide.position;
        const float dim = span > 0.0f ? fminf(1.0f, visible / span) : 0.0f;
        m3_spring_target(&state->fade, dim, state->ctx->motion, M3_FAST_EFFECTS);
        if (state->ctx->motion == M3_REDUCED)
            snap(&state->fade);
        else
            wake(state);
    }
    render(state);
}

static void handle_event(lv_event_t *event) {
    m3_tpl_bottom_sheet_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    const uint32_t now = lv_tick_get();
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        m3_focus_ring(state->handle, state->ctx->density, state->ctx->colors.secondary,
                      code == LV_EVENT_FOCUSED);
        return;
    }
    if (code == LV_EVENT_KEY) {
        const uint32_t key = lv_event_get_key(event);
        if (key == LV_KEY_ESC) {
            state->cfg.anchor = M3_BOTTOM_SHEET_HIDDEN;
        } else if (key == LV_KEY_UP || key == LV_KEY_DOWN) {
            const float fling = (float)m3_dp(state->ctx->density, 125);
            state->cfg.anchor =
                m3_bottom_sheet_settle(state->anchors, state->ctx->density, state->slide.target,
                                       key == LV_KEY_UP ? -fling : fling);
        } else {
            return;
        }
        state->dragging = false;
        retarget(state, 0.0f, state->clock == NULL);
        return;
    }

    lv_indev_t *indev = lv_indev_active();
    const bool pointer = indev != NULL && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER;
    lv_point_t point = {0, 0};
    if (pointer)
        lv_indev_get_point(indev, &point);

    if (code == LV_EVENT_PRESSED && pointer) {
        state->dragging = true;
        state->slide.velocity = 0.0f;
        state->start_position = m3_bottom_sheet_clamp(state->anchors, state->slide.position);
        state->start_y = point.y;
        state->last_y = point.y;
        state->last_sample = now;
        state->drag_velocity = 0.0f;
        m3_ripple_press(&state->ripple, now);
        wake(state);
    } else if (code == LV_EVENT_PRESSING && pointer && state->dragging) {
        drag_to(state, point.y, now);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        m3_ripple_release(&state->ripple, now);
        wake(state);
        if (state->dragging) {
            if (code == LV_EVENT_RELEASED && pointer)
                drag_to(state, point.y, now);
            const float velocity = code == LV_EVENT_RELEASED && now - state->last_sample <= 100U
                                       ? state->drag_velocity
                                       : 0.0f;
            state->dragging = false;
            state->cfg.anchor = m3_bottom_sheet_settle(state->anchors, state->ctx->density,
                                                       state->slide.position, velocity);
            retarget(state, velocity, state->clock == NULL);
        }
    }
}

static void dismiss(lv_event_t *event) {
    m3_tpl_bottom_sheet_state_t *state = lv_event_get_user_data(event);
    state->dragging = false;
    state->cfg.anchor = M3_BOTTOM_SHEET_HIDDEN;
    retarget(state, 0.0f, state->clock == NULL);
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_bottom_sheet_state_t *state = lv_event_get_user_data(event);
    if (state->clock != NULL)
        lv_timer_delete(state->clock);
    if (state->handle != NULL)
        (void)lv_obj_remove_event_cb(state->handle, handle_event);
    *state = (m3_tpl_bottom_sheet_state_t){0};
}

lv_obj_t *m3_tpl_bottom_sheet_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_bottom_sheet_state_t *state,
                                     const m3_tpl_bottom_sheet_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL)
        return NULL;
    const m3_tpl_bottom_sheet_cfg_t initial = *cfg;
    *state = (m3_tpl_bottom_sheet_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    if (state->root == NULL)
        return NULL;
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);
    lv_obj_set_ignore_layout(state->root, true);
    lv_obj_set_size(state->root, lv_pct(100), lv_pct(100));
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);

    state->scrim = m3_box(state->root);
    state->sheet = m3_box(state->root);
    if (state->scrim == NULL || state->sheet == NULL)
        goto failed;
    lv_obj_move_to_index(state->sheet, -1);
    const int32_t shadow_extent = m3_dp(ctx->density, 8);
    lv_obj_set_ext_draw_size(state->root, shadow_extent);
    lv_obj_refresh_ext_draw_size(state->root);
    state->content = m3_box(state->sheet);
    state->handle = m3_box(state->sheet);
    if (state->content == NULL || state->handle == NULL)
        goto failed;
    m3_ripple_init(&state->ripple, state->handle);
    state->grip = m3_box(state->handle);
    if (state->grip == NULL)
        goto failed;

    lv_obj_set_size(state->scrim, lv_pct(100), lv_pct(100));
    lv_obj_set_click_focusable(state->scrim, false);
    lv_obj_add_event_cb(state->scrim, dismiss, LV_EVENT_CLICKED, state);
    lv_obj_set_style_bg_opa(state->sheet, LV_OPA_TRANSP, 0);
    lv_obj_set_clickable(state->sheet, false);
    lv_obj_set_scrollable(state->sheet, false);
    lv_obj_set_overflow_visible(state->sheet, true);
    lv_obj_add_event_cb(state->sheet, draw_sheet, LV_EVENT_DRAW_MAIN, state);

    lv_obj_set_scrollable(state->content, true);
    lv_obj_set_scroll_dir(state->content, LV_DIR_VER);
    lv_obj_set_clickable(state->handle, true);
    lv_obj_set_click_focusable(state->handle, true);
    lv_obj_set_scroll_chain_ver(state->handle, false);
    lv_obj_set_press_lock(state->handle, true);
    lv_obj_align(state->handle, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_size(state->grip, m3_dp(ctx->density, 32), m3_dp(ctx->density, 4));
    lv_obj_set_style_radius(state->grip, m3_dp(ctx->density, 2), 0);
    lv_obj_set_style_bg_opa(state->grip, LV_OPA_40, 0);
    lv_obj_set_clickable(state->grip, false);
    lv_obj_center(state->grip);
    lv_obj_add_event_cb(state->handle, handle_event, LV_EVENT_ALL, state);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL)
        lv_group_add_obj(group, state->handle);

    state->clock = lv_timer_create(tick, 16, state);
    if (state->clock != NULL)
        lv_timer_pause(state->clock);
    lv_obj_update_layout(state->root);
    m3_tpl_bottom_sheet_sync(state, &initial);
    lv_obj_add_event_cb(state->root, resized, LV_EVENT_SIZE_CHANGED, state);
    return state->root;

failed:
    m3_tpl_bottom_sheet_destroy(state);
    return NULL;
}

void m3_tpl_bottom_sheet_sync(m3_tpl_bottom_sheet_state_t *state,
                              const m3_tpl_bottom_sheet_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL)
        return;
    state->cfg = *cfg;
    state->dragging = false;
    lv_obj_set_style_bg_color(state->scrim, state->ctx->colors.scrim, 0);
    lv_obj_set_style_bg_color(state->grip, state->ctx->colors.on_surface_variant, 0);
    const bool modal = state->cfg.variant == M3_BOTTOM_SHEET_MODAL;
    lv_obj_set_style_radius(state->sheet, m3_dp(state->ctx->density, 22), 0);
    m3_elevation_apply_dp(state->sheet, state->ctx->density, state->ctx->colors.shadow,
                          modal ? 8.0f : 6.0f, modal ? -2.0f : -1.0f, false);
    lv_obj_set_overflow_visible(state->sheet, true);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_ext_draw_size(state->root, m3_dp(state->ctx->density, 8));
    lv_obj_refresh_ext_draw_size(state->root);
    lv_obj_invalidate(state->sheet);
    const bool geometry_changed = layout_sheet(state);
    retarget(state, 0.0f, geometry_changed || state->clock == NULL);
}

void m3_tpl_bottom_sheet_destroy(m3_tpl_bottom_sheet_state_t *state) {
    if (state != NULL && state->root != NULL)
        lv_obj_delete(state->root);
}

static void demo_free(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_open(lv_event_t *event) {
    m3_tpl_bottom_sheet_state_t *state = lv_event_get_user_data(event);
    m3_tpl_bottom_sheet_cfg_t cfg = state->cfg;
    if (cfg.variant == M3_BOTTOM_SHEET_MODAL) {
        cfg.anchor = cfg.anchor == M3_BOTTOM_SHEET_HIDDEN ? M3_BOTTOM_SHEET_EXPANDED
                                                          : M3_BOTTOM_SHEET_HIDDEN;
    } else if (cfg.anchor == M3_BOTTOM_SHEET_HIDDEN) {
        cfg.anchor = M3_BOTTOM_SHEET_PARTIAL;
    } else if (cfg.anchor == M3_BOTTOM_SHEET_PARTIAL) {
        cfg.anchor = M3_BOTTOM_SHEET_EXPANDED;
    } else {
        cfg.anchor = M3_BOTTOM_SHEET_HIDDEN;
    }
    m3_tpl_bottom_sheet_sync(state, &cfg);
}

static lv_obj_t *demo_label(lv_obj_t *parent, const m3_context_t *ctx, const char *text,
                            m3_type_role_t role, lv_color_t color) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    m3_type_apply(label, ctx->density, role, false);
    lv_obj_set_style_text_color(label, color, 0);
    return label;
}

void m3_tpl_bottom_sheet_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const m3_density_t density = ctx->density;
    const int32_t shadow_extent = m3_dp(density, 8);
    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(row, m3_dp(density, 12), 0);
    lv_obj_set_ext_draw_size(row, shadow_extent);
    lv_obj_refresh_ext_draw_size(row);
    for (unsigned i = 0; i < 2; ++i) {
        const bool modal = i == 0U;
        m3_tpl_bottom_sheet_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL)
            return;
        lv_obj_t *frame = m3_box(row);
        lv_obj_set_size(frame, 0, lv_pct(100));
        lv_obj_set_flex_grow(frame, 1);
        lv_obj_set_style_bg_color(frame, ctx->colors.surface, 0);
        lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
        lv_obj_set_ext_draw_size(frame, shadow_extent);
        lv_obj_refresh_ext_draw_size(frame);
        const m3_tpl_bottom_sheet_cfg_t cfg = {
            .variant = modal ? M3_BOTTOM_SHEET_MODAL : M3_BOTTOM_SHEET_STANDARD,
            .anchor = modal ? M3_BOTTOM_SHEET_EXPANDED : M3_BOTTOM_SHEET_PARTIAL,
            .height_dp = modal ? 176.0f : 210.0f,
        };
        lv_obj_t *root = m3_tpl_bottom_sheet_create(frame, ctx, state, &cfg);
        if (root == NULL) {
            lv_free(state);
            lv_obj_delete(frame);
            continue;
        }
        lv_obj_add_event_cb(root, demo_free, LV_EVENT_DELETE, state);

        lv_obj_t *control = m3_box(root);
        lv_obj_move_to_index(control, 0);
        lv_obj_set_size(control, m3_dp(density, 176), m3_dp(density, 40));
        lv_obj_set_pos(control, m3_dp(density, 16), m3_dp(density, 16));
        lv_obj_set_style_radius(control, m3_dp(density, 20), 0);
        lv_obj_set_style_bg_color(control, ctx->colors.secondary_container, 0);
        lv_obj_set_style_bg_opa(control, LV_OPA_COVER, 0);
        lv_obj_set_clickable(control, true);
        lv_obj_add_event_cb(control, demo_open, LV_EVENT_CLICKED, state);
        lv_obj_t *action =
            demo_label(control, ctx, modal ? "Show modal sheet" : "Move standard sheet",
                       M3_LABEL_LARGE, ctx->colors.on_secondary_container);
        lv_obj_center(action);

        lv_obj_t *title = demo_label(state->content, ctx, modal ? "Sort by" : "Print details",
                                     M3_TITLE_LARGE, ctx->colors.on_surface);
        lv_obj_set_pos(title, m3_dp(density, 24), 0);
        lv_obj_t *body = demo_label(state->content, ctx,
                                    modal ? "Recently updated\nName\nSize"
                                          : "Layer height    0.20 mm\nEstimated time    2 h 15 min",
                                    M3_BODY_MEDIUM, ctx->colors.on_surface_variant);
        lv_obj_set_pos(body, m3_dp(density, 24), m3_dp(density, 32));
    }
}
