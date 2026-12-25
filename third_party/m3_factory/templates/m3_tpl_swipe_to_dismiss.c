#include "m3_tpl_swipe_to_dismiss.h"

#include <math.h>

enum { SLOP_DP = 8, THRESHOLD_DP = 80, ACTION_WIDTH_DP = 72, FRAME_MS = 16 };

static bool can_swipe(const m3_tpl_swipe_to_dismiss_state_t *state) {
    return !state->cfg.disabled && !state->cfg.dismissed && state->cfg.commit != NULL;
}

static int32_t threshold_for_width(const m3_tpl_swipe_to_dismiss_state_t *state, int32_t width) {
    const int32_t nominal = m3_dp(state->ctx->density, THRESHOLD_DP);
    const int32_t half_width = width / 2 + width % 2;
    return half_width < nominal ? half_width : nominal;
}

static void render_position(const m3_tpl_swipe_to_dismiss_state_t *state) {
    const int32_t travel = (int32_t)roundf(state->spring.position);
    lv_obj_set_style_translate_x(state->content, state->cfg.swipe_right ? travel : -travel,
                                 LV_PART_MAIN);
}

static void render_action(const m3_tpl_swipe_to_dismiss_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    const bool dismiss = state->cfg.dismiss;
    const lv_color_t container = dismiss ? colors->error_container : colors->secondary_container;
    const lv_color_t on_container =
        dismiss ? colors->on_error_container : colors->on_secondary_container;
    const lv_color_t fill = dismiss ? colors->error : colors->secondary;
    const lv_color_t on_fill = dismiss ? colors->on_error : colors->on_secondary;
    lv_obj_set_style_bg_color(state->root, state->armed ? fill : container, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->label, state->armed ? on_fill : on_container, LV_PART_MAIN);
}

static void stop_clock(m3_tpl_swipe_to_dismiss_state_t *state) {
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
}

static void tick_spring(lv_timer_t *timer) {
    m3_tpl_swipe_to_dismiss_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)(now - state->last_tick) * 0.001f;
    state->last_tick = now;
    const bool moving = m3_spring_step(&state->spring, seconds);
    if (!moving || state->spring.position <= 0.0f) {
        state->spring.position = 0.0f;
        state->spring.velocity = 0.0f;
        stop_clock(state);
    }
    render_position(state);
}

static void return_to_rest(m3_tpl_swipe_to_dismiss_state_t *state) {
    m3_spring_target(&state->spring, 0.0f, state->ctx->motion, M3_FAST_SPATIAL);
    if (state->spring.position > 0.0f) {
        state->last_tick = lv_tick_get();
        state->clock = lv_timer_create(tick_spring, FRAME_MS, state);
        if (state->clock != NULL) {
            return;
        }
    }
    state->spring.position = 0.0f;
    render_position(state);
}

static void clear_gesture(m3_tpl_swipe_to_dismiss_state_t *state) {
    state->pointer = NULL;
    state->dragging = false;
    state->armed = false;
    lv_obj_set_scroll_chain_ver(state->root, true);
}

static void finish_gesture(m3_tpl_swipe_to_dismiss_state_t *state, bool release) {
    const bool commit = release && state->armed;
    clear_gesture(state);
    render_action(state);
    if (commit && state->cfg.dismiss) {
        state->cfg.dismissed = true;
        lv_obj_set_hidden(state->root, true);
        state->spring = (m3_spring_t){0};
        render_position(state);
    } else {
        return_to_rest(state);
    }
    if (commit) {
        state->cfg.commit(state->cfg.user);
    }
}

static void start_gesture(m3_tpl_swipe_to_dismiss_state_t *state, lv_indev_t *pointer) {
    if (state->pointer != NULL || !can_swipe(state)) {
        return;
    }
    stop_clock(state);
    state->spring.velocity = 0.0f;
    state->start_travel = state->spring.position;
    state->pointer = pointer;
    lv_indev_get_point(pointer, &state->origin);
}

static void track_gesture(m3_tpl_swipe_to_dismiss_state_t *state, lv_indev_t *pointer) {
    const int32_t width = lv_obj_get_content_width(state->root);
    if (width <= 0 || lv_indev_get_scroll_obj(pointer) != NULL) {
        finish_gesture(state, false);
        return;
    }

    lv_point_t point;
    lv_indev_get_point(pointer, &point);
    const int64_t dx = (int64_t)point.x - state->origin.x;
    const int64_t dy = (int64_t)point.y - state->origin.y;
    const int64_t toward = state->cfg.swipe_right ? dx : -dx;
    const int32_t threshold = threshold_for_width(state, width);
    if (!state->dragging) {
        const int64_t across = dx < 0 ? -dx : dx;
        const int64_t vertical = dy < 0 ? -dy : dy;
        const int32_t nominal_slop = m3_dp(state->ctx->density, SLOP_DP);
        const int32_t slop = threshold < nominal_slop ? threshold : nominal_slop;
        if (across < slop && vertical < slop) {
            return;
        }
        if (across <= vertical || (toward < 0 && state->start_travel == 0.0f)) {
            finish_gesture(state, false);
            return;
        }
        state->dragging = true;
        lv_obj_set_scroll_chain_ver(state->root, false);
    }

    state->spring.position = fminf(fmaxf(state->start_travel + (float)toward, 0.0f), (float)width);
    const bool armed = state->spring.position >= (float)threshold;
    if (state->armed != armed) {
        state->armed = armed;
        render_action(state);
    }
    render_position(state);
}

static void row_event(lv_event_t *event) {
    m3_tpl_swipe_to_dismiss_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->root) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        stop_clock(state);
        *state = (m3_tpl_swipe_to_dismiss_state_t){0};
        return;
    }
    if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET) {
        const void *input = lv_event_get_param(event);
        if (state->pointer != NULL && (input == state->pointer || input == NULL)) {
            finish_gesture(state, false);
        }
        return;
    }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED) {
        return;
    }

    lv_indev_t *pointer = lv_event_get_indev(event);
    if (pointer == NULL || lv_indev_get_type(pointer) != LV_INDEV_TYPE_POINTER) {
        return;
    }
    if (code == LV_EVENT_PRESSED) {
        start_gesture(state, pointer);
    } else if (state->pointer == pointer) {
        if (code == LV_EVENT_PRESSING || state->dragging) {
            track_gesture(state, pointer);
        }
        if (code == LV_EVENT_RELEASED && state->pointer == pointer) {
            finish_gesture(state, lv_indev_get_scroll_obj(pointer) == NULL);
        }
    }
}

lv_obj_t *m3_tpl_swipe_to_dismiss_create(lv_obj_t *parent, const m3_context_t *ctx,
                                         m3_tpl_swipe_to_dismiss_state_t *state,
                                         const m3_tpl_swipe_to_dismiss_cfg_t *cfg) {
    *state = (m3_tpl_swipe_to_dismiss_state_t){.ctx = ctx, .root = m3_box(parent)};
    if (state->root == NULL) {
        return NULL;
    }
    lv_obj_add_event_cb(state->root, row_event, LV_EVENT_ALL, state);
    state->label = lv_label_create(state->root);
    state->content = m3_box(state->root);
    if (state->label == NULL || state->content == NULL) {
        m3_tpl_swipe_to_dismiss_destroy(state);
        return NULL;
    }

    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_overflow_visible(state->root, false);
    lv_obj_set_style_clip_corner(state->root, true, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_clickable(state->label, false);
    lv_label_set_long_mode(state->label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(state->label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_size(state->content, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_opa(state->content, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_size(state->root, lv_pct(100), m3_dp(ctx->density, 72));
    m3_tpl_swipe_to_dismiss_sync(state, cfg);
    return state->root;
}

void m3_tpl_swipe_to_dismiss_sync(m3_tpl_swipe_to_dismiss_state_t *state,
                                  const m3_tpl_swipe_to_dismiss_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    stop_clock(state);
    clear_gesture(state);
    state->cfg = *cfg;
    state->spring = (m3_spring_t){0};

    const bool interactive = can_swipe(state);
    const m3_context_t *ctx = state->ctx;
    lv_obj_set_clickable(state->root, interactive);
    lv_obj_set_press_lock(state->root, interactive);
    lv_obj_set_scroll_chain_hor(state->root, !interactive);
    lv_obj_set_style_radius(state->root, m3_dp(ctx->density, 16), LV_PART_MAIN);
    lv_obj_set_style_bg_color(state->content, ctx->colors.surface_container_high, LV_PART_MAIN);
    lv_obj_set_width(state->label, m3_dp(ctx->density, ACTION_WIDTH_DP));
    m3_type_apply(state->label, ctx->density, M3_LABEL_LARGE, true);
    lv_label_set_text(state->label, cfg->action_label != NULL ? cfg->action_label : "");
    lv_obj_align(state->label, cfg->swipe_right ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID, 0, 0);
    render_action(state);
    render_position(state);
    lv_obj_set_hidden(state->root, cfg->dismissed);
}

void m3_tpl_swipe_to_dismiss_destroy(m3_tpl_swipe_to_dismiss_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

typedef struct {
    m3_tpl_swipe_to_dismiss_state_t row;
    lv_obj_t *supporting;
} preview_t;

static void preview_committed(void *user) {
    preview_t *preview = user;
    if (!preview->row.cfg.dismissed) {
        lv_label_set_text(preview->supporting, "Pinned");
    }
}

static void preview_deleted(lv_event_t *event) {
    if (lv_event_get_target(event) == lv_event_get_current_target(event)) {
        lv_free(lv_event_get_user_data(event));
    }
}

static lv_obj_t *preview_label(lv_obj_t *parent, const m3_context_t *ctx, const char *text,
                               m3_type_role_t role, lv_color_t color) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    lv_obj_set_width(label, lv_pct(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    m3_type_apply(label, ctx->density, role, false);
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN);
    lv_label_set_text(label, text);
    return label;
}

static void preview_row(lv_obj_t *stage, const m3_context_t *ctx, const char *headline,
                        const char *supporting, m3_tpl_swipe_to_dismiss_cfg_t cfg) {
    preview_t *preview = lv_malloc(sizeof(*preview));
    if (preview == NULL) {
        return;
    }
    cfg.commit = preview_committed;
    cfg.user = preview;
    lv_obj_t *root = m3_tpl_swipe_to_dismiss_create(stage, ctx, &preview->row, &cfg);
    if (root == NULL) {
        lv_free(preview);
        return;
    }
    lv_obj_add_event_cb(root, preview_deleted, LV_EVENT_DELETE, preview);

    lv_obj_t *content = preview->row.content;
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_hor(content, m3_dp(ctx->density, 16), LV_PART_MAIN);
    const m3_colors_t *colors = &ctx->colors;
    lv_obj_t *title = preview_label(content, ctx, headline, M3_BODY_LARGE, colors->on_surface);
    preview->supporting =
        preview_label(content, ctx, supporting, M3_BODY_MEDIUM, colors->on_surface_variant);
    if (cfg.disabled) {
        lv_obj_set_style_text_opa(title, M3_DISABLED_CONTENT, LV_PART_MAIN);
        lv_obj_set_style_text_opa(preview->supporting, M3_DISABLED_CONTENT, LV_PART_MAIN);
    }
    if (cfg.dismiss) {
        /* Show a partial reveal so the action is visible in the static gallery. */
        preview->row.spring.position = (float)m3_dp(ctx->density, ACTION_WIDTH_DP);
        render_position(&preview->row);
    }
}

void m3_tpl_swipe_to_dismiss_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    preview_row(stage, ctx, "Weekend plans", "Swipe right to pin",
                (m3_tpl_swipe_to_dismiss_cfg_t){.action_label = "Pin", .swipe_right = true});
    preview_row(stage, ctx, "Expired reminder", "Swipe left to dismiss",
                (m3_tpl_swipe_to_dismiss_cfg_t){.action_label = "Dismiss", .dismiss = true});
    preview_row(stage, ctx, "Shared itinerary", "Swiping disabled",
                (m3_tpl_swipe_to_dismiss_cfg_t){.action_label = "Dismiss", .disabled = true});
}
