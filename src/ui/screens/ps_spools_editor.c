/*
 * Purpose: Edit spool drafts, save locally, and apply Spoolman load, swap, or eject.
 * Ownership: Builds one modal subtree under the caller's layer; borrows the retained UI model.
 * Threading: Single UI thread only; callbacks fire in the LVGL loop.
 * Lifetime: LVGL-owned modal widgets; pick/remaining state reset on each open.
 * Related: ui/screens/ps_spools_editor.h, ps_spools_host.h, ps_spools_remaining.h
 */
#include "ui/screens/ps_spools_editor.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_spools_color_grid.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_spools_pick.h"
#include "ui/screens/ps_spools_remaining.h"
#include <stdio.h>
#include <string.h>
void ps_spools_editor_build_group(lv_obj_t *, const char *, lv_event_cb_t, lv_obj_t **);
void ps_spools_editor_style_footer(lv_obj_t *, m3e_role_t);
void ps_spools_editor_color_grid(lv_obj_t *, uint32_t, ps_spool_color_pick_cb);
void ps_spools_editor_summary(lv_obj_t *, uint32_t, const char *, const char *, const char *,
                              unsigned, float);
void ps_spools_editor_custom_open(const char *, void (*)(const char *));
static const char *const k_materials[] = {"PLA", "PETG", "ABS", "ASA", "TPU"};
static const char *const k_extended_materials[] = {"NYLON", "PC", "PVA", "HIPS"};
static const ps_ui_model *s_model;
static lv_obj_t *s_summary, *s_group_btn;
static lv_obj_t *s_material_btns[5];
static lv_obj_t *s_more_btn, *s_custom_material;
static lv_obj_t *s_extended_btns[4];
static bool s_materials_extended;
static char s_material[PS_SPOOL_MATERIAL_MAX];
static uint32_t s_rgb;
static uint8_t s_group;
static uint8_t s_slot_index;
static uint32_t s_pick_id;
static lv_obj_t *s_dialog;
static void editor_deleted(lv_event_t *e) {
    (void)e;
    s_dialog = NULL;
    s_model = NULL;
    s_summary = NULL;
    memset(s_material_btns, 0, sizeof(s_material_btns));
    s_group_btn = NULL;
    s_more_btn = NULL;
    s_custom_material = NULL;
    s_materials_extended = false;
    memset(s_extended_btns, 0, sizeof(s_extended_btns));
}
static void close_editor(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}
static const ps_spool *picked_spool(const ps_spool_host_slot *slot) {
    const ps_spool *spool = s_pick_id != 0 ? ps_spools_find(&s_model->spools, s_pick_id) : NULL;
    if (!spool && slot && slot->source_spool_id != 0)
        spool = ps_spools_find(&s_model->spools, slot->source_spool_id);
    return spool;
}
static void repaint_summary(void) {
    if (!s_summary || !s_model)
        return;
    const ps_spool_host_slot *slot = ps_spools_host_at(s_slot_index);
    const ps_spool *spool = picked_spool(slot);
    const char *title = spool && spool->name[0] ? spool->name : (slot ? slot->label : "Slot");
    ps_spools_editor_summary(s_summary, s_rgb, title, s_material,
                             ps_spools_host_group_label(s_group), ps_spools_remaining_pct(),
                             ps_spools_remaining_grams());
}
static void remaining_changed(void *user) {
    (void)user;
    repaint_summary();
}
static void color_picked(uint32_t rgb, void *user) {
    (void)user;
    s_rgb = rgb;
    repaint_summary();
}
static void refresh_materials(void) {
    for (uint32_t i = 0; i < sizeof(k_materials) / sizeof(k_materials[0]); i++)
        if (s_material_btns[i])
            m3e_button_set_checked(s_material_btns[i], strcmp(k_materials[i], s_material) == 0);
}
static void custom_material_changed(const char *text) {
    if (!text || !text[0])
        return;
    snprintf(s_material, sizeof(s_material), "%s", text);
    refresh_materials();
    ps_spools_remaining_set_material(s_material);
    repaint_summary();
}
static void custom_material_pressed(lv_event_t *e) {
    (void)e;
    ps_spools_editor_custom_open(s_material, custom_material_changed);
}
static void more_pressed(lv_event_t *e) {
    (void)e;
    s_materials_extended = !s_materials_extended;
    if (s_more_btn)
        m3e_button_set_label(s_more_btn, s_materials_extended ? "Less" : "More");
    if (s_custom_material)
        lv_obj_set_hidden(s_custom_material, !s_materials_extended);
    for (uint32_t i = 0; i < sizeof(s_extended_btns) / sizeof(s_extended_btns[0]); i++)
        if (s_extended_btns[i])
            lv_obj_set_hidden(s_extended_btns[i], !s_materials_extended);
}
static void extended_material_pressed(lv_event_t *e) {
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    if (index >= sizeof(k_extended_materials) / sizeof(k_extended_materials[0]))
        return;
    snprintf(s_material, sizeof(s_material), "%s", k_extended_materials[index]);
    refresh_materials();
    ps_spools_remaining_set_material(s_material);
    repaint_summary();
}
static void material_pressed(lv_event_t *e) {
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    if (index >= sizeof(k_materials) / sizeof(k_materials[0]))
        return;
    snprintf(s_material, sizeof(s_material), "%s", k_materials[index]);
    refresh_materials();
    ps_spools_remaining_set_material(s_material);
    repaint_summary();
}
static void quick_picked(const ps_spool *spool, void *user) {
    (void)user;
    if (!spool)
        return;
    s_rgb = spool->color_rgb;
    s_pick_id = spool->id;
    if (spool->material[0] != '\0')
        snprintf(s_material, sizeof(s_material), "%s", spool->material);
    refresh_materials();
    ps_spools_color_grid_select(s_rgb);
    float grams, total;
    ps_spools_remaining_derive(ps_spools_host_at(s_slot_index), spool, &grams, &total);
    ps_spools_remaining_set_material(s_material);
    ps_spools_remaining_set_values(grams, total);
    repaint_summary();
}
static void pick_pressed(lv_event_t *e) {
    (void)e;
    if (!s_model || !ps_spools_host_connected(&s_model->spools))
        return;
    ps_spools_pick_open(ps_ui_layer(), ps_ui_ctx_get(), quick_picked, NULL);
}
static void group_pressed(lv_event_t *e) {
    (void)e;
    s_group = (uint8_t)((s_group + 1) % (uint8_t)PS_SPOOL_GROUP_COUNT);
    m3e_button_set_label(s_group_btn, ps_spools_host_group_label(s_group));
    repaint_summary();
}
static bool intent_actions_ready(void) {
    return ps_ui_intent_control() && s_model && ps_spools_host_online(&s_model->spools);
}
static void submit_and_close(lv_event_t *e, ps_command_intent intent) {
    ps_err_t error = ps_ui_intent_submit(intent);
    if (error == PS_OK || error == PS_ERR_CONFIRM_REQUIRED)
        close_editor(e);
}
static void load_pressed(lv_event_t *e) {
    if (s_pick_id != 0 && intent_actions_ready())
        submit_and_close(e, ps_intent_spool_load(s_pick_id));
}
static void swap_pressed(lv_event_t *e) {
    if (s_pick_id != 0 && intent_actions_ready())
        submit_and_close(e, ps_intent_set_spool(s_pick_id));
}
static void eject_pressed(lv_event_t *e) {
    if (ps_ui_intent_control())
        submit_and_close(e, ps_intent_spool_unload());
}
static void save_pressed(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    float remaining = ps_spools_remaining_touched() ? ps_spools_remaining_grams() : -1.0f;
    if (!ps_spools_host_save(s_slot_index, s_material, s_rgb, s_group, remaining))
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
    ps_ui_pad(row, 0, 4, 4);
    lv_obj_t *caption = ps_ui_label(row, "MATERIAL", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    bool connected = s_model && ps_spools_host_connected(&s_model->spools);
    lv_obj_t *pick = m3e_button_create(row, "Spoolman Pick", M3E_BUTTON_OUTLINED);
    lv_obj_set_height(pick, m3e_scale_px(32));
    ps_ui_text_font(lv_obj_get_child(pick, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(pick, 8);
    lv_obj_add_event_cb(pick, pick_pressed, LV_EVENT_CLICKED, NULL);
    if (!connected) {
        lv_obj_add_state(pick, LV_STATE_DISABLED);
        lv_obj_t *off = ps_ui_caption(row, "Spoolman offline", M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_text_font(off, &lv_font_montserrat_10);
    }
    lv_obj_t *bar = m3e_connected_group_create(row);
    for (uintptr_t i = 0; i < sizeof(k_materials) / sizeof(k_materials[0]); i++) {
        lv_obj_t *pill =
            m3e_connected_group_add(bar, k_materials[i], false, material_pressed, (void *)i);
        lv_obj_set_height(pill, m3e_scale_px(30));
        ps_ui_text_font(lv_obj_get_child(pill, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(pill, 9);
        s_material_btns[i] = pill;
    }
    s_more_btn = m3e_button_create(row, "More", M3E_BUTTON_TEXT);
    lv_obj_set_height(s_more_btn, m3e_scale_px(30));
    ps_ui_text_font(lv_obj_get_child(s_more_btn, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(s_more_btn, 9);
    lv_obj_add_event_cb(s_more_btn, more_pressed, LV_EVENT_CLICKED, NULL);
    for (uintptr_t i = 0; i < sizeof(k_extended_materials) / sizeof(k_extended_materials[0]); i++) {
        lv_obj_t *pill = m3e_button_create(row, k_extended_materials[i], M3E_BUTTON_TEXT);
        lv_obj_set_height(pill, m3e_scale_px(30));
        ps_ui_text_font(lv_obj_get_child(pill, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(pill, 9);
        lv_obj_add_event_cb(pill, extended_material_pressed, LV_EVENT_CLICKED, (void *)i);
        lv_obj_set_hidden(pill, true);
        s_extended_btns[i] = pill;
    }
    s_custom_material = m3e_button_create(row, "Custom", M3E_BUTTON_OUTLINED);
    lv_obj_set_height(s_custom_material, m3e_scale_px(30));
    lv_obj_add_event_cb(s_custom_material, custom_material_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_set_hidden(s_custom_material, true);
    refresh_materials();
}
void ps_spool_editor_open_slot(lv_obj_t *parent, const ps_ui_ctx *ctx, uint8_t slot_index) {
    if (s_dialog || !ctx || !ctx->model)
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
    if (s_pick_id == 0 && s_model->spools.spool_count > 0)
        s_pick_id =
            s_model->spools.active_id ? s_model->spools.active_id : s_model->spools.spools[0].id;
    float rem_g, rem_total;
    ps_spools_remaining_derive(slot, picked_spool(slot), &rem_g, &rem_total);
    lv_obj_t *dialog = ps_modal_open(parent, "Spool editor");
    if (!dialog)
        return;
    s_dialog = dialog;
    lv_obj_add_event_cb(dialog, editor_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = m3e_modal_body(dialog);
    ps_ui_pad(body, 0, 4, 4);
    ps_ui_scrollbar_gutter(body);
    s_summary = ps_ui_row(body);
    lv_obj_set_size(s_summary, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_pad(s_summary, 0, 4, 4);
    build_materials(body);
    ps_spools_editor_color_grid(body, s_rgb, color_picked);
    ps_spools_editor_build_group(body, ps_spools_host_group_label(s_group), group_pressed,
                                 &s_group_btn);
    ps_spools_remaining_build(body, s_material, rem_g, rem_total, remaining_changed, NULL);
    repaint_summary();
    lv_obj_t *cancel = ps_modal_footer_button(dialog, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *eject = ps_modal_footer_button(dialog, "Eject", M3E_BUTTON_OUTLINED);
    lv_obj_t *swap = ps_modal_footer_button(dialog, "Swap", M3E_BUTTON_TONAL);
    lv_obj_t *load = ps_modal_footer_button(dialog, "Load", M3E_BUTTON_FILLED);
    lv_obj_t *save = ps_modal_footer_button(dialog, PS_UI_TR(save), M3E_BUTTON_PILL);
    lv_obj_set_width(save, m3e_scale_px(96));
    lv_obj_set_flex_flow(m3e_modal_footer(dialog), LV_FLEX_FLOW_ROW_WRAP);
    ps_spools_editor_style_footer(cancel, M3E_ROLE_PRIMARY);
    ps_spools_editor_style_footer(eject, M3E_ROLE_ON_SURFACE);
    ps_spools_editor_style_footer(swap, M3E_ROLE_ON_PRIMARY_CONTAINER);
    ps_spools_editor_style_footer(load, M3E_ROLE_ON_PRIMARY);
    ps_spools_editor_style_footer(save, M3E_ROLE_ON_PRIMARY);
    lv_obj_add_event_cb(cancel, close_editor, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(load, load_pressed, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(swap, swap_pressed, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(eject, eject_pressed, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(save, save_pressed, LV_EVENT_CLICKED, dialog);
    if (s_model->spools.active_id == 0 || !ps_ui_intent_control())
        lv_obj_add_state(eject, LV_STATE_DISABLED);
    if (!intent_actions_ready()) {
        lv_obj_add_state(load, LV_STATE_DISABLED);
        lv_obj_add_state(swap, LV_STATE_DISABLED);
    }
    ps_modal_finish(dialog);
}
