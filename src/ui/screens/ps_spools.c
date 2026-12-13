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

static int32_t s_density = 1;

static void density_pressed(lv_event_t *e) {
    s_density = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_refresh_screen();
}

static void tool_pressed(lv_event_t *e) {
    uint8_t tool = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_select_tool(tool));
}

static void load_pressed(lv_event_t *e) {
    uint32_t id = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_spool_load(id));
}

static void unload_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_spool_unload());
}

static bool known_pct(float pct, uint32_t *out) {
    if (pct < 0.0f || pct > 100.0f)
        return false;
    *out = (uint32_t)pct;
    return true;
}

static bool spoolman_capable(const ps_ui_model *m) {
    return (m->caps.flags & PS_CAP_SPOOLMAN) != 0;
}

static lv_obj_t *unavailable(lv_obj_t *parent, const char *why) {
    ps_card_parts card = ps_ui_card(parent, "Spoolman", M3E_CARD_OUTLINED);
    lv_obj_set_width(card.card, LV_PCT(100));
    ps_ui_label(card.body, why, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_caption(card.body, "Enable the Spoolman module on the printer to manage spools.",
                  M3E_ROLE_ON_SURFACE_VARIANT);
    return card.card;
}

static lv_obj_t *active_card(lv_obj_t *parent, const ps_ui_model *model, bool compact) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_ELEVATED);
    lv_obj_set_width(card.card, LV_PCT(compact ? 56 : 40));
    lv_obj_set_height(card.card, compact ? 100 : 168);
    ps_ui_pad(card.card, 4, 2, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    const ps_spool *active =
        model->spools.active_id ? ps_spools_find(&model->spools, model->spools.active_id) : NULL;
    if (active == NULL) {
        ps_ui_label(card.body, "No spool loaded", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_t *row = ps_ui_row(card.body);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_t *pick = ps_ui_caption(row, "Tap a spool to load it", M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_fit(pick);
        return card.card;
    }
    uint32_t pct = 0;
    bool has_pct = known_pct(active->remaining_pct, &pct);
    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, 44);
    if (compact) {
        ps_ui_color_swatch(row, active->color_rgb, 18);
    } else {
        lv_obj_t *ring = m3e_spool_ring_create(row, 92);
        m3e_spool_ring_set_value(ring, has_pct ? pct : 0);
    }
    lv_obj_t *col = ps_ui_col(row);
    lv_obj_set_flex_grow(col, 1);
    ps_ui_pad(col, 0, 0, m3e_space(1));
    lv_obj_t *name = ps_ui_label(col, active->name[0] ? active->name : "Spool",
                                 compact ? M3E_TEXT_BODY : M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    ps_ui_fit(name);
    lv_obj_t *material = ps_ui_row(col);
    ps_ui_pad(material, 0, 0, 4);
    ps_ui_color_swatch(material, active->color_rgb, 10);
    ps_ui_label(material, active->material, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    char line[48];
    if (has_pct)
        snprintf(line, sizeof(line), "%.0f g - %u%%", (double)active->remaining_g, (unsigned)pct);
    else
        snprintf(line, sizeof(line), "%.0f g", (double)active->remaining_g);
    lv_obj_t *stat = ps_ui_caption(col, line, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(stat, &lv_font_montserrat_10);
    lv_obj_t *unload_row = ps_ui_row(card.body);
    lv_obj_set_width(unload_row, LV_PCT(100));
    lv_obj_set_flex_align(unload_row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *unload = m3e_button_create(unload_row, "Unload", M3E_BUTTON_TONAL);
    lv_obj_set_size(unload, 84, 32);
    ps_ui_dense(unload);
    lv_obj_set_ext_click_area(unload, 6);
    lv_obj_add_event_cb(unload, unload_pressed, LV_EVENT_CLICKED, NULL);
    return card.card;
}

static lv_obj_t *lanes_card(lv_obj_t *parent, const ps_ui_model *model, bool compact) {
    ps_card_parts card = ps_ui_card(parent, "MMU lanes", M3E_CARD_STANDARD);
    lv_obj_set_flex_grow(card.card, 1);
    lv_obj_set_height(card.card, compact ? 100 : 168);
    ps_ui_pad(card.card, 4, 2, 0);
    if (model->spools.lane_count == 0) {
        ps_ui_label(card.body, "Direct drive 1:1 - no lanes", M3E_TEXT_LABEL,
                    M3E_ROLE_ON_SURFACE_VARIANT);
        return card.card;
    }
    lv_obj_t *grid = ps_ui_row(card.body);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(grid, 0, 2, 2);
    for (uint8_t i = 0; i < model->spools.lane_count && i < 4; i++) {
        const ps_tool_lane *lane = &model->spools.lanes[i];
        char label[24];
        uint32_t pct = 0;
        if (known_pct(lane->remaining_pct, &pct))
            snprintf(label, sizeof(label), "T%u %u%%", (unsigned)lane->index, (unsigned)pct);
        else
            snprintf(label, sizeof(label), "T%u --", (unsigned)lane->index);
        lv_obj_t *button =
            m3e_button_create(grid, label, lane->present ? M3E_BUTTON_TONAL : M3E_BUTTON_OUTLINED);
        lv_obj_set_size(button, compact ? 76 : 104, 28);
        ps_ui_dense(button);
        lv_obj_set_ext_click_area(button, 8);
        if (!lane->present)
            lv_obj_add_state(button, LV_STATE_DISABLED);
        else
            lv_obj_add_event_cb(button, tool_pressed, LV_EVENT_CLICKED,
                                (void *)(uintptr_t)lane->index);
    }
    return card.card;
}

static lv_obj_t *spool_list(lv_obj_t *parent, const ps_ui_model *model, bool compact) {
    lv_obj_t *grid = lv_obj_create(parent);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(grid, true);
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, m3e_space(1), m3e_space(1));
    if (model->spools.spool_count == 0) {
        ps_ui_label(grid, "No spools reported by Spoolman.", M3E_TEXT_BODY,
                    M3E_ROLE_ON_SURFACE_VARIANT);
        return grid;
    }
    for (uint8_t i = 0; i < model->spools.spool_count; i++) {
        const ps_spool *spool = &model->spools.spools[i];
        ps_card_parts card = ps_ui_card(grid, NULL, M3E_CARD_STANDARD);
        lv_obj_set_size(card.card, LV_PCT(compact ? 49 : 31), compact ? 88 : 92);
        ps_ui_pad(card.card, 4, 2, 0);
        lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        lv_obj_t *row = ps_ui_row(card.body);
        lv_obj_set_width(row, LV_PCT(100));
        ps_ui_pad(row, 0, 0, m3e_space(1));
        ps_ui_color_swatch(row, spool->color_rgb, 16);
        lv_obj_t *title = ps_ui_label(row, spool->name[0] ? spool->name : "Spool", M3E_TEXT_LABEL,
                                      M3E_ROLE_ON_SURFACE);
        lv_obj_set_flex_grow(title, 1);
        ps_ui_fit(title);
        char detail[64];
        uint32_t pct = 0;
        if (known_pct(spool->remaining_pct, &pct))
            snprintf(detail, sizeof(detail), "%s - %.0f g - %u%%", spool->material,
                     (double)spool->remaining_g, (unsigned)pct);
        else
            snprintf(detail, sizeof(detail), "%s - %.0f g", spool->material,
                     (double)spool->remaining_g);
        lv_obj_t *caption = ps_ui_caption(card.body, detail, M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_fit(caption);
        ps_ui_text_font(caption, &lv_font_montserrat_10);
        lv_obj_t *action_row = ps_ui_row(card.body);
        lv_obj_set_width(action_row, LV_PCT(100));
        lv_obj_set_flex_align(action_row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        if (spool->active) {
            (void)ps_ui_chip(action_row, "Loaded", M3E_ROLE_SURFACE_CONTAINER_HIGH,
                             M3E_ROLE_ON_SURFACE_VARIANT);
        } else {
            lv_obj_t *load = m3e_button_create(action_row, "Load", M3E_BUTTON_OUTLINED);
            lv_obj_set_size(load, 72, 32);
            ps_ui_dense(load);
            lv_obj_set_ext_click_area(load, 6);
            lv_obj_add_event_cb(load, load_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)spool->id);
        }
    }
    return grid;
}

lv_obj_t *ps_screen_spools(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    bool compact = ps_breakpoint_compact(ctx->bp);
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(2), 0);

    lv_obj_t *toolbar = ps_ui_row(root);
    lv_obj_set_width(toolbar, LV_PCT(100));
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_label(toolbar, "Spools", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    const char *state = model->spools.available ? "Spoolman online" : "Spoolman unavailable";
    (void)ps_ui_chip(toolbar, state, M3E_ROLE_SURFACE_CONTAINER_HIGH,
                     model->spools.available ? M3E_ROLE_SUCCESS : M3E_ROLE_ON_SURFACE_VARIANT);

    if (!spoolman_capable(model) || !model->spools.enabled || !model->spools.available) {
        lv_obj_set_flex_grow(unavailable(root, spoolman_capable(model)
                                                   ? "Spoolman is not configured or unreachable."
                                                   : "This printer does not expose Spoolman."),
                             1);
        return root;
    }
    const char *density_names[] = {"List", "2x2", "4x2"};
    lv_obj_set_width(ps_ui_segment(root, density_names, 3, (uint32_t)s_density, density_pressed),
                     LV_PCT(100));

    lv_obj_t *top = ps_ui_row(root);
    lv_obj_set_width(top, LV_PCT(100));
    ps_ui_pad(top, 0, 0, m3e_space(1));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    (void)active_card(top, model, compact);
    (void)lanes_card(top, model, compact);
    (void)spool_list(root, model, compact);
    return root;
}
