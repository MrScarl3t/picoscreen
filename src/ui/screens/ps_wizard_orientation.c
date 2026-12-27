/*
 * Purpose: Builds wizard radio choices for screen orientation and size.
 * Ownership: Appends LVGL children to caller's wizard body; callbacks keep scalar args only.
 * Threading: Single UI thread; rotation/size changes defer via lv_async_call.
 * Lifetime: Radio state follows the wizard body.
 * Related: ui/screens/ps_wizard_orientation.h, ps_wizard_steps.c, ps_wizard_int.h
 */
#include "ui/screens/ps_wizard_orientation.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_wizard_int.h"
#include "ui/widgets/ps_ui_widgets.h"

static const int32_t s_diagonals[] = {0, 35, 43, 50, 70};

static void apply_async(void *unused) {
    (void)unused;
    ps_ui_rebuild();
    ps_wizard_rebuild(NULL);
}

static void rotation_selected(void *user) {
    if (!ps_policy_setting_key_allowed("ui.display_rotate"))
        return;
    int32_t rotation = (int32_t)(intptr_t)user;
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, rotation);
    lv_async_call(apply_async, NULL);
}

static int32_t diag_index(int32_t tenths) {
    for (int32_t i = 0; i < 5; i++)
        if (s_diagonals[i] == tenths)
            return i;
    return 0;
}

static void screen_size_selected(void *user) {
    if (!ps_policy_setting_key_allowed("display.screen_diagonal_in"))
        return;
    int32_t index = (int32_t)(intptr_t)user;
    ps_ui_notify_setting(PS_UI_SETTING_SCREEN_DIAGONAL, s_diagonals[index]);
    lv_async_call(ps_wizard_rebuild, NULL);
}

static lv_obj_t *orientation_choices(lv_obj_t *body) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return row;
}

static void rotation_glyph(lv_obj_t *radio, int32_t degrees) {
    bool landscape = degrees == 90 || degrees == 270;
    int32_t width = ps_ui_m3_scale_px(landscape ? 20 : 12);
    int32_t edge = ps_ui_m3_scale_px(2);
    lv_obj_t *phone = lv_obj_create(radio);
    lv_obj_set_clickable(phone, false);
    lv_obj_set_scrollable(phone, false);
    lv_obj_set_size(phone, width, ps_ui_m3_scale_px(landscape ? 12 : 20));
    ps_ui_pad(phone, 0, 0, 0);
    ps_ui_m3_style_apply_bg(phone, PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_style_apply_outline(phone, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_m3_style_apply_shape(phone, PS_UI_M3_SHAPE_XS);
    lv_obj_set_width(radio, lv_obj_get_style_width(radio, LV_PART_MAIN) + width + 4 * edge);
    lv_obj_align(phone, LV_ALIGN_RIGHT_MID, -edge, 0);
    lv_obj_t *bar = ps_ui_dot(phone, PS_UI_M3_ROLE_ON_SURFACE_VARIANT, edge);
    if (degrees == 180)
        lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, edge);
    else if (degrees == 90)
        lv_obj_align(bar, LV_ALIGN_LEFT_MID, edge, 0);
    else if (degrees == 270)
        lv_obj_align(bar, LV_ALIGN_RIGHT_MID, -edge, 0);
    else
        lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -edge);
}

void ps_wizard_build_orientation_step(lv_obj_t *body) {
    const ps_ui_model *m = ps_ui_model_get();
    bool rotation_ok = ps_policy_setting_key_allowed("ui.display_rotate");
    bool size_ok = ps_policy_setting_key_allowed("display.screen_diagonal_in");
    lv_obj_t *title = ps_ui_label(body, PS_UI_TR(screen_orientation), PS_UI_M3_TEXT_BODY,
                                  PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, ps_ui_m3_font_base(16));
    lv_obj_set_width(title, LV_PCT(100));
    ps_ui_text_center(title);
    if (!rotation_ok) {
        (void)ps_ui_label(body, PS_UI_TR(orientation_locked), PS_UI_M3_TEXT_CAPTION,
                          PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    } else {
        lv_obj_t *row = orientation_choices(body);
        ps_ui_radio_group *group = ps_ui_m3_radio_group_create(row);
        int32_t rotation = m->rotation;
        if (rotation != 90 && rotation != 180 && rotation != 270)
            rotation = 0;
        static const int32_t degrees[4] = {0, 90, 180, 270};
        const char *const names[4] = {PS_UI_TR(standard), PS_UI_TR(portrait), PS_UI_TR(inverted),
                                      PS_UI_TR(portrait)};
        for (int i = 0; i < 4; i++) {
            char label[64];
            snprintf(label, sizeof(label), "%d° %s", (int)degrees[i], names[i]);
            lv_obj_t *radio =
                ps_ui_m3_radio_create(row, group, label, rotation == degrees[i], false,
                                      rotation_selected, (void *)(intptr_t)degrees[i]);
            if (radio)
                rotation_glyph(radio, degrees[i]);
        }
    }

    lv_obj_t *size_title =
        ps_ui_label(body, PS_UI_TR(screen_size), PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(size_title, ps_ui_m3_font_base(16));
    lv_obj_set_width(size_title, LV_PCT(100));
    ps_ui_text_center(size_title);
    const char *const sizes[] = {PS_UI_TR(auto), "3.5\"", "4.3\"", "5.0\"", "7.0\""};
    lv_obj_t *row = orientation_choices(body);
    ps_ui_radio_group *group = ps_ui_m3_radio_group_create(row);
    int32_t selected = diag_index(m->screen_diagonal_tenths);
    for (int32_t i = 0; i < 5; i++)
        ps_ui_m3_radio_create(row, group, sizes[i], i == selected, !size_ok, screen_size_selected,
                              (void *)(intptr_t)i);
    if (!size_ok) {
        (void)ps_ui_label(body, PS_UI_TR(screen_size_locked), PS_UI_M3_TEXT_CAPTION,
                          PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    }
}
