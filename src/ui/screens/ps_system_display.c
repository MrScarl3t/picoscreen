/*
 * Purpose: System display/theme subpage with live display, theme, and seed controls.
 * Ownership: Appends content to caller's container; settings state lives in model/ps_ui.
 * Threading: Single UI thread; rotation/theme/seed rebuild via lv_async_call.
 * Lifetime: Widgets are LVGL-owned; no heap state.
 * Related: ui/screens/ps_system_pages.c, ps_system_pages_int.h, ps_modal_color.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_calibration.h"
#include "ui/screens/ps_modal_color.h"
#include "ui/screens/ps_modal_reset.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/widgets/ps_ui_widgets.h"

int32_t ps_system_display_rotation(const ps_ui_model *model) {
    int32_t rotation = model ? model->rotation : 0;
    return (rotation == 90 || rotation == 180 || rotation == 270) ? rotation : 0;
}

static void refresh_async(void *unused) {
    (void)unused;
    ps_ui_rebuild();
}

static void theme_async(void *unused) {
    (void)unused;
    ps_ui_theme_toggle();
}

static void theme_selected(lv_event_t *e) {
    if (!ps_policy_allow_theme_edit() || !ps_policy_setting_key_allowed("theme.theme_mode"))
        return;
    uint32_t index = (uint32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_m3_mode_t target = index == 0 ? PS_UI_M3_MODE_DARK : PS_UI_M3_MODE_LIGHT;
    if (target != ps_ui_model_get()->theme)
        lv_async_call(theme_async, NULL);
}

static void rotation_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("ui.display_rotate"))
        return;
    int32_t rotation = (int32_t)(intptr_t)lv_event_get_user_data(e) * 90;
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, rotation);
    lv_async_call(refresh_async, NULL);
}

static int32_t diag_index(int32_t tenths) {
    static const int32_t values[] = {0, 35, 43, 50, 70};
    for (int32_t i = 0; i < 5; i++)
        if (values[i] == tenths)
            return i;
    return 0;
}

static void screen_size_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("display.screen_diagonal_in"))
        return;
    static const int32_t values[] = {0, 35, 43, 50, 70};
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 4)
        index = 0;
    ps_ui_notify_setting(PS_UI_SETTING_SCREEN_DIAGONAL, values[index]);
}

static void calibrate_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_calibration())
        return;
    ps_calibration_open();
}

static void backlight_changed(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("display.backlight"))
        return;
    lv_obj_t *label = lv_event_get_user_data(e);
    char text[32];
    int32_t value = ps_ui_m3_slider_get_value(lv_event_get_target(e));
    snprintf(text, sizeof(text), PS_UI_TR(backlight_format), (int)value);
    if (label)
        lv_label_set_text(label, text);
    lv_obj_t *slider = lv_event_get_current_target(e);
    if (!ps_ui_m3_slider_is_animating(slider) && !lv_obj_has_state(slider, LV_STATE_PRESSED) &&
        value != ps_ui_model_get()->backlight)
        ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, value);
}

static void motion_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("theme.motion_level"))
        return;
    int32_t level = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, level);
}

static void font_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("theme.font"))
        return;
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_FONT, index);
}

static void file_layout_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("ui.file_layout"))
        return;
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 3)
        index = 0;
    ps_ui_notify_setting(PS_UI_SETTING_FILE_LAYOUT, index);
}

static void console_direction_selected(lv_event_t *e) {
    int32_t direction = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_CONSOLE_DIRECTION, direction);
}

static void overview_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 3)
        index = 0;
    if (!ps_policy_setting_key_allowed("home.overview_mode"))
        return;
    ps_ui_notify_setting(PS_UI_SETTING_OVERVIEW_MODE, index);
}

static void speed_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("theme.motion_speed"))
        return;
    static const int32_t speeds[] = {70, 100, 150};
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 2)
        index = 1;
    ps_ui_notify_setting(PS_UI_SETTING_MOTION_SPEED, speeds[index]);
    ps_sys_refresh_async();
}

static bool s_policy_locked;

static void build_appearance(lv_obj_t *parent, const ps_ui_model *m) {
    ps_card_parts card = ps_sys_card(parent);
    bool dark = m->theme == PS_UI_M3_MODE_DARK;
    const char *const modes[] = {PS_UI_TR(dark), PS_UI_TR(light)};
    lv_obj_t *appearance = ps_sys_segment_row(card.body, PS_UI_TR(appearance), modes, 2,
                                              dark ? 0u : 1u, theme_selected);
    ps_sys_policy_segment(appearance, PS_UI_TR(appearance), "theme.theme_mode", &s_policy_locked);

    ps_sys_describe(ps_sys_heading(card.body, PS_UI_TR(m3_seed)), PS_UI_TR(help_seed));
    lv_obj_t *seeds = ps_ui_row(card.body);
    lv_obj_set_width(seeds, LV_PCT(100));
    lv_obj_set_flex_flow(seeds, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(seeds, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));
    (void)ps_modal_color_seed_row(seeds, ps_ui_m3_scale_px(34), ps_ui_m3_scale_px(20), true);
    (void)ps_sys_policy_gate(seeds, ps_policy_setting_key_allowed("theme.seed_color"),
                             &s_policy_locked);
}

static void build_view_mode(lv_obj_t *parent, const ps_ui_model *m) {
    ps_card_parts card = ps_sys_card(parent);
    const char *const modes[] = {PS_UI_TR(view_mode_none), PS_UI_TR(view_mode_status),
                                 PS_UI_TR(view_mode_actions), PS_UI_TR(view_mode_system)};
    uint32_t active =
        (m->overview_mode >= 0 && m->overview_mode <= 3) ? (uint32_t)m->overview_mode : 0u;
    lv_obj_t *segment = ps_sys_segment_row(card.body, PS_UI_TR(view_mode_title), modes, 4, active,
                                           overview_selected);
    ps_sys_policy_segment(segment, PS_UI_TR(view_mode_title), "home.overview_mode",
                          &s_policy_locked);
}

static void build_brightness(lv_obj_t *parent, const ps_ui_model *m) {
    ps_card_parts card = ps_sys_card(parent);
    int32_t backlight = ps_sys_clamp_range(m->backlight, 10, 100);
    char text[32];
    snprintf(text, sizeof(text), PS_UI_TR(backlight_format), (int)backlight);
    lv_obj_t *backlight_label = ps_sys_heading(card.body, text);
    ps_sys_describe(backlight_label, PS_UI_TR(help_backlight));
    lv_obj_t *slider = ps_ui_m3_slider_safe_create(card.body, 10, 100, backlight);
    lv_obj_add_event_cb(slider, backlight_changed, LV_EVENT_VALUE_CHANGED, backlight_label);
    lv_obj_add_event_cb(slider, backlight_changed, LV_EVENT_READY, backlight_label);
    (void)ps_sys_policy_gate(slider, ps_policy_setting_key_allowed("display.backlight"),
                             &s_policy_locked);
}

static void build_screen(lv_obj_t *parent, const ps_ui_model *m) {
    ps_card_parts card = ps_sys_card(parent);
    const char *const diagonals[] = {PS_UI_TR(auto), "3.5\"", "4.3\"", "5.0\"", "7.0\""};
    lv_obj_t *size_seg =
        ps_sys_segment_row(card.body, PS_UI_TR(screen_size), diagonals, 5,
                           (uint32_t)diag_index(m->screen_diagonal_tenths), screen_size_selected);
    ps_sys_policy_segment(size_seg, PS_UI_TR(screen_size), "display.screen_diagonal_in",
                          &s_policy_locked);

    static const char *const angles[] = {"0°", "90°", "180°", "270°"};
    lv_obj_t *rotation_seg =
        ps_sys_segment_row(card.body, PS_UI_TR(rotation), angles, 4,
                           (uint32_t)(ps_system_display_rotation(m) / 90), rotation_selected);
    ps_sys_policy_segment(rotation_seg, PS_UI_TR(rotation), "ui.display_rotate", &s_policy_locked);

    lv_obj_t *cal = ps_sys_action(card.body, PS_UI_TR(calibrate_touch), calibrate_pressed, NULL,
                                  PS_UI_M3_BUTTON_TONAL);
    (void)ps_sys_policy_gate(cal, ps_policy_allow_calibration(), &s_policy_locked);
}

static void build_presentation(lv_obj_t *parent, const ps_ui_model *m) {
    ps_card_parts card = ps_sys_card(parent);
    int32_t motion = ps_sys_clamp_index(m->motion_level, 0, 2, 2);
    const char *const motion_modes[] = {PS_UI_TR(off), PS_UI_TR(essential), PS_UI_TR(full)};
    lv_obj_t *motion_seg = ps_sys_segment_row(card.body, PS_UI_TR(motion), motion_modes, 3,
                                              (uint32_t)motion, motion_selected);
    ps_sys_policy_segment(motion_seg, PS_UI_TR(motion), "theme.motion_level", &s_policy_locked);

    int32_t speed = m->motion_speed;
    uint32_t speed_active = speed == 150 ? 2u : speed == 70 ? 0u : 1u;
    const char *const speed_modes[] = {PS_UI_TR(relaxed), PS_UI_TR(normal), PS_UI_TR(fast)};
    lv_obj_t *speed_seg = ps_sys_segment_row(card.body, PS_UI_TR(motion_speed), speed_modes, 3,
                                             speed_active, speed_selected);
    ps_sys_policy_segment(speed_seg, PS_UI_TR(motion_speed), "theme.motion_speed",
                          &s_policy_locked);

    int32_t font = ps_sys_clamp_index(m->font, 0, 4, 0);
    const char *const fonts[] = {PS_UI_TR(geometric), PS_UI_TR(font_sans), PS_UI_TR(font_mono),
                                 PS_UI_TR(material), PS_UI_TR(condensed)};
    lv_obj_t *font_seg =
        ps_sys_segment_row(card.body, PS_UI_TR(font), fonts, 5, (uint32_t)font, font_selected);
    ps_sys_policy_segment(font_seg, PS_UI_TR(font), "theme.font", &s_policy_locked);

    uint32_t layout = (m->file_layout <= 3u) ? (uint32_t)m->file_layout : 0u;
    const char *const layout_modes[] = {PS_UI_TR(auto), PS_UI_TR(list), "2x2", "4x2"};
    lv_obj_t *layout_seg = ps_sys_segment_row(card.body, PS_UI_TR(file_layout), layout_modes, 4,
                                              layout, file_layout_selected);
    ps_sys_policy_segment(layout_seg, PS_UI_TR(file_layout), "ui.file_layout", &s_policy_locked);

    const char *const directions[] = {PS_UI_TR(console_top_to_bottom),
                                      PS_UI_TR(console_bottom_to_top)};
    uint32_t direction = m->console_direction == PS_CONSOLE_BOTTOM_TO_TOP ? 1u : 0u;
    lv_obj_t *direction_seg = ps_sys_segment_row(card.body, PS_UI_TR(console_direction), directions,
                                                 2, direction, console_direction_selected);
    ps_sys_policy_segment(direction_seg, PS_UI_TR(console_direction), "ui.console_direction",
                          &s_policy_locked);

    ps_sys_note(card.body, PS_UI_TR(display_apply));
}

void ps_system_build_display_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    s_policy_locked = false;
    build_appearance(parent, m);
    build_view_mode(parent, m);
    build_brightness(parent, m);
    ps_system_build_display_ambient_page(parent, ctx);
    build_screen(parent, m);
    build_presentation(parent, m);
    if (s_policy_locked)
        ps_sys_note(parent, PS_UI_TR(locked_controls));
}
