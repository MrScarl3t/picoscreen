#include "m3_tpl_scrim.h"

#include <math.h>

enum { SCRIM_FRAME_MS = 16 };

static void match_parent_bounds(m3_tpl_scrim_state_t *state) {
    lv_area_t outer;
    lv_area_t content;
    lv_obj_get_coords(state->parent, &outer);
    lv_obj_get_content_coords(state->parent, &content);

    /* LVGL positions children from the parent's content origin. */
    const lv_area_t bounds = {
        .x1 = outer.x1 - content.x1,
        .y1 = outer.y1 - content.y1,
        .x2 = outer.x2 - content.x1,
        .y2 = outer.y2 - content.y1,
    };
    if (state->bounds_valid && state->bounds.x1 == bounds.x1 && state->bounds.y1 == bounds.y1 &&
        state->bounds.x2 == bounds.x2 && state->bounds.y2 == bounds.y2) {
        return;
    }
    state->bounds = bounds;
    state->bounds_valid = true;
    lv_obj_set_size(state->root, lv_area_get_width(&bounds), lv_area_get_height(&bounds));
    lv_obj_set_pos(state->root, bounds.x1, bounds.y1);
}

static void parent_event(lv_event_t *event) {
    m3_tpl_scrim_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->parent) {
        return;
    }
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DELETE:
        state->parent = NULL;
        break;
    case LV_EVENT_SIZE_CHANGED:
    case LV_EVENT_STYLE_CHANGED:
    case LV_EVENT_LAYOUT_CHANGED:
        match_parent_bounds(state);
        break;
    default:
        break;
    }
}

static void stop_clock(m3_tpl_scrim_state_t *state) {
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
}

static void apply_alpha(m3_tpl_scrim_state_t *state) {
    const float alpha = fminf((float)LV_OPA_COVER, fmaxf(0.0f, state->alpha.position));
    lv_obj_set_style_bg_opa(state->root, (lv_opa_t)(alpha + 0.5f), LV_PART_MAIN);
}

static void finish_transition(m3_tpl_scrim_state_t *state) {
    stop_clock(state);
    state->alpha.position = state->alpha.target;
    state->alpha.velocity = 0.0f;
    apply_alpha(state);
    if (!state->cfg.visible) {
        lv_obj_set_clickable(state->root, false);
        lv_obj_set_hidden(state->root, true);
    }
}

static void clock_tick(lv_timer_t *timer) {
    m3_tpl_scrim_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;
    (void)m3_spring_step(&state->alpha, seconds);
    if (fabsf(state->alpha.position - state->alpha.target) < 0.5f &&
        fabsf(state->alpha.velocity) < 1.0f) {
        finish_transition(state);
        return;
    }
    apply_alpha(state);
}

static void scrim_event(lv_event_t *event) {
    m3_tpl_scrim_state_t *state = lv_event_get_user_data(event);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_CLICKED:
        if (state->cfg.visible && state->cfg.dismissible && state->cfg.dismiss != NULL) {
            state->cfg.dismiss(state->cfg.user);
        }
        break;
    case LV_EVENT_DELETE:
        stop_clock(state);
        if (state->parent != NULL) {
            lv_obj_remove_event_cb_with_user_data(state->parent, parent_event, state);
            state->parent = NULL;
        }
        state->root = NULL;
        break;
    default:
        break;
    }
}

lv_obj_t *m3_tpl_scrim_create(lv_obj_t *parent, const m3_context_t *ctx,
                              m3_tpl_scrim_state_t *state, const m3_tpl_scrim_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL) {
        return NULL;
    }
    const m3_tpl_scrim_cfg_t initial = *cfg;
    lv_obj_t *root = m3_box(parent);
    if (root == NULL) {
        return NULL;
    }
    *state = (m3_tpl_scrim_state_t){.root = root, .parent = parent, .ctx = ctx};

    lv_obj_set_floating(root, true);
    lv_obj_set_scrollable(root, false);
    lv_obj_set_scroll_chain_hor(root, false);
    lv_obj_set_scroll_chain_ver(root, false);
    lv_obj_set_clickable(root, false);
    lv_obj_set_click_focusable(root, false);
    lv_obj_set_hidden(root, true);
    lv_obj_set_align(root, LV_ALIGN_TOP_LEFT);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_add_event_cb(root, scrim_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(parent, parent_event, LV_EVENT_ALL, state);
    match_parent_bounds(state);
    m3_tpl_scrim_sync(state, &initial);
    return root;
}

void m3_tpl_scrim_sync(m3_tpl_scrim_state_t *state, const m3_tpl_scrim_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }
    state->cfg = *cfg;
    lv_obj_set_style_bg_color(state->root, state->ctx->colors.scrim, LV_PART_MAIN);
    if (state->cfg.visible) {
        lv_obj_move_to_index(state->root, -1);
        lv_obj_set_clickable(state->root, true);
        lv_obj_set_hidden(state->root, false);
    }

    const float target = state->cfg.visible ? 0.32f * (float)LV_OPA_COVER : 0.0f;
    if (state->alpha.target != target) {
        m3_spring_target(&state->alpha, target, state->ctx->motion, M3_FAST_EFFECTS);
    }
    if (state->ctx->motion == M3_REDUCED ||
        (state->alpha.position == target && state->alpha.velocity == 0.0f)) {
        finish_transition(state);
        return;
    }
    if (state->clock == NULL) {
        state->last_tick = lv_tick_get();
        state->clock = lv_timer_create(clock_tick, SCRIM_FRAME_MS, state);
        if (state->clock == NULL) {
            finish_transition(state);
        }
    }
}

void m3_tpl_scrim_destroy(m3_tpl_scrim_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

typedef struct {
    m3_tpl_scrim_state_t scrim;
    m3_context_t context;
} scrim_preview_t;

static void dismiss_preview(void *user) {
    m3_tpl_scrim_state_t *state = user;
    m3_tpl_scrim_cfg_t cfg = state->cfg;
    cfg.visible = false;
    m3_tpl_scrim_sync(state, &cfg);
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void make_preview(lv_obj_t *stage, const m3_context_t *ctx, const char *caption,
                         lv_color_t backdrop, lv_color_t ink, bool dismissible,
                         m3_motion_t motion) {
    scrim_preview_t *preview = lv_malloc(sizeof(*preview));
    if (preview == NULL) {
        return;
    }
    preview->context = *ctx;
    preview->context.motion = motion;

    lv_obj_t *panel = m3_box(stage);
    if (panel == NULL) {
        lv_free(preview);
        return;
    }
    lv_obj_set_size(panel, lv_pct(100), m3_dp(ctx->density, 88));
    lv_obj_set_style_bg_color(panel, backdrop, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_t *label = lv_label_create(panel);
    lv_label_set_text(label, caption);
    m3_type_apply(label, ctx->density, M3_TITLE_MEDIUM, false);
    lv_obj_set_style_text_color(label, ink, LV_PART_MAIN);
    lv_obj_center(label);

    const m3_tpl_scrim_cfg_t cfg = {
        .visible = true,
        .dismissible = dismissible,
        .dismiss = dismiss_preview,
        .user = &preview->scrim,
    };
    lv_obj_t *root = m3_tpl_scrim_create(panel, &preview->context, &preview->scrim, &cfg);
    if (root == NULL) {
        lv_obj_delete(panel);
        lv_free(preview);
        return;
    }
    lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, preview);
}

void m3_tpl_scrim_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    make_preview(stage, ctx, "Tap to dismiss", ctx->colors.primary_container,
                 ctx->colors.on_primary_container, true, ctx->motion);
    make_preview(stage, ctx, "Dismissal disabled", ctx->colors.secondary_container,
                 ctx->colors.on_secondary_container, false, ctx->motion);
    make_preview(stage, ctx, "Tap for instant dismissal", ctx->colors.tertiary_container,
                 ctx->colors.on_tertiary_container, true, M3_REDUCED);
}
