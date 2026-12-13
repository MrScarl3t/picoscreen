/*
 * Purpose: Composes Home: quick actions, library, temperature graph, tile grid.
 * Ownership: Creates widgets under the shell content parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Objects belong to the LVGL tree; values bind to global subjects.
 * Related: ui/ps_ui.h, ui/ps_home_tiles.c, ui/screens/ps_home_graph.c
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"

#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_home_graph.h"
#include "ui/screens/ps_home_library.h"
#include "ui/screens/ps_modals.h"

#include "m3e/m3e_tokens.h"

void ps_home_tiles(lv_obj_t *parent, const ps_ui_ctx *ctx);

static void move_pressed(lv_event_t *e) {
    ps_modal_motion(ps_ui_layer(), lv_event_get_user_data(e));
}
static void preheat_pressed(lv_event_t *e) {
    ps_modal_preheat(ps_ui_layer(), lv_event_get_user_data(e));
}
static void camera_pressed(lv_event_t *e) {
    (void)e;
    ps_toast(ps_ui_layer(), "No camera stream configured");
}
static lv_obj_t *primary_button(lv_obj_t *parent, const char *symbol, const char *caption,
                                lv_event_cb_t cb, void *data, bool dense) {
    lv_obj_t *btn = lv_obj_create(parent);
    lv_obj_set_scrollable(btn, false);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(btn, 2, 0, 0);
    m3e_style_apply_bg(btn, M3E_ROLE_PRIMARY_CONTAINER);
    m3e_style_apply_shape(btn, M3E_SHAPE_SM);
    lv_obj_t *icon = m3e_label_create(btn, symbol, M3E_TEXT_LABEL, M3E_ROLE_ON_PRIMARY_CONTAINER);
    ps_ui_text_font(icon, dense ? &lv_font_montserrat_16 : &lv_font_montserrat_24);
    if (caption) {
        lv_obj_t *text =
            m3e_label_create(btn, caption, M3E_TEXT_MICRO, M3E_ROLE_ON_PRIMARY_CONTAINER);
        ps_ui_text_font(text, &lv_font_montserrat_10);
        ps_ui_single_line(text);
    }
    if (cb)
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, data);
    return btn;
}
static void quick_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = lv_display_get_horizontal_resolution(disp);
    int32_t disp_h = lv_display_get_vertical_resolution(disp);
    bool narrow = disp_w <= 480 && disp_h <= 320;
    bool compact_532 = !narrow && disp_h <= 320;
    bool square =
        disp_w >= 600 && disp_h >= 600 && disp_w * 10 <= disp_h * 13 && disp_h * 10 <= disp_w * 13;
    bool portrait = disp_h > disp_w;
    bool wide = !narrow && !portrait && disp_h > 320 && (disp_w >= 700 || square);
    bool camera = (ctx->model->caps.flags & PS_CAP_CAMERA) &&
                  ps_ui_module_enabled(ctx->model, PS_MODULE_CAMERA);

    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, compact_532 ? 3 : 4, 0, 6);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    if (portrait) {
        lv_obj_t *row = ps_ui_row(card.body);
        lv_obj_set_size(row, LV_PCT(100), LV_PCT(100));
        ps_ui_pad(row, 0, 0, 4);
        lv_obj_t *move =
            primary_button(row, LV_SYMBOL_GPS, "Move / Home", move_pressed, (void *)ctx, false);
        lv_obj_t *heat =
            primary_button(row, LV_SYMBOL_TINT, "Preheat", preheat_pressed, (void *)ctx, false);
        lv_obj_t *cam =
            camera ? primary_button(row, LV_SYMBOL_VIDEO, "Camera", camera_pressed, NULL, false)
                   : NULL;
        lv_obj_t *buttons[] = {move, heat, cam};
        for (int i = 0; i < 3; i++) {
            if (!buttons[i])
                continue;
            lv_obj_set_height(buttons[i], LV_PCT(100));
            lv_obj_set_flex_grow(buttons[i], 1);
            lv_obj_set_width(buttons[i], 0);
        }
        return;
    }

    if (!wide) {
        lv_obj_t *row = ps_ui_row(card.body);
        lv_obj_set_size(row, LV_PCT(100), LV_PCT(100));
        ps_ui_pad(row, 0, 0, 3);
        lv_obj_t *move = primary_button(row, LV_SYMBOL_GPS, NULL, move_pressed, (void *)ctx, true);
        lv_obj_set_height(move, LV_PCT(100));
        lv_obj_set_flex_grow(move, 1);
        lv_obj_set_width(move, 0);
        lv_obj_t *heat =
            primary_button(row, LV_SYMBOL_TINT, NULL, preheat_pressed, (void *)ctx, true);
        lv_obj_set_height(heat, LV_PCT(100));
        lv_obj_set_flex_grow(heat, 1);
        lv_obj_set_width(heat, 0);
        if (camera) {
            lv_obj_t *cam = primary_button(row, LV_SYMBOL_VIDEO, NULL, camera_pressed, NULL, true);
            lv_obj_set_height(cam, LV_PCT(100));
            lv_obj_set_flex_grow(cam, 1);
            lv_obj_set_width(cam, 0);
        }
        return;
    }

    lv_obj_t *top = ps_ui_row(card.body);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_grow(top, 1);
    ps_ui_pad(top, 0, 0, 3);
    lv_obj_t *move =
        primary_button(top, LV_SYMBOL_GPS, "Move / Home", move_pressed, (void *)ctx, false);
    lv_obj_set_height(move, LV_PCT(100));
    lv_obj_set_flex_grow(move, 1);
    lv_obj_set_width(move, 0);
    lv_obj_t *heat =
        primary_button(top, LV_SYMBOL_TINT, "Preheat", preheat_pressed, (void *)ctx, false);
    lv_obj_set_height(heat, LV_PCT(100));
    lv_obj_set_flex_grow(heat, 1);
    lv_obj_set_width(heat, 0);
    if (camera) {
        lv_obj_t *cam =
            primary_button(card.body, LV_SYMBOL_VIDEO, "Camera", camera_pressed, NULL, false);
        lv_obj_set_width(cam, LV_PCT(100));
        lv_obj_set_height(cam, square ? 70 : 40);
    }
}
lv_obj_t *ps_screen_home(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    bool portrait = ctx->bp == PS_BP_PORTRAIT || ctx->bp == PS_BP_TINY;
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = lv_display_get_horizontal_resolution(disp);
    int32_t disp_h = lv_display_get_vertical_resolution(disp);
    bool narrow = disp_w <= 480 && disp_h <= 320;
    bool square =
        disp_w >= 600 && disp_h >= 600 && disp_w * 10 <= disp_h * 13 && disp_h * 10 <= disp_w * 13;
    int32_t side = narrow ? 112 : 210;

    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, square ? 6 : 5, 0);

    if (square) {
        lv_obj_t *top = ps_ui_row(root);
        lv_obj_set_size(top, LV_PCT(100), LV_PCT(33));
        ps_ui_pad(top, 0, 0, 6);
        lv_obj_t *quick = ps_ui_col(top);
        lv_obj_set_size(quick, 195, LV_PCT(100));
        quick_card(quick, ctx);
        lv_obj_t *graph = ps_ui_col(top);
        lv_obj_set_flex_grow(graph, 1);
        lv_obj_set_width(graph, 0);
        lv_obj_set_height(graph, LV_PCT(100));
        ps_home_graph_card(graph, ctx);
        lv_obj_t *mid = ps_ui_row(root);
        lv_obj_set_width(mid, LV_PCT(100));
        lv_obj_set_flex_grow(mid, 1);
        ps_home_tiles(mid, ctx);
        lv_obj_t *strip = ps_ui_col(root);
        lv_obj_set_size(strip, LV_PCT(100), 110);
        ps_home_library_strip(strip, ctx);
        return root;
    }

    if (portrait) {
        lv_obj_t *quick = ps_ui_col(root);
        lv_obj_set_size(quick, LV_PCT(100), 94);
        quick_card(quick, ctx);
        lv_obj_t *graph = ps_ui_col(root);
        lv_obj_set_size(graph, LV_PCT(100), 220);
        ps_home_graph_card(graph, ctx);
        lv_obj_t *mid = ps_ui_row(root);
        lv_obj_set_width(mid, LV_PCT(100));
        lv_obj_set_flex_grow(mid, 1);
        ps_home_tiles(mid, ctx);
        lv_obj_t *strip = ps_ui_col(root);
        lv_obj_set_size(strip, LV_PCT(100), 100);
        ps_home_library_strip(strip, ctx);
        return root;
    }

    lv_obj_t *top = ps_ui_row(root);
    lv_obj_set_width(top, LV_PCT(100));
    if (narrow)
        lv_obj_set_height(top, 94);
    else
        lv_obj_set_height(top, LV_PCT(disp_h <= 320 ? 28 : 36));
    ps_ui_pad(top, 0, 0, 5);

    lv_obj_t *quick = ps_ui_col(top);
    lv_obj_set_size(quick, side, LV_PCT(100));
    quick_card(quick, ctx);

    lv_obj_t *graph = ps_ui_col(top);
    lv_obj_set_flex_grow(graph, 1);
    lv_obj_set_width(graph, 0);
    lv_obj_set_height(graph, LV_PCT(100));
    ps_home_graph_card(graph, ctx);

    lv_obj_t *bottom = ps_ui_row(root);
    lv_obj_set_width(bottom, LV_PCT(100));
    lv_obj_set_flex_grow(bottom, 1);
    ps_ui_pad(bottom, 0, 0, 5);

    lv_obj_t *library = ps_ui_col(bottom);
    lv_obj_set_size(library, side, LV_PCT(100));
    ps_home_library_card(library, ctx);

    ps_home_tiles(bottom, ctx);
    return root;
}

typedef struct {
    lv_obj_t *dialog;
    char name[PS_FILENAME_MAX];
    bool mesh;
    bool level;
    bool purge;
} print_state;

static void free_print_state(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}
static void queue_pressed(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    if (ps_ui_intent_submit(ps_intent_queue_add(st->name)) == PS_OK)
        m3e_modal_close(st->dialog);
}
static void print_toggle(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    lv_obj_t *chip = lv_event_get_target(e);
    if (lv_obj_get_index(chip) == 0)
        st->mesh = !st->mesh;
    else if (lv_obj_get_index(chip) == 1)
        st->level = !st->level;
    else
        st->purge = !st->purge;
}
static void print_start(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_print_start_ex(st->name, st->mesh, st->level, st->purge));
}
static void close_print(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}
void ps_modal_print(lv_obj_t *parent, const char *filename) {
    if (!parent || !filename || filename[0] == '\0')
        return;
    lv_obj_t *dialog = m3e_modal_create(parent, "Start print");
    lv_obj_t *body = m3e_modal_body(dialog);
    print_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    snprintf(st->name, sizeof(st->name), "%s", filename);
    lv_obj_add_event_cb(dialog, free_print_state, LV_EVENT_DELETE, st);
    const ps_ui_model *model = ps_ui_model_get();
    bool busy = model && ps_print_state_is_active(model->snap.state);
    lv_obj_t *file = ps_ui_label(body, filename, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(file, LV_PCT(100));
    ps_ui_fit(file);
    lv_obj_t *chips = m3e_chip_bar_create(body);
    lv_obj_set_width(chips, LV_PCT(100));
    m3e_chip_bar_add(chips, "Bed Mesh", false, print_toggle, st);
    m3e_chip_bar_add(chips, "Level", false, print_toggle, st);
    m3e_chip_bar_add(chips, "Purge Line", false, print_toggle, st);
    if (busy) {
        lv_obj_t *why = ps_ui_caption(body, "A print job is already active", M3E_ROLE_ERROR);
        lv_obj_set_width(why, LV_PCT(100));
    }
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *queue = m3e_button_create(footer, "+Queue", M3E_BUTTON_TONAL);
    lv_obj_t *start = m3e_button_create(footer, "Start Print", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_print, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(queue, queue_pressed, LV_EVENT_CLICKED, st);
    lv_obj_add_event_cb(start, print_start, LV_EVENT_CLICKED, st);
    lv_obj_add_event_cb(start, close_print, LV_EVENT_CLICKED, dialog);
    if (busy)
        lv_obj_add_state(start, LV_STATE_DISABLED);
}
