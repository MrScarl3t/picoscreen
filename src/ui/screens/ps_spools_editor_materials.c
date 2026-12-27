/*
 * Purpose: Common and extended material choices for the spool editor.
 * Ownership: Editor body owns all material widgets.
 * Threading: Single UI thread, one editor at a time.
 * Lifetime: Static selection state cleared on material row deletion.
 * Related: ps_spools_editor_layout.h, ps_ui_m3_button.h.
 */
#include "core/ps_spools.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_spools_editor_layout.h"
#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>
#include <string.h>

static const char *const k_materials[] = {"PLA", "PETG", "ABS", "ASA", "TPU"};
static const char *const k_extended[] = {"NYLON", "PC", "PVA", "HIPS"};
static lv_obj_t *s_common[5], *s_extended[4], *s_more, *s_extra_row;
static char s_material[PS_SPOOL_MATERIAL_MAX];
static void (*s_changed)(const char *);

void ps_spools_editor_materials_select(const char *material) {
    if (material != s_material)
        snprintf(s_material, sizeof(s_material), "%s", material);
    for (size_t i = 0; i < sizeof(k_materials) / sizeof(k_materials[0]); i++)
        ps_ui_m3_button_set_checked(s_common[i], strcmp(k_materials[i], s_material) == 0);
    for (size_t i = 0; i < sizeof(k_extended) / sizeof(k_extended[0]); i++)
        ps_ui_m3_button_set_checked(s_extended[i], strcmp(k_extended[i], s_material) == 0);
}

static void select_material(const char *material) {
    if (!material || !material[0])
        return;
    ps_spools_editor_materials_select(material);
    if (s_changed)
        s_changed(s_material);
}

static void material_pressed(lv_event_t *event) {
    select_material(lv_event_get_user_data(event));
}

static void custom_pressed(lv_event_t *event) {
    (void)event;
    ps_spools_editor_custom_open(s_material, select_material);
}

static void more_pressed(lv_event_t *event) {
    (void)event;
    bool expand = lv_obj_is_hidden(s_extra_row);
    lv_obj_set_hidden(s_extra_row, !expand);
    for (uint32_t i = 0; i < lv_obj_get_child_count(s_extra_row); i++)
        lv_obj_set_hidden(lv_obj_get_child(s_extra_row, i), !expand);
    ps_ui_m3_button_set_label(s_more, expand ? PS_UI_TR(spool_material_less)
                                             : PS_UI_TR(spool_material_more));
}

static void deleted(lv_event_t *event) {
    (void)event;
    s_changed = NULL;
    memset(s_common, 0, sizeof(s_common));
    memset(s_extended, 0, sizeof(s_extended));
    s_more = s_extra_row = NULL;
}

static lv_obj_t *material_row(lv_obj_t *parent) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(row, 0, ps_ui_m3_compact() ? 2 : ps_ui_m3_space(1), ps_ui_m3_space(1));
    return row;
}

static void compact(lv_obj_t *button) {
    ps_ui_dense(button);
    lv_obj_set_height(button, ps_ui_m3_scale_px(ps_ui_m3_compact() ? 26 : 32));
    ps_ui_text_font(lv_obj_get_child(button, 0), ps_ui_m3_font_base(10));
    lv_obj_set_ext_click_area(button, 8);
}

void ps_spools_editor_materials_build(lv_obj_t *parent, const char *material, bool connected,
                                      lv_event_cb_t pick, void (*changed)(const char *)) {
    s_changed = changed;
    lv_obj_t *row = material_row(parent);
    lv_obj_add_event_cb(row, deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *caption = ps_ui_label(row, PS_UI_TR(spool_material_caption), PS_UI_M3_TEXT_CAPTION,
                                    PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, ps_ui_m3_font_base(10));
    lv_obj_t *pick_btn =
        ps_ui_m3_button_create(row, PS_UI_TR(spool_material_pick), PS_UI_M3_BUTTON_OUTLINED);
    compact(pick_btn);
    lv_obj_add_event_cb(pick_btn, pick, LV_EVENT_CLICKED, NULL);
    if (!connected) {
        lv_obj_add_state(pick_btn, LV_STATE_DISABLED);
        lv_obj_t *off =
            ps_ui_caption(row, PS_UI_TR(spoolman_offline), PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        ps_ui_text_font(off, ps_ui_m3_font_base(10));
    }
    lv_obj_t *bar = ps_ui_m3_connected_group_create(row);
    lv_obj_set_width(bar, LV_SIZE_CONTENT);
    for (size_t i = 0; i < sizeof(k_materials) / sizeof(k_materials[0]); i++) {
        s_common[i] = ps_ui_m3_connected_group_add(bar, k_materials[i], false, material_pressed,
                                                   (void *)k_materials[i]);
        compact(s_common[i]);
    }
    s_more = ps_ui_m3_button_create(row, PS_UI_TR(spool_material_more), PS_UI_M3_BUTTON_TEXT);
    compact(s_more);
    lv_obj_add_event_cb(s_more, more_pressed, LV_EVENT_CLICKED, NULL);
    s_extra_row = material_row(parent);
    for (size_t i = 0; i < sizeof(k_extended) / sizeof(k_extended[0]); i++) {
        s_extended[i] = ps_ui_m3_button_create(s_extra_row, k_extended[i], PS_UI_M3_BUTTON_TONAL);
        compact(s_extended[i]);
        lv_obj_add_event_cb(s_extended[i], material_pressed, LV_EVENT_CLICKED,
                            (void *)k_extended[i]);
        lv_obj_set_hidden(s_extended[i], true);
    }
    lv_obj_t *custom = ps_ui_m3_button_create(s_extra_row, PS_UI_TR(spool_material_other),
                                              PS_UI_M3_BUTTON_OUTLINED);
    compact(custom);
    lv_obj_add_event_cb(custom, custom_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_set_hidden(custom, true);
    lv_obj_set_hidden(s_extra_row, true);
    ps_spools_editor_materials_select(material);
}
