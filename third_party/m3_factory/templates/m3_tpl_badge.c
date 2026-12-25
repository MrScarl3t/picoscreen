#include "m3_tpl_badge.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void badge_stop_clock(m3_tpl_badge_state_t *state) {
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
}

static void badge_finish_effect(m3_tpl_badge_state_t *state) {
    badge_stop_clock(state);
    lv_obj_set_style_opa(state->root, LV_OPA_COVER, LV_PART_MAIN);
}

static void badge_set_effect_opacity(m3_tpl_badge_state_t *state) {
    const float position = fminf(1.0f, fmaxf(0.0f, state->effect.position));
    lv_obj_set_style_opa(state->root, (lv_opa_t)(position * (float)LV_OPA_COVER), LV_PART_MAIN);
}

static void badge_tick(lv_timer_t *timer) {
    m3_tpl_badge_state_t *state = lv_timer_get_user_data(timer);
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

static void badge_start_effect(m3_tpl_badge_state_t *state) {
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

static void badge_deleted(lv_event_t *event) {
    m3_tpl_badge_state_t *state = lv_event_get_user_data(event);
    badge_stop_clock(state);
    state->root = NULL;
    state->label = NULL;
    state->ctx = NULL;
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

static void badge_update_label(m3_tpl_badge_state_t *state, bool dot) {
    if (dot) {
        if (state->label != NULL) {
            lv_obj_delete(state->label);
            state->label = NULL;
        }
        return;
    }

    if (state->label == NULL) {
        state->label = lv_label_create(state->root);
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

static void badge_measure(const m3_tpl_badge_state_t *state, bool dot, int32_t *width,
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

static void badge_place(const m3_tpl_badge_state_t *state, bool dot, int32_t width, int32_t height,
                        bool was_anchored) {
    lv_obj_t *root = state->root;
    lv_obj_set_ignore_layout(root, state->cfg.anchored);
    if (!state->cfg.anchored) {
        if (was_anchored) {
            lv_obj_align(root, LV_ALIGN_DEFAULT, 0, 0);
        }
        return;
    }

    lv_obj_t *anchor = lv_obj_get_parent(root);
    const m3_density_t d = state->ctx->density;
    const int32_t shift = width - m3_dp(d, dot ? 2 : 6);
    const int32_t y = m3_dp(d, dot ? 2 : 4) - height;
    const int32_t extent = width > height ? width : height;
    lv_obj_set_overflow_visible(anchor, true);
    lv_obj_set_ext_draw_size(anchor, extent);
    lv_obj_refresh_ext_draw_size(anchor);
    if (state->cfg.rtl) {
        lv_obj_align(root, LV_ALIGN_TOP_LEFT, -shift, y);
    } else {
        lv_obj_align(root, LV_ALIGN_TOP_RIGHT, shift, y);
    }
}

lv_obj_t *m3_tpl_badge_create(lv_obj_t *parent, const m3_context_t *ctx,
                              m3_tpl_badge_state_t *state, const m3_tpl_badge_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL) {
        return NULL;
    }

    const m3_tpl_badge_cfg_t initial = *cfg;
    *state = (m3_tpl_badge_state_t){.ctx = ctx, .cfg = initial};
    state->root = m3_box(parent);
    if (state->root == NULL) {
        state->ctx = NULL;
        return NULL;
    }

    lv_obj_set_clickable(state->root, false);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(state->root, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_all(state->root, 0, LV_PART_MAIN);
    lv_obj_add_event_cb(state->root, badge_deleted, LV_EVENT_DELETE, state);
    m3_tpl_badge_sync(state, &initial);
    return state->root;
}

void m3_tpl_badge_sync(m3_tpl_badge_state_t *state, const m3_tpl_badge_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }

    const bool dot = cfg->variant == M3_BADGE_DOT;
    const bool was_anchored = state->cfg.anchored;
    const bool count_changed =
        !dot && cfg->count != state->cfg.count && (cfg->count <= 99 || state->cfg.count <= 99);
    const bool appearance_changed = cfg->variant != state->cfg.variant || count_changed;
    state->cfg = *cfg;

    lv_obj_set_style_bg_color(state->root, state->ctx->colors.error, LV_PART_MAIN);
    badge_update_label(state, dot);
    int32_t width;
    int32_t height;
    badge_measure(state, dot, &width, &height);
    lv_obj_set_size(state->root, width, height);
    badge_place(state, dot, width, height, was_anchored);

    if (appearance_changed) {
        badge_start_effect(state);
    } else if (state->ctx->motion == M3_REDUCED || state->clock == NULL) {
        badge_finish_effect(state);
    }
}

void m3_tpl_badge_destroy(m3_tpl_badge_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void badge_demo_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void badge_demo_example(lv_obj_t *row, const m3_context_t *ctx, const char *caption,
                               const char *symbol, const m3_tpl_badge_cfg_t *cfg) {
    const m3_density_t d = ctx->density;
    lv_obj_t *example = m3_box(row);
    lv_obj_set_size(example, m3_dp(d, 108), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(example, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(example, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(example, m3_dp(d, 16), LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(example, m3_dp(d, 8), LV_PART_MAIN);
    lv_obj_set_style_pad_row(example, m3_dp(d, 8), LV_PART_MAIN);

    lv_obj_t *anchor = m3_box(example);
    lv_obj_set_size(anchor, m3_dp(d, 48), m3_dp(d, 48));
    lv_obj_set_style_bg_color(anchor, ctx->colors.secondary_container, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(anchor, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(anchor, m3_dp(d, 16), LV_PART_MAIN);
    lv_obj_t *icon = lv_label_create(anchor);
    lv_label_set_text(icon, symbol);
    m3_type_apply(icon, d, M3_TITLE_MEDIUM, false);
    lv_obj_set_style_text_color(icon, ctx->colors.on_secondary_container, LV_PART_MAIN);
    lv_obj_center(icon);

    lv_obj_t *label = lv_label_create(example);
    lv_label_set_text(label, caption);
    m3_type_apply(label, d, M3_LABEL_MEDIUM, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface, LV_PART_MAIN);

    m3_tpl_badge_state_t *state = lv_malloc(sizeof(*state));
    if (state != NULL) {
        lv_obj_t *badge = m3_tpl_badge_create(anchor, ctx, state, cfg);
        if (badge != NULL) {
            lv_obj_add_event_cb(badge, badge_demo_deleted, LV_EVENT_DELETE, state);
        } else {
            lv_free(state);
        }
    }
}

void m3_tpl_badge_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const struct {
        const char *caption;
        const char *symbol;
        m3_tpl_badge_cfg_t cfg;
    } examples[] = {
        {"Dot", LV_SYMBOL_BELL, {.variant = M3_BADGE_DOT, .anchored = true}},
        {"Count", LV_SYMBOL_ENVELOPE, {.variant = M3_BADGE_COUNT, .count = 7, .anchored = true}},
        {"Overflow", LV_SYMBOL_LIST, {.variant = M3_BADGE_COUNT, .count = 100, .anchored = true}},
        {"RTL",
         LV_SYMBOL_LIST,
         {.variant = M3_BADGE_COUNT, .count = 100, .anchored = true, .rtl = true}},
    };

    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); i += 2) {
        lv_obj_t *row = m3_box(stage);
        lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        badge_demo_example(row, ctx, examples[i].caption, examples[i].symbol, &examples[i].cfg);
        badge_demo_example(row, ctx, examples[i + 1].caption, examples[i + 1].symbol,
                           &examples[i + 1].cfg);
    }
}
