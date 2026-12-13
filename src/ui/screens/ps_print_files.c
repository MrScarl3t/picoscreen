/*
 * Purpose: Renders the Print files body and cards for the shared idle header.
 * Ownership: Creates widgets under the caller's parent; index is module-static.
 * Threading: Single UI thread only.
 * Lifetime: Static bounded file index; widgets are LVGL-owned.
 * Related: ui/screens/ps_print.c, core/ps_files.h, ui/ps_ui_util.h
 */
#include "ui/screens/ps_print_screens.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "core/ps_files.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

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

/* Material and size on one line; modified date and estimate on the next. */
static void file_lines(const ps_file_entry *file, char *material, char *when) {
    char date[16] = "Unknown date";
    time_t stamp = (time_t)file->modified;
    struct tm *tm;
    uint32_t minutes = file->estimated_s / 60u;
    if (file->modified > 0 && (tm = gmtime(&stamp)) != NULL)
        (void)strftime(date, sizeof(date), "%Y-%m-%d", tm);
    snprintf(material, 64, "%s - %.1f MB",
             file->filament_type[0] ? file->filament_type : "Material",
             (double)file->size / (1024.0 * 1024.0));
    if (minutes >= 60)
        snprintf(when, 64, "%s - Est %uh %02um", date, minutes / 60u, minutes % 60u);
    else if (minutes > 0)
        snprintf(when, 64, "%s - Est %um", date, (unsigned)minutes);
    else
        snprintf(when, 64, "%s", date);
}

static lv_obj_t *action_row(lv_obj_t *parent, const ps_file_entry *file, int32_t height) {
    lv_obj_t *row = ps_ui_row(parent);
    ps_ui_pad(row, 0, 0, m3e_space(1));
    lv_obj_t *print = m3e_button_create(row, "Print", M3E_BUTTON_TONAL);
    lv_obj_set_flex_grow(print, 1);
    lv_obj_set_height(print, height);
    ps_ui_dense(print);
    ps_ui_button_fit(print);
    lv_obj_set_ext_click_area(print, 6);
    lv_obj_add_event_cb(print, print_pressed, LV_EVENT_CLICKED, (void *)file);
    lv_obj_t *queue = m3e_button_create(row, "+", M3E_BUTTON_OUTLINED);
    ps_ui_compact_button(queue, height);
    lv_obj_set_ext_click_area(queue, 6);
    lv_obj_add_event_cb(queue, queue_pressed, LV_EVENT_CLICKED, (void *)file);
    return row;
}

static lv_obj_t *file_card(lv_obj_t *parent, const ps_file_entry *file, const ps_ui_model *m) {
    bool list = ps_print_density() == PS_PRINT_DENSITY_LIST;
    bool wide = ps_print_density() == PS_PRINT_DENSITY_2X2;
    bool last = m->snap.filename[0] != '\0' && strcmp(m->snap.filename, file->name) == 0;
    char material[64];
    char plain[64];
    char when[96];
    file_lines(file, material, plain);
    if (last)
        snprintf(when, sizeof(when), "Last printed - %s", plain);
    else
        set_str(when, sizeof(when), plain);
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, list ? LV_PCT(100) : LV_PCT(wide ? 48 : 23));
    lv_obj_set_height(card.card, list ? 62 : wide ? 142 : 130);
    ps_ui_pad(card.card, 2, m3e_space(1), 0);
    ps_ui_card_fill(&card);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    if (last)
        m3e_style_apply_outline(card.card, M3E_ROLE_PRIMARY);

    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    if (file->thumbnail[0] != '\0')
        (void)ps_ui_thumb(row, file->thumbnail, list ? 44 : wide ? 44 : 30);
    else
        (void)ps_ui_cube(row, list ? 44 : wide ? 44 : 30);
    lv_obj_t *info = ps_ui_col(row);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    lv_obj_t *name =
        ps_ui_label(info, file->name, list ? M3E_TEXT_BODY : M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_fit(name);
    lv_obj_t *mat = ps_ui_caption(info, material, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(mat);
    lv_obj_t *actions;
    if (list) {
        lv_obj_t *sub = ps_ui_caption(info, when, M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_fit(sub);
        actions = action_row(row, file, 34);
        lv_obj_set_width(actions, 118);
    } else {
        lv_obj_t *sub = ps_ui_caption(card.body, when, M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_fit(sub);
        actions = action_row(card.body, file, wide ? 30 : 28);
        lv_obj_set_width(actions, LV_PCT(100));
    }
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
    lv_obj_t *content = lv_obj_create(parent);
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
    if (s_files.visible_count == 0) {
        lv_obj_t *label = ps_ui_label(content, "No files match this search", M3E_TEXT_BODY,
                                      M3E_ROLE_ON_SURFACE_VARIANT);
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
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);

    (void)ps_print_header(root, ctx);
    if (ps_print_tab() == PS_PRINT_TAB_QUEUE) {
        (void)ps_print_queue_history_page(root, ctx);
        return root;
    }
    (void)files_content(root, ctx->model);
    return root;
}
