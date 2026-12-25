/*
 * Purpose: Print file browser folder state, breadcrumb bar, and direct child folder cards.
 * Ownership: Static current path and bounded folder table; widgets belong to the caller's tree.
 * Threading: Single UI thread only; folder taps rebuild the active Print screen.
 * Lifetime: Path and folder names live for process; cards are LVGL-owned.
 * Related: ui/screens/ps_print_files.c, ui/ps_ui_util.h, core/ps_files.h
 */
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_print_folder_state.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_print_actions.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/widgets/ps_ui_widgets.h"

#define FOLDER_MAX PS_UI_FILES_MAX
#define META_DOT " \xE2\x80\xA2 "

typedef struct ps_folder_entry {
    char name[PS_NAME_MAX];
    uint16_t count;
} ps_folder_entry;

static ps_folder_entry s_folders[FOLDER_MAX];
static uint8_t s_folder_count;
static bool s_refresh_pending;

static char lower_char(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool contains_ci(const char *text, const char *needle) {
    size_t tlen;
    size_t nlen;
    if (!needle || needle[0] == '\0')
        return true;
    tlen = strlen(text);
    nlen = strlen(needle);
    if (nlen > tlen)
        return false;
    for (size_t i = 0; i + nlen <= tlen; i++) {
        size_t j = 0;
        while (j < nlen && lower_char(text[i + j]) == lower_char(needle[j]))
            j++;
        if (j == nlen)
            return true;
    }
    return false;
}

static void build_folders(const ps_ui_model *m) {
    size_t clen = strlen(ps_print_folder_current());
    s_folder_count = 0;
    for (uint8_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++) {
        const char *path = ps_print_file_path(&m->files[i]);
        const char *rest;
        const char *slash;
        size_t nlen;
        uint8_t found = s_folder_count;
        if (clen > 0) {
            if (strncmp(path, ps_print_folder_current(), clen) != 0 || path[clen] != '/')
                continue;
            rest = path + clen + 1;
        } else {
            rest = path;
        }
        slash = strchr(rest, '/');
        if (!slash)
            continue;
        nlen = (size_t)(slash - rest);
        if (nlen == 0 || nlen >= PS_NAME_MAX)
            continue;
        for (uint8_t j = 0; j < s_folder_count; j++) {
            if (strlen(s_folders[j].name) == nlen && strncmp(s_folders[j].name, rest, nlen) == 0) {
                found = j;
                break;
            }
        }
        if (found == s_folder_count) {
            if (s_folder_count >= FOLDER_MAX)
                continue;
            memset(&s_folders[found], 0, sizeof(s_folders[found]));
            memcpy(s_folders[found].name, rest, nlen);
            s_folders[found].name[nlen] = '\0';
            s_folder_count++;
        }
        s_folders[found].count++;
    }
    for (uint8_t i = 1; i < s_folder_count; i++) {
        ps_folder_entry entry = s_folders[i];
        uint8_t pos = i;
        while (pos > 0 && strcmp(s_folders[pos - 1].name, entry.name) > 0) {
            s_folders[pos] = s_folders[pos - 1];
            pos--;
        }
        s_folders[pos] = entry;
    }
}

static void refresh_async(void *unused) {
    (void)unused;
    s_refresh_pending = false;
    ps_ui_refresh_screen();
}

static void schedule_refresh(void) {
    if (s_refresh_pending)
        return;
    s_refresh_pending = lv_async_call(refresh_async, NULL) == LV_RESULT_OK;
}

static void crumb_pressed(lv_event_t *e) {
    ps_print_folder_set_depth((int)(intptr_t)lv_event_get_user_data(e));
    schedule_refresh();
}

static void add_crumb(lv_obj_t *bar, const char *text, int depth) {
    lv_obj_t *btn = ps_ui_m3_button_create(bar, text, PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *label = lv_obj_get_child(btn, 0);
    lv_obj_set_height(btn, 26);
    lv_obj_set_width(btn, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(btn, 0);
    lv_obj_set_ext_click_area(btn, 11);
    if (label) {
        ps_ui_text_font(label, ps_ui_m3_font_base(10));
        lv_obj_set_width(label, LV_SIZE_CONTENT);
        lv_obj_set_height(label, lv_font_get_line_height(ps_ui_m3_font_base(10)));
        ps_ui_single_line(label);
        ps_ui_text_center(label);
    }
    lv_obj_add_event_cb(btn, crumb_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)depth);
}

void ps_print_folder_breadcrumbs(lv_obj_t *parent) {
    lv_obj_t *bar;
    char label[PS_UI_PATH_MAX + 8];
    int depth = 1;
    const char *cursor;
    if (!parent || ps_print_folder_current()[0] == '\0')
        return;
    for (cursor = ps_print_folder_current(); *cursor != '\0'; cursor++) {
        if (*cursor == '/')
            depth++;
    }
    bar = ps_ui_row(parent);
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_height(bar, 26);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(bar, 0, 0, ps_ui_m3_space(1));
    lv_obj_set_scrollable(bar, true);
    lv_obj_set_scroll_dir(bar, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(bar, LV_SCROLLBAR_MODE_OFF);
    snprintf(label, sizeof(label), LV_SYMBOL_LEFT " %s", ps_print_folder_current());
    add_crumb(bar, label, depth - 1);
}

static void folder_pressed(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e) - 1;
    if (index >= 0 && index < s_folder_count && ps_print_folder_enter(s_folders[index].name))
        schedule_refresh();
}

static lv_obj_t *folder_card(lv_obj_t *parent, uint8_t index, const ps_print_grid *grid,
                             const ps_print_geometry *geom) {
    bool list = grid && grid->list;
    bool four = grid && grid->cols >= 4;
    bool compact = ps_ui_m3_tokens_compact();
    char counts[48];
    ps_card_parts card =
        ps_print_media_card(parent, (geom && !list) ? geom->pad : ps_ui_m3_space(1));
    lv_obj_t *info;
    lv_obj_t *name;
    lv_obj_t *meta;
    if (list) {
        lv_obj_set_width(card.card, LV_PCT(100));
        lv_obj_set_height(card.card, compact ? 56 : 64);
    } else {
        lv_obj_set_size(card.card, geom->tile_w, geom->tile_h);
    }
    ps_ui_min_height(card.card, 48);
    lv_obj_set_hidden(card.header, true);
    lv_obj_set_hidden(card.footer, true);
    ps_ui_card_fill(&card);
    lv_obj_set_flex_flow(card.body, list ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card.body, list ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, ps_ui_m3_space(1), list ? ps_ui_m3_space(2) : 0);
    (void)ps_ui_m3_icon_badge_glyph(card.body, LV_SYMBOL_DIRECTORY,
                                    list ? 30 : (compact ? 32 : 40));
    info = ps_ui_col(card.body);
    if (list) {
        lv_obj_set_flex_grow(info, 1);
        lv_obj_set_width(info, 0);
    } else {
        lv_obj_set_width(info, LV_PCT(100));
    }
    ps_ui_pad(info, 0, 0, 0);
    name = ps_ui_label(info, s_folders[index].name, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    ps_ui_text_font(name, (list || (!four && !compact)) ? ps_ui_m3_font_base(12)
                                                        : ps_ui_m3_font_base(10));
    ps_ui_fit(name);
    if (!list)
        ps_ui_text_center(name);
    snprintf(counts, sizeof(counts), "Folder" META_DOT "%u files",
             (unsigned)s_folders[index].count);
    meta = ps_ui_label(info, counts, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(meta, LV_PCT(100));
    ps_ui_text_font(meta, ps_ui_m3_font_base(10));
    ps_ui_fit(meta);
    if (!list)
        ps_ui_text_center(meta);
    lv_obj_add_event_cb(card.card, folder_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)(index + 1));
    ps_print_media_bind(card.card);
    return card.card;
}

uint8_t ps_print_folder_cards(lv_obj_t *parent, const ps_ui_model *m, const char *query,
                              const ps_print_grid *grid, const ps_print_geometry *geom) {
    uint8_t rendered = 0;
    if (!parent || !m)
        return 0;
    build_folders(m);
    for (uint8_t i = 0; i < s_folder_count; i++) {
        if (query && query[0] != '\0' && !contains_ci(s_folders[i].name, query))
            continue;
        (void)folder_card(parent, i, grid, geom);
        rendered++;
    }
    return rendered;
}
