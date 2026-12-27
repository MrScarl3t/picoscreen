/*
 * Purpose: Informational System subpages plus the Display ambient/AOD settings card.
 * Ownership: Appends content to the caller's subpage container; owns no retained widgets.
 * Threading: Single UI thread only; version tap toggles developer mode.
 * Lifetime: All widgets are LVGL-owned by the subpage container.
 * Related: ui/screens/ps_system_pages.c, ps_system_pages_int.h, ps_system_updates.c
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "ps_build_config.h"
#include "ui/widgets/ps_ui_widgets.h"

#include "ui/ps_ui_util.h"
#if !PS_OEM_LOCK_DEV
#include "ui/screens/ps_dev.h"
#endif
#include "ui/screens/ps_system_pages_int.h"

static void backup_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_config_ui())
        return;
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_BACKUP);
}

#if !PS_OEM_LOCK_DEV
static void version_pressed(lv_event_t *e) {
    (void)e;
    ps_dev_version_tap();
}
#endif

#if PS_TIER_ID < 3
void ps_system_build_updates_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_sys_card(parent);
    (void)ctx;
    if (!ps_policy_allow_updates_ui()) {
        ps_sys_info(card.body, PS_UI_TR(status_label), PS_UI_TR(disabled_by_policy));
        ps_sys_note(card.body, PS_UI_TR(updates_disabled_policy));
        return;
    }
    ps_sys_info(card.body, PS_UI_TR(status_label), PS_UI_TR(up_to_date));
    ps_sys_note(card.body, PS_UI_TR(updates_not_in_build));
}
#endif

void ps_system_build_about_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_sys_card(parent);
    char text[96];
    snprintf(text, sizeof(text), "v%s", PS_VERSION);
    lv_obj_t *version = ps_ui_m3_button_create(card.body, text, PS_UI_M3_BUTTON_TONAL);
    lv_obj_set_width(version, LV_SIZE_CONTENT);
    ps_ui_dense(version);
    lv_obj_set_height(version, 34);
    lv_obj_set_ext_click_area(version, 7);
#if !PS_OEM_LOCK_DEV
    if (ps_policy_allow_dev_mode())
        lv_obj_add_event_cb(version, version_pressed, LV_EVENT_CLICKED, NULL);
#endif
    ps_sys_info(card.body, PS_UI_TR(about_commit),
                PS_BUILD_COMMIT[0] ? PS_BUILD_COMMIT : PS_UI_TR(unknown));
    ps_sys_info(card.body, PS_UI_TR(about_tier), PS_TIER_NAME);
    ps_sys_info(card.body, PS_UI_TR(about_isa), PS_BUILD_ISA);
    ps_sys_info(card.body, "Moonraker",
                ctx->model->moonraker_version[0] ? ctx->model->moonraker_version
                                                 : PS_UI_TR(unknown));
    ps_sys_info(card.body, ps_firmware_name(ctx->model->firmware),
                ctx->model->klipper_version[0] ? ctx->model->klipper_version : PS_UI_TR(unknown));
    if (ps_policy_allow_config_ui()) {
        ps_card_parts backup = ps_sys_card(parent);
        ps_sys_note(backup.body, PS_UI_TR(about_backup_note));
        ps_sys_action(backup.body, PS_UI_TR(backup_restore), backup_pressed, NULL,
                      PS_UI_M3_BUTTON_TONAL);
    }
    ps_sys_info(card.body, "UI", "LVGL 9.6 / m3_factory");
}

static bool s_ambient_locked;

static void ambient_mode_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("display.ambient_mode"))
        return;
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 2)
        index = 1;
    ps_ui_notify_setting(PS_UI_SETTING_AMBIENT_MODE, index);
    ps_sys_refresh_async();
}

static void sleep_timeout_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("display.auto_sleep"))
        return;
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_AUTO_SLEEP, ps_sys_sleep_seconds(index));
    ps_sys_refresh_async();
}

static void sleep_print_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("display.sleep_during_print"))
        return;
    int32_t value = (int32_t)(intptr_t)lv_event_get_user_data(e) ? 1 : 0;
    ps_ui_notify_setting(PS_UI_SETTING_SLEEP_DURING_PRINT, value);
    ps_sys_refresh_async();
}

static void ambient_brightness_changed(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("display.ambient_brightness"))
        return;
    lv_obj_t *label = lv_event_get_user_data(e);
    char text[40];
    int32_t value = ps_ui_m3_slider_get_value(lv_event_get_target(e));
    snprintf(text, sizeof(text), PS_UI_TR(ambient_brightness), (int)value);
    if (label)
        lv_label_set_text(label, text);
    lv_obj_t *slider = lv_event_get_current_target(e);
    if (!ps_ui_m3_slider_is_animating(slider) && !lv_obj_has_state(slider, LV_STATE_PRESSED) &&
        value != ps_ui_model_get()->ambient_brightness)
        ps_ui_notify_setting(PS_UI_SETTING_AMBIENT_BRIGHTNESS, value);
}

static void pixel_shift_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("display.ambient_pixel_shift"))
        return;
    int32_t value = (int32_t)(intptr_t)lv_event_get_user_data(e) ? 1 : 0;
    ps_ui_notify_setting(PS_UI_SETTING_AMBIENT_PIXEL_SHIFT, value);
    ps_sys_refresh_async();
}

void ps_system_build_display_ambient_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    ps_card_parts card = ps_sys_card(parent);
    s_ambient_locked = false;
    int32_t ambient_mode = ps_sys_clamp_index(m->ambient_mode, 0, 2, 1);
    const char *const modes[] = {PS_UI_TR(always_awake), PS_UI_TR(black_screen),
                                 PS_UI_TR(always_on_info)};
    lv_obj_t *ambient_seg = ps_sys_segment_row(card.body, PS_UI_TR(sleep_mode), modes, 3,
                                               (uint32_t)ambient_mode, ambient_mode_selected);
    ps_sys_policy_segment(ambient_seg, PS_UI_TR(sleep_mode), "display.ambient_mode",
                          &s_ambient_locked);
    ps_sys_note(card.body, PS_UI_TR(sleep_explanation));

    const char *const delays[] = {PS_UI_TR(off), "1m", "3m", "5m", "10m", "15m", "30m"};
    int32_t sleep_index = ps_sys_sleep_index(m->auto_sleep);
    lv_obj_t *timeout_seg =
        ps_sys_segment_row(card.body, PS_UI_TR(display_timeout), delays, 7,
                           sleep_index < 0 ? 7u : (uint32_t)sleep_index, sleep_timeout_selected);
    ps_sys_policy_segment(timeout_seg, PS_UI_TR(display_timeout), "display.auto_sleep",
                          &s_ambient_locked);
    ps_sys_sleep_custom_note(card.body, m->auto_sleep);

    const char *const off_on[] = {PS_UI_TR(off), PS_UI_TR(on)};
    lv_obj_t *sleep_seg = ps_sys_segment_row(card.body, PS_UI_TR(sleep_during_print), off_on, 2,
                                             m->sleep_during_print ? 1u : 0u, sleep_print_selected);
    ps_sys_policy_segment(sleep_seg, PS_UI_TR(sleep_during_print), "display.sleep_during_print",
                          &s_ambient_locked);

    int32_t brightness = ps_sys_clamp_range(m->ambient_brightness, 10, 100);
    char text[40];
    snprintf(text, sizeof(text), PS_UI_TR(ambient_brightness), (int)brightness);
    lv_obj_t *brightness_label = ps_sys_heading(card.body, text);
    lv_obj_t *slider = ps_ui_m3_slider_safe_create(card.body, 10, 100, brightness);
    lv_obj_add_event_cb(slider, ambient_brightness_changed, LV_EVENT_VALUE_CHANGED,
                        brightness_label);
    lv_obj_add_event_cb(slider, ambient_brightness_changed, LV_EVENT_READY, brightness_label);
    (void)ps_sys_policy_gate(slider, ps_policy_setting_key_allowed("display.ambient_brightness"),
                             &s_ambient_locked);

    /* Info density is hidden until ambient mode consumes display.ambient_content. */
    lv_obj_t *shift_seg =
        ps_sys_segment_row(card.body, PS_UI_TR(pixel_shift), off_on, 2,
                           m->ambient_pixel_shift ? 1u : 0u, pixel_shift_selected);
    ps_sys_policy_segment(shift_seg, PS_UI_TR(pixel_shift), "display.ambient_pixel_shift",
                          &s_ambient_locked);
    ps_sys_note(card.body, PS_UI_TR(changes_live));
    if (s_ambient_locked)
        ps_sys_note(parent, PS_UI_TR(locked_controls));
}
