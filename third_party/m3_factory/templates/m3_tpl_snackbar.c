#include "m3_tpl_snackbar.h"

#include <math.h>

static void size_action(m3_tpl_snackbar_state_t *state) {
    if (lv_obj_is_hidden(state->action)) {
        return;
    }

    m3_density_t d = state->ctx->density;
    lv_obj_t *label = state->action_label;
    const char *text = lv_label_get_text(label);
    const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    int32_t letter_space = lv_obj_get_style_text_letter_space(label, LV_PART_MAIN);
    int32_t line_space = lv_obj_get_style_text_line_space(label, LV_PART_MAIN);
    int32_t inset = m3_dp(d, 8);
    lv_point_t text_size;
    lv_text_get_size(&text_size, text, font, letter_space, line_space, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);

    int32_t available = lv_obj_get_content_width(state->root) - m3_dp(d, 4);
    if (state->cfg.dismissible) {
        available -= m3_dp(d, 40) + m3_dp(d, 4);
    }
    int32_t width = text_size.x + 2 * inset;
    int32_t limit = LV_MAX(m3_dp(d, 32), available * 2 / 5);
    if (available > 0 && width > limit) {
        width = limit;
    }

    int32_t label_width = width - 2 * inset;
    lv_text_get_size(&text_size, text, font, letter_space, line_space, label_width,
                     LV_TEXT_FLAG_NONE);
    lv_obj_set_width(label, label_width);
    lv_obj_set_size(state->action, width, LV_MAX(m3_dp(d, 40), text_size.y + m3_dp(d, 8)));
}

static void size_root(m3_tpl_snackbar_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const int32_t minimum = m3_dp(d, state->cfg.multiline ? 68 : 48);
    const int32_t clearance = m3_dp(d, 48) - m3_dp(d, 40);
    lv_obj_set_height(state->root, LV_MAX(minimum, lv_obj_get_height(state->row) + clearance));
}

static void on_row_resize(lv_event_t *event) {
    size_root(lv_event_get_user_data(event));
}

static void on_resize(lv_event_t *event) {
    m3_tpl_snackbar_state_t *state = lv_event_get_user_data(event);
    size_action(state);
    if (state->cfg.docked) {
        lv_obj_align(state->root, LV_ALIGN_BOTTOM_MID, 0, 0);
    }
}

static void wake_clock(m3_tpl_snackbar_state_t *state) {
    if (state->clock && !state->ticking) {
        state->last_tick = lv_tick_get();
        state->ticking = true;
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void apply_slide(m3_tpl_snackbar_state_t *state) {
    lv_obj_set_style_translate_y(state->root, (int32_t)lroundf(state->slide.position), 0);
    if (state->finished && !state->moving) {
        lv_obj_set_hidden(state->root, true);
    }
}

static void slide_to(m3_tpl_snackbar_state_t *state, float target) {
    m3_spring_target(&state->slide, target, state->ctx->motion, M3_DEFAULT_SPATIAL);
    state->moving = state->clock && state->ctx->motion != M3_REDUCED;
    if (state->moving) {
        wake_clock(state);
    } else {
        state->slide.position = target;
        state->slide.velocity = 0.0f;
    }
    apply_slide(state);
}

static void tick(lv_timer_t *timer) {
    m3_tpl_snackbar_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    if (state->moving) {
        float seconds = (float)LV_MIN(elapsed, 50U) / 1000.0f;
        (void)m3_spring_step(&state->slide, seconds);
        if (fabsf(state->slide.position - state->slide.target) < 0.1f &&
            fabsf(state->slide.velocity) < 1.0f) {
            state->slide.position = state->slide.target;
            state->slide.velocity = 0.0f;
            state->moving = false;
        }
        apply_slide(state);
    }

    bool reduced = state->ctx->motion == M3_REDUCED;
    if (state->action_ripple.active) {
        (void)m3_ripple_tick(&state->action_ripple, now, state->ctx->colors.inverse_primary,
                             reduced);
    }
    if (state->dismiss_ripple.active) {
        (void)m3_ripple_tick(&state->dismiss_ripple, now, state->ctx->colors.inverse_on_surface,
                             reduced);
    }
    if (!state->moving && !state->action_ripple.active && !state->dismiss_ripple.active) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void cancel_timeout(m3_tpl_snackbar_state_t *state) {
    if (state->timeout) {
        lv_timer_delete(state->timeout);
        state->timeout = NULL;
    }
}

static void finish(m3_tpl_snackbar_state_t *state, bool action) {
    if (state->finished) {
        return;
    }
    state->finished = true;
    cancel_timeout(state);
    uint32_t now = lv_tick_get();
    if (state->action_ripple.active && !state->action_ripple.lifting) {
        m3_ripple_release(&state->action_ripple, now);
    }
    if (state->dismiss_ripple.active && !state->dismiss_ripple.lifting) {
        m3_ripple_release(&state->dismiss_ripple, now);
    }
    slide_to(state, (float)m3_dp(state->ctx->density, 24));
    void (*callback)(void *) = action ? state->cfg.action : state->cfg.dismiss;
    if (callback) {
        callback(state->cfg.user);
    }
}

static void expire(lv_timer_t *timer) {
    m3_tpl_snackbar_state_t *state = lv_timer_get_user_data(timer);
    finish(state, false);
}

static void control_event(lv_event_t *event) {
    m3_tpl_snackbar_state_t *state = lv_event_get_user_data(event);
    lv_obj_t *control = lv_event_get_current_target(event);
    bool action = control == state->action;
    m3_ripple_t *ripple = action ? &state->action_ripple : &state->dismiss_ripple;
    lv_color_t ink =
        action ? state->ctx->colors.inverse_primary : state->ctx->colors.inverse_on_surface;
    lv_event_code_t code = lv_event_get_code(event);

    switch (code) {
    case LV_EVENT_PRESSED:
        if (!state->finished) {
            m3_ripple_press(ripple, lv_tick_get());
            wake_clock(state);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (ripple->active && !ripple->lifting) {
            m3_ripple_release(ripple, lv_tick_get());
            wake_clock(state);
        }
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        m3_focus_ring(control, state->ctx->density, ink, code == LV_EVENT_FOCUSED);
        break;
    case LV_EVENT_CLICKED:
        if (!lv_obj_is_hidden(control)) {
            finish(state, action);
        }
        break;
    default:
        break;
    }
}

static void on_delete(lv_event_t *event) {
    m3_tpl_snackbar_state_t *state = lv_event_get_user_data(event);
    lv_obj_remove_event_cb(state->root, on_resize);
    lv_obj_remove_event_cb(state->row, on_row_resize);
    lv_obj_remove_event_cb(state->action, control_event);
    lv_obj_remove_event_cb(state->dismiss, control_event);
    cancel_timeout(state);
    if (state->clock) {
        lv_timer_delete(state->clock);
    }
    *state = (m3_tpl_snackbar_state_t){0};
}

static lv_obj_t *make_control(m3_tpl_snackbar_state_t *state, m3_ripple_t *ripple) {
    lv_obj_t *control = m3_box(state->row);
    lv_obj_set_style_radius(control, m3_dp(state->ctx->density, 20), 0);
    lv_obj_set_style_clip_corner(control, true, 0);
    lv_obj_set_clickable(control, true);
    lv_obj_set_click_focusable(control, true);
    m3_ripple_init(ripple, control);
    lv_obj_add_event_cb(control, control_event, LV_EVENT_ALL, state);
    lv_group_t *group = lv_group_get_default();
    if (group) {
        lv_group_add_obj(group, control);
    }
    return control;
}

lv_obj_t *m3_tpl_snackbar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_snackbar_state_t *state, const m3_tpl_snackbar_cfg_t *cfg) {
    m3_density_t d = ctx->density;
    *state = (m3_tpl_snackbar_state_t){
        .ctx = ctx, .slide.position = (float)m3_dp(d, 24), .finished = true};
    lv_obj_t *root = state->root = m3_box(parent);
    lv_obj_set_width(root, lv_pct(100));
    lv_obj_set_clickable(root, false);
    lv_obj_set_click_focusable(root, false);
    lv_obj_set_overflow_visible(root, true);
    lv_obj_set_style_bg_color(root, ctx->colors.inverse_surface, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(root, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_left(root, m3_dp(d, 16), 0);
    lv_obj_set_style_max_width(root, m3_dp(d, 600), 0);
    m3_elevation_apply(root, d, ctx->colors.shadow, M3_ELEVATION_6, false);

    state->row = m3_box(root);
    lv_obj_set_size(state->row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_center(state->row);
    lv_obj_set_style_pad_column(state->row, m3_dp(d, 4), 0);
    lv_obj_set_flex_flow(state->row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START);

    state->message = lv_label_create(state->row);
    lv_obj_set_flex_grow(state->message, 1);
    lv_label_set_long_mode(state->message, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(state->message, ctx->colors.inverse_on_surface, 0);
    m3_type_apply(state->message, d, M3_BODY_MEDIUM, false);

    state->action = make_control(state, &state->action_ripple);
    state->action_label = lv_label_create(state->action);
    lv_obj_set_style_text_color(state->action_label, ctx->colors.inverse_primary, 0);
    lv_obj_set_style_text_align(state->action_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(state->action_label, LV_LABEL_LONG_WRAP);
    m3_type_apply(state->action_label, d, M3_LABEL_LARGE, false);
    lv_obj_center(state->action_label);

    state->dismiss = make_control(state, &state->dismiss_ripple);
    lv_obj_set_size(state->dismiss, m3_dp(d, 40), m3_dp(d, 40));
    state->icon = lv_image_create(state->dismiss);
    (void)m3_material_symbol_apply(state->icon, M3_MATERIAL_SYMBOL_CLOSE, d,
                                   ctx->colors.inverse_on_surface);
    lv_obj_center(state->icon);

    state->clock = lv_timer_create(tick, 16, state);
    if (state->clock) {
        lv_timer_pause(state->clock);
    }
    lv_obj_add_event_cb(root, on_resize, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->row, on_row_resize, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(root, on_delete, LV_EVENT_DELETE, state);
    m3_tpl_snackbar_sync(state, cfg);
    return root;
}

void m3_tpl_snackbar_sync(m3_tpl_snackbar_state_t *state, const m3_tpl_snackbar_cfg_t *cfg) {
    if (!state->root) {
        return;
    }
    bool presenting = state->finished;
    bool restart = presenting || state->cfg.timeout_ms != cfg->timeout_ms;
    bool was_docked = state->cfg.docked;
    bool has_action = cfg->action_label && cfg->action_label[0] != '\0';
    m3_density_t d = state->ctx->density;
    state->cfg = *cfg;
    if (was_docked != cfg->docked) {
        lv_obj_set_ignore_layout(state->root, cfg->docked);
        if (!cfg->docked) {
            lv_obj_set_align(state->root, LV_ALIGN_DEFAULT);
        }
    }
    lv_label_set_text(state->message, cfg->message ? cfg->message : "");
    lv_label_set_text(state->action_label, has_action ? cfg->action_label : "");
    lv_obj_set_hidden(state->action, !has_action);
    lv_obj_set_hidden(state->dismiss, !cfg->dismissible);
    lv_obj_set_style_pad_right(state->root, m3_dp(d, has_action || cfg->dismissible ? 8 : 16), 0);
    size_root(state);
    size_action(state);
    if (cfg->docked) {
        lv_obj_align(state->root, LV_ALIGN_BOTTOM_MID, 0, 0);
    }

    if (presenting) {
        state->finished = false;
        lv_obj_set_hidden(state->root, false);
        slide_to(state, 0.0f);
    }
    if (restart) {
        cancel_timeout(state);
        if (cfg->timeout_ms) {
            state->timeout = lv_timer_create(expire, cfg->timeout_ms, state);
            if (state->timeout) {
                lv_timer_set_repeat_count(state->timeout, 1);
            }
        }
    }
}

void m3_tpl_snackbar_destroy(m3_tpl_snackbar_state_t *state) {
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void free_demo(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_snackbar_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const m3_tpl_snackbar_cfg_t examples[] = {
        {.message = "Changes saved"},
        {.message = "Draft moved to trash", .action_label = "Undo", .dismissible = true},
        {.message = "You are offline.\nChanges will sync when you reconnect.",
         .action_label = "Retry",
         .multiline = true,
         .docked = true},
    };
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        m3_tpl_snackbar_state_t *state = lv_malloc(sizeof(*state));
        if (state) {
            lv_obj_t *root = m3_tpl_snackbar_create(stage, ctx, state, &examples[i]);
            lv_obj_add_event_cb(root, free_demo, LV_EVENT_DELETE, state);
        }
    }
}
