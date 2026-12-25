/*
 * Purpose: Composes the System hub: one header row plus the 4x2 tile grid or the open subpage.
 * Ownership: Creates widgets under the shell content parent; section state is module-static.
 * Threading: Single UI thread; tile clicks rebuild only the System screen.
 * Lifetime: Widgets are LVGL-owned; section state is a plain enum.
 * Related: ui/screens/ps_system_pages.c, ps_system_display.c, ui/ps_ui_m3.h
 */
#include <stdio.h>

#include "config/ps_policy.h"
#include "ui/widgets/ps_ui_widgets.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_pages.h"
#if PS_TIER_ID >= 3
#include "ui/screens/ps_system_updates.h"
#endif

typedef struct hub_entry {
    const char *glyph;
    ps_tr_key title;
    ps_system_section section;
    ps_ui_m3_icon_id_t icon;
} hub_entry;

static const hub_entry s_entries[8] = {
    {NULL, PS_TR_printers, PS_SYS_PRINTERS, PS_UI_M3_ICON_PRINT},
    {LV_SYMBOL_WIFI, PS_TR_network, PS_SYS_NETWORK, PS_UI_M3_ICON_NONE},
    {LV_SYMBOL_IMAGE, PS_TR_display_theme, PS_SYS_DISPLAY, PS_UI_M3_ICON_NONE},
    {LV_SYMBOL_DOWNLOAD, PS_TR_updates, PS_SYS_UPDATES, PS_UI_M3_ICON_NONE},
    {LV_SYMBOL_WARNING, PS_TR_safety_ui, PS_SYS_SAFETY, PS_UI_M3_ICON_NONE},
    {LV_SYMBOL_DRIVE, PS_TR_afc_mmu, PS_SYS_MMU, PS_UI_M3_ICON_NONE},
    {NULL, PS_TR_host_health, PS_SYS_HEALTH, PS_UI_M3_ICON_PULSE},
    {NULL, PS_TR_about, PS_SYS_ABOUT, PS_UI_M3_ICON_INFO},
};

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

/* Single header row shared by the grid and every subpage. */
static void build_header(lv_obj_t *root, const ps_ui_ctx *ctx) {
    ps_system_section section = ps_system_section_current();
    lv_obj_t *head = ps_ui_row(root);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(head, 0, 0, ps_ui_m3_space(1));

    lv_obj_t *left = ps_ui_row(head);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(left, 0, 0, ps_ui_m3_space(1));
    if (section != PS_SYS_COUNT) {
        char back_text[64];
        snprintf(back_text, sizeof(back_text), LV_SYMBOL_LEFT "  %s", PS_UI_TR(back));
        lv_obj_t *back = ps_ui_m3_button_create(left, back_text, PS_UI_M3_BUTTON_STANDARD);
        lv_obj_set_height(back, ps_ui_m3_scale_px(32));
        ps_ui_dense(back);
        lv_obj_set_ext_click_area(back, 8);
        lv_obj_add_event_cb(back, back_pressed, LV_EVENT_CLICKED, NULL);
    }
    const char *title =
        section == PS_SYS_COUNT ? PS_UI_TR(system_settings) : ps_system_section_title(section);
    lv_obj_t *label = ps_ui_label(left, title, PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(label, 1);
    ps_ui_single_line(label);
    ps_ui_text_font(label, ps_ui_m3_font_base(16));

    lv_obj_t *actions = ps_ui_row(head);
    ps_ui_pad(actions, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *help = ps_ui_m3_button_create(actions, "?", PS_UI_M3_BUTTON_OUTLINED);
    ps_ui_dense(help);
    ps_ui_compact_button(help, ps_ui_m3_scale_px(34));
    lv_obj_set_ext_click_area(help, 8);
    lv_obj_add_event_cb(help, help_pressed, LV_EVENT_CLICKED, NULL);

    char power_text[48];
    snprintf(power_text, sizeof(power_text), LV_SYMBOL_POWER " %s", PS_UI_TR(power));
    lv_obj_t *power = ps_ui_action_button(actions, power_text, PS_UI_M3_BUTTON_TONAL, false,
                                          power_pressed, (void *)ctx);
    ps_ui_dense(power);
    lv_obj_set_size(power, LV_SIZE_CONTENT, ps_ui_m3_scale_px(34));
    ps_ui_text_font(lv_obj_get_child(power, 0), ps_ui_m3_font_base(12));
    lv_obj_set_ext_click_area(power, 7);
}

static bool health_good(const ps_ui_model *m) {
    float temp = m->mcu_temp_valid ? m->mcu_temp_c : m->host_temp_c;
    bool valid = m->mcu_temp_valid || m->host_temp_valid;
    return m->link_state == PS_LINK_LIVE && valid && m->host_pressure <= 80 && temp < 75.0f;
}

static void add_tile(lv_obj_t *row, const hub_entry *entry, const char *sub, ps_ui_m3_role_t tone,
                     int32_t badge) {
    ps_card_parts card = ps_ui_card(row, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_width(card.card, 0);
    lv_obj_set_height(card.card, LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    ps_ui_card_fill(&card);
    ps_ui_card_inset(&card, PS_UI_CARD_HOME);
    ps_ui_pad(card.body, 0, ps_ui_m3_scale_px(3), 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    if (entry->icon != PS_UI_M3_ICON_NONE)
        ps_ui_m3_icon_badge_icon(card.body, entry->icon, badge);
    else
        ps_ui_m3_icon_badge_glyph(card.body, entry->glyph, badge);
    if (entry->section == PS_SYS_MMU &&
        !(ps_ui_model_get()->caps.flags & (PS_CAP_MMU | PS_CAP_AFC)))
        ps_ui_m3_style_apply_bg(card.card, PS_UI_M3_ROLE_SURFACE_LOW);

    lv_obj_t *title = ps_ui_label(card.body, ps_tr(entry->title, ps_ui_model_get()->language),
                                  PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title,
                    ps_ui_m3_tokens_compact() ? ps_ui_m3_font_base(12) : ps_ui_m3_font_base(14));
    ps_ui_fit(title);
    ps_ui_text_center(title);

    lv_obj_t *sub_label =
        ps_ui_label(card.body, sub, PS_UI_M3_TEXT_MICRO,
                    tone < PS_UI_M3_ROLE_COUNT ? tone : PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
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
    int32_t badge = ps_ui_m3_scale_px(ps_ui_m3_tokens_scale_pct() >= 120 ? 36 : 32);

    char host[96];
    if (m->snap.printer.host[0])
        snprintf(host, sizeof(host), "%s:%u", m->snap.printer.host, (unsigned)m->snap.printer.port);
    else
        snprintf(host, sizeof(host), "%s", PS_UI_TR(not_configured));
    char display[96];
    snprintf(display, sizeof(display), "%s • %d°",
             m->theme == PS_UI_M3_MODE_DARK ? PS_UI_TR(dark) : PS_UI_TR(light),
             (int)ps_system_display_rotation(m));
    char lanes[96];
#if PS_TIER_ID >= 3
    if (m->spools.lane_count > 0)
        snprintf(lanes, sizeof(lanes), PS_UI_TR(lanes_count_format),
                 (unsigned)m->spools.lane_count);
    else
        snprintf(lanes, sizeof(lanes), "%s", PS_UI_TR(direct_1to1));
#else
    snprintf(lanes, sizeof(lanes), "%s", PS_UI_TR(direct_1to1));
#endif
    float temp = m->mcu_temp_valid ? m->mcu_temp_c : m->host_temp_c;
    bool temp_valid = m->mcu_temp_valid || m->host_temp_valid;
    char health[128];
    char maintenance[96];
    if (ps_ui_m3_tokens_compact())
        maintenance[0] = '\0';
    else
        snprintf(maintenance, sizeof(maintenance), " • %s", PS_UI_TR(maintenance));
    if (temp_valid)
        snprintf(health, sizeof(health), "%s %.0f°C%s",
                 health_good(m) ? PS_UI_TR(good) : PS_UI_TR(check), (double)temp, maintenance);
    else
        snprintf(health, sizeof(health), "%s%s",
                 health_good(m) ? PS_UI_TR(good) : PS_UI_TR(no_data), maintenance);
    char updates[96];
    uint8_t pending = 0;
#if PS_TIER_ID >= 3
    pending = ps_system_updates_count(m);
#endif
    if (pending > 0)
        snprintf(updates, sizeof(updates), PS_UI_TR(updates_available_format), (unsigned)pending);
    else
        snprintf(updates, sizeof(updates), "%s", PS_UI_TR(up_to_date));
    const char *about = ps_policy_allow_config_ui() ? PS_UI_TR(info_backup) : PS_UI_TR(info);

    const char *subs[8] = {host,
                           PS_UI_TR(wifi_lan),
                           display,
                           updates,
                           m->control_enabled ? PS_UI_TR(safety_recovery)
                                              : PS_UI_TR(locked_recovery),
                           lanes,
                           health,
                           about};
    ps_ui_m3_role_t tones[8] = {PS_UI_M3_ROLE_COUNT,
                                PS_UI_M3_ROLE_COUNT,
                                PS_UI_M3_ROLE_COUNT,
                                pending > 0 ? PS_UI_M3_ROLE_WARNING : PS_UI_M3_ROLE_COUNT,
                                PS_UI_M3_ROLE_COUNT,
                                PS_UI_M3_ROLE_COUNT,
                                health_good(m) ? PS_UI_M3_ROLE_SUCCESS : PS_UI_M3_ROLE_COUNT,
                                PS_UI_M3_ROLE_COUNT};

    lv_obj_t *grid = ps_ui_col(root);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    ps_ui_pad(grid, 0, ps_ui_m3_space(1), 0);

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
        ps_ui_pad(rows[r], 0, 0, ps_ui_m3_space(1));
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
    ps_ui_pad(root, 0, ps_ui_m3_space(1), 0);

    build_header(root, ctx);
    if (section == PS_SYS_COUNT) {
        build_grid(root, ctx);
        return root;
    }

    lv_obj_t *page = ps_ui_col(root);
    lv_obj_set_size(page, LV_PCT(100), 0);
    lv_obj_set_flex_grow(page, 1);
    ps_ui_min_height(page, 0);
    ps_ui_pad(page, ps_ui_m3_space(2), ps_ui_m3_space(1), 0);
    lv_obj_set_scrollable(page, true);
    lv_obj_set_scroll_dir(page, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(page, LV_SCROLLBAR_MODE_OFF);
    ps_system_build_page(page, ctx, section);
    return root;
}
