#include "m3_tpl_drag_handle.h"

static void handle_deleted(lv_event_t *event) {
    m3_tpl_drag_handle_state_t *state = lv_event_get_user_data(event);
    *state = (m3_tpl_drag_handle_state_t){0};
}

static int32_t pointer_position(const m3_tpl_drag_handle_state_t *state, lv_indev_t *pointer) {
    lv_point_t point;
    lv_indev_get_point(pointer, &point);
    return state->cfg.horizontal_drag ? point.x : point.y;
}

static void handle_pointer(lv_event_t *event) {
    m3_tpl_drag_handle_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_INDEV_RESET) {
        if (state->pointer == lv_event_get_param(event)) {
            state->pointer = NULL;
        }
        return;
    }
    if (state->cfg.drag == NULL || (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING &&
                                    code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST)) {
        return;
    }

    lv_indev_t *pointer = lv_indev_active();
    if (pointer == NULL || lv_indev_get_type(pointer) != LV_INDEV_TYPE_POINTER) {
        return;
    }
    if (code == LV_EVENT_PRESSED && state->pointer == NULL) {
        state->pointer = pointer;
        state->last_position = pointer_position(state, pointer);
        return;
    }
    if (state->pointer != pointer || code == LV_EVENT_PRESSED) {
        return;
    }

    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        state->pointer = NULL;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        return;
    }
    const int32_t position = pointer_position(state, pointer);
    const int32_t delta = position - state->last_position;
    state->last_position = position;
    if (delta != 0) {
        state->cfg.drag(state->cfg.user, delta);
    }
}

lv_obj_t *m3_tpl_drag_handle_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_drag_handle_state_t *state,
                                    const m3_tpl_drag_handle_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL)
        return NULL;
    *state = (m3_tpl_drag_handle_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    state->grip = m3_box(state->root);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_click_focusable(state->grip, false);
    lv_obj_set_align(state->grip, LV_ALIGN_TOP_LEFT);
    lv_obj_set_style_bg_opa(state->grip, LV_OPA_40, 0);
    lv_obj_add_event_cb(state->root, handle_deleted, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(state->root, handle_pointer, LV_EVENT_ALL, state);
    m3_tpl_drag_handle_sync(state, cfg);
    return state->root;
}

void m3_tpl_drag_handle_sync(m3_tpl_drag_handle_state_t *state,
                             const m3_tpl_drag_handle_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }
    if (state->cfg.horizontal_drag != cfg->horizontal_drag || state->cfg.drag != cfg->drag ||
        state->cfg.user != cfg->user) {
        state->pointer = NULL;
    }
    state->cfg = *cfg;

    const bool interactive = cfg->drag != NULL;
    const m3_density_t density = state->ctx->density;
    const int32_t long_target = m3_dp(density, 64);
    const int32_t short_target = m3_dp(density, 48);
    const int32_t grip_length = m3_dp(density, 32);
    const int32_t grip_thickness = m3_dp(density, 4);
    const int32_t target_width = cfg->horizontal_drag ? short_target : long_target;
    const int32_t target_height = cfg->horizontal_drag ? long_target : short_target;
    const int32_t grip_width = cfg->horizontal_drag ? grip_thickness : grip_length;
    const int32_t grip_height = cfg->horizontal_drag ? grip_length : grip_thickness;
    lv_obj_set_size(state->root, target_width, target_height);
    lv_obj_set_size(state->grip, grip_width, grip_height);
    /* Split the scaled gap, leaving any odd pixel on the right or bottom. */
    const int32_t grip_x = (target_width - grip_width) / 2;
    const int32_t grip_y = (target_height - grip_height) / 2;
    lv_obj_set_pos(state->grip, grip_x, grip_y);
    lv_obj_set_style_radius(state->grip, m3_dp(density, 2), 0);
    lv_obj_set_style_bg_color(state->grip, state->ctx->colors.on_surface_variant, 0);
    lv_obj_set_clickable(state->root, interactive);
    lv_obj_set_press_lock(state->root, interactive);
    lv_obj_set_scroll_chain_hor(state->root, !interactive || !cfg->horizontal_drag);
    lv_obj_set_scroll_chain_ver(state->root, !interactive || cfg->horizontal_drag);
}

void m3_tpl_drag_handle_destroy(m3_tpl_drag_handle_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

typedef struct {
    m3_tpl_drag_handle_state_t handle;
    int32_t offset;
    int32_t limit;
} drag_handle_preview_t;

static void preview_drag(void *user, int32_t delta) {
    drag_handle_preview_t *preview = user;
    const int32_t position = preview->offset + delta;
    const int32_t limit = preview->limit;
    preview->offset = position < -limit ? -limit : (position > limit ? limit : position);
    if (preview->handle.cfg.horizontal_drag) {
        lv_obj_set_x(preview->handle.root, preview->offset);
    } else {
        lv_obj_set_y(preview->handle.root, preview->offset);
    }
}

static void preview_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void preview_handle(lv_obj_t *stage, const m3_context_t *ctx, bool horizontal_drag,
                           const char *caption) {
    lv_obj_t *label = lv_label_create(stage);
    lv_label_set_text(label, caption);
    m3_type_apply(label, ctx->density, M3_LABEL_MEDIUM, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface_variant, 0);

    lv_obj_t *panel = m3_box(stage);
    lv_obj_set_size(panel, lv_pct(100), m3_dp(ctx->density, 88));
    lv_obj_set_style_radius(panel, m3_dp(ctx->density, 16), 0);
    lv_obj_set_style_bg_color(panel, ctx->colors.surface_container_high, 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);

    drag_handle_preview_t *preview = lv_malloc(sizeof(*preview));
    if (preview == NULL) {
        return;
    }
    *preview = (drag_handle_preview_t){.limit = m3_dp(ctx->density, 16)};
    const m3_tpl_drag_handle_cfg_t cfg = {
        .horizontal_drag = horizontal_drag,
        .drag = preview_drag,
        .user = preview,
    };
    lv_obj_t *root = m3_tpl_drag_handle_create(panel, ctx, &preview->handle, &cfg);
    lv_obj_center(root);
    lv_obj_add_event_cb(root, preview_deleted, LV_EVENT_DELETE, preview);
}

void m3_tpl_drag_handle_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    preview_handle(stage, ctx, false, "Sheet grip");
    preview_handle(stage, ctx, true, "Pane grip");
}
