/*
 * Purpose: Composes the Tier 3 Spools and MMU screen with active spool and lanes.
 * Ownership: Creates widgets under the shell content parent; no retained state.
 * Threading: Single UI thread; emits typed intents through ps_ui_intent.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation or model reflow.
 * Related: ui/ps_ui.h, core/ps_spools.h, ui/ps_ui_intent.h
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

/* 0 = list, 1 = 2x2, 2 = 4x2; mirrors the reference density switcher. */
static int32_t s_density = 1;

static void density_pressed(lv_event_t *e) {
    s_density = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_refresh_screen();
}

static void spool_pressed(lv_event_t *e) {
    uint32_t id = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_set_spool(id));
}

static void tool_pressed(lv_event_t *e) {
    uint8_t tool = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_select_tool(tool));
}

static lv_obj_t *unavailable(lv_obj_t *parent) {
    ps_card_parts card = ps_ui_card(parent, "Spoolman", M3E_CARD_OUTLINED);
    lv_obj_set_width(card.card, LV_PCT(100));
    ps_ui_label(card.body, "Spoolman is not configured or unreachable.", M3E_TEXT_BODY,
                M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_caption(card.body, "Enable the Spoolman module on the printer to manage spools.",
                  M3E_ROLE_ON_SURFACE_VARIANT);
    return card.card;
}

static bool known_pct(float pct, uint32_t *out) {
    if (pct < 0.0f || pct > 100.0f) {
        return false;
    }
    *out = (uint32_t)pct;
    return true;
}

static lv_obj_t *active_card(lv_obj_t *parent, const ps_ui_model *model, int32_t width,
                             bool compact) {
    ps_card_parts card = ps_ui_card(parent, "Active Spool", M3E_CARD_ELEVATED);
    lv_obj_set_width(card.card, LV_PCT(width));
    lv_obj_set_flex_grow(card.card, width >= 100 ? 0 : 1);
    if (compact) {
        lv_obj_set_height(card.card, 144);
        ps_ui_pad(card.card, m3e_space(2), m3e_space(1), m3e_space(1));
    } else {
        ps_ui_min_height(card.card, 164);
    }
    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    const ps_spool *active =
        model->spools.active_id ? ps_spools_find(&model->spools, model->spools.active_id) : NULL;
    if (active == NULL) {
        ps_ui_label(card.body, "No spool loaded", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        return card.card;
    }
    uint32_t pct = 0;
    bool has_pct = known_pct(active->remaining_pct, &pct);
    lv_obj_t *ring = m3e_spool_ring_create(row, compact ? 48 : 104);
    m3e_spool_ring_set_value(ring, has_pct ? pct : 0);
    lv_obj_t *col = ps_ui_col(row);
    lv_obj_set_flex_grow(col, 1);
    char line[64];
    snprintf(line, sizeof(line), "%s", active->name[0] ? active->name : "Spool");
    ps_ui_label(col, line, compact ? M3E_TEXT_BODY : M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    if (compact) {
        lv_obj_t *material_row = ps_ui_row(col);
        ps_ui_color_swatch(material_row, active->color_rgb, 14);
        ps_ui_label(material_row, active->material, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    } else {
        ps_ui_label(col, active->material, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    }
    if (has_pct) {
        snprintf(line, sizeof(line), "%.0f g - %u%%", (double)active->remaining_g, (unsigned)pct);
    } else {
        snprintf(line, sizeof(line), "%.0f g - --", (double)active->remaining_g);
    }
    ps_ui_label(col, line, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    if (!compact) {
        ps_ui_color_swatch(col, active->color_rgb, 28);
    }
    return card.card;
}

static lv_obj_t *lanes_card(lv_obj_t *parent, const ps_ui_model *model, bool compact) {
    ps_card_parts card = ps_ui_card(parent, "MMU Lanes", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, compact ? 0 : LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    if (compact) {
        lv_obj_set_height(card.card, 144);
        ps_ui_pad(card.card, m3e_space(2), m3e_space(1), m3e_space(1));
    } else {
        ps_ui_min_height(card.card, 92);
    }
    if (model->spools.lane_count == 0) {
        ps_ui_label(card.body, "No multi-tool lanes detected.", M3E_TEXT_BODY,
                    M3E_ROLE_ON_SURFACE_VARIANT);
        return card.card;
    }
    lv_obj_t *grid = ps_ui_row(card.body);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    for (uint8_t i = 0; i < model->spools.lane_count; i++) {
        const ps_tool_lane *lane = &model->spools.lanes[i];
        char label[24];
        uint32_t pct = 0;
        if (known_pct(lane->remaining_pct, &pct)) {
            snprintf(label, sizeof(label), "T%u  %u%%", (unsigned)lane->index, (unsigned)pct);
        } else {
            snprintf(label, sizeof(label), "T%u  --", (unsigned)lane->index);
        }
        lv_obj_t *button =
            m3e_button_create(grid, label, lane->present ? M3E_BUTTON_TONAL : M3E_BUTTON_OUTLINED);
        lv_obj_set_size(button, compact ? 60 : 112, 48);
        if (!lane->present) {
            lv_obj_add_state(button, LV_STATE_DISABLED);
        } else {
            lv_obj_add_event_cb(button, tool_pressed, LV_EVENT_CLICKED,
                                (void *)(uintptr_t)lane->index);
        }
    }
    return card.card;
}

static lv_obj_t *spool_list(lv_obj_t *parent, const ps_ui_model *model, bool compact) {
    lv_obj_t *grid = lv_obj_create(parent);
    lv_obj_set_width(grid, LV_PCT(100));
    if (compact) {
        lv_obj_set_height(grid, 72);
        lv_obj_set_scrollable(grid, true);
        lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    } else {
        lv_obj_set_flex_grow(grid, 1);
        ps_ui_min_height(grid, 96);
        lv_obj_set_scrollable(grid, false);
    }
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, m3e_space(2), m3e_space(2));
    if (model->spools.spool_count == 0) {
        ps_ui_label(grid, "No spools reported by Spoolman.", M3E_TEXT_BODY,
                    M3E_ROLE_ON_SURFACE_VARIANT);
        return grid;
    }
    for (uint8_t i = 0; i < model->spools.spool_count; i++) {
        const ps_spool *spool = &model->spools.spools[i];
        ps_card_parts card = ps_ui_card(grid, NULL, M3E_CARD_STANDARD);
        int32_t width = s_density == 0 ? 100 : (s_density == 1 ? 48 : 31);
        lv_obj_set_size(card.card, LV_PCT(width), compact ? 64 : 88);
        lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        lv_obj_t *row = ps_ui_row(card.body);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        ps_ui_color_swatch(row, spool->color_rgb, 22);
        char title[64];
        snprintf(title, sizeof(title), "%s", spool->name[0] ? spool->name : "Spool");
        lv_obj_t *name = ps_ui_label(row, title, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        ps_ui_fit(name);
        char detail[64];
        uint32_t pct = 0;
        if (known_pct(spool->remaining_pct, &pct)) {
            snprintf(detail, sizeof(detail), "%s - %.0f g - %u%%", spool->material,
                     (double)spool->remaining_g, (unsigned)pct);
        } else {
            snprintf(detail, sizeof(detail), "%s - %.0f g", spool->material,
                     (double)spool->remaining_g);
        }
        ps_ui_caption(card.body, detail, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_add_event_cb(card.card, spool_pressed, LV_EVENT_CLICKED,
                            (void *)(uintptr_t)spool->id);
    }
    return grid;
}

lv_obj_t *ps_screen_spools(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(root, true);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(root, 0, m3e_space(2), 0);

    lv_obj_t *toolbar = ps_ui_row(root);
    lv_obj_set_width(toolbar, LV_PCT(100));
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_label(toolbar, "Spools", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    const char *state = model->spools.available ? "Spoolman online" : "Spoolman unavailable";
    ps_ui_chip(toolbar, state,
               model->spools.available ? M3E_ROLE_SUCCESS : M3E_ROLE_ERROR_CONTAINER,
               model->spools.available ? M3E_ROLE_ON_SUCCESS : M3E_ROLE_ON_ERROR_CONTAINER);

    if (!model->spools.enabled || !model->spools.available) {
        lv_obj_set_flex_grow(unavailable(root), 1);
        return root;
    }

    bool compact = ps_breakpoint_compact(ctx->bp);
    const char *density_names[] = {"List", "2x2", "4x2"};
    lv_obj_t *density = ps_ui_segment(root, density_names, 3, s_density, density_pressed);
    lv_obj_set_width(density, LV_PCT(100));

    lv_obj_t *top = ps_ui_row(root);
    lv_obj_set_width(top, LV_PCT(100));
    if (compact) {
        lv_obj_set_height(top, 144);
    } else {
        lv_obj_set_flex_grow(top, 1);
    }
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    (void)active_card(top, model, compact ? 54 : 38, compact);
    (void)lanes_card(top, model, compact);

    if (!compact) {
        ps_ui_label(root, "Spool library", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    }
    (void)spool_list(root, model, compact);
    return root;
}
