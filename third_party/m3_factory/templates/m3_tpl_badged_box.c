#include "m3_tpl_badged_box.h"

#include <math.h>
#include <stdio.h>

static void badge_stop_clock(m3_tpl_badged_box_state_t *state) {
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
}

static void badge_finish_effect(m3_tpl_badged_box_state_t *state) {
    badge_stop_clock(state);
    lv_obj_set_style_opa(state->badge, LV_OPA_COVER, LV_PART_MAIN);
}

static void badge_set_effect_opacity(m3_tpl_badged_box_state_t *state) {
    const float position = fminf(1.0f, fmaxf(0.0f, state->effect.position));
    lv_obj_set_style_opa(state->badge, (lv_opa_t)(position * (float)LV_OPA_COVER), LV_PART_MAIN);
}

static void badge_tick(lv_timer_t *timer) {
    m3_tpl_badged_box_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;
    m3_spring_step(&state->effect, seconds);
    if (fabsf(state->effect.position - 1.0f) < 0.005f && fabsf(state->effect.velocity) < 0.01f) {
        badge_finish_effect(state);
        return;
    }
    badge_set_effect_opacity(state);
}

static void badge_start_effect(m3_tpl_badged_box_state_t *state) {
    if (state->ctx->motion == M3_REDUCED) {
        badge_finish_effect(state);
        return;
    }

    state->effect = (m3_spring_t){.position = 0.65f};
    m3_spring_target(&state->effect, 1.0f, state->ctx->motion, M3_FAST_EFFECTS);
    state->last_tick = lv_tick_get();
    if (state->clock == NULL) {
        state->clock = lv_timer_create(badge_tick, 16, state);
    }
    if (state->clock != NULL) {
        badge_set_effect_opacity(state);
    } else {
        badge_finish_effect(state);
    }
}

static void badge_set_count(lv_obj_t *label, uint32_t count) {
    if (count > 99) {
        lv_label_set_text(label, "99+");
        return;
    }

    char text[sizeof("4294967295")];
    (void)snprintf(text, sizeof(text), "%lu", (unsigned long)count);
    lv_label_set_text(label, text);
}

static void badge_update_label(m3_tpl_badged_box_state_t *state, bool dot) {
    if (dot) {
        if (state->label != NULL) {
            lv_obj_delete(state->label);
            state->label = NULL;
        }
        return;
    }

    if (state->label == NULL) {
        state->label = lv_label_create(state->badge);
        if (state->label == NULL) {
            return;
        }
        lv_obj_set_clickable(state->label, false);
        lv_obj_set_click_focusable(state->label, false);
        lv_obj_set_style_base_dir(state->label, LV_BASE_DIR_LTR, LV_PART_MAIN);
        lv_obj_center(state->label);
    }

    m3_type_apply(state->label, state->ctx->density, M3_LABEL_SMALL, false);
    lv_obj_set_style_text_color(state->label, state->ctx->colors.on_error, LV_PART_MAIN);
    badge_set_count(state->label, state->cfg.count);
}

static void badge_measure(const m3_tpl_badged_box_state_t *state, bool dot, int32_t *width,
                          int32_t *height) {
    const m3_density_t d = state->ctx->density;
    const int32_t minimum = m3_dp(d, dot ? 6 : 16);
    *width = minimum;
    *height = minimum;
    if (state->label == NULL) {
        return;
    }

    const lv_obj_t *label = state->label;
    const char *text = lv_label_get_text(label);
    const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    const int32_t spacing = lv_obj_get_style_text_letter_space(label, LV_PART_MAIN);
    int32_t text_width = 0;
    for (const char *badge_char = text; *badge_char != '\0'; ++badge_char) {
        text_width += lv_font_get_glyph_width(font, (uint8_t)badge_char[0], (uint8_t)badge_char[1]);
        if (badge_char[1] != '\0') {
            text_width += spacing;
        }
    }
    const int32_t padded_width = text_width + 2 * m3_dp(d, 4);
    if (padded_width > *width) {
        *width = padded_width;
    }
    const int32_t line_height = lv_font_get_line_height(font);
    if (line_height > *height) {
        *height = line_height;
    }
}

/* Keep the same top-trailing overlap as the anchored badge template. */
static void badge_place(const m3_tpl_badged_box_state_t *state, bool dot, int32_t width,
                        int32_t height) {
    const m3_density_t d = state->ctx->density;
    const int32_t shift = width - m3_dp(d, dot ? 2 : 6);
    const int32_t y = m3_dp(d, dot ? 2 : 4) - height;
    const int32_t extent = width > height ? width : height;
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_ext_draw_size(state->root, extent);
    lv_obj_refresh_ext_draw_size(state->root);
    if (state->cfg.rtl) {
        lv_obj_align(state->badge, LV_ALIGN_TOP_LEFT, -shift, y);
    } else {
        lv_obj_align(state->badge, LV_ALIGN_TOP_RIGHT, shift, y);
    }
}

static void wrapper_deleted(lv_event_t *event) {
    m3_tpl_badged_box_state_t *state = lv_event_get_user_data(event);
    badge_stop_clock(state);
    state->badge = NULL;
    state->label = NULL;
    state->root = NULL;
    state->content = NULL;
    state->ctx = NULL;
}

static void size_wrapper(m3_tpl_badged_box_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const int32_t width_dp = state->cfg.width_dp > 0 ? state->cfg.width_dp : 48;
    const int32_t height_dp = state->cfg.height_dp > 0 ? state->cfg.height_dp : 48;
    lv_obj_set_size(state->root, m3_dp(d, (float)width_dp), m3_dp(d, (float)height_dp));
}

lv_obj_t *m3_tpl_badged_box_create(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_tpl_badged_box_state_t *state,
                                   const m3_tpl_badged_box_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL || state->root != NULL) {
        return NULL;
    }

    const m3_tpl_badged_box_cfg_t initial = *cfg;
    *state = (m3_tpl_badged_box_state_t){.ctx = ctx, .cfg = initial};
    state->root = m3_box(parent);
    if (state->root == NULL) {
        state->ctx = NULL;
        return NULL;
    }

    lv_obj_add_event_cb(state->root, wrapper_deleted, LV_EVENT_DELETE, state);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_style_pad_all(state->root, 0, LV_PART_MAIN);
    lv_obj_set_overflow_visible(state->root, true);

    state->content = m3_box(state->root);
    if (state->content == NULL) {
        m3_tpl_badged_box_destroy(state);
        return NULL;
    }
    lv_obj_set_size(state->content, lv_pct(100), lv_pct(100));
    lv_obj_set_click_focusable(state->content, false);

    state->badge = m3_box(state->root);
    if (state->badge == NULL) {
        m3_tpl_badged_box_destroy(state);
        return NULL;
    }
    lv_obj_set_clickable(state->badge, false);
    lv_obj_set_click_focusable(state->badge, false);
    lv_obj_set_scrollable(state->badge, false);
    lv_obj_set_ignore_layout(state->badge, true);
    lv_obj_set_style_bg_opa(state->badge, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(state->badge, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_all(state->badge, 0, LV_PART_MAIN);
    m3_tpl_badged_box_sync(state, &initial);
    return state->root;
}

void m3_tpl_badged_box_sync(m3_tpl_badged_box_state_t *state, const m3_tpl_badged_box_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }

    const bool dot = cfg->variant == M3_BADGED_BOX_DOT;
    const bool count_changed =
        !dot && cfg->count != state->cfg.count && (cfg->count <= 99 || state->cfg.count <= 99);
    const bool appearance_changed =
        cfg->variant != state->cfg.variant || count_changed || (state->cfg.hidden && !cfg->hidden);
    state->cfg = *cfg;
    size_wrapper(state);

    lv_obj_set_style_bg_color(state->badge, state->ctx->colors.error, LV_PART_MAIN);
    badge_update_label(state, dot);
    int32_t width;
    int32_t height;
    badge_measure(state, dot, &width, &height);
    lv_obj_set_size(state->badge, width, height);
    badge_place(state, dot, width, height);
    lv_obj_set_hidden(state->badge, state->cfg.hidden);

    if (state->cfg.hidden || state->ctx->motion == M3_REDUCED) {
        badge_finish_effect(state);
    } else if (appearance_changed) {
        badge_start_effect(state);
    } else if (state->clock == NULL) {
        badge_finish_effect(state);
    }
}

void m3_tpl_badged_box_destroy(m3_tpl_badged_box_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

typedef struct {
    const char *caption;
    const char *target_text;
    m3_tpl_badged_box_cfg_t cfg;
    bool filled;
    bool dismissible;
} badged_box_example_t;

static void demo_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_toggle_badge(lv_event_t *event) {
    m3_tpl_badged_box_state_t *state = lv_event_get_user_data(event);
    m3_tpl_badged_box_cfg_t cfg = state->cfg;
    cfg.hidden = !cfg.hidden;
    m3_tpl_badged_box_sync(state, &cfg);
}

static void demo_make_action(m3_tpl_badged_box_state_t *state, lv_obj_t *caption) {
    lv_obj_t *action = state->content;
    lv_obj_set_clickable(action, true);
    lv_obj_set_click_focusable(action, true);
    lv_obj_add_event_cb(action, demo_toggle_badge, LV_EVENT_CLICKED, state);

    const m3_context_t *ctx = state->ctx;
    lv_obj_set_style_bg_color(action, ctx->colors.secondary_container, LV_STATE_PRESSED);
    lv_obj_set_style_outline_opa(action, LV_OPA_COVER, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(action, m3_dp(ctx->density, 2), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_color(action, ctx->colors.primary, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_pad(action, m3_dp(ctx->density, 2), LV_STATE_FOCUS_KEY);
    lv_label_set_long_mode(caption, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(caption, lv_pct(100));
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
}

static void demo_example(lv_obj_t *row, const m3_context_t *ctx,
                         const badged_box_example_t *example) {
    const m3_density_t d = ctx->density;
    lv_obj_t *column = m3_box(row);
    lv_obj_set_size(column, m3_dp(d, 144), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(column, m3_dp(d, 24), LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(column, m3_dp(d, 12), LV_PART_MAIN);
    lv_obj_set_style_pad_row(column, m3_dp(d, 8), LV_PART_MAIN);

    m3_tpl_badged_box_state_t *state = lv_malloc(sizeof(*state));
    if (state == NULL) {
        return;
    }
    *state = (m3_tpl_badged_box_state_t){0};
    lv_obj_t *root = m3_tpl_badged_box_create(column, ctx, state, &example->cfg);
    if (root == NULL) {
        lv_free(state);
        return;
    }
    lv_obj_add_event_cb(root, demo_deleted, LV_EVENT_DELETE, state);

    const lv_color_t fill =
        example->filled ? ctx->colors.primary_container : ctx->colors.secondary_container;
    const lv_color_t ink =
        example->filled ? ctx->colors.on_primary_container : ctx->colors.on_secondary_container;
    lv_obj_set_style_bg_color(state->content, fill, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->content, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(state->content, m3_dp(d, example->filled ? 20 : 12), LV_PART_MAIN);

    lv_obj_t *target = lv_label_create(state->content);
    lv_label_set_text(target, example->target_text);
    m3_type_apply(target, d, M3_LABEL_LARGE, false);
    lv_obj_set_style_text_color(target, ink, LV_PART_MAIN);
    lv_obj_center(target);

    lv_obj_t *caption = lv_label_create(column);
    lv_label_set_text(caption, example->caption);
    m3_type_apply(caption, d, M3_LABEL_MEDIUM, false);
    lv_obj_set_style_text_color(caption, ctx->colors.on_surface, LV_PART_MAIN);
    if (example->dismissible) {
        demo_make_action(state, caption);
    }
}

void m3_tpl_badged_box_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const badged_box_example_t examples[] = {
        {"Notifications", LV_SYMBOL_BELL, {.variant = M3_BADGED_BOX_DOT}, false, false},
        {"Tap to toggle",
         "Inbox",
         {.width_dp = 112, .height_dp = 40, .variant = M3_BADGED_BOX_COUNT, .count = 7},
         true,
         true},
        {"Updates (RTL)",
         LV_SYMBOL_LIST,
         {.width_dp = 72,
          .height_dp = 32,
          .variant = M3_BADGED_BOX_COUNT,
          .count = 120,
          .rtl = true},
         true,
         false},
    };

    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        demo_example(row, ctx, &examples[i]);
    }
}
