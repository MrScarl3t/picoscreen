#include "m3_tpl_surface.h"

static lv_color_t surface_fill(const m3_colors_t *colors, m3_surface_tone_t tone) {
    switch (tone) {
    case M3_SURFACE_CONTAINER_LOWEST:
        return colors->surface_container_lowest;
    case M3_SURFACE_CONTAINER_LOW:
        return colors->surface_container_low;
    case M3_SURFACE_CONTAINER:
        return colors->surface_container;
    case M3_SURFACE_CONTAINER_HIGH:
        return colors->surface_container_high;
    case M3_SURFACE_CONTAINER_HIGHEST:
        return colors->surface_container_highest;
    case M3_SURFACE_BASE:
    default:
        return colors->surface;
    }
}

static void surface_apply_elevation(const m3_tpl_surface_state_t *state) {
    static const struct {
        float width_dp;
        float offset_dp;
    } shadows[] = {
        {0, 0}, {4, 1}, {8, 2}, {12, 3}, {16, 4}, {20, 6},
    };
    int32_t elevation = state->cfg.elevation;
    if (elevation < 0) {
        elevation = 0;
    } else if (elevation > 5) {
        elevation = 5;
    }
    lv_obj_t *root = state->root;
    m3_density_t density = state->ctx->density;
    lv_obj_set_style_shadow_color(root, state->ctx->colors.shadow, 0);
    lv_obj_set_style_shadow_width(root, m3_dp(density, shadows[elevation].width_dp), 0);
    lv_obj_set_style_shadow_offset_y(root, m3_dp(density, shadows[elevation].offset_dp), 0);
    lv_obj_set_style_shadow_opa(root, elevation == 0 ? LV_OPA_TRANSP : LV_OPA_30, 0);
}

static void surface_apply_container(const m3_tpl_surface_state_t *state) {
    lv_obj_t *root = state->root;
    m3_density_t density = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    const m3_tpl_surface_cfg_t *cfg = &state->cfg;
    float radius = cfg->radius_dp > 0 ? (float)cfg->radius_dp : 0.0f;
    float padding = cfg->padding_dp > 0 ? (float)cfg->padding_dp : 0.0f;

    lv_obj_set_style_radius(root, m3_dp(density, radius), 0);
    lv_obj_set_style_pad_all(root, m3_dp(density, padding), 0);
    lv_obj_set_style_bg_color(root, surface_fill(colors, cfg->tone), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(root, colors->on_surface, 0);
    lv_obj_set_style_border_width(root, cfg->outlined ? m3_dp(density, 1) : 0, 0);
    lv_obj_set_style_border_color(root, colors->outline_variant, 0);
    lv_obj_set_style_border_opa(root, cfg->outlined ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_post(root, true, 0);
}

static void surface_delete(lv_event_t *event) {
    m3_tpl_surface_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) == state->root) {
        *state = (m3_tpl_surface_state_t){0};
    }
}

void m3_tpl_surface_sync(m3_tpl_surface_state_t *state, const m3_tpl_surface_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }
    state->cfg = *cfg;
    surface_apply_container(state);
    surface_apply_elevation(state);
}

lv_obj_t *m3_tpl_surface_create(lv_obj_t *parent, const m3_context_t *ctx,
                                m3_tpl_surface_state_t *state, const m3_tpl_surface_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL) {
        return NULL;
    }
    m3_tpl_surface_cfg_t initial = *cfg;
    lv_obj_t *root = m3_box(parent);
    *state = (m3_tpl_surface_state_t){0};
    if (root == NULL) {
        return NULL;
    }
    state->root = root;
    state->ctx = ctx;
    if (lv_obj_add_event_cb(root, surface_delete, LV_EVENT_DELETE, state) == NULL) {
        lv_obj_delete(root);
        *state = (m3_tpl_surface_state_t){0};
        return NULL;
    }
    lv_obj_set_size(root, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_click_focusable(root, false);
    m3_tpl_surface_sync(state, &initial);
    return root;
}

void m3_tpl_surface_destroy(m3_tpl_surface_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void surface_demo_delete(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static bool surface_demo_sample(lv_obj_t *stage, const m3_context_t *ctx,
                                const m3_tpl_surface_cfg_t *cfg, const char *title,
                                const char *description) {
    m3_tpl_surface_state_t *state = lv_malloc(sizeof *state);
    if (state == NULL) {
        return false;
    }
    lv_obj_t *root = m3_tpl_surface_create(stage, ctx, state, cfg);
    if (root == NULL) {
        lv_free(state);
        return false;
    }
    if (lv_obj_add_event_cb(root, surface_demo_delete, LV_EVENT_DELETE, state) == NULL) {
        m3_tpl_surface_destroy(state);
        lv_free(state);
        return false;
    }

    m3_density_t density = ctx->density;
    lv_obj_set_width(root, lv_pct(100));
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(root, m3_dp(density, 4), 0);

    lv_obj_t *heading = lv_label_create(root);
    m3_type_apply(heading, density, M3_TITLE_MEDIUM, false);
    lv_label_set_text(heading, title);

    lv_obj_t *body = lv_label_create(root);
    lv_obj_set_width(body, lv_pct(100));
    m3_type_apply(body, density, M3_BODY_MEDIUM, false);
    lv_obj_set_style_text_color(body, ctx->colors.on_surface_variant, 0);
    lv_label_set_text(body, description);
    return true;
}

static const struct {
    m3_tpl_surface_cfg_t cfg;
    const char *title;
    const char *description;
} surface_samples[] = {
    {{M3_SURFACE_BASE, 0, 12, 16, false}, "Surface", "Base surface tone"},
    {{M3_SURFACE_CONTAINER_HIGH, 0, 12, 16, true}, "Outlined", "High container tone"},
    {{M3_SURFACE_CONTAINER_LOW, 2, 20, 16, false}, "Raised", "Low container tone"},
    {{M3_SURFACE_CONTAINER_HIGHEST, 4, 20, 16, true},
     "Raised and outlined",
     "Highest container tone"},
};

void m3_tpl_surface_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    for (size_t i = 0; i < sizeof surface_samples / sizeof surface_samples[0]; ++i) {
        if (!surface_demo_sample(stage, ctx, &surface_samples[i].cfg, surface_samples[i].title,
                                 surface_samples[i].description)) {
            return;
        }
    }
}
