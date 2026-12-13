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

static uint32_t s_seed_arg;

static void back_pressed(lv_event_t *e) {
    m3e_modal_close((lv_obj_t *)lv_event_get_user_data(e));
}

static lv_obj_t *open_page(lv_obj_t *parent, const char *title) {
    lv_obj_t *dialog = m3e_modal_create(parent, title);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_height(body, 168);
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *back = m3e_button_create(footer, "Back", M3E_BUTTON_TONAL);
    lv_obj_set_height(back, 40);
    ps_ui_dense(back);
    lv_obj_add_event_cb(back, back_pressed, LV_EVENT_CLICKED, dialog);
    return dialog;
}

static void info_row(lv_obj_t *body, const char *label, const char *value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_label(row, label, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *right = ps_ui_label(row, value, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(right, LV_PCT(58));
    lv_label_set_long_mode(right, LV_LABEL_LONG_DOT);
}

static void theme_async(void *unused) {
    (void)unused;
    ps_ui_theme_toggle();
}

static void theme_pressed(lv_event_t *e) {
    (void)e;
    lv_async_call(theme_async, NULL);
}

static void seed_async(void *unused) {
    (void)unused;
    ps_ui_set_seed(s_seed_arg);
}

static void seed_pressed(lv_event_t *e) {
    const char *hex = (const char *)lv_event_get_user_data(e);
    unsigned value = 0;
    if (hex && hex[0] == '#')
        hex++;
    s_seed_arg = sscanf(hex ? hex : "", "%x", &value) == 1 ? value : 0;
    lv_async_call(seed_async, NULL);
}

static uint32_t seed_of(const char *hex) {
    unsigned value = 0;
    if (hex && hex[0] == '#')
        hex++;
    return sscanf(hex ? hex : "", "%x", &value) == 1 ? value : 0;
}

static void add_seed(lv_obj_t *row, const char *label, const char *hex) {
    lv_obj_t *button = m3e_button_create(row, label, M3E_BUTTON_OUTLINED);
    lv_obj_set_height(button, 34);
    ps_ui_dense(button);
    lv_obj_add_event_cb(button, seed_pressed, LV_EVENT_CLICKED, (void *)hex);
    if (seed_of(hex) == m3e_tokens_seed())
        m3e_button_set_checked(button, true);
}

void ps_system_open_display_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = open_page(parent, "Display & Theme");
    lv_obj_t *body = m3e_modal_body(dialog);
    bool dark = ctx->model->theme == M3E_MODE_DARK;

    info_row(body, "Theme", dark ? "Dark" : "Light");
    lv_obj_t *toggle =
        m3e_button_create(body, dark ? "Switch to Light" : "Switch to Dark", M3E_BUTTON_TONAL);
    lv_obj_set_width(toggle, LV_PCT(100));
    lv_obj_set_height(toggle, 40);
    ps_ui_dense(toggle);
    lv_obj_add_event_cb(toggle, theme_pressed, LV_EVENT_CLICKED, NULL);

    ps_ui_caption(body, "M3 seed palette", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *seeds = ps_ui_row(body);
    lv_obj_set_width(seeds, LV_PCT(100));
    lv_obj_set_flex_flow(seeds, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(seeds, 0, 4, 4);
    add_seed(seeds, "Purple", "#6750A4");
    add_seed(seeds, "Ocean", "#3B82F6");
    add_seed(seeds, "Forest", "#00897B");
    add_seed(seeds, "Amber", "#B45309");

    char text[64];
    snprintf(text, sizeof(text), "%d deg", (int)ctx->model->rotation);
    info_row(body, "Rotation", text);
    info_row(body, "Backlight", "Set by HAL config");
    info_row(body, "Rotation source", "display_rotate (config)");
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
    info_row(body, "Host", m->snap.printer.host);
    snprintf(text, sizeof(text), "%u", (unsigned)m->snap.printer.port);
    info_row(body, "Port", text);
    info_row(body, "Link", link);
    info_row(body, "Data", m->link_stale ? "Stale samples" : "Live samples");
    info_row(body, "Auto reconnect", "Enabled (config)");
#if PS_TIER_ID >= 5
    snprintf(text, sizeof(text), "%u ms", (unsigned)m->diag.ws_rtt_ms);
    info_row(body, "WS latency", text);
    snprintf(text, sizeof(text), "%u", (unsigned)m->diag.ws_reconnects);
    info_row(body, "Reconnects", text);
#endif
}
