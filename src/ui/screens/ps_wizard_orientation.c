/*
 * Purpose: Builds wizard orientation step with rotation cards and Screen Size choice.
 * Ownership: Appends LVGL children to caller's wizard body; callbacks keep scalar args only.
 * Threading: Single UI thread; rotation/size changes defer via lv_async_call.
 * Lifetime: Widgets are LVGL-owned by the wizard body; no heap state.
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

static void rotation_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("ui.display_rotate"))
        return;
    int32_t rotation = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, rotation);
    lv_async_call(apply_async, NULL);
}

static int32_t diag_index(int32_t tenths) {
    for (int32_t i = 0; i < 5; i++)
        if (s_diagonals[i] == tenths)
            return i;
    return 0;
}

static void screen_size_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("display.screen_diagonal_in"))
        return;
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 4)
        index = 0;
    ps_ui_notify_setting(PS_UI_SETTING_SCREEN_DIAGONAL, s_diagonals[index]);
    lv_async_call(ps_wizard_rebuild, NULL);
}

static void phone_glyph(lv_obj_t *parent, bool active, ps_ui_m3_role_t fg, int32_t degrees) {
    lv_obj_t *phone = lv_obj_create(parent);
    lv_obj_set_scrollable(phone, false);
    bool landscape = degrees == 90 || degrees == 270;
    lv_obj_set_size(phone, ps_ui_m3_scale_px(landscape ? 20 : 12),
                    ps_ui_m3_scale_px(landscape ? 12 : 20));
    ps_ui_pad(phone, 0, 0, 0);
    ps_ui_m3_style_apply_bg(phone,
                            active ? PS_UI_M3_ROLE_PRIMARY_CONTAINER : PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_style_apply_outline(phone, fg);
    ps_ui_m3_style_apply_shape(phone, PS_UI_M3_SHAPE_XS);
    lv_obj_t *bar = ps_ui_dot(phone, fg, ps_ui_m3_scale_px(2));
    int32_t edge = ps_ui_m3_scale_px(2);
    if (degrees == 180)
        lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, edge);
    else if (degrees == 90)
        lv_obj_align(bar, LV_ALIGN_LEFT_MID, edge, 0);
    else if (degrees == 270)
        lv_obj_align(bar, LV_ALIGN_RIGHT_MID, -edge, 0);
    else
        lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -edge);
}

static void rotation_card(lv_obj_t *row, int32_t degrees, const char *name, bool active) {
    lv_obj_t *card = lv_obj_create(row);
    lv_obj_set_scrollable(card, false);
    lv_obj_set_clickable(card, true);
    lv_obj_set_height(card,
                      ps_ui_m3_tokens_compact() ? ps_ui_m3_scale_px(84) : ps_ui_m3_scale_px(96));
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card, ps_ui_m3_space(2), ps_ui_m3_space(1), 0);
    ps_ui_m3_style_apply_bg(card,
                            active ? PS_UI_M3_ROLE_PRIMARY_CONTAINER : PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_style_apply_outline(card,
                                 active ? PS_UI_M3_ROLE_PRIMARY : PS_UI_M3_ROLE_OUTLINE_VARIANT);
    ps_ui_m3_role_t fg = active ? PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER : PS_UI_M3_ROLE_ON_SURFACE;
    ps_ui_m3_role_t sub =
        active ? PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER : PS_UI_M3_ROLE_ON_SURFACE_VARIANT;
    phone_glyph(card, active, sub, degrees);
    char text[16];
    snprintf(text, sizeof(text), "%d°", (int)degrees);
    lv_obj_t *deg = ps_ui_label(card, text, PS_UI_M3_TEXT_TITLE, fg);
    ps_ui_text_font(deg, &lv_font_montserrat_20);
    (void)ps_ui_label(card, name, PS_UI_M3_TEXT_CAPTION, sub);
    lv_obj_add_event_cb(card, rotation_selected, LV_EVENT_CLICKED, (void *)(intptr_t)degrees);
}

static void disable_tree(lv_obj_t *obj) {
    if (!obj)
        return;
    lv_obj_add_state(obj, LV_STATE_DISABLED);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        lv_obj_add_state(lv_obj_get_child(obj, (int32_t)i), LV_STATE_DISABLED);
}

void ps_wizard_build_orientation_step(lv_obj_t *body) {
    const ps_ui_model *m = ps_ui_model_get();
    bool rotation_ok = ps_policy_setting_key_allowed("ui.display_rotate");
    bool size_ok = ps_policy_setting_key_allowed("display.screen_diagonal_in");
    lv_obj_t *title = ps_ui_label(body, PS_UI_TR(screen_orientation), PS_UI_M3_TEXT_BODY,
                                  PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_16);
    lv_obj_set_width(title, LV_PCT(100));
    ps_ui_text_center(title);
    if (!rotation_ok) {
        (void)ps_ui_label(body, PS_UI_TR(orientation_locked), PS_UI_M3_TEXT_CAPTION,
                          PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    } else {
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_pad(row, 0, 0, ps_ui_m3_space(2));
        int32_t rotation = m->rotation;
        if (rotation != 90 && rotation != 180 && rotation != 270)
            rotation = 0;
        static const int32_t degrees[4] = {0, 90, 180, 270};
        const char *const names[4] = {PS_UI_TR(standard), PS_UI_TR(portrait), PS_UI_TR(inverted),
                                      PS_UI_TR(portrait)};
        for (int i = 0; i < 4; i++)
            rotation_card(row, degrees[i], names[i], rotation == degrees[i]);
    }

    lv_obj_t *size_title =
        ps_ui_label(body, PS_UI_TR(screen_size), PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(size_title, &lv_font_montserrat_16);
    lv_obj_set_width(size_title, LV_PCT(100));
    ps_ui_text_center(size_title);
    const char *const sizes[] = {PS_UI_TR(auto), "3.5\"", "4.3\"", "5.0\"", "7.0\""};
    lv_obj_t *seg = ps_ui_segment(body, sizes, 5, (uint32_t)diag_index(m->screen_diagonal_tenths),
                                  screen_size_selected);
    lv_obj_set_width(seg, LV_PCT(100));
    for (uint32_t i = 0; seg && i < lv_obj_get_child_count(seg); i++)
        lv_obj_set_ext_click_area(lv_obj_get_child(seg, (int32_t)i), ps_ui_m3_scale_px(9));
    if (!size_ok) {
        disable_tree(seg);
        (void)ps_ui_label(body, PS_UI_TR(screen_size_locked), PS_UI_M3_TEXT_CAPTION,
                          PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    }
}
