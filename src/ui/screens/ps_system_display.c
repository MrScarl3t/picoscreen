/*
 * Purpose: System display/theme and network subpages with live theme and seed controls.
 * Ownership: Creates one self-contained subpage under the caller's parent.
 * Threading: Single UI thread; theme/seed changes rebuild via lv_async_call.
 * Lifetime: Subpage widgets self-delete with their parent layer.
 * Related: ui/screens/ps_system_pages.c, ui/screens/ps_system_pages.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

typedef struct sys_seed {
    const char *name;
    uint32_t rgb;
} sys_seed;

/* Preset seed colours mirrored by the reference palette swatches. */
static const sys_seed s_seeds[] = {
    {"Purple", 6770852u}, /* #6750A4 */
    {"Ocean", 3900150u},  /* #3B82F6 */
    {"Forest", 35195u},   /* #00897B */
    {"Amber", 11817737u}, /* #B45309 */
};

static uint32_t s_seed_arg;

static void back_pressed(lv_event_t *e) {
    m3e_modal_close((lv_obj_t *)lv_event_get_user_data(e));
}

/* Subpages scroll inside the M3 dialog; keep them inside every panel height. */
static int32_t page_body_height(void) {
    int32_t h = lv_display_get_vertical_resolution(NULL);
    int32_t body = h - 150;
    if (body < 120)
        body = 120;
    if (body > 360)
        body = 360;
    return body;
}

static lv_obj_t *open_page(lv_obj_t *parent, const char *title) {
    lv_obj_t *dialog = m3e_modal_create(parent, title);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_height(body, page_body_height());
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *back = m3e_button_create(footer, LV_SYMBOL_LEFT "  Back", M3E_BUTTON_TONAL);
    lv_obj_set_height(back, 40);
    ps_ui_dense(back);
    lv_obj_set_ext_click_area(back, 4);
    lv_obj_add_event_cb(back, back_pressed, LV_EVENT_CLICKED, dialog);
    return dialog;
}

static void info_row(lv_obj_t *body, const char *label, const char *value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *left = ps_ui_label(row, label, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(left);
    lv_obj_t *right = ps_ui_label(row, value, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(right, LV_PCT(58));
    lv_label_set_long_mode(right, LV_LABEL_LONG_DOT);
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

static void add_seed(lv_obj_t *row, const sys_seed *seed) {
    bool active = seed->rgb == (ps_ui_model_get()->seed & 16777215u);
    lv_obj_t *button =
        ps_ui_flat_box(row, 34, active ? M3E_ROLE_PRIMARY_CONTAINER : M3E_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(button, 34);
    ps_ui_color_swatch(button, seed->rgb, 20);
    lv_obj_set_ext_click_area(button, 5);
    lv_obj_add_event_cb(button, seed_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)seed->rgb);
}

void ps_system_open_display_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = open_page(parent, "Display & Theme");
    lv_obj_t *body = m3e_modal_body(dialog);
    const ps_ui_model *m = ctx->model;
    bool dark = m->theme == M3E_MODE_DARK;

    info_row(body, "Appearance", dark ? "Dark" : "Light");
    static const char *const modes[] = {"Dark", "Light"};
    lv_obj_t *mode = ps_ui_segment(body, modes, 2, dark ? 0 : 1, theme_selected);
    lv_obj_set_width(mode, LV_PCT(100));

    ps_ui_caption(body, "M3 seed palette", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *seeds = ps_ui_row(body);
    lv_obj_set_width(seeds, LV_PCT(100));
    lv_obj_set_flex_flow(seeds, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(seeds, 0, 4, 6);
    for (size_t i = 0; i < sizeof(s_seeds) / sizeof(s_seeds[0]); i++)
        add_seed(seeds, &s_seeds[i]);

    char text[64];
    snprintf(text, sizeof(text), "%d deg", (int)m->rotation);
    info_row(body, "Rotation", text);
    info_row(body, "Backlight", "Not available");
    ps_ui_caption(body, "Rotation and backlight apply from picoscreen.cfg at boot.",
                  M3E_ROLE_ON_SURFACE_VARIANT);
}

void ps_system_open_network_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = open_page(parent, "Network");
    lv_obj_t *body = m3e_modal_body(dialog);
    const ps_ui_model *m = ctx->model;
    const char *link = "Offline";
    if (m->link_state == PS_LINK_LIVE)
        link = "Connected";
    else if (m->link_state == PS_LINK_CONNECTING)
        link = "Connecting";
    else if (m->link_state == PS_LINK_STALE)
        link = "Stale";
    char text[64];
    info_row(body, "Moonraker host", m->snap.printer.host);
    snprintf(text, sizeof(text), "%u", (unsigned)m->snap.printer.port);
    info_row(body, "Port", text);
    info_row(body, "Link", link);
    info_row(body, "Interface", "Not available");
    info_row(body, "IP address", "Not available");
    info_row(body, "Gateway / DNS", "Not available");
    info_row(body, "Data", m->link_stale ? "Stale samples" : "Live samples");
    info_row(body, "Auto reconnect", "Enabled (config)");
#if PS_TIER_ID >= 5
    snprintf(text, sizeof(text), "%u ms", (unsigned)m->diag.ws_rtt_ms);
    info_row(body, "WS latency", text);
    snprintf(text, sizeof(text), "%u", (unsigned)m->diag.ws_reconnects);
    info_row(body, "Reconnects", text);
#endif
}
