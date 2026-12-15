/*
 * Purpose: Renders the Print files body: sortable G-code cards with thumbnails and actions.
 * Ownership: Creates widgets under the caller's parent; the filtered index is module-static.
 * Threading: Single UI thread only.
 * Lifetime: Static bounded file index; widgets are LVGL-owned.
 * Related: ui/screens/ps_print.c, core/ps_files.h, ui/ps_ui_thumb.c
 */
#include "ui/screens/ps_print_screens.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "core/ps_files.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_folders.h"

/* U+2022 BULLET: the only separator glyph present in the baked Montserrat fonts. */
#define META_DOT " \xE2\x80\xA2 "

static ps_file_list s_files;

static void set_str(char *dst, size_t cap, const char *src) {
    if (dst && cap)
        snprintf(dst, cap, "%s", src ? src : "");
}

static void queue_pressed(lv_event_t *e) {
    const ps_file_entry *file = lv_event_get_user_data(e);
    lv_event_stop_bubbling(e);
    (void)ps_ui_intent_submit(ps_intent_queue_add(file->path[0] != '\0' ? file->path : file->name));
}

static void print_pressed(lv_event_t *e) {
    const ps_file_entry *file = lv_event_get_user_data(e);
    lv_event_stop_bubbling(e);
    ps_modal_print(ps_ui_layer(), file->path[0] != '\0' ? file->path : file->name);
}

static void fill_index(const ps_ui_model *m) {
    ps_files_init(&s_files);
    for (uint8_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++) {
        ps_file_entry entry;
        if (!ps_print_folder_direct(&m->files[i]))
            continue;
        memset(&entry, 0, sizeof(entry));
        set_str(entry.path, sizeof(entry.path), m->files[i].path);
        set_str(entry.name, sizeof(entry.name), m->files[i].name);
        set_str(entry.thumbnail, sizeof(entry.thumbnail), m->files[i].thumbnail);
        set_str(entry.filament_type, sizeof(entry.filament_type), m->files[i].filament_type);
        entry.size = m->files[i].size;
        entry.modified = m->files[i].modified;
        entry.estimated_s = m->files[i].minutes * 60u;
        entry.filament_g = m->files[i].grams;
        if (entry.path[0] == '\0')
            set_str(entry.path, sizeof(entry.path), entry.name);
        (void)ps_files_add(&s_files, &entry);
    }
    ps_files_apply(&s_files, ps_print_query(), ps_print_sort());
}

/* Real slicer metadata when present; file size only as the last resort. */
static void meta_text(const ps_file_entry *file, char *buf, size_t cap) {
    uint32_t minutes = file->estimated_s / 60u;
    bool grams = file->filament_g > 0.05f;
    bool typed = file->filament_type[0] != '\0';
    char duration[20] = "";
    if (minutes >= 60)
        snprintf(duration, sizeof(duration), "%uh%02um", minutes / 60u, minutes % 60u);
    else if (minutes > 0)
        snprintf(duration, sizeof(duration), "%um", minutes);
    if (duration[0] && grams && typed)
        snprintf(buf, cap, "%s" META_DOT "%.0fg %s", duration, (double)file->filament_g,
                 file->filament_type);
    else if (duration[0] && grams)
        snprintf(buf, cap, "%s" META_DOT "%.0fg", duration, (double)file->filament_g);
    else if (duration[0])
        snprintf(buf, cap, "%s", duration);
    else if (grams && typed)
        snprintf(buf, cap, "%.0fg %s", (double)file->filament_g, file->filament_type);
    else if (file->size >= 50000u)
        snprintf(buf, cap, "%.1f MB", (double)file->size / (1024.0 * 1024.0));
    else
        buf[0] = '\0';
}

/* 40 px surface-low preview box; a cube only when the slicer key is absent. */
static lv_obj_t *thumb_box(lv_obj_t *parent, const ps_file_entry *file, int32_t size) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_size(box, size, size);
    lv_obj_set_scrollable(box, false);
    ps_ui_pad(box, 0, 0, 0);
    m3e_style_apply_bg(box, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_shape(box, M3E_SHAPE_XS);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (file->thumbnail[0] != '\0')
        (void)ps_ui_thumb(box, file->thumbnail, size);
    else
        (void)ps_ui_cube(box, size);
    return box;
}

static lv_obj_t *action_row(lv_obj_t *parent, const ps_file_entry *file, bool tight) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    lv_obj_t *print = m3e_button_create(row, "Print", M3E_BUTTON_PILL);
    lv_obj_set_flex_grow(print, 1);
    lv_obj_set_height(print, 30);
    ps_ui_button_fit(print);
    lv_obj_set_ext_click_area(print, 4);
    lv_obj_add_event_cb(print, print_pressed, LV_EVENT_CLICKED, (void *)file);
    lv_obj_t *queue = m3e_button_create(row, tight ? "+" : "+ Queue", M3E_BUTTON_OUTLINED);
    lv_obj_set_size(queue, tight ? 34 : 74, 30);
    ps_ui_button_fit(queue);
    lv_obj_set_ext_click_area(queue, 4);
    lv_obj_add_event_cb(queue, queue_pressed, LV_EVENT_CLICKED, (void *)file);
    return row;
}

static lv_obj_t *card_header(lv_obj_t *card, const ps_file_entry *file, bool four) {
    char meta[64];
    meta_text(file, meta, sizeof(meta));
    lv_obj_t *head = ps_ui_row(card);
    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_pad(head, 0, 0, m3e_space(1));
    (void)thumb_box(head, file, four ? 30 : 40);
    lv_obj_t *info = ps_ui_col(head);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    lv_obj_t *name = ps_ui_label(info, file->name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_fit(name);
    ps_ui_text_font(name, four ? &lv_font_montserrat_10 : &lv_font_montserrat_12);
    lv_obj_t *line = ps_ui_row(info);
    lv_obj_set_width(line, LV_PCT(100));
    if (!four) {
        lv_obj_t *badge =
            ps_ui_chip(line, "GCODE", M3E_ROLE_PRIMARY_CONTAINER, M3E_ROLE_ON_PRIMARY_CONTAINER);
        ps_ui_text_font(badge, &lv_font_montserrat_10);
    }
    lv_obj_t *meta_label = ps_ui_caption(line, meta, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_flex_grow(meta_label, 1);
    ps_ui_text_font(meta_label, &lv_font_montserrat_10);
    ps_ui_fit(meta_label);
    return head;
}

static lv_obj_t *file_card(lv_obj_t *parent, const ps_file_entry *file, const ps_ui_model *m) {
    bool list = ps_print_density() == PS_PRINT_DENSITY_LIST;
    bool four = ps_print_density() == PS_PRINT_DENSITY_4X2;
    bool last = m->snap.filename[0] != '\0' && strcmp(m->snap.filename, file->name) == 0;
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, list ? LV_PCT(100) : LV_PCT(four ? 23 : 48));
    lv_obj_set_height(card.card, list ? 72 : 106);
    ps_ui_pad(card.card, 2, m3e_space(1), 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    if (last)
        m3e_style_apply_outline(card.card, M3E_ROLE_PRIMARY);

    if (list) {
        lv_obj_t *head = card_header(card.body, file, false);
        lv_obj_set_flex_grow(head, 1);
        lv_obj_t *actions = action_row(head, file, true);
        lv_obj_set_width(actions, 106);
        return card.card;
    }
    (void)card_header(card.body, file, four);
    (void)action_row(card.body, file, four);
    lv_obj_add_event_cb(card.card, print_pressed, LV_EVENT_CLICKED, (void *)file);
    return card.card;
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
    lv_obj_t *label = ps_ui_label(parent, text, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
}

static lv_obj_t *files_content(lv_obj_t *parent, const ps_ui_model *m) {
    bool list = ps_print_density() == PS_PRINT_DENSITY_LIST;
    const char *query = ps_print_query();
    uint8_t folders;
    lv_obj_t *content;
    ps_print_folders_sync(m);
    content = lv_obj_create(parent);
    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_flex_flow(content, list ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(content, list ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    ps_ui_transparent(content);
    ps_ui_pad(content, 0, m3e_space(1), m3e_space(1));
    if (m->file_count == 0) {
        empty_state(content, m);
        return content;
    }
    fill_index(m);
    folders = ps_print_folder_cards(content, m, query);
    if (s_files.visible_count == 0) {
        if (folders > 0)
            return content;
        lv_obj_t *label = ps_ui_label(
            content, query[0] != '\0' ? "No files match this search" : "This folder is empty",
            M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(label, LV_PCT(100));
        return content;
    }
    for (uint16_t i = 0; i < s_files.visible_count; i++) {
        const ps_file_entry *file = ps_files_at(&s_files, i);
        if (file)
            (void)file_card(content, file, m);
    }
    return content;
}

lv_obj_t *ps_print_files_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    ps_print_folders_sync(ctx->model);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);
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
