#include "m3_tpl_scaffold.h"

enum { OVERLAY_SPACE_DP = 16 };

static lv_obj_t *box(lv_obj_t *parent) {
    if (parent == NULL) {
        return NULL;
    }
    lv_obj_t *obj = lv_obj_create(parent);
    if (obj != NULL) {
        lv_obj_remove_style_all(obj);
        lv_obj_set_scrollable(obj, false);
        lv_obj_set_clickable(obj, false);
        lv_obj_set_click_focusable(obj, false);
        lv_obj_set_overflow_visible(obj, false);
    }
    return obj;
}

static void set_surface(lv_obj_t *obj, lv_color_t color) {
    lv_obj_set_style_bg_color(obj, color, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
}

static lv_obj_t *slot(lv_obj_t *parent, lv_flex_flow_t flow, lv_flex_align_t align) {
    lv_obj_t *host = box(parent);
    if (host != NULL) {
        lv_obj_set_size(host, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(host, flow);
        lv_obj_set_flex_align(host, align, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    }
    return host;
}

static int32_t limit_inset(m3_density_t density, float dp, int32_t limit) {
    int32_t length = dp > 0.0f ? m3_dp(density, dp) : 0;
    return length < limit ? length : limit;
}

static void apply_insets(m3_tpl_scaffold_state_t *state) {
    const m3_tpl_scaffold_cfg_t *cfg = &state->cfg;
    m3_density_t density = state->ctx->density;
    lv_obj_t *body = state->body;
    int32_t width = lv_obj_get_width(body);
    int32_t height = lv_obj_get_height(body);
    width = width > 0 ? width : 0;
    height = height > 0 ? height : 0;

    int32_t left = limit_inset(density, cfg->inset_left_dp, width);
    int32_t right = limit_inset(density, cfg->inset_right_dp, width - left);
    int32_t top = limit_inset(density, cfg->inset_top_dp, height);
    int32_t bottom = limit_inset(density, cfg->inset_bottom_dp, height - top);
    lv_obj_set_style_pad_left(body, left, 0);
    lv_obj_set_style_pad_right(body, right, 0);
    lv_obj_set_style_pad_top(body, top, 0);
    lv_obj_set_style_pad_bottom(body, bottom, 0);

    int32_t edge = limit_inset(density, OVERLAY_SPACE_DP, (width - left - right) / 2);
    int32_t floor = limit_inset(density, OVERLAY_SPACE_DP, height - top - bottom);
    lv_obj_set_style_pad_hor(state->overlays, edge, 0);
    lv_obj_set_style_pad_bottom(state->overlays, floor, 0);
}

static void body_resized(lv_event_t *event) {
    m3_tpl_scaffold_state_t *state = lv_event_get_user_data(event);
    apply_insets(state);
}

static void overlay_resized(lv_event_t *event) {
    m3_tpl_scaffold_state_t *state = lv_event_get_user_data(event);
    bool stacked = lv_obj_get_height(state->fab) > 0 && lv_obj_get_height(state->snackbar) > 0;
    int32_t gap = stacked ? m3_dp(state->ctx->density, OVERLAY_SPACE_DP) : 0;
    lv_obj_set_style_pad_row(state->overlays, gap, 0);
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_scaffold_state_t *state = lv_event_get_user_data(event);
    lv_obj_remove_event_cb_with_user_data(state->body, body_resized, state);
    lv_obj_remove_event_cb_with_user_data(state->fab, overlay_resized, state);
    lv_obj_remove_event_cb_with_user_data(state->snackbar, overlay_resized, state);
    *state = (m3_tpl_scaffold_state_t){0};
}

lv_obj_t *m3_tpl_scaffold_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_scaffold_state_t *state, const m3_tpl_scaffold_cfg_t *cfg) {
    *state = (m3_tpl_scaffold_state_t){0};
    lv_obj_t *root = box(parent);
    if (root == NULL) {
        return NULL;
    }
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    state->root = root;
    state->ctx = ctx;
    state->top_bar = slot(root, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START);
    state->body = box(root);
    state->bottom_bar = slot(root, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START);
    state->content = box(state->body);
    state->overlays = slot(state->body, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START);
    state->snackbar = slot(state->overlays, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER);
    state->fab = slot(state->overlays, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_END);

    if (state->top_bar == NULL || state->body == NULL || state->bottom_bar == NULL ||
        state->content == NULL || state->overlays == NULL || state->snackbar == NULL ||
        state->fab == NULL) {
        lv_obj_delete(root);
        *state = (m3_tpl_scaffold_state_t){0};
        return NULL;
    }
    lv_obj_set_size(state->body, lv_pct(100), 0);
    lv_obj_set_flex_grow(state->body, 1);
    lv_obj_set_size(state->content, lv_pct(100), lv_pct(100));
    lv_obj_set_scroll_dir(state->content, LV_DIR_VER);
    lv_obj_align(state->overlays, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_add_event_cb(root, root_deleted, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(state->body, body_resized, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->fab, overlay_resized, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->snackbar, overlay_resized, LV_EVENT_SIZE_CHANGED, state);
    m3_tpl_scaffold_sync(state, cfg);
    return root;
}

void m3_tpl_scaffold_sync(m3_tpl_scaffold_state_t *state, const m3_tpl_scaffold_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    state->cfg = *cfg;
    set_surface(state->root, state->ctx->colors.surface);
    if (!cfg->scroll_content) {
        lv_obj_scroll_to_y(state->content, 0, LV_ANIM_OFF);
    }
    lv_obj_set_scrollable(state->content, cfg->scroll_content);
    apply_insets(state);
}

void m3_tpl_scaffold_destroy(m3_tpl_scaffold_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static lv_obj_t *demo_icon_slot(lv_obj_t *parent, const m3_context_t *ctx,
                                m3_material_symbol_t glyph, lv_color_t ink) {
    m3_density_t d = ctx->density;
    lv_obj_t *slot = box(parent);
    if (slot == NULL) {
        return NULL;
    }
    lv_obj_set_size(slot, m3_dp(d, 48), m3_dp(d, 48));
    lv_obj_t *icon = lv_image_create(slot);
    if (icon != NULL && m3_material_symbol_apply(icon, glyph, d, ink)) {
        lv_obj_center(icon);
    }
    return slot;
}

static void demo_top_bar(lv_obj_t *parent, const m3_context_t *ctx) {
    m3_density_t d = ctx->density;
    const m3_colors_t *c = &ctx->colors;
    lv_obj_t *bar = box(parent);
    if (bar == NULL) {
        return;
    }
    lv_obj_set_size(bar, lv_pct(100), m3_dp(d, 64));
    set_surface(bar, c->surface);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(bar, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_right(bar, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_column(bar, m3_dp(d, 4), 0);
    (void)demo_icon_slot(bar, ctx, M3_MATERIAL_SYMBOL_MENU, c->on_surface);
    lv_obj_t *title = lv_label_create(bar);
    if (title == NULL) {
        return;
    }
    lv_label_set_text_static(title, "Downloads");
    m3_type_apply(title, d, M3_TITLE_LARGE, false);
    lv_obj_set_style_text_color(title, c->on_surface, 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(title, 1);
    lv_obj_set_clickable(title, false);
    (void)demo_icon_slot(bar, ctx, M3_MATERIAL_SYMBOL_MORE_VERT, c->on_surface_variant);
}

static void demo_bottom_bar(lv_obj_t *parent, const m3_context_t *ctx) {
    m3_density_t d = ctx->density;
    const m3_colors_t *c = &ctx->colors;
    lv_obj_t *bar = box(parent);
    if (bar == NULL) {
        return;
    }
    lv_obj_set_size(bar, lv_pct(100), m3_dp(d, 80));
    set_surface(bar, c->surface_container);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(bar, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_right(bar, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_column(bar, 0, 0);
    const m3_material_symbol_t glyphs[] = {
        M3_MATERIAL_SYMBOL_ARCHIVE,
        M3_MATERIAL_SYMBOL_LIST,
        M3_MATERIAL_SYMBOL_GRID_VIEW,
    };
    for (size_t i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); ++i) {
        (void)demo_icon_slot(bar, ctx, glyphs[i], c->on_surface_variant);
    }
}

static void demo_content_row(lv_obj_t *parent, const m3_context_t *ctx, m3_material_symbol_t glyph,
                             const char *title, const char *supporting) {
    m3_density_t d = ctx->density;
    const m3_colors_t *c = &ctx->colors;
    lv_obj_t *row = box(parent);
    if (row == NULL) {
        return;
    }
    lv_obj_set_size(row, lv_pct(100), m3_dp(d, 60));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, m3_dp(d, 12), 0);
    lv_obj_t *icon = lv_image_create(row);
    if (icon != NULL && m3_material_symbol_apply(icon, glyph, d, c->on_surface_variant)) {
        lv_obj_center(icon);
    }
    lv_obj_t *texts = box(row);
    if (texts == NULL) {
        return;
    }
    lv_obj_set_height(texts, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(texts, 1);
    lv_obj_set_flex_flow(texts, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(texts, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t *headline = lv_label_create(texts);
    if (headline != NULL) {
        lv_label_set_text_static(headline, title);
        m3_type_apply(headline, d, M3_BODY_LARGE, false);
        lv_obj_set_style_text_color(headline, c->on_surface, 0);
        lv_obj_set_clickable(headline, false);
    }
    lv_obj_t *sub = lv_label_create(texts);
    if (sub != NULL) {
        lv_label_set_text_static(sub, supporting);
        m3_type_apply(sub, d, M3_BODY_MEDIUM, false);
        lv_obj_set_style_text_color(sub, c->on_surface_variant, 0);
        lv_obj_set_clickable(sub, false);
    }
}

static void demo_content(lv_obj_t *content, const m3_context_t *ctx) {
    m3_density_t d = ctx->density;
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(content, m3_dp(d, 4), 0);
    demo_content_row(content, ctx, M3_MATERIAL_SYMBOL_DOWNLOAD, "Offline files", "12 items");
    demo_content_row(content, ctx, M3_MATERIAL_SYMBOL_DESCRIPTION, "Guides", "Updated today");
    demo_content_row(content, ctx, M3_MATERIAL_SYMBOL_FOLDER, "Maps", "3 regions");
}

static lv_obj_t *demo_snackbar(lv_obj_t *parent, const m3_context_t *ctx) {
    m3_density_t d = ctx->density;
    const m3_colors_t *c = &ctx->colors;
    lv_obj_t *snackbar = box(parent);
    if (snackbar == NULL) {
        return NULL;
    }
    lv_obj_set_size(snackbar, lv_pct(100), m3_dp(d, 48));
    lv_obj_set_style_max_width(snackbar, m3_dp(d, 288), 0);
    lv_obj_set_style_radius(snackbar, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_hor(snackbar, m3_dp(d, 16), 0);
    set_surface(snackbar, c->inverse_surface);
    lv_obj_set_flex_flow(snackbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(snackbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *label = lv_label_create(snackbar);
    if (label != NULL) {
        lv_label_set_text_static(label, "Download complete");
        m3_type_apply(label, d, M3_BODY_MEDIUM, false);
        lv_obj_set_style_text_color(label, c->inverse_on_surface, 0);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_flex_grow(label, 1);
        lv_obj_set_clickable(label, false);
    }
    m3_elevation_apply(snackbar, d, c->shadow, M3_ELEVATION_6, false);
    lv_obj_set_clickable(snackbar, true);
    return snackbar;
}

static lv_obj_t *demo_fab(lv_obj_t *parent, const m3_context_t *ctx) {
    m3_density_t d = ctx->density;
    const m3_colors_t *c = &ctx->colors;
    lv_obj_t *fab = box(parent);
    if (fab == NULL) {
        return NULL;
    }
    lv_obj_set_size(fab, m3_dp(d, 56), m3_dp(d, 56));
    lv_obj_set_style_radius(fab, m3_dp(d, 16), 0);
    set_surface(fab, c->primary_container);
    lv_obj_t *icon = lv_image_create(fab);
    if (icon != NULL &&
        m3_material_symbol_apply(icon, M3_MATERIAL_SYMBOL_ADD, d, c->on_primary_container)) {
        lv_obj_center(icon);
    }
    m3_elevation_apply(fab, d, c->shadow, M3_ELEVATION_6, false);
    lv_obj_set_clickable(fab, true);
    return fab;
}

static void toggle_snackbar(lv_event_t *event) {
    lv_obj_t *snackbar = lv_event_get_user_data(event);
    lv_obj_set_hidden(snackbar, !lv_obj_is_hidden(snackbar));
}

static void preview_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_scaffold_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    m3_tpl_scaffold_state_t *state = lv_malloc(sizeof(*state));
    if (state == NULL) {
        return;
    }
    const m3_tpl_scaffold_cfg_t cfg = {
        .inset_left_dp = 16, .inset_top_dp = 8, .inset_right_dp = 16, .inset_bottom_dp = 4};
    lv_obj_set_style_pad_all(stage, 0, 0);
    lv_obj_t *root = m3_tpl_scaffold_create(stage, ctx, state, &cfg);
    if (root == NULL) {
        lv_free(state);
        return;
    }
    lv_obj_add_event_cb(root, preview_deleted, LV_EVENT_DELETE, state);

    demo_top_bar(state->top_bar, ctx);
    demo_content(state->content, ctx);
    demo_bottom_bar(state->bottom_bar, ctx);
    lv_obj_t *fab = demo_fab(state->fab, ctx);
    lv_obj_t *snackbar = demo_snackbar(state->snackbar, ctx);
    if (fab != NULL && snackbar != NULL) {
        lv_obj_add_event_cb(fab, toggle_snackbar, LV_EVENT_CLICKED, snackbar);
        lv_obj_add_event_cb(snackbar, toggle_snackbar, LV_EVENT_CLICKED, snackbar);
    }
}
