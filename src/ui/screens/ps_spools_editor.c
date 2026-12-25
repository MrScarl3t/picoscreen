/*
 * Purpose: Edit spool drafts, save locally, and apply Spoolman load, swap, or eject.
 * Ownership: Builds one modal subtree under the caller's layer; borrows the retained UI model.
 * Threading: Single UI thread only; callbacks fire in the LVGL loop.
 * Lifetime: LVGL-owned modal widgets; pick/remaining state reset on each open.
 * Related: ui/screens/ps_spools_editor.h, ps_spools_host.h, ps_spools_remaining.h
 */
#include "ui/screens/ps_spools_editor.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_spools_color_grid.h"
#include "ui/screens/ps_spools_editor_layout.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_spools_pick.h"
#include "ui/screens/ps_spools_remaining.h"
#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>
#include <string.h>
static const ps_ui_model *s_model;
static lv_obj_t *s_summary, *s_group_btn;
static char s_material[PS_SPOOL_MATERIAL_MAX];
static uint32_t s_rgb;
static uint8_t s_group;
static uint8_t s_slot_index;
static uint32_t s_pick_id;
static bool s_pick_changed;
static lv_obj_t *s_dialog;
static void editor_deleted(lv_event_t *e) {
    (void)e;
    s_dialog = NULL;
    s_model = NULL;
    s_summary = NULL;
    s_group_btn = NULL;
}
static void close_editor(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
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
    const char *title =
        spool && spool->name[0] ? spool->name : (slot ? slot->label : PS_UI_TR(spool_slot));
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
static void material_changed(const char *text) {
    if (!text || !text[0])
        return;
    snprintf(s_material, sizeof(s_material), "%s", text);
    ps_spools_remaining_set_material(s_material);
    repaint_summary();
}
static void quick_picked(const ps_spool *spool, void *user) {
    (void)user;
    if (!spool)
        return;
    s_rgb = spool->color_rgb;
    s_pick_id = spool->id;
    s_pick_changed = true;
    if (spool->material[0] != '\0')
        snprintf(s_material, sizeof(s_material), "%s", spool->material);
    ps_spools_editor_materials_select(s_material);
    ps_spools_color_grid_select(s_rgb);
    float grams, total;
    ps_spools_remaining_derive(NULL, spool, &grams, &total);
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
    ps_ui_m3_button_set_label(s_group_btn, ps_spools_host_group_label(s_group));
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
    const ps_spool_host_slot *slot = ps_spools_host_at(s_slot_index);
    float remaining =
        (ps_spools_remaining_touched() || s_pick_changed) ? ps_spools_remaining_grams() : -1.0f;
    uint32_t source = (s_pick_changed || (slot && slot->source_spool_id != 0)) ? s_pick_id : 0;
    if (!ps_spools_host_save_with_source(s_slot_index, s_material, s_rgb, s_group, remaining,
                                         source))
        return;
    ps_ui_m3_modal_close(dialog);
    ps_ui_refresh_screen();
    ps_ui_toast_show(PS_UI_TR(spool_config_saved), 2200, false);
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
    s_pick_changed = false;
    if (s_pick_id == 0 && s_model->spools.spool_count > 0)
        s_pick_id =
            s_model->spools.active_id ? s_model->spools.active_id : s_model->spools.spools[0].id;
    float rem_g, rem_total;
    ps_spools_remaining_derive(slot, picked_spool(slot), &rem_g, &rem_total);
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(spool_editor_title));
    if (!dialog)
        return;
    s_dialog = dialog;
    lv_obj_add_event_cb(dialog, editor_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    ps_spools_editor_prepare(dialog);
    s_summary = ps_ui_row(body);
    lv_obj_set_size(s_summary, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_pad(s_summary, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));
    ps_spools_editor_materials_build(body, s_material, ps_spools_host_connected(&s_model->spools),
                                     pick_pressed, material_changed);
    ps_spools_editor_color_grid(body, s_rgb, color_picked);
    ps_spools_editor_build_group(body, ps_spools_host_group_label(s_group), group_pressed,
                                 &s_group_btn);
    ps_spools_remaining_build(body, s_material, rem_g, rem_total, remaining_changed, NULL);
    repaint_summary();
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *eject =
        ps_modal_footer_button(dialog, PS_UI_TR(spool_eject), PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_t *swap = ps_modal_footer_button(dialog, PS_UI_TR(spool_swap), PS_UI_M3_BUTTON_TONAL);
    lv_obj_t *load = ps_modal_footer_button(dialog, PS_UI_TR(spool_load), PS_UI_M3_BUTTON_FILLED);
    lv_obj_t *save = ps_modal_footer_button(dialog, PS_UI_TR(save), PS_UI_M3_BUTTON_PILL);
    lv_obj_set_width(save, ps_ui_m3_scale_px(96));
    lv_obj_set_flex_flow(ps_ui_m3_modal_footer(dialog), LV_FLEX_FLOW_ROW_WRAP);
    ps_spools_editor_style_footer(cancel, PS_UI_M3_ROLE_PRIMARY);
    ps_spools_editor_style_footer(eject, PS_UI_M3_ROLE_ON_SURFACE);
    ps_spools_editor_style_footer(swap, PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
    ps_spools_editor_style_footer(load, PS_UI_M3_ROLE_ON_PRIMARY);
    ps_spools_editor_style_footer(save, PS_UI_M3_ROLE_ON_PRIMARY);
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
