/*
 * Purpose: Renders the Print files tab with search, sort, view modes, and thumbnails.
 * Ownership: Creates widgets under the caller's parent; tab/filter state is static.
 * Threading: Single UI thread only.
 * Lifetime: Static bounded file index; widgets are LVGL-owned.
 * Related: ui/screens/ps_print_queue.c, core/ps_files.h, ui/ps_ui_util.h
 */
#include "ui/screens/ps_print_screens.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "core/ps_files.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

enum { PS_TAB_FILES = 0, PS_TAB_QUEUE = 1, PS_TAB_HISTORY = 2 };

static int s_tab;
static bool s_grid = true;
static ps_file_sort s_sort = PS_FILE_SORT_NEWEST;
static char s_query[48];
static ps_file_list s_files;
static lv_obj_t *s_search_modal;

static void set_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0)
        return;
    size_t n = src ? strlen(src) : 0;
    if (n >= cap)
        n = cap - 1;
    if (n)
        memcpy(dst, src, n);
    dst[n] = '\0';
}

static void view_pressed(lv_event_t *e) {
    (void)e;
    s_grid = !s_grid;
    ps_ui_refresh_screen();
}

static void sort_pressed(lv_event_t *e) {
    (void)e;
    s_sort = (ps_file_sort)(((int)s_sort + 1) % 4);
    ps_ui_refresh_screen();
}

static void search_apply(lv_event_t *e) {
    lv_obj_t *textarea = lv_event_get_user_data(e);
    const char *text = lv_textarea_get_text(textarea);
    set_str(s_query, sizeof(s_query), text);
    if (s_search_modal) {
        m3e_modal_close(s_search_modal);
        s_search_modal = NULL;
    }
    ps_ui_refresh_screen();
}

static void search_clear(lv_event_t *e) {
    (void)e;
    s_query[0] = '\0';
    if (s_search_modal) {
        m3e_modal_close(s_search_modal);
        s_search_modal = NULL;
    }
    ps_ui_refresh_screen();
}

static void search_close(lv_event_t *e) {
    (void)e;
    if (s_search_modal) {
        m3e_modal_close(s_search_modal);
        s_search_modal = NULL;
    }
}

static void search_pressed(lv_event_t *e) {
    (void)e;
    s_search_modal = m3e_modal_create(ps_ui_layer(), "Search files");
    lv_obj_t *body = m3e_modal_body(s_search_modal);
    lv_obj_t *textarea = lv_textarea_create(body);
    lv_textarea_set_one_line(textarea, true);
    lv_textarea_set_placeholder_text(textarea, "Name or folder");
    lv_textarea_set_text(textarea, s_query);
    lv_obj_set_width(textarea, LV_PCT(100));
    ps_ui_input_style(textarea);
    lv_obj_t *kb = m3e_keyboard_create(body, textarea);
    lv_obj_set_width(kb, LV_PCT(100));
    lv_obj_t *footer = m3e_modal_footer(s_search_modal);
    lv_obj_t *clear = m3e_button_create(footer, "Clear", M3E_BUTTON_TEXT);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(clear, search_clear, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(cancel, search_close, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(apply, search_apply, LV_EVENT_CLICKED, textarea);
    lv_obj_add_event_cb(textarea, search_apply, LV_EVENT_READY, textarea);
}

static void print_pressed(lv_event_t *e) {
    const ps_file_entry *file = lv_event_get_user_data(e);
    ps_modal_print(ps_ui_layer(), file->path[0] != '\0' ? file->path : file->name);
}

static void fill_index(const ps_ui_model *m) {
    ps_files_init(&s_files);
    for (uint8_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++) {
        ps_file_entry entry;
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
    ps_files_apply(&s_files, s_query, s_sort);
}

static void file_meta(const ps_file_entry *file, char *out, size_t cap) {
    uint32_t seconds = file->estimated_s ? file->estimated_s : 0;
    double mb = (double)file->size / (1024.0 * 1024.0);
    snprintf(out, cap, "%uh %02um - %.1f MB - %.0f g", seconds / 3600u, (seconds / 60u) % 60u, mb,
             file->filament_g);
}

static lv_obj_t *file_row(lv_obj_t *parent, const ps_file_entry *file) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, 72);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_flex_grow(card.body, 1);
    (void)ps_ui_thumb(card.body, file->thumbnail, 48);
    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_t *name = ps_ui_label(info, file->name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    ps_ui_single_line(name);
    char meta[96];
    file_meta(file, meta, sizeof(meta));
    ps_ui_caption(info, meta, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *print = m3e_button_create(card.body, "Print", M3E_BUTTON_TONAL);
    lv_obj_set_size(print, 74, 44);
    ps_ui_dense(print);
    lv_obj_add_event_cb(print, print_pressed, LV_EVENT_CLICKED, (void *)file);
    lv_obj_add_event_cb(card.card, print_pressed, LV_EVENT_CLICKED, (void *)file);
    return card.card;
}

static lv_obj_t *file_grid(lv_obj_t *parent, const ps_file_entry *file) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(45), 150);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    (void)ps_ui_thumb(card.body, file->thumbnail, 56);
    lv_obj_t *name = ps_ui_label(card.body, file->name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_height(name, 20);
    char meta[96];
    file_meta(file, meta, sizeof(meta));
    lv_obj_t *sub = ps_ui_caption(card.body, meta, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(sub, LV_PCT(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);
    lv_obj_set_height(sub, 18);
    lv_obj_t *print = m3e_button_create(card.footer, "Print", M3E_BUTTON_TONAL);
    lv_obj_set_size(print, LV_PCT(100), 38);
    ps_ui_dense(print);
    lv_obj_add_event_cb(print, print_pressed, LV_EVENT_CLICKED, (void *)file);
    lv_obj_add_event_cb(card.card, print_pressed, LV_EVENT_CLICKED, (void *)file);
    return card.card;
}

static int32_t s_tab_map[3];
static uint32_t s_tab_map_count;

static void tab_segment_pressed(lv_event_t *e) {
    uint32_t index = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    if (index >= s_tab_map_count)
        return;
    s_tab = s_tab_map[index];
    ps_ui_refresh_screen();
}

static void tab_bar(lv_obj_t *parent, const ps_ui_model *m) {
    const char *labels[3];
    uint32_t active = 0;
    s_tab_map_count = 0;
    labels[s_tab_map_count] = "Files";
    s_tab_map[s_tab_map_count++] = PS_TAB_FILES;
    if (ps_ui_queue_available(m)) {
        labels[s_tab_map_count] = "Queue";
        s_tab_map[s_tab_map_count++] = PS_TAB_QUEUE;
    }
    if (ps_ui_history_available(m)) {
        labels[s_tab_map_count] = "History";
        s_tab_map[s_tab_map_count++] = PS_TAB_HISTORY;
    }
    for (uint32_t i = 0; i < s_tab_map_count; i++) {
        if (s_tab_map[i] == s_tab)
            active = i;
    }
    lv_obj_set_width(ps_ui_segment(parent, labels, s_tab_map_count, active, tab_segment_pressed),
                     LV_PCT(100));
}

static void files_toolbar(lv_obj_t *parent) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    lv_obj_t *search = m3e_button_create(row, s_query[0] ? s_query : "Search", M3E_BUTTON_TONAL);
    lv_obj_set_flex_grow(search, 1);
    lv_obj_set_height(search, 38);
    ps_ui_dense(search);
    ps_ui_button_fit(search);
    lv_obj_add_event_cb(search, search_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *view = m3e_button_create(row, s_grid ? "Grid" : "List", M3E_BUTTON_OUTLINED);
    lv_obj_set_size(view, 68, 38);
    ps_ui_dense(view);
    lv_obj_add_event_cb(view, view_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *sort = m3e_button_create(row, ps_file_sort_name(s_sort), M3E_BUTTON_OUTLINED);
    lv_obj_set_size(sort, 88, 38);
    ps_ui_dense(sort);
    lv_obj_add_event_cb(sort, sort_pressed, LV_EVENT_CLICKED, NULL);
}

static lv_obj_t *files_content(lv_obj_t *parent, const ps_ui_model *m) {
    lv_obj_t *content = lv_obj_create(parent);
    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_flex_flow(content, s_grid ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    ps_ui_transparent(content);
    ps_ui_pad(content, 0, m3e_space(2), m3e_space(2));
    if (m->file_count == 0) {
        lv_obj_t *msg = ps_ui_label(content, "No G-code files discovered", M3E_TEXT_BODY,
                                    M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(msg, LV_PCT(100));
        return content;
    }
    fill_index(m);
    if (s_files.visible_count == 0) {
        lv_obj_t *msg = ps_ui_label(content, "No files match this search", M3E_TEXT_BODY,
                                    M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(msg, LV_PCT(100));
        return content;
    }
    for (uint16_t i = 0; i < s_files.visible_count; i++) {
        const ps_file_entry *file = ps_files_at(&s_files, i);
        if (file)
            (void)(s_grid ? file_grid(content, file) : file_row(content, file));
    }
    return content;
}

lv_obj_t *ps_print_files_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    if (s_tab == PS_TAB_QUEUE && !ps_ui_queue_available(m))
        s_tab = PS_TAB_FILES;
    if (s_tab == PS_TAB_HISTORY && !ps_ui_history_available(m))
        s_tab = PS_TAB_FILES;

    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);

    lv_obj_t *title = ps_ui_label(root, "Print Library", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(title, LV_PCT(100));
    tab_bar(root, m);

    if (s_tab == PS_TAB_FILES)
        files_toolbar(root);
    if (s_tab == PS_TAB_QUEUE)
        (void)ps_print_queue_page(root, ctx);
    else if (s_tab == PS_TAB_HISTORY)
        (void)ps_print_history_page(root, ctx);
    else
        (void)files_content(root, m);
    return root;
}
