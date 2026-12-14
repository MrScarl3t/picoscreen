/*
 * Purpose: Spools tab editor modal: active spool summary, material filter, filament swatches,
 *          and Load / Swap / Eject actions routed through existing spool intents.
 * Ownership: Builds one modal subtree under the caller's layer; borrows the retained UI model.
 * Threading: Single UI thread only; callbacks fire in the LVGL loop.
 * Lifetime: LVGL-owned modal widgets; pick state is static and reset on each open.
 * Related: ui/screens/ps_spools_editor.h, ui/screens/ps_modals.h, core/ps_intent.h
 */
#include "ui/screens/ps_spools_editor.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_icon_badge.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

#define EDITOR_SWATCH 30

static const char *const k_materials[] = {"All", "PLA", "PETG", "ABS", "ASA", "TPU"};

static const ps_ui_model *s_model;
static lv_obj_t *s_summary;
static lv_obj_t *s_grid;
static uint32_t s_pick_id;

static const ps_spool *spool_of(const ps_ui_model *model, uint32_t id) {
    const ps_spool *first = NULL;
    if (!model)
        return NULL;
    for (uint8_t i = 0; i < model->spools.spool_count; i++) {
        const ps_spool *spool = &model->spools.spools[i];
        if (first == NULL)
            first = spool;
        if (id != 0 && spool->id == id)
            return spool;
    }
    return id == 0 ? first : NULL;
}

static void close_editor(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void repaint_summary(void) {
    if (!s_summary || !s_model)
        return;
    lv_obj_clean(s_summary);
    const ps_spool *spool = spool_of(s_model, s_pick_id);
    if (spool == NULL) {
        ps_ui_label(s_summary, "No spools reported by Spoolman.", M3E_TEXT_BODY,
                    M3E_ROLE_ON_SURFACE_VARIANT);
        return;
    }
    s_pick_id = spool->id;
    int32_t pct = spool->remaining_pct < 0.0f ? 0 : (int32_t)(spool->remaining_pct + 0.5f);
    lv_obj_t *ring_box = ps_ui_row(s_summary);
    lv_obj_set_size(ring_box, 84, 84);
    lv_obj_t *ring = m3e_spool_ring_create(ring_box, 80);
    m3e_spool_ring_set_value(ring, pct > 100 ? 100 : pct);
    if (spool->color_rgb != 0) {
        lv_obj_t *core = ps_ui_color_swatch(ring_box, spool->color_rgb, 44);
        lv_obj_center(core);
    }
    lv_obj_t *col = ps_ui_col(s_summary);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_t *name = ps_ui_label(col, spool->name[0] ? spool->name : "Spool", M3E_TEXT_LABEL,
                                 M3E_ROLE_ON_SURFACE);
    ps_ui_fit(name);
    char line[64];
    snprintf(line, sizeof(line), "%s • %.0f g • %d%%",
             spool->material[0] ? spool->material : "Unknown", (double)spool->remaining_g, pct);
    lv_obj_t *detail = ps_ui_caption(col, line, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(detail);
    snprintf(line, sizeof(line), "Spool #%u", (unsigned)spool->id);
    lv_obj_t *ident = ps_ui_caption(col, line, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(ident, &lv_font_montserrat_10);
}

static void swatch_pressed(lv_event_t *e) {
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    if (!s_model || index >= s_model->spools.spool_count)
        return;
    s_pick_id = s_model->spools.spools[index].id;
    repaint_summary();
}

static void material_pressed(lv_event_t *e) {
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    if (!s_model || !s_grid)
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(s_grid); i++) {
        lv_obj_t *cell = lv_obj_get_child(s_grid, (int32_t)i);
        uintptr_t spool_index = (uintptr_t)lv_obj_get_user_data(cell);
        if (spool_index >= s_model->spools.spool_count)
            continue;
        const char *material = s_model->spools.spools[spool_index].material;
        bool visible = index == 0 || lv_strcmp(material, k_materials[index]) == 0;
        lv_obj_set_hidden(cell, !visible);
    }
    lv_obj_t *target = lv_event_get_target(e);
    lv_obj_t *row = lv_obj_get_parent(target);
    for (uint32_t i = 0; i < lv_obj_get_child_count(row); i++)
        m3e_button_set_checked(lv_obj_get_child(row, (int32_t)i),
                               target == lv_obj_get_child(row, (int32_t)i));
}

static void load_pressed(lv_event_t *e) {
    (void)e;
    if (s_pick_id != 0)
        (void)ps_ui_intent_submit(ps_intent_spool_load(s_pick_id));
}

static void swap_pressed(lv_event_t *e) {
    (void)e;
    if (s_model && s_model->spools.active_id != 0)
        (void)ps_ui_intent_submit(ps_intent_set_spool(s_model->spools.active_id));
}

static void eject_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_spool_unload());
}

static void build_swatches(lv_obj_t *parent) {
    s_grid = ps_ui_row(parent);
    lv_obj_set_width(s_grid, LV_PCT(100));
    lv_obj_set_flex_flow(s_grid, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(s_grid, 0, 1, 1);
    for (uint8_t i = 0; i < s_model->spools.spool_count; i++) {
        lv_obj_t *cell = ps_ui_flat_box(s_grid, EDITOR_SWATCH + 8, M3E_ROLE_SURFACE_LOW, true);
        lv_obj_set_size(cell, EDITOR_SWATCH + 8, EDITOR_SWATCH + 8);
        lv_obj_set_user_data(cell, (void *)(uintptr_t)i);
        lv_obj_add_event_cb(cell, swatch_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        lv_obj_set_ext_click_area(cell, 6);
        (void)m3e_icon_badge_swatch(cell, s_model->spools.spools[i].color_rgb, EDITOR_SWATCH);
    }
}

void ps_spool_editor_open(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (ctx == NULL || ctx->model == NULL)
        return;
    s_model = ctx->model;
    s_pick_id = s_model->spools.active_id;
    if (s_pick_id == 0 && s_model->spools.spool_count > 0)
        s_pick_id = s_model->spools.spools[0].id;

    lv_obj_t *dialog = ps_modal_open(parent, "Spool editor");
    if (dialog == NULL)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(body, 0, 2, 2);

    s_summary = ps_ui_row(body);
    lv_obj_set_width(s_summary, LV_PCT(100));
    ps_ui_pad(s_summary, 0, 0, 3);
    repaint_summary();

    ps_ui_caption(body, "MATERIAL", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *materials = ps_ui_row(body);
    lv_obj_set_width(materials, LV_PCT(100));
    ps_ui_pad(materials, 0, 0, 1);
    for (uintptr_t i = 0; i < sizeof(k_materials) / sizeof(k_materials[0]); i++) {
        lv_obj_t *pill = m3e_button_create(materials, k_materials[i],
                                           i == 0 ? M3E_BUTTON_TONAL : M3E_BUTTON_TEXT);
        lv_obj_set_height(pill, 28);
        lv_obj_set_ext_click_area(pill, 8);
        if (i == 0)
            m3e_button_set_checked(pill, true);
        lv_obj_add_event_cb(pill, material_pressed, LV_EVENT_CLICKED, (void *)i);
    }

    ps_ui_caption(body, "FILAMENT", M3E_ROLE_ON_SURFACE_VARIANT);
    build_swatches(body);

    lv_obj_t *cancel = ps_modal_footer_button(dialog, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *eject = ps_modal_footer_button(dialog, "Eject", M3E_BUTTON_OUTLINED);
    lv_obj_t *swap = ps_modal_footer_button(dialog, "Swap", M3E_BUTTON_TONAL);
    lv_obj_t *load = ps_modal_footer_button(dialog, "Load", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_editor, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(load, load_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(swap, swap_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(eject, eject_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(load, close_editor, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(swap, close_editor, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(eject, close_editor, LV_EVENT_CLICKED, dialog);
    if (s_model->spools.active_id == 0)
        lv_obj_add_state(eject, LV_STATE_DISABLED);
    if (s_model->spools.spool_count == 0) {
        lv_obj_add_state(load, LV_STATE_DISABLED);
        lv_obj_add_state(swap, LV_STATE_DISABLED);
    }
    ps_modal_finish(dialog);
}
