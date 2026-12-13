/*
 * Purpose: Renders the Print files tab with sort, density, search, and file cards.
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

enum { PS_TAB_FILES = 0, PS_TAB_QUEUE = 1 };

static int s_tab;
static bool s_grid = true;
static ps_file_sort s_sort = PS_FILE_SORT_NEWEST;
static char s_query[48];
static ps_file_list s_files;
static lv_obj_t *s_search_modal;

static void set_str(char *dst, size_t cap, const char *src) {
    if (dst && cap)
        snprintf(dst, cap, "%s", src ? src : "");
}

static void view_pressed(lv_event_t *e) {
    s_grid = (intptr_t)lv_event_get_user_data(e) != 0;
    ps_ui_refresh_screen();
}

static const char *sort_label(ps_file_sort sort) {
    static const char *names[] = {"Recent", "Name", "Duration", "Size"};
    return (unsigned)sort < 4u ? names[sort] : "Recent";
}

static void sort_pressed(lv_event_t *e) {
    (void)e;
    s_sort = s_sort == PS_FILE_SORT_NEWEST ? PS_FILE_SORT_NAME
             : s_sort == PS_FILE_SORT_NAME ? PS_FILE_SORT_DURATION
                                           : PS_FILE_SORT_NEWEST;
    ps_ui_refresh_screen();
}

static void search_deleted(lv_event_t *e) {
    (void)e;
    s_search_modal = NULL;
}

static void close_search(void) {
    if (s_search_modal)
        m3e_modal_close(s_search_modal);
    s_search_modal = NULL;
}

static void search_apply(lv_event_t *e) {
    lv_obj_t *textarea = lv_event_get_user_data(e);
    const char *text = lv_textarea_get_text(textarea);
    set_str(s_query, sizeof(s_query), text);
    close_search();
    ps_ui_refresh_screen();
}

static void search_clear(lv_event_t *e) {
    (void)e;
    s_query[0] = '\0';
    close_search();
    ps_ui_refresh_screen();
}

static void search_close(lv_event_t *e) {
    (void)e;
    close_search();
}

static void search_pressed(lv_event_t *e) {
    (void)e;
    if (s_search_modal != NULL)
        return;
    s_search_modal = m3e_modal_create(ps_ui_layer(), "Search files");
    lv_obj_add_event_cb(s_search_modal, search_deleted, LV_EVENT_DELETE, NULL);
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
    uint32_t seconds = file->estimated_s;
    double mb = (double)file->size / (1024.0 * 1024.0);
    snprintf(out, cap, "%uh %02um - %.0f g - %.1f MB", seconds / 3600u, (seconds / 60u) % 60u,
             file->filament_g, mb);
}

static void add_actions(lv_obj_t *parent, const ps_file_entry *file, int32_t height) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    lv_obj_t *print = m3e_button_create(row, "Print", M3E_BUTTON_TONAL);
    lv_obj_set_flex_grow(print, 1);
    lv_obj_set_height(print, height);
    ps_ui_dense(print);
    lv_obj_set_ext_click_area(print, 5);
    lv_obj_add_event_cb(print, print_pressed, LV_EVENT_CLICKED, (void *)file);
    lv_obj_t *queue = m3e_button_create(row, "+ Queue", M3E_BUTTON_OUTLINED);
    lv_obj_set_flex_grow(queue, 1);
    lv_obj_set_height(queue, height);
    ps_ui_dense(queue);
    ps_ui_button_fit(queue);
    lv_obj_set_ext_click_area(queue, 5);
    lv_obj_add_event_cb(queue, queue_pressed, LV_EVENT_CLICKED, (void *)file);
}

static lv_obj_t *file_thumb(lv_obj_t *parent, const ps_file_entry *file, int32_t size) {
    if (file->thumbnail[0] != '\0')
        return ps_ui_thumb(parent, file->thumbnail, size);
    return ps_ui_cube(parent, size);
}

static lv_obj_t *file_card(lv_obj_t *parent, const ps_file_entry *file, bool grid) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, grid ? LV_PCT(48) : LV_PCT(100));
    lv_obj_set_height(card.card, grid ? 146 : 70);
    ps_ui_pad(card.card, m3e_space(2), m3e_space(1), 0);
    ps_ui_card_fill(&card);
    char meta[96];
    file_meta(file, meta, sizeof(meta));
    lv_obj_t *thumb;
    if (grid) {
        lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        thumb = file_thumb(card.body, file, 36);
        (void)thumb;
        lv_obj_t *name = ps_ui_label(card.body, file->name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        ps_ui_fit(name);
        lv_obj_t *sub = ps_ui_caption(card.body, meta, M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_fit(sub);
        lv_obj_set_flex_grow(card.body, 1);
    } else {
        lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        (void)file_thumb(card.body, file, 34);
        lv_obj_t *info = ps_ui_col(card.body);
        lv_obj_set_flex_grow(info, 1);
        lv_obj_t *name = ps_ui_label(info, file->name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        ps_ui_fit(name);
        lv_obj_t *sub = ps_ui_caption(info, meta, M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_fit(sub);
    }
    add_actions(card.card, file, grid ? 34 : 36);
    lv_obj_add_event_cb(card.card, print_pressed, LV_EVENT_CLICKED, (void *)file);
    return card.card;
}

static void tab_pressed(lv_event_t *e) {
    s_tab = (int)(intptr_t)lv_event_get_user_data(e);
    ps_ui_refresh_screen();
}

static void tab_bar(lv_obj_t *parent, const ps_ui_model *m) {
    const char *labels[2];
    uint32_t count = 0;
    labels[count++] = "Files";
    if (ps_ui_queue_available(m) || ps_ui_history_available(m))
        labels[count++] = "Queue & History";
    lv_obj_set_width(ps_ui_segment(parent, labels, count, (uint32_t)s_tab, tab_pressed),
                     LV_PCT(100));
}

static void files_toolbar(lv_obj_t *parent) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    char sort_text[32];
    snprintf(sort_text, sizeof(sort_text), "Sort: %s " LV_SYMBOL_DOWN, sort_label(s_sort));
    lv_obj_t *sort = m3e_button_create(row, sort_text, M3E_BUTTON_OUTLINED);
    lv_obj_set_size(sort, 132, 32);
    ps_ui_dense(sort);
    ps_ui_button_fit(sort);
    lv_obj_set_ext_click_area(sort, 6);
    lv_obj_add_event_cb(sort, sort_pressed, LV_EVENT_CLICKED, NULL);

    const char *density[] = {"List", "2x2"};
    lv_obj_t *seg = ps_ui_segment(row, density, 2, s_grid ? 1 : 0, view_pressed);
    lv_obj_set_size(seg, 104, 32);

    lv_obj_t *search =
        m3e_button_create(row, s_query[0] ? s_query : "Search files", M3E_BUTTON_STANDARD);
    lv_obj_set_flex_grow(search, 1);
    lv_obj_set_height(search, 32);
    ps_ui_dense(search);
    ps_ui_button_fit(search);
    ps_ui_single_line(lv_obj_get_child(search, 0));
    lv_obj_set_ext_click_area(search, 6);
    lv_obj_add_event_cb(search, search_pressed, LV_EVENT_CLICKED, NULL);
}

static lv_obj_t *files_content(lv_obj_t *parent, const ps_ui_model *m) {
    lv_obj_t *content = lv_obj_create(parent);
    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_flex_flow(content, s_grid ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    ps_ui_transparent(content);
    ps_ui_pad(content, 0, m3e_space(2), m3e_space(1));
    if (m->file_count == 0) {
        ps_ui_label(content, "No G-code files discovered", M3E_TEXT_BODY,
                    M3E_ROLE_ON_SURFACE_VARIANT);
        return content;
    }
    fill_index(m);
    if (s_files.visible_count == 0) {
        ps_ui_label(content, "No files match this search", M3E_TEXT_BODY,
                    M3E_ROLE_ON_SURFACE_VARIANT);
        return content;
    }
    for (uint16_t i = 0; i < s_files.visible_count; i++) {
        const ps_file_entry *file = ps_files_at(&s_files, i);
        if (file)
            (void)file_card(content, file, s_grid);
    }
    return content;
}

lv_obj_t *ps_print_files_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    if (s_tab == PS_TAB_QUEUE && !ps_ui_queue_available(m) && !ps_ui_history_available(m))
        s_tab = PS_TAB_FILES;

    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);

    tab_bar(root, m);
    if (s_tab == PS_TAB_QUEUE) {
        (void)ps_print_queue_history_page(root, ctx);
        return root;
    }
    files_toolbar(root);
    lv_obj_t *crumb = ps_ui_row(root);
    lv_obj_set_width(crumb, LV_PCT(100));
    ps_ui_chip(crumb, LV_SYMBOL_DIRECTORY "  Root", M3E_ROLE_SURFACE_CONTAINER_HIGH,
               M3E_ROLE_ON_SURFACE_VARIANT);
    (void)files_content(root, m);
    return root;
}
