/*
 * Purpose: System display/theme and network subpages with live display/preview controls.
 * Ownership: Appends content to caller's container; settings state lives in model/ps_ui.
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

/* M3 seed presets mirrored by the reference palette swatches (decimal components). */
static const seed_spec s_seeds[] = {
    {"Blue", 59, 130, 246},  {"Red", 239, 68, 68},     {"Emerald", 16, 185, 129},
    {"Amber", 245, 158, 11}, {"Violet", 139, 92, 246}, {"Cyan", 6, 182, 212},
};

static uint32_t s_seed_arg;

static uint32_t seed_rgb(const seed_spec *seed) {
    return ((uint32_t)seed->r << 16) | ((uint32_t)seed->g << 8) | (uint32_t)seed->b;
}

int32_t ps_system_display_rotation(const ps_ui_model *model) {
    int32_t rotation = model ? model->rotation : 0;
    return (rotation == 90 || rotation == 180 || rotation == 270) ? rotation : 0;
}

static void refresh_async(void *unused) {
    (void)unused;
    ps_ui_rebuild();
}

static void page_refresh_async(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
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
    int32_t rotation = (int32_t)(intptr_t)lv_event_get_user_data(e) * 90;
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, rotation);
    lv_async_call(refresh_async, NULL);
}

static void backlight_changed(lv_event_t *e) {
    lv_obj_t *label = lv_event_get_user_data(e);
    char text[32];
    int32_t value = m3e_slider_get_value(lv_event_get_target(e));
    snprintf(text, sizeof(text), "Backlight (%d%%)", (int)value);
    if (label)
        lv_label_set_text(label, text);
    ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, value);
}

static void motion_selected(lv_event_t *e) {
    int32_t level = 2 - (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, level);
}

static void font_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_FONT, index);
    lv_async_call(page_refresh_async, NULL);
}

static void speed_selected(lv_event_t *e) {
    static const int32_t speeds[] = {150, 100, 70};
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 2)
        index = 1;
    ps_ui_notify_setting(PS_UI_SETTING_MOTION_SPEED, speeds[index]);
    lv_async_call(page_refresh_async, NULL);
}

static void ambient_mode_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 2)
        index = 1;
    ps_ui_notify_setting(PS_UI_SETTING_AMBIENT_MODE, index);
    lv_async_call(page_refresh_async, NULL);
}

static void sleep_print_selected(lv_event_t *e) {
    int32_t value = (int32_t)(intptr_t)lv_event_get_user_data(e) ? 1 : 0;
    ps_ui_notify_setting(PS_UI_SETTING_SLEEP_DURING_PRINT, value);
    lv_async_call(page_refresh_async, NULL);
}

static void ambient_brightness_changed(lv_event_t *e) {
    lv_obj_t *label = lv_event_get_user_data(e);
    char text[40];
    int32_t value = m3e_slider_get_value(lv_event_get_target(e));
    snprintf(text, sizeof(text), "Ambient brightness %d%%", (int)value);
    if (label)
        lv_label_set_text(label, text);
    ps_ui_notify_setting(PS_UI_SETTING_AMBIENT_BRIGHTNESS, value);
}

static void pixel_shift_selected(lv_event_t *e) {
    int32_t value = (int32_t)(intptr_t)lv_event_get_user_data(e) ? 1 : 0;
    ps_ui_notify_setting(PS_UI_SETTING_AMBIENT_PIXEL_SHIFT, value);
    lv_async_call(page_refresh_async, NULL);
}

static void ambient_content_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 1)
        index = 0;
    ps_ui_notify_setting(PS_UI_SETTING_AMBIENT_CONTENT, index);
    lv_async_call(page_refresh_async, NULL);
}

static void sleep_timeout_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_AUTO_SLEEP, ps_sys_sleep_seconds(index));
    lv_async_call(page_refresh_async, NULL);
}

static lv_obj_t *heading(lv_obj_t *parent, const char *text) {
    lv_obj_t *label = ps_ui_label(parent, text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
    return label;
}

static lv_obj_t *segment_row(lv_obj_t *body, const char *title, const char *const *labels,
                             uint32_t count, uint32_t active, lv_event_cb_t cb) {
    (void)heading(body, title);
    lv_obj_t *seg = ps_ui_segment(body, labels, count, active, cb);
    lv_obj_set_width(seg, LV_PCT(100));
    return seg;
}

static int32_t clamp_index(int32_t value, int32_t low, int32_t high, int32_t fallback) {
    return (value >= low && value <= high) ? value : fallback;
}

static int32_t clamp_range(int32_t value, int32_t low, int32_t high) {
    if (value < low)
        return low;
    if (value > high)
        return high;
    return value;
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

static void build_appearance(lv_obj_t *parent, const ps_ui_model *m) {
    ps_card_parts card = ps_sys_card(parent);
    bool dark = m->theme == M3E_MODE_DARK;
    static const char *const modes[] = {"Dark", "Light"};
    (void)segment_row(card.body, "Appearance", modes, 2, dark ? 0u : 1u, theme_selected);

    (void)heading(card.body, "M3 seed color");
    lv_obj_t *seeds = ps_ui_row(card.body);
    lv_obj_set_width(seeds, LV_PCT(100));
    lv_obj_set_flex_flow(seeds, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(seeds, 0, m3e_space(1), m3e_space(1));
    for (size_t i = 0; i < sizeof(s_seeds) / sizeof(s_seeds[0]); i++)
        add_seed(seeds, &s_seeds[i]);
}

static void build_screen(lv_obj_t *parent, const ps_ui_model *m) {
    ps_card_parts card = ps_sys_card(parent);
    static const char *const angles[] = {"0°", "90°", "180°", "270°"};
    (void)segment_row(card.body, "Rotation", angles, 4,
                      (uint32_t)(ps_system_display_rotation(m) / 90), rotation_selected);

    int32_t backlight = clamp_range(m->backlight, 10, 100);
    char text[32];
    snprintf(text, sizeof(text), "Backlight (%d%%)", (int)backlight);
    lv_obj_t *backlight_label = heading(card.body, text);
    lv_obj_t *slider = m3e_slider_create(card.body, 10, 100, backlight);
    lv_obj_add_event_cb(slider, backlight_changed, LV_EVENT_VALUE_CHANGED, backlight_label);

    int32_t motion = clamp_index(m->motion_level, 0, 2, 2);
    static const char *const motion_modes[] = {"Full", "Essential", "Off"};
    (void)segment_row(card.body, "Motion", motion_modes, 3, (uint32_t)(2 - motion),
                      motion_selected);

    int32_t speed = m->motion_speed;
    uint32_t speed_active = speed == 150 ? 0u : speed == 70 ? 2u : 1u;
    static const char *const speed_modes[] = {"Fast", "Normal", "Relaxed"};
    (void)segment_row(card.body, "Motion speed", speed_modes, 3, speed_active, speed_selected);

    int32_t font = clamp_index(m->font, 0, 4, 0);
    static const char *const fonts[] = {"Geometric", "Sans", "Mono", "Material", "Condensed"};
    (void)segment_row(card.body, "Font", fonts, 5, (uint32_t)font, font_selected);
    ps_sys_note(card.body, "Rotation, backlight, motion and font apply immediately and save to "
                           "picoscreen.cfg.");
}

static void build_ambient(lv_obj_t *parent, const ps_ui_model *m) {
    ps_card_parts card = ps_sys_card(parent);
    int32_t ambient_mode = clamp_index(m->ambient_mode, 0, 2, 1);
    static const char *const modes[] = {"Always awake", "Black screen", "Always-on info"};
    (void)segment_row(card.body, "Always-on / sleep mode", modes, 3, (uint32_t)ambient_mode,
                      ambient_mode_selected);
    ps_sys_note(card.body,
                "Black screen turns the panel off; Always-on info dims to ambient brightness.");

    static const char *const delays[] = {"Never", "5m", "10m", "30m"};
    (void)segment_row(card.body, "Inactive display timeout", delays, 4,
                      (uint32_t)ps_sys_sleep_index(m->auto_sleep), sleep_timeout_selected);

    static const char *const off_on[] = {"Off", "On"};
    (void)segment_row(card.body, "Sleep during print", off_on, 2, m->sleep_during_print ? 1u : 0u,
                      sleep_print_selected);

    int32_t brightness = clamp_range(m->ambient_brightness, 10, 100);
    char text[40];
    snprintf(text, sizeof(text), "Ambient brightness %d%%", (int)brightness);
    lv_obj_t *brightness_label = heading(card.body, text);
    lv_obj_t *slider = m3e_slider_create(card.body, 10, 100, brightness);
    lv_obj_add_event_cb(slider, ambient_brightness_changed, LV_EVENT_VALUE_CHANGED,
                        brightness_label);

    static const char *const density[] = {"Full info", "Minimal"};
    (void)segment_row(card.body, "Information density", density, 2,
                      (uint32_t)clamp_index(m->ambient_content, 0, 1, 0), ambient_content_selected);
    (void)segment_row(card.body, "Ambient pixel shift", off_on, 2, m->ambient_pixel_shift ? 1u : 0u,
                      pixel_shift_selected);
    ps_sys_note(card.body, "Changes apply live and save to picoscreen.cfg.");
}

void ps_system_build_display_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    build_appearance(parent, m);
    build_screen(parent, m);
    build_ambient(parent, m);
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
