/*
 * Purpose: Print file browser folder state, breadcrumb bar, and direct child folder cards.
 * Ownership: Static current path and bounded folder table; widgets belong to the caller's tree.
 * Threading: Single UI thread only; folder taps rebuild the active Print screen.
 * Lifetime: Path and folder names live for process; cards are LVGL-owned.
 * Related: ui/screens/ps_print_files.c, ui/ps_ui_util.h, core/ps_files.h
 */
#include "ui/screens/ps_print_folders.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_icon_badge.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_print_actions.h"
#include "ui/screens/ps_print_screens.h"

#define FOLDER_MAX PS_UI_FILES_MAX
#define META_DOT " \xE2\x80\xA2 "

typedef struct ps_folder_entry {
    char name[PS_NAME_MAX];
    uint16_t count;
} ps_folder_entry;

static char s_current[PS_UI_PATH_MAX];
static ps_folder_entry s_folders[FOLDER_MAX];
static uint8_t s_folder_count;

static const char *file_path(const ps_ui_file *file) {
    return file->path[0] != '\0' ? file->path : file->name;
}

static const char *path_dir(const char *path, size_t *len_out) {
    const char *slash = strrchr(path, '/');
    size_t len = slash ? (size_t)(slash - path) : 0;
    if (len_out)
        *len_out = len;
    return path;
}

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

static bool current_exists(const ps_ui_model *m) {
    size_t len = strlen(s_current);
    if (len == 0)
        return true;
    for (uint8_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++) {
        const char *path = file_path(&m->files[i]);
        if (strncmp(path, s_current, len) == 0 && path[len] == '/')
            return true;
    }
    return false;
}

void ps_print_folders_sync(const ps_ui_model *m) {
    if (!m) {
        s_current[0] = '\0';
        return;
    }
    if (!current_exists(m))
        s_current[0] = '\0';
}

const char *ps_print_folder_current(void) {
    return s_current;
}

bool ps_print_folder_direct(const ps_ui_file *file) {
    size_t len = 0;
    const char *path;
    if (!file)
        return false;
    path = file_path(file);
    (void)path_dir(path, &len);
    return len == strlen(s_current) && strncmp(path, s_current, len) == 0;
}

static void build_folders(const ps_ui_model *m) {
    size_t clen = strlen(s_current);
    s_folder_count = 0;
    for (uint8_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++) {
        const char *path = file_path(&m->files[i]);
        const char *rest;
        const char *slash;
        size_t nlen;
        uint8_t found = s_folder_count;
        if (clen > 0) {
            if (strncmp(path, s_current, clen) != 0 || path[clen] != '/')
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

static void set_depth(int depth) {
    int seen = 1;
    if (depth <= 0) {
        s_current[0] = '\0';
        return;
    }
    for (size_t i = 0; s_current[i] != '\0'; i++) {
        if (s_current[i] == '/' && ++seen > depth) {
            s_current[i] = '\0';
            return;
        }
    }
}

static void crumb_pressed(lv_event_t *e) {
    set_depth((int)(intptr_t)lv_event_get_user_data(e));
    ps_ui_refresh_screen();
}

static void add_crumb(lv_obj_t *bar, const char *text, int depth) {
    lv_obj_t *btn = m3e_button_create(bar, text, M3E_BUTTON_TEXT);
    lv_obj_t *label = lv_obj_get_child(btn, 0);
    lv_obj_set_height(btn, 26);
    lv_obj_set_width(btn, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(btn, 0);
    lv_obj_set_ext_click_area(btn, 10);
    if (label) {
        ps_ui_text_font(label, &lv_font_montserrat_10);
        lv_obj_set_width(label, LV_SIZE_CONTENT);
        lv_obj_set_height(label, lv_font_get_line_height(&lv_font_montserrat_10));
        ps_ui_single_line(label);
        ps_ui_text_center(label);
    }
    lv_obj_add_event_cb(btn, crumb_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)depth);
}

void ps_print_folder_breadcrumbs(lv_obj_t *parent) {
    lv_obj_t *bar = ps_ui_row(parent);
    char segment[PS_UI_PATH_MAX];
    const char *cursor = s_current;
    int depth = 0;
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_height(bar, 28);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(bar, 0, 0, m3e_space(1));
    lv_obj_set_scrollable(bar, true);
    lv_obj_set_scroll_dir(bar, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(bar, LV_SCROLLBAR_MODE_OFF);
    add_crumb(bar, LV_SYMBOL_DIRECTORY " Root", 0);
    while (*cursor != '\0') {
        const char *slash = strchr(cursor, '/');
        size_t len = slash ? (size_t)(slash - cursor) : strlen(cursor);
        lv_obj_t *sep;
        if (len >= sizeof(segment))
            len = sizeof(segment) - 1;
        memcpy(segment, cursor, len);
        segment[len] = '\0';
        depth++;
        sep = ps_ui_label(bar, "/", M3E_TEXT_LABEL, M3E_ROLE_OUTLINE);
        ps_ui_text_font(sep, &lv_font_montserrat_10);
        ps_ui_single_line(sep);
        lv_obj_set_height(sep, lv_font_get_line_height(&lv_font_montserrat_10));
        add_crumb(bar, segment, depth);
        if (!slash)
            break;
        cursor = slash + 1;
    }
}

static void folder_pressed(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e) - 1;
    char next[PS_UI_PATH_MAX + PS_NAME_MAX + 1];
    if (index < 0 || index >= s_folder_count)
        return;
    if (s_current[0] != '\0')
        snprintf(next, sizeof(next), "%s/%s", s_current, s_folders[index].name);
    else
        snprintf(next, sizeof(next), "%s", s_folders[index].name);
    size_t next_len = strlen(next);
    if (next_len >= sizeof(s_current))
        return;
    memcpy(s_current, next, next_len + 1);
    ps_ui_refresh_screen();
}

static lv_obj_t *folder_card(lv_obj_t *parent, uint8_t index, int density) {
    bool list = density == PS_PRINT_DENSITY_LIST;
    bool four = density == PS_PRINT_DENSITY_4X2;
    bool compact = m3e_tokens_compact();
    char counts[48];
    ps_card_parts card = ps_print_media_card(parent);
    lv_obj_t *info;
    lv_obj_t *name;
    lv_obj_t *meta;
    lv_obj_set_width(card.card, list ? LV_PCT(100) : LV_PCT(four ? 23 : 48));
    lv_obj_set_height(card.card, list ? (compact ? 56 : 64) : LV_PCT(48));
    ps_ui_pad(card.card, m3e_space(1), 0, 0);
    lv_obj_set_hidden(card.header, true);
    lv_obj_set_hidden(card.footer, true);
    ps_ui_card_fill(&card);
    lv_obj_set_flex_flow(card.body, list ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card.body, list ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, m3e_space(1), list ? m3e_space(2) : 0);
    (void)m3e_icon_badge_glyph(card.body, LV_SYMBOL_DIRECTORY, list ? 30 : (compact ? 32 : 40));
    info = ps_ui_col(card.body);
    if (list) {
        lv_obj_set_flex_grow(info, 1);
        lv_obj_set_width(info, 0);
    } else {
        lv_obj_set_width(info, LV_PCT(100));
    }
    ps_ui_pad(info, 0, 0, 0);
    name = ps_ui_label(info, s_folders[index].name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    ps_ui_text_font(name, (list || (!four && !compact)) ? &lv_font_montserrat_12
                                                        : &lv_font_montserrat_10);
    ps_ui_fit(name);
    if (!list)
        ps_ui_text_center(name);
    snprintf(counts, sizeof(counts), "Folder" META_DOT "%u files",
             (unsigned)s_folders[index].count);
    meta = ps_ui_label(info, counts, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(meta, LV_PCT(100));
    ps_ui_text_font(meta, &lv_font_montserrat_10);
    ps_ui_fit(meta);
    if (!list)
        ps_ui_text_center(meta);
    lv_obj_add_event_cb(card.card, folder_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)(index + 1));
    ps_print_media_bind(card.card);
    return card.card;
}

uint8_t ps_print_folder_cards(lv_obj_t *parent, const ps_ui_model *m, const char *query,
                              int density) {
    uint8_t rendered = 0;
    if (!parent || !m)
        return 0;
    build_folders(m);
    for (uint8_t i = 0; i < s_folder_count; i++) {
        if (query && query[0] != '\0' && !contains_ci(s_folders[i].name, query))
            continue;
        (void)folder_card(parent, i, density);
        rendered++;
    }
    return rendered;
}
