/*
 * Purpose: Wizard header, capability summary, job_queue notice, and guide toggle helpers.
 * Ownership: Appends children to caller parents; guide checkbox state is one static bool.
 * Threading: Single UI thread only; callbacks update static state synchronously.
 * Lifetime: LVGL-owned widgets; guide state resets when wizard closes (no heap).
 * Related: ps_wizard.c, ps_wizard_int.h, ps_guide_tour.h, ps_ui_util.h
 */
#include "ui/screens/ps_wizard_int.h"

#include <stdio.h>

#include "core/ps_i18n.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct wizard_cap {
    uint32_t flag;
    ps_tr_key label;
} wizard_cap;

static const wizard_cap s_caps[] = {
    {PS_CAP_EXTRUDER, PS_TR_extruder},
    {PS_CAP_HEATER_BED, PS_TR_bed_heater},
    {PS_CAP_CHAMBER, PS_TR_chamber},
    {PS_CAP_PROBE, PS_TR_probe},
    {PS_CAP_BED_MESH, PS_TR_bed_mesh},
    {PS_CAP_INPUT_SHAPER, PS_TR_input_shaper},
    {PS_CAP_MPC, PS_TR_mpc},
    {PS_CAP_FILAMENT_SENSOR, PS_TR_filament_sensor},
    {PS_CAP_MMU, PS_TR_mmu},
    {PS_CAP_AFC, PS_TR_afc},
    {PS_CAP_CAMERA, PS_TR_camera},
    {PS_CAP_SPOOLMAN, PS_TR_spoolman},
    {PS_CAP_TOOLHEAD, PS_TR_toolhead},
    {PS_CAP_GCODE_MOVE, PS_TR_gcode_move},
    {PS_CAP_PRINT_STATS, PS_TR_print_stats},
    {PS_CAP_VIRTUAL_SDCARD, PS_TR_virtual_sd},
    {PS_CAP_EXCLUDE_OBJECT, PS_TR_exclude_object},
    {PS_CAP_FAN, PS_TR_fans},
    {PS_CAP_LIGHT, PS_TR_light},
    {PS_CAP_JOB_QUEUE, PS_TR_job_queue},
    {PS_CAP_HISTORY, PS_TR_history},
    {PS_CAP_POWER, PS_TR_power},
    {PS_CAP_UPDATE, PS_TR_update},
    {PS_CAP_TEMP_SENSOR, PS_TR_temp_sensors},
    {PS_CAP_PURGE_LINE, PS_TR_purge_line},
    {PS_CAP_FILAMENT_MACROS, PS_TR_filament_macros},
    {PS_CAP_DRYER, PS_TR_dryer},
};

static bool s_guide_enabled = true;

static void guide_label(bool enabled, char *text, size_t size) {
    snprintf(text, size, "%s%s", enabled ? LV_SYMBOL_OK " " : "  ", PS_UI_TR(guide_tips));
}

static void guide_toggle_cb(lv_event_t *e) {
    lv_obj_t *btn = lv_event_get_target(e);
    s_guide_enabled = !s_guide_enabled;
    char text[128];
    guide_label(s_guide_enabled, text, sizeof(text));
    ps_ui_m3_button_set_label(btn, text);
    ps_ui_m3_button_set_checked(btn, s_guide_enabled);
}

bool ps_wizard_guide_enabled(void) {
    return s_guide_enabled;
}

void ps_wizard_guide_reset(void) {
    s_guide_enabled = true;
}

lv_obj_t *ps_wizard_build_guide_toggle(lv_obj_t *parent) {
    char text[128];
    guide_label(s_guide_enabled, text, sizeof(text));
    lv_obj_t *btn = ps_ui_m3_button_create(parent, text, PS_UI_M3_BUTTON_OUTLINED);
    if (!btn)
        return NULL;
    lv_obj_set_height(btn, 48);
    lv_obj_set_ext_click_area(btn, 4);
    ps_ui_text_font(lv_obj_get_child(btn, 0),
                    ps_ui_m3_tokens_compact() ? &lv_font_montserrat_10 : &lv_font_montserrat_12);
    ps_ui_button_fit(btn);
    ps_ui_m3_button_set_checked(btn, s_guide_enabled);
    lv_obj_add_event_cb(btn, guide_toggle_cb, LV_EVENT_CLICKED, NULL);
    return btn;
}

void ps_wizard_build_header(lv_obj_t *parent, int32_t step) {
    if (!parent)
        return;
    lv_obj_t *dots = ps_ui_row(parent);
    ps_ui_pad(dots, 0, 0, ps_ui_m3_space(1));
    for (int32_t i = 1; i <= 5; i++) {
        if (i == step) {
            lv_obj_t *active = ps_ui_surface_box(dots, 8, PS_UI_M3_ROLE_PRIMARY, false);
            lv_obj_set_width(active, 28);
            lv_obj_set_clickable(active, false);
        } else {
            (void)ps_ui_dot(dots, i < step ? PS_UI_M3_ROLE_SUCCESS : PS_UI_M3_ROLE_OUTLINE_VARIANT,
                            10);
        }
    }
    char step_text[32];
    const ps_ui_model *model = ps_ui_model_get();
    const int32_t language = model != NULL ? model->language : 0;
    snprintf(step_text, sizeof(step_text), "%s %d %s 5", PS_TR(step, language), (int)step,
             PS_TR(of, language));
    lv_obj_t *label =
        ps_ui_label(parent, step_text, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, &lv_font_montserrat_12);
}

static void build_caps_row(lv_obj_t *parent, uint32_t flags) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));
    uint32_t shown = 0;
    for (size_t i = 0; i < sizeof(s_caps) / sizeof(s_caps[0]); i++) {
        if ((flags & s_caps[i].flag) == 0u)
            continue;
        lv_obj_t *chip =
            ps_ui_chip(row, ps_tr(s_caps[i].label, ps_ui_model_get()->language),
                       PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        ps_ui_text_font(chip, &lv_font_montserrat_10);
        shown++;
    }
    if (shown == 0) {
        lv_obj_t *chip =
            ps_ui_chip(row, PS_UI_TR(none_reported), PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH,
                       PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        ps_ui_text_font(chip, &lv_font_montserrat_10);
    }
}

static void build_job_queue_notice(lv_obj_t *parent) {
    lv_obj_t *notice = lv_obj_create(parent);
    lv_obj_set_scrollable(notice, false);
    lv_obj_set_width(notice, LV_PCT(100));
    lv_obj_set_height(notice, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(notice, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(notice, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(notice, ps_ui_m3_space(2), 0, ps_ui_m3_space(2));
    ps_ui_m3_style_apply_bg(notice, PS_UI_M3_ROLE_WARNING);
    ps_ui_m3_style_apply_shape(notice, PS_UI_M3_SHAPE_SM);

    lv_obj_t *icon =
        ps_ui_label(notice, LV_SYMBOL_WARNING, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_WARNING);
    ps_ui_text_font(icon, &lv_font_montserrat_12);
    lv_obj_t *msg = ps_ui_label(notice, PS_UI_TR(queue_disabled), PS_UI_M3_TEXT_CAPTION,
                                PS_UI_M3_ROLE_ON_WARNING);
    lv_obj_set_flex_grow(msg, 1);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(msg, &lv_font_montserrat_10);
}

void ps_wizard_build_finish_details(lv_obj_t *parent) {
    if (!parent)
        return;
    const ps_ui_model *model = ps_ui_model_get();
    lv_obj_t *title = ps_ui_label(parent, PS_UI_TR(detected_capabilities), PS_UI_M3_TEXT_CAPTION,
                                  PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_10);
    build_caps_row(parent, model ? model->caps.flags : 0u);
    if (!ps_ui_queue_available(model))
        build_job_queue_notice(parent);
}
