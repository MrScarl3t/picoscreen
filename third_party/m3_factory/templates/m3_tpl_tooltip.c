#include "m3_tpl_tooltip.h"

#include <math.h>

enum { HOVER_MS = 500, HOLD_MS = 1500, LEAVE_MS = 180, FRAME_MS = 16 };

static int32_t clamp(int32_t value, int32_t low, int32_t high) {
    if (high < low || value < low)
        return low;
    return value > high ? high : value;
}

static int32_t caret_depth(const m3_tpl_tooltip_state_t *state) {
    if (state->cfg.rich || !state->cfg.caret) {
        return 0;
    }
    return m3_dp(state->ctx->density, 6);
}

static lv_color_t fill_color(const m3_tpl_tooltip_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    return state->cfg.rich ? colors->surface_container : colors->inverse_surface;
}

static int32_t text_width(lv_obj_t *label) {
    if (lv_obj_is_hidden(label))
        return 0;
    lv_point_t size;
    lv_text_get_size(&size, lv_label_get_text(label), lv_obj_get_style_text_font(label, 0),
                     lv_obj_get_style_text_letter_space(label, 0),
                     lv_obj_get_style_text_line_space(label, 0), LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

static void size_popup(m3_tpl_tooltip_state_t *state, int32_t display_width) {
    m3_density_t d = state->ctx->density;
    int32_t inset = m3_dp(d, state->cfg.rich ? 16 : 8);
    int32_t minimum = m3_dp(d, 40);
    int32_t maximum = m3_dp(d, state->cfg.rich ? 320 : 200);
    int32_t body = text_width(state->body);
    int32_t title = text_width(state->title);
    int32_t action = text_width(state->action_label);
    int32_t action_inset = m3_dp(d, 12);
    if (action > 0)
        action += 2 * action_inset;
    int32_t content = body > title ? body : title;
    if (action > content)
        content = action;
    if (maximum > display_width)
        maximum = display_width;
    int32_t width = clamp(content + 2 * inset, minimum, maximum);
    lv_obj_set_width(state->root, width);
    const int32_t tooltip_layout_width = clamp(action, 0, width - 2 * inset);
    lv_obj_set_width(state->action, tooltip_layout_width);
    state->display_width = display_width;
}

static bool clip_area(lv_area_t *area, const lv_area_t *bounds) {
    area->x1 = LV_MAX(area->x1, bounds->x1);
    area->y1 = LV_MAX(area->y1, bounds->y1);
    area->x2 = LV_MIN(area->x2, bounds->x2);
    area->y2 = LV_MIN(area->y2, bounds->y2);
    return area->x1 <= area->x2 && area->y1 <= area->y2;
}

static bool visible_anchor(lv_obj_t *anchor, lv_area_t *visible) {
    lv_display_t *display = lv_obj_get_display(anchor);
    lv_area_t viewport = {0, 0, lv_display_get_horizontal_resolution(display) - 1,
                          lv_display_get_vertical_resolution(display) - 1};
    lv_obj_update_layout(anchor);
    lv_obj_get_coords(anchor, visible);
    if (!clip_area(visible, &viewport))
        return false;
    for (lv_obj_t *obj = anchor; obj; obj = lv_obj_get_parent(obj)) {
        if (lv_obj_is_hidden(obj))
            return false;
        if (obj != anchor && !lv_obj_is_overflow_visible(obj)) {
            lv_area_t bounds;
            lv_obj_get_coords(obj, &bounds);
            if (!clip_area(visible, &bounds))
                return false;
        }
    }
    return true;
}

static void root_ext_draw_size(lv_event_t *event) {
    m3_tpl_tooltip_state_t *state = lv_event_get_user_data(event);
    int32_t *extent = lv_event_get_param(event);
    const int32_t required = m3_dp(state->ctx->density, 4);
    if (*extent < required)
        *extent = required;
}

static void place_popup(m3_tpl_tooltip_state_t *state) {
    lv_area_t anchor;
    if (!visible_anchor(state->anchor, &anchor)) {
        lv_obj_set_hidden(state->root, true);
        return;
    }
    lv_display_t *display = lv_obj_get_display(state->anchor);
    int32_t screen_w = lv_display_get_horizontal_resolution(display);
    int32_t screen_h = lv_display_get_vertical_resolution(display);
    if (state->display_width != screen_w)
        size_popup(state, screen_w);
    lv_obj_set_hidden(state->root, false);
    lv_obj_update_layout(state->root);

    int32_t width = lv_obj_get_width(state->face);
    int32_t height = lv_obj_get_height(state->face);
    int32_t depth = caret_depth(state);
    int32_t gap = m3_dp(state->ctx->density, 4) + depth;
    int32_t above = anchor.y1;
    int32_t below = screen_h - anchor.y2 - 1;
    bool use_below = state->cfg.prefer_below;
    int32_t preferred = use_below ? below : above;
    int32_t alternate = use_below ? above : below;
    if (preferred < height + gap && alternate > preferred)
        use_below = !use_below;

    int32_t center = anchor.x1 + (anchor.x2 - anchor.x1) / 2;
    int32_t x = clamp(center - (width - 1) / 2, 0, screen_w - width);
    int32_t face_y = use_below ? anchor.y2 + 1 + gap : anchor.y1 - gap - height;
    face_y = clamp(face_y, 0, screen_h - height);
    int32_t y = face_y - depth;
    int32_t caret_x = center - x;
    lv_area_t current;
    lv_obj_get_coords(state->root, &current);
    if (current.x1 != x || current.y1 != y)
        lv_obj_set_pos(state->root, x, y);
    if (state->below != use_below || state->caret_x != caret_x) {
        state->below = use_below;
        state->caret_x = caret_x;
        lv_obj_invalidate(state->root);
    }
}

static void draw_caret(lv_event_t *event) {
    m3_tpl_tooltip_state_t *state = lv_event_get_user_data(event);
    int32_t depth = caret_depth(state);
    if (depth <= 0)
        return;
    lv_area_t root, face;
    lv_obj_get_coords(state->root, &root);
    lv_obj_get_coords(state->face, &face);
    int32_t half = m3_dp(state->ctx->density, 5);
    int32_t inset = m3_dp(state->ctx->density, state->cfg.rich ? 8 : 4) + half;
    int32_t tip_x = root.x1 + state->caret_x;
    int32_t base_x = clamp(tip_x, face.x1 + inset, face.x2 - inset);
    int32_t edge = state->below ? face.y1 : face.y2;
    int32_t tip_y = state->below ? edge - depth : edge + depth;
    lv_draw_triangle_dsc_t triangle;
    lv_draw_triangle_dsc_init(&triangle);
    triangle.color = fill_color(state);
    triangle.opa = LV_OPA_COVER;
    triangle.p[0] =
        (lv_point_precise_t){(lv_value_precise_t)(base_x - half), (lv_value_precise_t)edge};
    triangle.p[1] =
        (lv_point_precise_t){(lv_value_precise_t)(base_x + half), (lv_value_precise_t)edge};
    triangle.p[2] = (lv_point_precise_t){(lv_value_precise_t)tip_x, (lv_value_precise_t)tip_y};
    lv_draw_triangle(lv_event_get_layer(event), &triangle);
}

static void stop_clock(m3_tpl_tooltip_state_t *state) {
    if (state->clock) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
}

static void refresh(m3_tpl_tooltip_state_t *state, uint32_t now) {
    if (state->held && now - state->hold_since >= HOLD_MS)
        state->held = false;
    bool requested = state->focused || state->held || state->over_panel || state->action_focused ||
                     (state->hover && now - state->hover_since >= HOVER_MS);
    if (requested) {
        state->leaving = false;
    } else if (state->cfg.rich && state->wanted && !state->leaving) {
        state->leaving = true;
        state->leave_since = now;
    }
    bool wanted = requested || (state->leaving && now - state->leave_since < LEAVE_MS);
    if (wanted != state->wanted) {
        state->wanted = wanted;
        m3_spring_target(&state->opacity, wanted ? 1.0f : 0.0f, state->ctx->motion,
                         M3_FAST_EFFECTS);
        state->moving = true;
        state->last_tick = now;
        if (wanted)
            lv_obj_move_foreground(state->root);
    }

    if (state->moving) {
        uint32_t elapsed = now - state->last_tick;
        state->last_tick = now;
        if (elapsed)
            m3_spring_step(&state->opacity, (float)elapsed / 1000.0f);
        if (state->ctx->motion == M3_REDUCED ||
            (fabsf(state->opacity.position - state->opacity.target) < 0.002f &&
             fabsf(state->opacity.velocity) < 0.02f)) {
            state->opacity.position = state->opacity.target;
            state->opacity.velocity = 0.0f;
            state->moving = false;
        }
    }

    if (state->wanted || state->moving) {
        float alpha = fminf(1.0f, fmaxf(0.0f, state->opacity.position));
        lv_opa_t opacity = (lv_opa_t)(alpha * (float)LV_OPA_COVER);
        if (lv_obj_get_style_opa_layered(state->root, 0) != opacity)
            lv_obj_set_style_opa_layered(state->root, opacity, 0);
        place_popup(state);
    } else {
        lv_obj_set_hidden(state->root, true);
    }
    if (state->ripple.active)
        m3_ripple_tick(&state->ripple, now, state->ctx->colors.primary,
                       state->ctx->motion == M3_REDUCED);
    if (!state->wanted && !state->moving && !state->hover && !state->ripple.active)
        stop_clock(state);
}

static void tick(lv_timer_t *timer) {
    refresh(lv_timer_get_user_data(timer), lv_tick_get());
}

static void wake(m3_tpl_tooltip_state_t *state, uint32_t now) {
    refresh(state, now);
    if (!state->clock && (state->wanted || state->moving || state->hover || state->ripple.active))
        state->clock = lv_timer_create(tick, FRAME_MS, state);
}

static void anchor_event(lv_event_t *event) {
    m3_tpl_tooltip_state_t *state = lv_event_get_user_data(event);
    uint32_t now = lv_tick_get();
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DELETE:
        state->anchor = NULL;
        m3_tpl_tooltip_destroy(state);
        return;
    case LV_EVENT_HOVER_OVER:
        state->hover = true;
        state->hover_since = state->wanted ? now - HOVER_MS : now;
        break;
    case LV_EVENT_HOVER_LEAVE:
        state->hover = false;
        break;
    case LV_EVENT_FOCUSED:
        state->focused = true;
        if (state->cfg.focus_ring) {
            m3_focus_ring(state->anchor, state->ctx->density, state->ctx->colors.primary, true);
        }
        break;
    case LV_EVENT_DEFOCUSED:
        state->focused = false;
        if (state->cfg.focus_ring) {
            m3_focus_ring(state->anchor, state->ctx->density, state->ctx->colors.primary, false);
        }
        break;
    case LV_EVENT_LONG_PRESSED:
        state->held = true;
        state->hold_since = now;
        break;
    default:
        return;
    }
    wake(state, now);
}

static void panel_event(lv_event_t *event) {
    m3_tpl_tooltip_state_t *state = lv_event_get_user_data(event);
    if (!state->cfg.rich || !state->wanted)
        return;
    bool action = lv_event_get_target(event) == state->action;
    uint32_t now = lv_tick_get();
    switch (lv_event_get_code(event)) {
    case LV_EVENT_HOVER_OVER:
        state->over_panel = true;
        break;
    case LV_EVENT_HOVER_LEAVE:
        state->over_panel = false;
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        if (!action)
            return;
        state->action_focused = lv_event_get_code(event) == LV_EVENT_FOCUSED;
        m3_focus_ring(state->action, state->ctx->density, state->ctx->colors.secondary,
                      state->action_focused);
        break;
    case LV_EVENT_PRESSED:
        if (action)
            m3_ripple_press(&state->ripple, now);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (action && state->ripple.active)
            m3_ripple_release(&state->ripple, now);
        break;
    case LV_EVENT_CLICKED:
        if (action && state->cfg.action)
            state->cfg.action(state->cfg.user);
        return;
    default:
        return;
    }
    wake(state, now);
}

static void deleted(lv_event_t *event) {
    m3_tpl_tooltip_state_t *state = lv_event_get_user_data(event);
    if (state->anchor && state->cfg.focus_ring && state->focused) {
        m3_focus_ring(state->anchor, state->ctx->density, state->ctx->colors.primary, false);
    }
    lv_obj_remove_event_cb_with_user_data(state->root, panel_event, state);
    lv_obj_remove_event_cb_with_user_data(state->action, panel_event, state);
    stop_clock(state);
    if (state->anchor)
        lv_obj_remove_event_cb_with_user_data(state->anchor, anchor_event, state);
    *state = (m3_tpl_tooltip_state_t){0};
}

static void set_text(lv_obj_t *label, const char *text, bool show, m3_density_t density,
                     m3_type_role_t role, lv_color_t color) {
    lv_label_set_text(label, text ? text : "");
    lv_obj_set_hidden(label, !show || !text || !text[0]);
    m3_type_apply(label, density, role, false);
    lv_obj_set_style_text_color(label, color, 0);
}

lv_obj_t *m3_tpl_tooltip_create(lv_obj_t *parent, const m3_context_t *ctx,
                                m3_tpl_tooltip_state_t *state, const m3_tpl_tooltip_cfg_t *cfg) {
    if (!parent || !ctx || !state || !cfg)
        return NULL;
    m3_tpl_tooltip_cfg_t initial = *cfg;
    *state = (m3_tpl_tooltip_state_t){.anchor = parent, .ctx = ctx};
    state->root = m3_box(lv_display_get_layer_top(lv_obj_get_display(parent)));
    lv_obj_set_size(state->root, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_hidden(state->root, true);

    state->face = m3_box(state->root);
    lv_obj_set_size(state->face, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->face, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(state->face, false);
    lv_obj_set_clickable(state->face, false);
    state->title = lv_label_create(state->face);
    state->body = lv_label_create(state->face);
    lv_label_set_long_mode(state->title, LV_LABEL_LONG_WRAP);
    lv_label_set_long_mode(state->body, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(state->title, lv_pct(100));
    lv_obj_set_width(state->body, lv_pct(100));

    state->action = m3_box(state->face);
    lv_obj_set_height(state->action, m3_dp(ctx->density, 40));
    lv_obj_set_scrollable(state->action, false);
    lv_obj_set_flex_flow(state->action, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->action, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    m3_ripple_init(&state->ripple, state->action);
    state->action_label = lv_label_create(state->action);
    lv_obj_set_width(state->action_label, lv_pct(100));
    lv_obj_set_style_text_align(state->action_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(state->action_label, LV_LABEL_LONG_WRAP);

    lv_obj_add_event_cb(parent, anchor_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(state->root, deleted, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(state->root, root_ext_draw_size, LV_EVENT_REFR_EXT_DRAW_SIZE, state);
    lv_obj_add_event_cb(state->root, draw_caret, LV_EVENT_DRAW_MAIN_END, state);
    lv_obj_add_event_cb(state->root, panel_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(state->action, panel_event, LV_EVENT_ALL, state);
    m3_tpl_tooltip_sync(state, &initial);
    return state->root;
}

void m3_tpl_tooltip_sync(m3_tpl_tooltip_state_t *state, const m3_tpl_tooltip_cfg_t *cfg) {
    if (!state || !state->root || !cfg)
        return;
    const bool was_ring = state->cfg.focus_ring;
    state->cfg = *cfg;
    m3_density_t d = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    bool rich = cfg->rich;
    bool has_action = rich && cfg->action_label && cfg->action_label[0];
    lv_color_t text = rich ? colors->on_surface_variant : colors->inverse_on_surface;
    int32_t depth = caret_depth(state);
    lv_obj_set_style_pad_top(state->root, depth, 0);
    lv_obj_set_style_pad_bottom(state->root, depth, 0);
    lv_obj_set_clickable(state->root, rich);
    lv_obj_set_style_bg_color(state->face, fill_color(state), 0);
    lv_obj_set_style_bg_opa(state->face, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(state->face, m3_dp(d, rich ? 12 : 4), 0);
    lv_obj_set_style_pad_hor(state->face, m3_dp(d, rich ? 16 : 8), 0);
    lv_obj_set_style_pad_ver(state->face, m3_dp(d, rich ? 16 : 4), 0);
    lv_obj_set_style_pad_row(state->face, m3_dp(d, 4), 0);
    lv_obj_set_style_min_height(state->face, rich ? 0 : m3_dp(d, 24), 0);
    lv_obj_set_flex_align(state->face, rich ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,
                          rich ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START,
                          rich ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START);
    lv_obj_set_overflow_visible(state->root, true);
    m3_elevation_apply(state->face, d, colors->shadow, M3_ELEVATION_2, false);
    set_text(state->title, cfg->title, rich, d, M3_TITLE_SMALL, colors->on_surface);
    set_text(state->body, cfg->body, true, d, rich ? M3_BODY_MEDIUM : M3_BODY_SMALL, text);

    lv_obj_set_hidden(state->action, !has_action);
    lv_obj_set_clickable(state->action, has_action && cfg->action);
    lv_obj_set_click_focusable(state->action, has_action && cfg->action);
    lv_obj_set_style_pad_hor(state->action, m3_dp(d, 12), 0);
    lv_obj_set_style_pad_ver(state->action, 0, 0);
    lv_obj_set_style_radius(state->action, m3_dp(d, 20), 0);
    lv_obj_set_height(state->action, m3_dp(d, 40));
    lv_obj_set_style_min_height(state->action, m3_dp(d, 40), 0);
    set_text(state->action_label, cfg->action_label, has_action, d, M3_LABEL_LARGE,
             colors->primary);
    if (state->anchor && state->focused && (was_ring || cfg->focus_ring)) {
        m3_focus_ring(state->anchor, d, colors->primary, cfg->focus_ring);
    }
    if (!has_action || !cfg->action) {
        state->action_focused = false;
        m3_focus_ring(state->action, d, colors->secondary, false);
    }
    if (!rich) {
        state->over_panel = false;
        state->leaving = false;
    }
    lv_display_t *display = lv_obj_get_display(state->anchor);
    size_popup(state, lv_display_get_horizontal_resolution(display));
    lv_obj_refresh_ext_draw_size(state->root);
    lv_obj_invalidate(state->root);
    wake(state, lv_tick_get());
}

void m3_tpl_tooltip_destroy(m3_tpl_tooltip_state_t *state) {
    if (state && state->root)
        lv_obj_delete(state->root);
}

static void demo_free(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_details(void *user) {
    m3_tpl_tooltip_state_t *state = user;
    m3_tpl_tooltip_cfg_t next = state->cfg;
    next.body = "The estimate includes preheating,\nprinting and cooldown.";
    m3_tpl_tooltip_sync(state, &next);
}

static void demo_sample(lv_obj_t *stage, const m3_context_t *ctx, const char *caption,
                        m3_tpl_tooltip_cfg_t cfg) {
    m3_density_t d = ctx->density;
    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, lv_pct(100), m3_dp(d, cfg.rich ? 188 : 82));
    lv_obj_set_scrollable(row, false);

    lv_obj_t *anchor = m3_box(row);
    lv_obj_set_size(anchor, m3_dp(d, 152), m3_dp(d, 40));
    lv_obj_align(anchor, cfg.rich ? LV_ALIGN_TOP_MID : LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_scrollable(anchor, false);
    lv_obj_set_clickable(anchor, true);
    lv_obj_set_click_focusable(anchor, true);
    lv_obj_set_style_radius(anchor, m3_dp(d, 20), 0);
    lv_obj_set_style_bg_color(anchor, ctx->colors.secondary_container, 0);
    lv_obj_set_style_bg_opa(anchor, LV_OPA_COVER, 0);
    lv_obj_t *label = lv_label_create(anchor);
    lv_label_set_text(label, caption);
    m3_type_apply(label, d, M3_LABEL_LARGE, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_secondary_container, 0);
    lv_obj_center(label);

    m3_tpl_tooltip_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return;
    cfg.user = state;
    lv_obj_t *popup = m3_tpl_tooltip_create(anchor, ctx, state, &cfg);
    lv_obj_add_event_cb(popup, demo_free, LV_EVENT_DELETE, state);
    lv_obj_send_event(anchor, LV_EVENT_FOCUSED, NULL);
}

void m3_tpl_tooltip_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    demo_sample(stage, ctx, "Nozzle",
                (m3_tpl_tooltip_cfg_t){
                    .body = "Set nozzle temperature",
                    .caret = true,
                });
    demo_sample(stage, ctx, "Print time",
                (m3_tpl_tooltip_cfg_t){
                    .title = "Estimated time",
                    .body = "Heating and printing take about\n38 minutes.",
                    .action_label = "Details",
                    .action = demo_details,
                    .rich = true,
                    .prefer_below = true,
                    .focus_ring = true,
                });
}
