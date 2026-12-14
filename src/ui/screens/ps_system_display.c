/*
 * Purpose: System display/theme and network subpages with live display/preview controls.
 * Ownership: Appends content to the caller's subpage container; UI choices are file-static.
 * Threading: Single UI thread; rotation/theme/seed rebuild via lv_async_call.
 * Lifetime: Widgets are LVGL-owned; no heap state.
 * Related: ui/screens/ps_system_pages.c, ps_system_pages_int.h, ps_system_pages.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"

typedef struct seed_spec {
    const char *name;
    uint8_t r;
    uint8_t g;
    uint8_t b;
} seed_spec;

/* Seed presets mirrored by the reference palette swatches (decimal components). */
static const seed_spec s_seeds[] = {
    {"Purple", 103, 80, 164},
    {"Ocean", 59, 130, 246},
    {"Forest", 0, 137, 123},
    {"Amber", 180, 83, 9},
};

static int32_t s_rotation = -1;
static int32_t s_backlight = -1;
static int32_t s_motion = -1;
static uint32_t s_seed_arg;

static uint32_t seed_rgb(const seed_spec *seed) {
    return ((uint32_t)seed->r << 16) | ((uint32_t)seed->g << 8) | (uint32_t)seed->b;
}

int32_t ps_system_display_rotation(const ps_ui_model *model) {
    if (s_rotation < 0) {
        int32_t applied = model ? model->rotation : 0;
        s_rotation = (applied == 90 || applied == 180 || applied == 270) ? applied : 0;
    }
    return s_rotation;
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
    uint32_t index = (uint32_t)(intptr_t)lv_event_get_user_data(e);
    m3e_mode_t target = index == 0 ? M3E_MODE_DARK : M3E_MODE_LIGHT;
    if (target != ps_ui_model_get()->theme)
        lv_async_call(theme_async, NULL);
}

static void seed_async(void *unused) {
    (void)unused;
    ps_ui_set_seed(s_seed_arg);
}

static void seed_pressed(lv_event_t *e) {
    s_seed_arg = (uint32_t)(intptr_t)lv_event_get_user_data(e);
    lv_async_call(seed_async, NULL);
}

static void rotation_selected(lv_event_t *e) {
    s_rotation = (int32_t)(intptr_t)lv_event_get_user_data(e) * 90;
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, s_rotation);
    lv_async_call(refresh_async, NULL);
}

static void backlight_changed(lv_event_t *e) {
    lv_obj_t *label = lv_event_get_user_data(e);
    char text[32];
    s_backlight = m3e_slider_get_value(lv_event_get_target(e));
    snprintf(text, sizeof(text), "Backlight %d%%", (int)s_backlight);
    if (label)
        lv_label_set_text(label, text);
    ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, s_backlight);
}

static void motion_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    s_motion = 2 - index;
    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, s_motion);
}

static void add_seed(lv_obj_t *row, const seed_spec *seed) {
    uint32_t rgb = seed_rgb(seed);
    bool active = rgb == (ps_ui_model_get()->seed & 16777215u);
    lv_obj_t *button =
        ps_ui_flat_box(row, 34, active ? M3E_ROLE_PRIMARY_CONTAINER : M3E_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(button, 34);
    ps_ui_color_swatch(button, rgb, 20);
    lv_obj_set_ext_click_area(button, 6);
    lv_obj_add_event_cb(button, seed_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)rgb);
}

void ps_system_build_display_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    bool dark = m->theme == M3E_MODE_DARK;
    if (s_backlight < 0) {
        int32_t value = m->backlight;
        if (value < 10)
            value = 100;
        if (value > 100)
            value = 100;
        s_backlight = value;
    }
    if (s_motion < 0) {
        int32_t level = m->motion_level;
        if (level < 0 || level > 2)
            level = 2;
        s_motion = level;
    }

    ps_card_parts card = ps_sys_card(parent);
    lv_obj_t *appearance =
        ps_ui_label(card.body, "Appearance", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(appearance, &lv_font_montserrat_12);
    static const char *const modes[] = {"Dark", "Light"};
    lv_obj_t *mode = ps_ui_segment(card.body, modes, 2, dark ? 0 : 1, theme_selected);
    lv_obj_set_width(mode, LV_PCT(100));

    lv_obj_t *seed_heading =
        ps_ui_label(card.body, "M3 seed color", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(seed_heading, &lv_font_montserrat_12);
    lv_obj_t *seeds = ps_ui_row(card.body);
    lv_obj_set_width(seeds, LV_PCT(100));
    lv_obj_set_flex_flow(seeds, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(seeds, 0, m3e_space(1), m3e_space(1));
    for (size_t i = 0; i < sizeof(s_seeds) / sizeof(s_seeds[0]); i++)
        add_seed(seeds, &s_seeds[i]);

    ps_card_parts screen = ps_sys_card(parent);
    lv_obj_t *rotation_heading =
        ps_ui_label(screen.body, "Rotation", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(rotation_heading, &lv_font_montserrat_12);
    static const char *const angles[] = {"0°", "90°", "180°", "270°"};
    uint32_t active_angle = (uint32_t)(ps_system_display_rotation(m) / 90);
    lv_obj_t *rotation = ps_ui_segment(screen.body, angles, 4, active_angle, rotation_selected);
    lv_obj_set_width(rotation, LV_PCT(100));

    char text[32];
    snprintf(text, sizeof(text), "Backlight %d%%", (int)s_backlight);
    lv_obj_t *backlight_label =
        ps_ui_label(screen.body, text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(backlight_label, &lv_font_montserrat_12);
    lv_obj_t *slider = m3e_slider_create(screen.body, 10, 100, s_backlight);
    lv_obj_add_event_cb(slider, backlight_changed, LV_EVENT_VALUE_CHANGED, backlight_label);

    lv_obj_t *motion_heading =
        ps_ui_label(screen.body, "Motion", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(motion_heading, &lv_font_montserrat_12);
    static const char *const motion_modes[] = {"Full", "Essential", "Off"};
    lv_obj_t *motion =
        ps_ui_segment(screen.body, motion_modes, 3, (uint32_t)(2 - s_motion), motion_selected);
    lv_obj_set_width(motion, LV_PCT(100));
    ps_sys_note(screen.body,
                "Rotation, backlight and motion apply immediately and save to picoscreen.cfg.");
}

void ps_system_build_network_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    char text[32];
    ps_card_parts card = ps_sys_card(parent);
    ps_sys_info(card.body, "Moonraker host",
                m->snap.printer.host[0] ? m->snap.printer.host : "Not set");
    snprintf(text, sizeof(text), "%u", (unsigned)m->snap.printer.port);
    ps_sys_info(card.body, "Port", text);
    ps_sys_info(card.body, "Link",
                m->link_state == PS_LINK_LIVE         ? "Connected"
                : m->link_state == PS_LINK_CONNECTING ? "Connecting"
                : m->link_state == PS_LINK_STALE      ? "Stale"
                                                      : "Offline");
    ps_sys_info(card.body, "Interface", "Wi-Fi / LAN");
    ps_sys_info(card.body, "Samples", m->link_stale ? "Stale" : "Live");
    ps_sys_note(card.body, "Interface and address changes load from picoscreen.cfg at boot.");
}
