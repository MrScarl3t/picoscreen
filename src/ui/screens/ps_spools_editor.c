/*
 * Purpose: Spools editor modal: 13 filament presets, custom HSL picker, material/group draft,
 *          host-local Save, and Load / Swap / Eject intents when Spoolman spools exist.
 * Ownership: Builds one modal subtree under the caller's layer; borrows the retained UI model.
 * Threading: Single UI thread only; callbacks fire in the LVGL loop.
 * Lifetime: LVGL-owned modal widgets; pick state is static and reset on each open.
 * Related: ui/screens/ps_spools_editor.h, ps_spools_host.h, ps_modal_spool_color.h
 */
#include "ui/screens/ps_spools_editor.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_spools_color_grid.h"
#include "ui/screens/ps_spools_host.h"

static const char *const k_materials[] = {"PLA", "PETG", "ABS", "ASA", "TPU"};

static const ps_ui_model *s_model;
static lv_obj_t *s_summary;
static lv_obj_t *s_material_btns[5];
static lv_obj_t *s_group_btn;
static char s_material[PS_SPOOL_MATERIAL_MAX];
static uint32_t s_rgb;
static uint8_t s_group;
static uint8_t s_slot_index;
static uint32_t s_pick_id;

static void close_editor(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void repaint_summary(void) {
    if (!s_summary || !s_model)
        return;
    lv_obj_clean(s_summary);
    const ps_spool_host_slot *slot = ps_spools_host_at(s_slot_index);
    uint8_t pct = slot && slot->present && slot->has_pct ? slot->pct : 100;
    (void)ps_ui_color_swatch(s_summary, s_rgb, 30);
    lv_obj_t *col = ps_ui_col(s_summary);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_width(col, 0);
    const ps_spool *spool = NULL;
    if (slot && slot->source_spool_id != 0)
        spool = ps_spools_find(&s_model->spools, slot->source_spool_id);
    const char *title = spool && spool->name[0] ? spool->name : (slot ? slot->label : "Slot");
    lv_obj_t *name = ps_ui_label(col, title, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(name, &lv_font_montserrat_12);
    ps_ui_fit(name);
    char line[80];
    snprintf(line, sizeof(line), "%s • %s • %u%%", s_material[0] ? s_material : "PLA",
             ps_spools_host_group_label(s_group), (unsigned)pct);
    lv_obj_t *detail = ps_ui_caption(col, line, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(detail, &lv_font_montserrat_10);
    ps_ui_fit(detail);
}

static void color_picked(uint32_t rgb, void *user) {
    (void)user;
    s_rgb = rgb;
    repaint_summary();
}

static void material_pressed(lv_event_t *e) {
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    if (index >= sizeof(k_materials) / sizeof(k_materials[0]))
        return;
    snprintf(s_material, sizeof(s_material), "%s", k_materials[index]);
    for (uint32_t i = 0; i < sizeof(k_materials) / sizeof(k_materials[0]); i++)
        m3e_button_set_checked(s_material_btns[i], i == index);
    repaint_summary();
}

static void group_pressed(lv_event_t *e) {
    (void)e;
    s_group = (uint8_t)((s_group + 1) % (uint8_t)PS_SPOOL_GROUP_COUNT);
    m3e_button_set_label(s_group_btn, ps_spools_host_group_label(s_group));
    repaint_summary();
}

static void load_pressed(lv_event_t *e) {
    (void)e;
    if (s_pick_id != 0)
        (void)ps_ui_intent_submit(ps_intent_spool_load(s_pick_id));
}

static void swap_pressed(lv_event_t *e) {
    (void)e;
    if (s_pick_id != 0)
        (void)ps_ui_intent_submit(ps_intent_set_spool(s_pick_id));
}

static void eject_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_spool_unload());
}

static void save_pressed(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    if (!ps_spools_host_save(s_slot_index, s_material, s_rgb, s_group))
        return;
    m3e_modal_close(dialog);
    ps_ui_refresh_screen();
    ps_ui_toast_show("Spool configuration saved", 2200, false);
}

static void build_materials(lv_obj_t *parent) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, 1);
    lv_obj_t *caption = ps_ui_label(row, "MATERIAL", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    for (uintptr_t i = 0; i < sizeof(k_materials) / sizeof(k_materials[0]); i++) {
        lv_obj_t *pill = m3e_button_create(row, k_materials[i], M3E_BUTTON_TEXT);
        lv_obj_set_height(pill, 30);
        ps_ui_text_font(lv_obj_get_child(pill, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(pill, 9);
        m3e_button_set_checked(pill, strcmp(k_materials[i], s_material) == 0);
        lv_obj_add_event_cb(pill, material_pressed, LV_EVENT_CLICKED, (void *)i);
        s_material_btns[i] = pill;
    }
}

static void build_group(lv_obj_t *parent) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *caption =
        ps_ui_label(row, "INFINITE GROUP", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    s_group_btn = m3e_button_create(row, ps_spools_host_group_label(s_group), M3E_BUTTON_TONAL);
    lv_obj_set_height(s_group_btn, 30);
    ps_ui_text_font(lv_obj_get_child(s_group_btn, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(s_group_btn, 9);
    lv_obj_add_event_cb(s_group_btn, group_pressed, LV_EVENT_CLICKED, NULL);
}

void ps_spool_editor_open_slot(lv_obj_t *parent, const ps_ui_ctx *ctx, uint8_t slot_index) {
    if (!ctx || ctx->model == NULL)
        return;
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || ps_spools_host_count() == 0)
        return;
    if (slot_index >= ps_spools_host_count())
        slot_index = 0;
    const ps_spool_host_slot *slot = ps_spools_host_at(slot_index);
    if (!slot)
        return;
    s_model = ctx->model;
    s_slot_index = slot_index;
    const char *initial_material = slot->material;
    if (initial_material[0] == '\0' || strcmp(initial_material, "Loaded") == 0)
        initial_material = "PLA";
    snprintf(s_material, sizeof(s_material), "%s", initial_material);
    s_rgb = slot->rgb != 0 ? slot->rgb : ps_spools_color_grid_default();
    s_group = slot->group < PS_SPOOL_GROUP_COUNT ? slot->group : PS_SPOOL_GROUP_OFF;
    s_pick_id = slot->source_spool_id;
    if (s_pick_id == 0 && s_model->spools.spool_count > 0) {
        s_pick_id = s_model->spools.active_id;
        if (s_pick_id == 0)
            s_pick_id = s_model->spools.spools[0].id;
    }
    memset(s_material_btns, 0, sizeof(s_material_btns));

    lv_obj_t *dialog = ps_modal_open(parent, "Spool editor");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(body, 0, 1, 1);

    s_summary = ps_ui_row(body);
    lv_obj_set_width(s_summary, LV_PCT(100));
    lv_obj_set_flex_align(s_summary, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(s_summary, 0, 0, 2);

    build_materials(body);
    lv_obj_t *filament = ps_ui_row(body);
    lv_obj_set_width(filament, LV_PCT(100));
    lv_obj_set_flex_align(filament, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_pad(filament, 0, 0, 1);
    lv_obj_t *filament_caption =
        ps_ui_label(filament, "FILAMENT", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(filament_caption, &lv_font_montserrat_10);
    lv_obj_t *grid_col = ps_ui_col(filament);
    lv_obj_set_flex_grow(grid_col, 1);
    lv_obj_set_width(grid_col, 0);
    ps_spools_color_grid_build(grid_col, s_rgb, color_picked, NULL);
    build_group(body);
    repaint_summary();

    lv_obj_t *cancel = ps_modal_footer_button(dialog, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *eject = ps_modal_footer_button(dialog, "Eject", M3E_BUTTON_OUTLINED);
    lv_obj_t *swap = ps_modal_footer_button(dialog, "Swap", M3E_BUTTON_TONAL);
    lv_obj_t *load = ps_modal_footer_button(dialog, "Load", M3E_BUTTON_FILLED);
    lv_obj_t *save = ps_modal_footer_button(dialog, "Save", M3E_BUTTON_PILL);
    lv_obj_add_event_cb(cancel, close_editor, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(load, load_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(swap, swap_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(eject, eject_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(load, close_editor, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(swap, close_editor, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(eject, close_editor, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(save, save_pressed, LV_EVENT_CLICKED, dialog);
    if (s_model->spools.active_id == 0)
        lv_obj_add_state(eject, LV_STATE_DISABLED);
    if (s_model->spools.spool_count == 0) {
        lv_obj_add_state(load, LV_STATE_DISABLED);
        lv_obj_add_state(swap, LV_STATE_DISABLED);
    }
    ps_modal_finish(dialog);
}

void ps_spool_editor_open(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!ctx || ctx->model == NULL)
        return;
    if (ps_spools_host_count() == 0)
        ps_spools_host_sync(&ctx->model->spools, ctx->model->toolheads, false);
    uint8_t index = 0;
    uint32_t active = ctx->model->spools.active_id;
    if (active != 0) {
        for (uint8_t i = 0; i < ps_spools_host_count(); i++) {
            const ps_spool_host_slot *slot = ps_spools_host_at(i);
            if (slot && slot->source_spool_id == active) {
                index = i;
                break;
            }
        }
    }
    ps_spool_editor_open_slot(parent, ctx, index);
}
