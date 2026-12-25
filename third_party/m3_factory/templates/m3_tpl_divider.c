#include "m3_tpl_divider.h"

/* M3_POLICY: hairline */

static void divider_deleted(lv_event_t *event) {
    m3_tpl_divider_state_t *state = lv_event_get_user_data(event);
    state->root = NULL;
    state->line = NULL;
    state->ctx = NULL;
}

static lv_obj_t *decorative_box(lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_overflow_visible(obj, false);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    return obj;
}

lv_obj_t *m3_tpl_divider_create(lv_obj_t *parent, const m3_context_t *ctx,
                                m3_tpl_divider_state_t *state, const m3_tpl_divider_cfg_t *cfg) {
    state->ctx = ctx;
    state->root = decorative_box(parent);
    state->line = decorative_box(state->root);
    lv_obj_set_align(state->line, LV_ALIGN_TOP_LEFT);
    lv_obj_set_style_bg_opa(state->line, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(state->root, divider_deleted, LV_EVENT_DELETE, state);
    m3_tpl_divider_sync(state, cfg);
    return state->root;
}

void m3_tpl_divider_sync(m3_tpl_divider_state_t *state, const m3_tpl_divider_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }

    state->cfg = *cfg;
    const m3_density_t density = state->ctx->density;
    const int32_t thickness = m3_dp(density, 1);
    const int32_t inset = cfg->inset_dp > 0.0f ? m3_dp(density, cfg->inset_dp) : 0;
    const bool rtl = lv_obj_get_style_base_dir(state->root, LV_PART_MAIN) == LV_BASE_DIR_RTL;
    const int32_t horizontal_inset = cfg->vertical ? 0 : inset;

    lv_obj_set_style_pad_left(state->root, rtl ? 0 : horizontal_inset, 0);
    lv_obj_set_style_pad_right(state->root, rtl ? horizontal_inset : 0, 0);
    lv_obj_set_style_pad_top(state->root, cfg->vertical ? inset : 0, 0);

    const int32_t width = cfg->vertical ? thickness : lv_pct(100);
    const int32_t height = cfg->vertical ? lv_pct(100) : thickness;
    lv_obj_set_size(state->root, width, height);
    lv_obj_set_size(state->line, width, height);
    lv_obj_set_style_bg_color(state->line, state->ctx->colors.outline_variant, 0);
    lv_obj_set_hidden(state->line, thickness <= 0);
}

void m3_tpl_divider_destroy(m3_tpl_divider_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void demo_divider_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static lv_obj_t *demo_divider(lv_obj_t *parent, const m3_context_t *ctx, bool vertical,
                              float inset_dp) {
    m3_tpl_divider_state_t *state = lv_malloc(sizeof(*state));
    if (state == NULL) {
        return NULL;
    }

    const m3_tpl_divider_cfg_t cfg = {.vertical = vertical, .inset_dp = inset_dp};
    lv_obj_t *root = m3_tpl_divider_create(parent, ctx, state, &cfg);
    lv_obj_add_event_cb(root, demo_divider_deleted, LV_EVENT_DELETE, state);
    return root;
}

static void demo_label(lv_obj_t *parent, const m3_context_t *ctx, const char *text) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    m3_type_apply(label, ctx->density, M3_LABEL_MEDIUM, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface_variant, 0);
}

void m3_tpl_divider_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    demo_label(stage, ctx, "Horizontal full bleed");
    demo_divider(stage, ctx, false, 0);
    demo_label(stage, ctx, "Horizontal inset");
    demo_divider(stage, ctx, false, 16);

    demo_label(stage, ctx, "Vertical full bleed and inset");
    lv_obj_t *row = decorative_box(stage);
    lv_obj_set_size(row, lv_pct(100), m3_dp(ctx->density, 56));
    lv_obj_t *full = demo_divider(row, ctx, true, 0);
    lv_obj_t *inset = demo_divider(row, ctx, true, 16);
    if (full != NULL) {
        lv_obj_align(full, LV_ALIGN_LEFT_MID, m3_dp(ctx->density, 24), 0);
    }
    if (inset != NULL) {
        lv_obj_align(inset, LV_ALIGN_LEFT_MID, m3_dp(ctx->density, 64), 0);
    }
}
