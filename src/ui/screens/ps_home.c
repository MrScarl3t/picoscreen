/*
 * Purpose: Composes Home: quick actions, library, temperature graph, tile grid.
 * Ownership: Creates widgets under the shell content parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Objects belong to the LVGL tree; values bind to global subjects.
 * Related: ui/ps_ui.h, ui/ps_home_tiles.c, ui/screens/ps_home_graph.c
 */
#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_home_graph.h"
#include "ui/screens/ps_home_library.h"
#include "ui/screens/ps_home_overview.h"
#include "ui/screens/ps_modal_camera.h"
#include "ui/screens/ps_modals.h"

void ps_home_tiles(lv_obj_t *parent, const ps_ui_ctx *ctx);

static void move_pressed(lv_event_t *e) {
    ps_modal_motion(ps_ui_layer(), lv_event_get_user_data(e));
}

static void preheat_pressed(lv_event_t *e) {
    ps_modal_preheat(ps_ui_layer(), lv_event_get_user_data(e));
}

static void camera_pressed(lv_event_t *e) {
    (void)e;
    ps_modal_camera_open(ps_ui_layer(), ps_ui_ctx_get());
}

/* Tonal action: scaled icon above/next to a centred caption. */
static lv_obj_t *quick_button(lv_obj_t *parent, const char *symbol, const char *caption,
                              lv_event_cb_t cb, void *data, bool inline_row) {
    lv_obj_t *btn = m3e_button_create(parent, caption, M3E_BUTTON_TONAL);
    lv_obj_t *icon;
    lv_obj_t *text;
    lv_obj_set_flex_flow(btn, inline_row ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(btn, m3e_scale_px(1), 0, inline_row ? m3e_space(1) : 0);
    icon = m3e_label_create(btn, symbol, M3E_TEXT_LABEL, M3E_ROLE_ON_PRIMARY_CONTAINER);
    ps_ui_text_font(icon, m3e_tokens_compact() ? &lv_font_montserrat_16 : &lv_font_montserrat_20);
    lv_obj_move_to_index(icon, 0);
    text = lv_obj_get_child(btn, 1);
    if (text) {
        lv_obj_set_width(text, inline_row ? LV_SIZE_CONTENT : LV_PCT(100));
        ps_ui_text_font(text,
                        m3e_tokens_compact() ? &lv_font_montserrat_10 : &lv_font_montserrat_12);
        ps_ui_text_center(text);
    }
    if (cb)
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, data);
    return btn;
}

static void quick_card(lv_obj_t *parent, const ps_ui_ctx *ctx, bool expanded) {
    ps_card_parts card = ps_ui_card_std(parent, NULL, M3E_CARD_STANDARD);
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = m3e_panel_dp(lv_display_get_horizontal_resolution(disp));
    int32_t disp_h = m3e_panel_dp(lv_display_get_vertical_resolution(disp));
    bool side = !expanded && disp_w >= disp_h;
    bool camera = (ctx->model->caps.flags & PS_CAP_CAMERA) &&
                  ps_ui_module_enabled(ctx->model, PS_MODULE_CAMERA);
    lv_obj_t *row;
    lv_obj_t *move;
    lv_obj_t *heat;

    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_scale_px(expanded ? 2 : 3), m3e_scale_px(2), 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    if (side) {
        row = ps_ui_col(card.body);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_flex_grow(row, 1);
        ps_ui_pad(row, 0, m3e_space(1), 0);
        move = quick_button(row, LV_SYMBOL_GPS, "Move / Home", move_pressed, (void *)ctx, true);
        lv_obj_set_width(move, LV_PCT(100));
        lv_obj_set_height(move, 0);
        lv_obj_set_flex_grow(move, 1);

        lv_obj_t *bottom = ps_ui_row(row);
        lv_obj_set_width(bottom, LV_PCT(100));
        lv_obj_set_height(bottom, 0);
        lv_obj_set_flex_grow(bottom, 1);
        ps_ui_pad(bottom, 0, 0, m3e_space(1));
        heat = quick_button(bottom, LV_SYMBOL_TINT, "Preheat", preheat_pressed, (void *)ctx, false);
        lv_obj_set_flex_grow(heat, 1);
        lv_obj_set_width(heat, 0);
        lv_obj_set_height(heat, LV_PCT(100));
        if (camera) {
            lv_obj_t *cam =
                quick_button(bottom, LV_SYMBOL_EYE_OPEN, "Camera", camera_pressed, NULL, false);
            lv_obj_set_flex_grow(cam, 1);
            lv_obj_set_width(cam, 0);
            lv_obj_set_height(cam, LV_PCT(100));
        }
        return;
    }

    row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_grow(row, 1);
    ps_ui_pad(row, 0, 0, m3e_space(1));
    move = quick_button(row, LV_SYMBOL_GPS, "Move / Home", move_pressed, (void *)ctx, true);
    heat = quick_button(row, LV_SYMBOL_TINT, "Preheat", preheat_pressed, (void *)ctx, true);
    lv_obj_set_flex_grow(move, 1);
    lv_obj_set_flex_grow(heat, 1);
    lv_obj_set_width(move, 0);
    lv_obj_set_width(heat, 0);
    lv_obj_set_height(move, LV_PCT(100));
    lv_obj_set_height(heat, LV_PCT(100));
    if (camera) {
        lv_obj_t *cam = quick_button(row, LV_SYMBOL_EYE_OPEN, "Camera", camera_pressed, NULL, true);
        lv_obj_set_flex_grow(cam, 1);
        lv_obj_set_width(cam, 0);
        lv_obj_set_height(cam, LV_PCT(100));
    }
}

static void graph_or_overview(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (ctx->model->show_graph)
        ps_home_graph_card(parent, ctx);
    else
        (void)ps_home_overview_card(parent, ctx);
}

lv_obj_t *ps_screen_home(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = m3e_panel_dp(lv_display_get_horizontal_resolution(disp));
    int32_t disp_h = m3e_panel_dp(lv_display_get_vertical_resolution(disp));
    bool portrait = disp_h > disp_w;
    bool square =
        disp_w >= 600 && disp_h >= 600 && disp_w * 10 <= disp_h * 13 && disp_h * 10 <= disp_w * 13;
    bool compact = !portrait && !square && disp_h <= 360;
    int32_t side = compact ? m3e_scale_px(112) : LV_PCT(25);
    int32_t library = compact ? m3e_scale_px(148) : LV_PCT(33);
    int32_t mode = ctx->model->overview_mode;
    bool no_panel = !ctx->model->show_graph && (mode <= 0 || mode > 3);

    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_scale_px(5), 0);

    if (square) {
        lv_obj_t *mid;
        lv_obj_t *strip;
        if (no_panel) {
            lv_obj_t *quick = ps_ui_col(root);
            lv_obj_set_size(quick, LV_PCT(100), m3e_scale_px(72));
            quick_card(quick, ctx, true);
        } else {
            lv_obj_t *top = ps_ui_row(root);
            lv_obj_t *quick;
            lv_obj_t *graph;
            lv_obj_set_size(top, LV_PCT(100), LV_PCT(33));
            ps_ui_pad(top, 0, 0, m3e_scale_px(6));
            quick = ps_ui_col(top);
            lv_obj_set_size(quick, m3e_scale_px(195), LV_PCT(100));
            quick_card(quick, ctx, false);
            graph = ps_ui_col(top);
            lv_obj_set_flex_grow(graph, 1);
            lv_obj_set_width(graph, 0);
            lv_obj_set_height(graph, LV_PCT(100));
            graph_or_overview(graph, ctx);
        }
        mid = ps_ui_row(root);
        lv_obj_set_width(mid, LV_PCT(100));
        lv_obj_set_flex_grow(mid, 1);
        ps_home_tiles(mid, ctx);
        strip = ps_ui_col(root);
        lv_obj_set_size(strip, LV_PCT(100), m3e_scale_px(110));
        ps_home_library_strip(strip, ctx);
        return root;
    }

    if (portrait) {
        lv_obj_t *quick = ps_ui_col(root);
        lv_obj_t *mid;
        lv_obj_t *strip;
        lv_obj_set_size(quick, LV_PCT(100), m3e_scale_px(no_panel ? 72 : 94));
        quick_card(quick, ctx, no_panel);
        if (!no_panel) {
            lv_obj_t *graph = ps_ui_col(root);
            lv_obj_set_size(graph, LV_PCT(100), m3e_scale_px(220));
            graph_or_overview(graph, ctx);
        }
        mid = ps_ui_row(root);
        lv_obj_set_width(mid, LV_PCT(100));
        lv_obj_set_flex_grow(mid, 1);
        ps_home_tiles(mid, ctx);
        strip = ps_ui_col(root);
        lv_obj_set_size(strip, LV_PCT(100), m3e_scale_px(100));
        ps_home_library_strip(strip, ctx);
        return root;
    }

    lv_obj_t *top = ps_ui_row(root);
    lv_obj_t *quick;
    lv_obj_t *graph;
    lv_obj_t *bottom;
    lv_obj_t *library_card;
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_height(top, no_panel ? m3e_scale_px(72) : (compact ? m3e_scale_px(94) : LV_PCT(36)));
    ps_ui_pad(top, 0, 0, m3e_scale_px(5));

    quick = ps_ui_col(top);
    if (no_panel) {
        lv_obj_set_size(quick, LV_PCT(100), LV_PCT(100));
        quick_card(quick, ctx, true);
    } else {
        lv_obj_set_size(quick, side, LV_PCT(100));
        quick_card(quick, ctx, false);

        graph = ps_ui_col(top);
        lv_obj_set_flex_grow(graph, 1);
        lv_obj_set_width(graph, 0);
        lv_obj_set_height(graph, LV_PCT(100));
        graph_or_overview(graph, ctx);
    }

    bottom = ps_ui_row(root);
    lv_obj_set_width(bottom, LV_PCT(100));
    lv_obj_set_flex_grow(bottom, 1);
    ps_ui_pad(bottom, 0, 0, m3e_scale_px(5));

    library_card = ps_ui_col(bottom);
    lv_obj_set_size(library_card, library, LV_PCT(100));
    ps_home_library_card(library_card, ctx);

    ps_home_tiles(bottom, ctx);
    return root;
}
