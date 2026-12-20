/*
 * Purpose: Composes the System hub: one header row plus the 4x2 tile grid or the open subpage.
 * Ownership: Creates widgets under the shell content parent; section state is module-static.
 * Threading: Single UI thread; tile clicks rebuild only the System screen.
 * Lifetime: Widgets are LVGL-owned; section state is a plain enum.
 * Related: ui/screens/ps_system_pages.c, ps_system_display.c, libs/m3e
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_icon_badge.h"
#include "m3e/m3e_tokens.h"

#include "config/ps_policy.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_pages.h"
#if PS_TIER_ID >= 3
#include "ui/screens/ps_system_updates.h"
#endif

typedef struct hub_entry {
    const char *glyph;
    const char *title;
    ps_system_section section;
} hub_entry;

static const hub_entry s_entries[8] = {
    {LV_SYMBOL_FILE, "Printers", PS_SYS_PRINTERS},
    {LV_SYMBOL_WIFI, "Network", PS_SYS_NETWORK},
    {LV_SYMBOL_IMAGE, "Display & Theme", PS_SYS_DISPLAY},
    {LV_SYMBOL_WARNING, "Safety & UI", PS_SYS_SAFETY},
    {LV_SYMBOL_DRIVE, "AFC / MMU", PS_SYS_MMU},
    {LV_SYMBOL_LOOP, "Host Health", PS_SYS_HEALTH},
    {LV_SYMBOL_DOWNLOAD, "Updates", PS_SYS_UPDATES},
    {LV_SYMBOL_SETTINGS, "About", PS_SYS_ABOUT},
};

ps_system_section ps_system_section_current(void) {
    return (ps_system_section)ps_ui_screen_subtab(PS_SCREEN_ID_system);
}

void ps_system_section_set(ps_system_section section) {
    int32_t value = (int32_t)section;
    if (value < 0 || value > (int32_t)PS_SYS_COUNT)
        value = (int32_t)PS_SYS_COUNT;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_system, value);
}

static void open_section(lv_event_t *e) {
    ps_system_section_set((ps_system_section)(intptr_t)lv_event_get_user_data(e));
    ps_ui_refresh_screen();
}

static bool entry_allowed(ps_system_section section) {
    if (section == PS_SYS_PRINTERS)
        return ps_policy_allow_printers_edit();
    if (section == PS_SYS_NETWORK)
        return ps_policy_allow_network_edit();
    if (section == PS_SYS_UPDATES)
        return ps_policy_allow_updates_ui();
    return true;
}

static ps_system_section parent_section(ps_system_section section) {
    switch (section) {
    case PS_SYS_RELIABILITY:
        return PS_SYS_SAFETY;
    case PS_SYS_MAINTENANCE:
        return PS_SYS_HEALTH;
    case PS_SYS_BACKUP:
        return PS_SYS_ABOUT;
    default:
        return PS_SYS_COUNT;
    }
}

static void back_pressed(lv_event_t *e) {
    (void)e;
    if (ps_ui_nav_back())
        return;
    ps_system_section_set(parent_section(ps_system_section_current()));
    ps_ui_refresh_screen();
}

static void help_pressed(lv_event_t *e) {
    (void)e;
    ps_system_section current = ps_system_section_current();
    ps_system_section_set(current == PS_SYS_GUIDE ? PS_SYS_COUNT : PS_SYS_GUIDE);
    ps_ui_refresh_screen();
}

static void power_pressed(lv_event_t *e) {
    ps_modal_power(ps_ui_layer(), (const ps_ui_ctx *)lv_event_get_user_data(e));
}

/* Cross-screen entry used by Spools and nested links; section state updates
 * immediately while the screen rebuild is deferred to the next LVGL tick. */
static void show_system_async(void *unused) {
    (void)unused;
    ps_ui_show_screen(PS_SCREEN_ID_system);
}

void ps_system_open_section(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_system_section section) {
    (void)parent;
    (void)ctx;
    int32_t from = ps_ui_model_get()->active_screen;
    if (from >= 0 && from != PS_SCREEN_ID_system)
        ps_ui_nav_push(from, ps_ui_screen_subtab(from));
    ps_system_section_set(section);
    lv_async_call(show_system_async, NULL);
}

/* Single header row shared by the grid and every subpage. */
static void build_header(lv_obj_t *root, const ps_ui_ctx *ctx) {
    ps_system_section section = ps_system_section_current();
    lv_obj_t *head = ps_ui_row(root);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(head, 0, 0, m3e_space(1));

    lv_obj_t *left = ps_ui_row(head);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(left, 0, 0, m3e_space(1));
    if (section != PS_SYS_COUNT) {
        lv_obj_t *back = m3e_button_create(left, LV_SYMBOL_LEFT "  Back", M3E_BUTTON_TONAL);
        lv_obj_set_height(back, m3e_scale_px(32));
        ps_ui_dense(back);
        lv_obj_set_ext_click_area(back, 8);
        lv_obj_add_event_cb(back, back_pressed, LV_EVENT_CLICKED, NULL);
    }
    const char *title =
        section == PS_SYS_COUNT ? "System Settings" : ps_system_section_title(section);
    lv_obj_t *label = ps_ui_label(left, title, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(label, 1);
    ps_ui_single_line(label);
    ps_ui_text_font(label, &lv_font_montserrat_16);

    lv_obj_t *actions = ps_ui_row(head);
    ps_ui_pad(actions, 0, 0, m3e_space(1));
    lv_obj_t *help = m3e_button_create(actions, LV_SYMBOL_LIST, M3E_BUTTON_TONAL);
    ps_ui_dense(help);
    ps_ui_compact_button(help, m3e_scale_px(34));
    lv_obj_set_ext_click_area(help, 8);
    lv_obj_add_event_cb(help, help_pressed, LV_EVENT_CLICKED, NULL);

    lv_obj_t *power = ps_ui_flat_box(actions, m3e_scale_px(34), M3E_ROLE_ERROR_CONTAINER, false);
    ps_ui_pad(power, 1, 0, 0);
    lv_obj_t *plabel =
        ps_ui_label(power, LV_SYMBOL_POWER " Power", M3E_TEXT_CAPTION, M3E_ROLE_ON_ERROR_CONTAINER);
    ps_ui_text_font(plabel, &lv_font_montserrat_12);
    lv_obj_set_ext_click_area(power, 7);
    lv_obj_add_event_cb(power, power_pressed, LV_EVENT_CLICKED, (void *)ctx);
}

static bool health_good(const ps_ui_model *m) {
    float temp = m->mcu_temp_valid ? m->mcu_temp_c : m->host_temp_c;
    bool valid = m->mcu_temp_valid || m->host_temp_valid;
    return m->link_state == PS_LINK_LIVE && valid && m->host_pressure <= 80 && temp < 75.0f;
}

static void add_tile(lv_obj_t *row, const hub_entry *entry, const char *sub, m3e_role_t tone,
                     int32_t badge) {
    ps_card_parts card = ps_ui_card(row, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, 0);
    lv_obj_set_height(card.card, LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_scale_px(2), m3e_scale_px(1), 0);
    ps_ui_pad(card.body, 0, m3e_scale_px(3), 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    m3e_icon_badge_glyph(card.body, entry->glyph, badge);

    lv_obj_t *title = ps_ui_label(card.body, entry->title, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_14);
    ps_ui_fit(title);
    ps_ui_text_center(title);

    lv_obj_t *sub_label = ps_ui_label(card.body, sub, M3E_TEXT_MICRO,
                                      tone < M3E_ROLE_COUNT ? tone : M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(sub_label);
    ps_ui_text_center(sub_label);
    lv_obj_add_event_cb(card.card, open_section, LV_EVENT_CLICKED,
                        (void *)(intptr_t)entry->section);
}

static void build_grid(lv_obj_t *root, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    int32_t width = lv_display_get_horizontal_resolution(NULL);
    int32_t height = lv_display_get_vertical_resolution(NULL);
    int per_row = height > width ? 2 : 4;
    int32_t badge = m3e_scale_px(m3e_tokens_scale_pct() >= 120 ? 36 : 32);

    char host[96];
    if (m->snap.printer.host[0])
        snprintf(host, sizeof(host), "%s:%u", m->snap.printer.host, (unsigned)m->snap.printer.port);
    else
        snprintf(host, sizeof(host), "Not configured");
    char display[32];
    snprintf(display, sizeof(display), "%s • %d°", m->theme == M3E_MODE_DARK ? "Dark" : "Light",
             (int)ps_system_display_rotation(m));
    char lanes[32];
#if PS_TIER_ID >= 3
    if (m->spools.lane_count > 0)
        snprintf(lanes, sizeof(lanes), "%u lanes", (unsigned)m->spools.lane_count);
    else
        snprintf(lanes, sizeof(lanes), "Direct (1:1)");
#else
    snprintf(lanes, sizeof(lanes), "Direct (1:1)");
#endif
    float temp = m->mcu_temp_valid ? m->mcu_temp_c : m->host_temp_c;
    bool temp_valid = m->mcu_temp_valid || m->host_temp_valid;
    char health[40];
    const char *maintenance = m3e_tokens_compact() ? "" : " • Maintenance";
    if (temp_valid)
        snprintf(health, sizeof(health), "%s %.0f°C%s", health_good(m) ? "Good" : "Check",
                 (double)temp, maintenance);
    else
        snprintf(health, sizeof(health), "%s%s", health_good(m) ? "Good" : "No data", maintenance);
    char updates[32];
    uint8_t pending = 0;
#if PS_TIER_ID >= 3
    pending = ps_system_updates_count(m);
#endif
    if (pending > 0)
        snprintf(updates, sizeof(updates), "%u available", (unsigned)pending);
    else
        snprintf(updates, sizeof(updates), "Up to date");
    const char *about = ps_policy_allow_config_ui() ? "Info • Backup" : "Info";

    const char *subs[8] = {host,    "Wi-Fi / LAN",
                           display, m->control_enabled ? "Safety • Recovery" : "Locked • Recovery",
                           lanes,   health,
                           updates, about};
    m3e_role_t tones[8] = {M3E_ROLE_COUNT,
                           M3E_ROLE_COUNT,
                           M3E_ROLE_COUNT,
                           M3E_ROLE_COUNT,
                           M3E_ROLE_COUNT,
                           health_good(m) ? M3E_ROLE_SUCCESS : M3E_ROLE_COUNT,
                           pending > 0 ? M3E_ROLE_WARNING : M3E_ROLE_COUNT,
                           M3E_ROLE_COUNT};

    lv_obj_t *grid = ps_ui_col(root);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    ps_ui_pad(grid, 0, m3e_space(1), 0);

    int visible_indices[8];
    int visible_count = 0;
    for (int i = 0; i < 8; i++) {
        if (entry_allowed(s_entries[i].section))
            visible_indices[visible_count++] = i;
    }
    lv_obj_t *rows[4];
    int row_count = visible_count > 0 ? (visible_count + per_row - 1) / per_row : 1;
    for (int r = 0; r < row_count; r++) {
        rows[r] = ps_ui_row(grid);
        lv_obj_set_width(rows[r], LV_PCT(100));
        lv_obj_set_height(rows[r], 0);
        lv_obj_set_flex_grow(rows[r], 1);
        lv_obj_set_flex_align(rows[r], LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_pad(rows[r], 0, 0, m3e_space(1));
    }
    for (int v = 0; v < visible_count; v++) {
        int i = visible_indices[v];
        add_tile(rows[v / per_row], &s_entries[i], subs[i], tones[i], badge);
    }
}

lv_obj_t *ps_screen_system(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_system_section section = ps_system_section_current();
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);

    build_header(root, ctx);
    if (section == PS_SYS_COUNT) {
        build_grid(root, ctx);
        return root;
    }

    lv_obj_t *page = ps_ui_col(root);
    lv_obj_set_size(page, LV_PCT(100), 0);
    lv_obj_set_flex_grow(page, 1);
    ps_ui_min_height(page, 0);
    ps_ui_pad(page, 0, m3e_space(1), 0);
    lv_obj_set_scrollable(page, true);
    lv_obj_set_scroll_dir(page, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(page, LV_SCROLLBAR_MODE_OFF);
    ps_system_build_page(page, ctx, section);
    return root;
}
