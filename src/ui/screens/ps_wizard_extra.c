/*
 * Purpose: Wizard header, capability summary, job_queue notice, and guide toggle helpers.
 * Ownership: Appends children to caller parents; guide checkbox state is one static bool.
 * Threading: Single UI thread only; callbacks update static state synchronously.
 * Lifetime: LVGL-owned widgets; guide state resets when wizard closes (no heap).
 * Related: ps_wizard.c, ps_wizard_int.h, ps_guide_tour.h, ps_ui_util.h
 */
#include "ui/screens/ps_wizard_int.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

typedef struct wizard_cap {
    uint32_t flag;
    const char *label;
} wizard_cap;

static const wizard_cap s_caps[] = {
    {PS_CAP_EXTRUDER, "Extruder"},
    {PS_CAP_HEATER_BED, "Bed Heater"},
    {PS_CAP_CHAMBER, "Chamber"},
    {PS_CAP_PROBE, "Probe"},
    {PS_CAP_BED_MESH, "Bed Mesh"},
    {PS_CAP_INPUT_SHAPER, "Input Shaper"},
    {PS_CAP_MPC, "MPC"},
    {PS_CAP_FILAMENT_SENSOR, "Filament Sensor"},
    {PS_CAP_MMU, "MMU"},
    {PS_CAP_AFC, "AFC"},
    {PS_CAP_CAMERA, "Camera"},
    {PS_CAP_SPOOLMAN, "Spoolman"},
    {PS_CAP_TOOLHEAD, "Toolhead"},
    {PS_CAP_GCODE_MOVE, "G-code Move"},
    {PS_CAP_PRINT_STATS, "Print Stats"},
    {PS_CAP_VIRTUAL_SDCARD, "Virtual SD"},
    {PS_CAP_EXCLUDE_OBJECT, "Exclude Object"},
    {PS_CAP_FAN, "Fans"},
    {PS_CAP_LIGHT, "Light"},
    {PS_CAP_JOB_QUEUE, "Job Queue"},
    {PS_CAP_HISTORY, "History"},
    {PS_CAP_POWER, "Power"},
    {PS_CAP_UPDATE, "Update"},
    {PS_CAP_TEMP_SENSOR, "Temp Sensors"},
    {PS_CAP_PURGE_LINE, "Purge Line"},
    {PS_CAP_FILAMENT_MACROS, "Filament Macros"},
    {PS_CAP_DRYER, "Dryer"},
};

static bool s_guide_enabled = true;

static const char *guide_label(bool enabled) {
    return enabled ? LV_SYMBOL_OK " Guide me with tips & tricks after setup"
                   : "  Guide me with tips & tricks after setup";
}

static void guide_toggle_cb(lv_event_t *e) {
    lv_obj_t *btn = lv_event_get_target(e);
    s_guide_enabled = !s_guide_enabled;
    m3e_button_set_label(btn, guide_label(s_guide_enabled));
    m3e_button_set_checked(btn, s_guide_enabled);
}

bool ps_wizard_guide_enabled(void) {
    return s_guide_enabled;
}

void ps_wizard_guide_reset(void) {
    s_guide_enabled = true;
}

lv_obj_t *ps_wizard_build_guide_toggle(lv_obj_t *parent) {
    lv_obj_t *btn = m3e_button_create(parent, guide_label(s_guide_enabled), M3E_BUTTON_OUTLINED);
    if (!btn)
        return NULL;
    lv_obj_set_height(btn, 48);
    lv_obj_set_ext_click_area(btn, 4);
    ps_ui_text_font(lv_obj_get_child(btn, 0),
                    m3e_tokens_compact() ? &lv_font_montserrat_10 : &lv_font_montserrat_12);
    ps_ui_button_fit(btn);
    m3e_button_set_checked(btn, s_guide_enabled);
    lv_obj_add_event_cb(btn, guide_toggle_cb, LV_EVENT_CLICKED, NULL);
    return btn;
}

void ps_wizard_build_header(lv_obj_t *parent, int32_t step) {
    if (!parent)
        return;
    lv_obj_t *dots = ps_ui_row(parent);
    ps_ui_pad(dots, 0, 0, m3e_space(1));
    for (int32_t i = 1; i <= 5; i++) {
        if (i == step) {
            lv_obj_t *active = ps_ui_flat_box(dots, 8, M3E_ROLE_PRIMARY, false);
            lv_obj_set_width(active, 28);
            lv_obj_set_clickable(active, false);
        } else {
            (void)ps_ui_dot(dots, i < step ? M3E_ROLE_SUCCESS : M3E_ROLE_OUTLINE_VARIANT, 10);
        }
    }
    char step_text[32];
    snprintf(step_text, sizeof(step_text), "Step %d of 5", (int)step);
    lv_obj_t *label = ps_ui_label(parent, step_text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, &lv_font_montserrat_12);
}

static void build_caps_row(lv_obj_t *parent, uint32_t flags) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, m3e_space(1), m3e_space(1));
    uint32_t shown = 0;
    for (size_t i = 0; i < sizeof(s_caps) / sizeof(s_caps[0]); i++) {
        if ((flags & s_caps[i].flag) == 0u)
            continue;
        lv_obj_t *chip = ps_ui_chip(row, s_caps[i].label, M3E_ROLE_SURFACE_CONTAINER_HIGH,
                                    M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_text_font(chip, &lv_font_montserrat_10);
        shown++;
    }
    if (shown == 0) {
        lv_obj_t *chip = ps_ui_chip(row, "None reported", M3E_ROLE_SURFACE_CONTAINER_HIGH,
                                    M3E_ROLE_ON_SURFACE_VARIANT);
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
    ps_ui_pad(notice, m3e_space(2), 0, m3e_space(2));
    m3e_style_apply_bg(notice, M3E_ROLE_WARNING);
    m3e_style_apply_shape(notice, M3E_SHAPE_SM);

    lv_obj_t *icon = ps_ui_label(notice, LV_SYMBOL_WARNING, M3E_TEXT_CAPTION, M3E_ROLE_ON_WARNING);
    ps_ui_text_font(icon, &lv_font_montserrat_12);
    lv_obj_t *msg = ps_ui_label(
        notice,
        "Job Queue disabled in moonraker.conf - add [job_queue] to enable print queueing, "
        "otherwise History-only mode will be used",
        M3E_TEXT_CAPTION, M3E_ROLE_ON_WARNING);
    lv_obj_set_flex_grow(msg, 1);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(msg, &lv_font_montserrat_10);
}

void ps_wizard_build_finish_details(lv_obj_t *parent) {
    if (!parent)
        return;
    const ps_ui_model *model = ps_ui_model_get();
    lv_obj_t *title =
        ps_ui_label(parent, "Detected capabilities:", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_10);
    build_caps_row(parent, model ? model->caps.flags : 0u);
    if (!ps_ui_queue_available(model))
        build_job_queue_notice(parent);
}
