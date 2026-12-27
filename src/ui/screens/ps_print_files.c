/*
 * Purpose: Renders the Print files body: badged media tiles/rows and action popup entry.
 * Ownership: Creates widgets under the caller's parent; the filtered index is module-static.
 * Threading: Single UI thread only.
 * Lifetime: Static bounded file index; widgets are LVGL-owned.
 * Related: ui/screens/ps_print.c, core/ps_files.h, ui/ps_ui_thumb.c
 */
#include "ui/screens/ps_print_screens.h"

#include <stdio.h>
#include <string.h>

#include "core/ps_files.h"
#include "core/ps_str.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_actions.h"
#include "ui/screens/ps_print_badge.h"
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/widgets/ps_ui_widgets.h"

/* U+2022 BULLET: the only separator glyph present in the baked Montserrat fonts. */
#define META_DOT " \xE2\x80\xA2 "

typedef struct ui_file_cache {
    ps_file_entry entries[PS_UI_FILES_MAX];
    uint16_t visible[PS_UI_FILES_MAX];
    uint16_t count;
    uint16_t visible_count;
} ui_file_cache;

static ui_file_cache s_files;

static const char *raw_name(const ps_file_entry *file) {
    if (!file)
        return "";
    return file->name[0] != '\0' ? file->name : file->path;
}

static void tile_pressed(lv_event_t *e) {
    const ps_file_entry *file = lv_event_get_user_data(e);
    if (!file)
        return;
    ps_modal_print(ps_ui_layer(), file->path[0] != '\0' ? file->path : file->name);
}

static const char *path_basename(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash != NULL ? slash + 1 : path;
}

static int compare_name(const ps_file_entry *left, const ps_file_entry *right) {
    size_t index = 0;
    while (left->name[index] != '\0' && right->name[index] != '\0') {
        char a = ps_lower_ascii(left->name[index]);
        char b = ps_lower_ascii(right->name[index]);
        if (a != b)
            return a < b ? -1 : 1;
        index++;
    }
    if (left->name[index] == right->name[index])
        return 0;
    return left->name[index] == '\0' ? -1 : 1;
}

static int compare_entries(const ps_file_entry *left, const ps_file_entry *right,
                           ps_file_sort sort) {
    int result = 0;
    if (sort == PS_FILE_SORT_NEWEST) {
        result =
            left->modified == right->modified ? 0 : (left->modified > right->modified ? -1 : 1);
    } else if (sort == PS_FILE_SORT_OLDEST) {
        result =
            left->modified == right->modified ? 0 : (left->modified < right->modified ? -1 : 1);
    } else if (sort == PS_FILE_SORT_SIZE) {
        result = left->size == right->size ? 0 : (left->size > right->size ? -1 : 1);
    } else if (sort == PS_FILE_SORT_DURATION) {
        result = left->estimated_s == right->estimated_s
                     ? 0
                     : (left->estimated_s > right->estimated_s ? -1 : 1);
    }
    if (result == 0)
        result = compare_name(left, right);
    if (result == 0)
        result = strcmp(left->path, right->path);
    return result;
}

static void cache_add(const ps_file_entry *entry) {
    const char *name;
    ps_file_entry copy;
    if (s_files.count >= PS_UI_FILES_MAX || !ps_file_path_safe(entry->path))
        return;
    name = entry->name[0] != '\0' ? entry->name : path_basename(entry->path);
    if (name[0] == '\0')
        return;
    memset(&copy, 0, sizeof(copy));
    if (!ps_copy_text(copy.path, sizeof(copy.path), entry->path) ||
        !ps_copy_text(copy.name, sizeof(copy.name), name) ||
        !ps_copy_text(copy.filament_type, sizeof(copy.filament_type), entry->filament_type) ||
        !ps_copy_text(copy.thumbnail, sizeof(copy.thumbnail), entry->thumbnail))
        return;
    copy.size = entry->size;
    copy.modified = entry->modified;
    copy.estimated_s = entry->estimated_s;
    copy.filament_mm = entry->filament_mm;
    copy.filament_g = entry->filament_g;
    s_files.entries[s_files.count++] = copy;
}

static void cache_apply(const char *query, ps_file_sort sort) {
    s_files.visible_count = 0;
    for (uint16_t i = 0; i < s_files.count; i++) {
        const ps_file_entry *e = &s_files.entries[i];
        if (!query || query[0] == '\0' || ps_contains_ci(e->name, query) ||
            ps_contains_ci(e->path, query))
            s_files.visible[s_files.visible_count++] = i;
    }
    for (uint16_t i = 1; i < s_files.visible_count; i++) {
        uint16_t key = s_files.visible[i];
        uint16_t j = i;
        while (j > 0 && compare_entries(&s_files.entries[s_files.visible[j - 1]],
                                        &s_files.entries[key], sort) > 0) {
            s_files.visible[j] = s_files.visible[j - 1];
            j--;
        }
        s_files.visible[j] = key;
    }
}

static void fill_index(const ps_ui_model *m) {
    memset(&s_files, 0, sizeof(s_files));
    for (uint8_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++) {
        ps_file_entry entry;
        if (!ps_print_folder_direct(&m->files[i]))
            continue;
        memset(&entry, 0, sizeof(entry));
        ps_copy_text(entry.path, sizeof(entry.path), m->files[i].path);
        ps_copy_text(entry.name, sizeof(entry.name), m->files[i].name);
        ps_copy_text(entry.thumbnail, sizeof(entry.thumbnail), m->files[i].thumbnail);
        ps_copy_text(entry.filament_type, sizeof(entry.filament_type), m->files[i].filament_type);
        entry.size = m->files[i].size;
        entry.modified = m->files[i].modified;
        entry.estimated_s = m->files[i].minutes * 60u;
        entry.filament_g = m->files[i].grams;
        if (entry.path[0] == '\0')
            ps_copy_text(entry.path, sizeof(entry.path), entry.name);
        cache_add(&entry);
    }
    cache_apply(ps_print_query(), ps_print_sort());
}

static void append_meta(char *buf, size_t cap, const char *part) {
    size_t len;
    if (!buf || cap == 0 || !part || part[0] == '\0')
        return;
    len = strlen(buf);
    if (len == 0)
        snprintf(buf, cap, "%s", part);
    else if (len + 3 < cap)
        snprintf(buf + len, cap - len, "%s%s", META_DOT, part);
}

/* Compact slicer metadata; optional file size for list rows and popup parity. */
static void meta_text(const ps_file_entry *file, char *buf, size_t cap, bool with_size) {
    char part[32];
    if (!buf || cap == 0)
        return;
    buf[0] = '\0';
    uint32_t minutes = file->estimated_s / 60u;
    if (minutes >= 60u) {
        snprintf(part, sizeof(part), "%uh %02um", minutes / 60u, minutes % 60u);
        append_meta(buf, cap, part);
    } else if (minutes > 0) {
        snprintf(part, sizeof(part), "%um", minutes);
        append_meta(buf, cap, part);
    }
    if (file->filament_g > 0.05f) {
        snprintf(part, sizeof(part), "%.0f g", (double)file->filament_g);
        append_meta(buf, cap, part);
    }
    if (file->filament_type[0] != '\0')
        append_meta(buf, cap, file->filament_type);
    if (file->size > 0) {
        if (file->size >= 1024u * 1024u)
            snprintf(part, sizeof(part), "%.1f MB", (double)file->size / (1024.0 * 1024.0));
        else if (file->size >= 1024u)
            snprintf(part, sizeof(part), "%u KB", (unsigned)(file->size / 1024u));
        else
            snprintf(part, sizeof(part), "%u B", (unsigned)file->size);
        if (buf[0] == '\0' || with_size)
            append_meta(buf, cap, part);
    }
}

static lv_obj_t *grid_tile(lv_obj_t *parent, const ps_file_entry *file, const ps_print_grid *grid,
                           const ps_print_geometry *geom) {
    bool four = grid && grid->cols >= 4;
    bool compact = ps_ui_m3_tokens_compact();
    char title[PS_FILENAME_MAX];
    lv_obj_t *scrim;
    ps_card_parts card = ps_print_media_card(parent, geom->pad);
    lv_obj_set_size(card.card, geom->tile_w, geom->tile_h);
    ps_ui_min_height(card.card, 48);
    lv_obj_set_hidden(card.header, true);
    lv_obj_set_hidden(card.footer, true);
    ps_ui_card_fill(&card);
    ps_ui_pad(card.body, 0, 0, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *media = ps_print_badged_thumb_box(card.body, file->thumbnail, raw_name(file),
                                                geom->thumb_w, geom->thumb_h, geom->thumb_size);

    scrim = media ? ps_ui_m3_overlay_scrim_create(media) : NULL;
    if (scrim) {
        lv_obj_set_size(scrim, LV_PCT(100), LV_SIZE_CONTENT);
        ps_ui_m3_num(scrim, LV_STYLE_MARGIN_TOP, ps_ui_m3_space(1), 0);
        lv_obj_set_clickable(scrim, false);
        lv_obj_set_event_bubble(scrim, true);
        ps_print_smart_title(raw_name(file), title, sizeof(title));
        lv_obj_t *name = ps_ui_label(scrim, title, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
        lv_obj_set_width(name, LV_PCT(100));
        ps_ui_text_font(name, (compact || four) ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(12));
        ps_ui_fit(name);
        ps_ui_text_center(name);
        if (!four) {
            char meta[96];
            meta_text(file, meta, sizeof(meta), false);
            if (meta[0] != '\0') {
                lv_obj_t *line =
                    ps_ui_label(scrim, meta, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
                lv_obj_set_width(line, LV_PCT(100));
                ps_ui_text_font(line, ps_ui_m3_font_base(10));
                ps_ui_fit(line);
                ps_ui_text_center(line);
            }
        }
    }
    lv_obj_add_event_cb(card.card, tile_pressed, LV_EVENT_CLICKED, (void *)file);
    ps_print_media_bind(card.card);
    return card.card;
}

static lv_obj_t *list_row(lv_obj_t *parent, const ps_file_entry *file) {
    bool compact = ps_ui_m3_tokens_compact();
    int32_t thumb = compact ? 52 : 64;
    char meta[128];
    char title[PS_FILENAME_MAX];
    ps_card_parts card = ps_print_media_card(parent, ps_ui_m3_space(1));
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, thumb + ps_ui_m3_space(4));
    ps_ui_min_height(card.card, 48);
    lv_obj_set_hidden(card.header, true);
    lv_obj_set_hidden(card.footer, true);
    ps_ui_card_fill(&card);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 0, ps_ui_m3_space(2));
    (void)ps_ui_thumb(card.body, file->thumbnail, thumb);
    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    ps_ui_pad(info, 0, ps_ui_m3_space(1), 0);
    ps_print_smart_title(raw_name(file), title, sizeof(title));
    lv_obj_t *title_row = ps_ui_row(info);
    lv_obj_set_width(title_row, LV_PCT(100));
    ps_ui_pad(title_row, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *name = ps_ui_label(title_row, title, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(name, 1);
    lv_obj_set_width(name, 0);
    ps_ui_text_font(name, ps_ui_m3_font_base(12));
    ps_ui_fit(name);
    (void)ps_print_type_badge(title_row, raw_name(file));
    meta_text(file, meta, sizeof(meta), true);
    if (meta[0] != '\0') {
        lv_obj_t *line =
            ps_ui_label(info, meta, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(line, LV_PCT(100));
        ps_ui_text_font(line, ps_ui_m3_font_base(10));
        ps_ui_fit(line);
    }
    lv_obj_add_event_cb(card.card, tile_pressed, LV_EVENT_CLICKED, (void *)file);
    ps_print_media_bind(card.card);
    return card.card;
}

static lv_obj_t *file_card(lv_obj_t *parent, const ps_file_entry *file, const ps_print_grid *grid,
                           const ps_print_geometry *geom) {
    if (grid && grid->list)
        return list_row(parent, file);
    return grid_tile(parent, file, grid, geom);
}

static void empty_state(lv_obj_t *parent, const ps_ui_model *m) {
    const char *text;
    if (m->link_state == PS_LINK_CONNECTING)
        text = "Loading G-code files...";
    else if (m->link_state == PS_LINK_DISCONNECTED)
        text = "Printer offline - connect to browse G-code files";
    else if (m->link_state == PS_LINK_STALE)
        text = "File list is stale - waiting for the next update";
    else
        text = "No G-code files found on the printer";
    (void)ps_ui_empty_state(parent, text);
}

static lv_obj_t *files_content(lv_obj_t *parent, const ps_ui_model *m) {
    ps_print_grid grid = ps_print_current_grid();
    ps_print_geometry geom;
    bool list = grid.list;
    const char *query = ps_print_query();
    uint8_t folders;
    lv_obj_t *content;
    int32_t gap = ps_ui_m3_space(1);
    ps_print_folders_sync(m);
    content = lv_obj_create(parent);
    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_flex_flow(content, list ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    ps_ui_transparent(content);
    ps_ui_pad(content, 0, gap, gap);
    ps_ui_scrollbar_gutter(content);
    if (m->file_count == 0) {
        empty_state(content, m);
        return content;
    }
    fill_index(m);
    if (!list)
        lv_obj_update_layout(content);
    geom = ps_print_grid_geometry(&grid, list ? 0 : lv_obj_get_content_width(content),
                                  list ? 0 : lv_obj_get_content_height(content),
                                  ps_ui_m3_tokens_compact());
    folders = ps_print_folder_cards(content, m, query, &grid, &geom);
    if (s_files.visible_count == 0) {
        if (folders > 0)
            return content;
        lv_obj_t *label = ps_ui_label(
            content, query[0] != '\0' ? "No files match this search" : "This folder is empty",
            PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(label, LV_PCT(100));
        return content;
    }
    for (uint16_t i = 0; i < s_files.visible_count; i++) {
        const ps_file_entry *file = &s_files.entries[s_files.visible[i]];
        (void)file_card(content, file, &grid, &geom);
    }
    return content;
}

lv_obj_t *ps_print_files_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    ps_print_folders_sync(ctx->model);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, ps_ui_m3_space(1), 0);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    (void)ps_print_header(root, ctx);
    if (ps_print_tab() == PS_PRINT_TAB_QUEUE) {
        (void)ps_print_queue_history_page(root, ctx);
        return root;
    }
    ps_print_folder_breadcrumbs(root);
    (void)files_content(root, ctx->model);
    return root;
}
