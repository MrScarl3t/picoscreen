/*
 * Purpose: Composes Print: idle header with tabs/controls, files/queue/USB body, active view.
 * Ownership: Creates widgets under the shell content parent; tab/filter state is static.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; the search dialog closes with its layer.
 * Related: ui/screens/ps_print_files.c, ui/screens/ps_print_active.c
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_print_usb.h"

static int s_density = PS_PRINT_DENSITY_2X2;
static ps_file_sort s_sort = PS_FILE_SORT_NEWEST;
static char s_query[48];
static lv_obj_t *s_search_modal;

int ps_print_tab(void) {
    const ps_ui_model *m = ps_ui_model_get();
    int tab = (int)ps_ui_screen_subtab(PS_SCREEN_ID_print);
    if (tab < PS_PRINT_TAB_FILES || tab > PS_PRINT_TAB_USB)
        tab = PS_PRINT_TAB_FILES;
    if (tab == PS_PRINT_TAB_USB && !(m && m->usb_present)) {
        tab = PS_PRINT_TAB_FILES;
        ps_ui_set_screen_subtab(PS_SCREEN_ID_print, tab);
    }
    return tab;
}

void ps_print_show_tab(int32_t tab) {
    const ps_ui_model *m = ps_ui_model_get();
    if (tab < PS_PRINT_TAB_FILES || tab > PS_PRINT_TAB_USB)
        tab = PS_PRINT_TAB_FILES;
    if (tab == PS_PRINT_TAB_USB && !(m && m->usb_present))
        tab = PS_PRINT_TAB_FILES;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, tab);
    if (m && m->active_screen == PS_SCREEN_ID_print)
        ps_ui_refresh_screen();
}

int ps_print_density(void) {
    const ps_ui_model *m = ps_ui_model_get();
    if (m && m->file_count <= 1)
        return PS_PRINT_DENSITY_LIST;
    if (m && m->file_count <= 4 && s_density == PS_PRINT_DENSITY_4X2)
        return PS_PRINT_DENSITY_2X2;
    return s_density;
}

ps_file_sort ps_print_sort(void) {
    return s_sort;
}

const char *ps_print_query(void) {
    return s_query;
}

void ps_print_set_query(const char *query) {
    snprintf(s_query, sizeof(s_query), "%s", query ? query : "");
}

static void view_pressed(lv_event_t *e) {
    s_density = (int)(intptr_t)lv_event_get_user_data(e);
    ps_ui_refresh_screen();
}

static const char *sort_label(ps_file_sort sort) {
    static const char *names[] = {"Recent", "Name", "Size", "Duration"};
    return (unsigned)sort < 4u ? names[sort] : "Recent";
}

static void sort_pressed(lv_event_t *e) {
    (void)e;
    s_sort = (ps_file_sort)(((unsigned)s_sort + 1u) % 4u);
    ps_ui_refresh_screen();
}

static void search_deleted(lv_event_t *e) {
    (void)e;
    s_search_modal = NULL;
}

/* Closing helper; also used as the Cancel handler (event argument unused). */
static void close_search(lv_event_t *e) {
    (void)e;
    if (s_search_modal)
        m3e_modal_close(s_search_modal);
    s_search_modal = NULL;
}

static void search_apply(lv_event_t *e) {
    lv_obj_t *textarea = lv_event_get_user_data(e);
    ps_print_set_query(lv_textarea_get_text(textarea));
    close_search(NULL);
    ps_ui_refresh_screen();
}

static void search_clear(lv_event_t *e) {
    (void)e;
    ps_print_set_query("");
    close_search(NULL);
    ps_ui_refresh_screen();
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
    lv_obj_add_event_cb(cancel, close_search, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(apply, search_apply, LV_EVENT_CLICKED, textarea);
    lv_obj_add_event_cb(textarea, search_apply, LV_EVENT_READY, textarea);
}

static void tab_pressed(lv_event_t *e) {
    int32_t tab = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (ps_ui_subtab_pressed(PS_SCREEN_ID_print, tab))
        return;
    ps_print_show_tab(tab);
}

/* Content-sized pill bar that never wraps; the row owns layout instead. */
static lv_obj_t *pill_bar(lv_obj_t *parent, const char *const *labels, uint32_t count,
                          uint32_t active, lv_event_cb_t cb) {
    lv_obj_t *bar = ps_ui_segment(parent, labels, count, active, cb);
    if (!bar)
        return NULL;
    lv_obj_set_width(bar, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(bar, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_ext_click_area(bar, 2);
    return bar;
}

static void tab_bar(lv_obj_t *parent, const ps_ui_model *m) {
    const char *labels[] = {"Files", ps_ui_queue_available(m) ? "Queue & History" : "History",
                            "USB"};
    uint32_t count = (m && m->usb_present) ? 3u : 2u;
    uint32_t active = (uint32_t)ps_print_tab();
    if (active >= count)
        active = PS_PRINT_TAB_FILES;
    lv_obj_t *tabs = pill_bar(parent, labels, count, active, tab_pressed);
    if (tabs)
        lv_obj_set_height(tabs, 32);
}

static void tune_button(lv_obj_t *button, int32_t width) {
    lv_obj_set_size(button, width, 30);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, 4);
}

static void file_controls(lv_obj_t *parent, bool compact, const ps_ui_model *m) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    char sort_text[32];
    if (compact)
        snprintf(sort_text, sizeof(sort_text), "Sort: %s " LV_SYMBOL_DOWN, sort_label(s_sort));
    else
        snprintf(sort_text, sizeof(sort_text), "%s " LV_SYMBOL_DOWN, sort_label(s_sort));
    lv_obj_t *sort = m3e_button_create(row, sort_text, M3E_BUTTON_OUTLINED);
    tune_button(sort, compact ? 104 : 132);
    lv_obj_add_event_cb(sort, sort_pressed, LV_EVENT_CLICKED, NULL);

    uint8_t file_count = m ? m->file_count : 0;
    if (file_count > 1) {
        const char *density[] = {"List", "2x2", "4x2"};
        uint32_t choices = file_count > 4 ? 3u : 2u;
        uint32_t active = (uint32_t)ps_print_density();
        lv_obj_t *seg = pill_bar(row, density, choices, active, view_pressed);
        if (seg)
            lv_obj_set_height(seg, 30);
    }

    lv_obj_t *search = m3e_button_create(row, s_query[0] ? s_query : "Search", M3E_BUTTON_STANDARD);
    lv_obj_set_flex_grow(search, 1);
    lv_obj_set_width(search, 0);
    lv_obj_set_height(search, 30);
    ps_ui_button_fit(search);
    lv_obj_set_ext_click_area(search, 4);
    lv_obj_add_event_cb(search, search_pressed, LV_EVENT_CLICKED, NULL);
    if (s_query[0] != '\0') {
        lv_obj_t *clear = m3e_button_create(row, LV_SYMBOL_CLOSE, M3E_BUTTON_TONAL);
        ps_ui_compact_button(clear, 30);
        lv_obj_set_size(clear, 32, 30);
        lv_obj_set_ext_click_area(clear, 6);
        lv_obj_add_event_cb(clear, search_clear, LV_EVENT_CLICKED, NULL);
    }
}

static void start_next_pressed(lv_event_t *e) {
    const ps_ui_model *m = lv_event_get_user_data(e);
    if (m && ps_ui_queue_available(m) && m->queue_count > 0)
        ps_modal_print(ps_ui_layer(), m->queue[0].name);
}

static void stats_pressed(lv_event_t *e) {
    ps_modal_stats(ps_ui_layer(), lv_event_get_user_data(e));
}

static void queue_actions(lv_obj_t *parent, const ps_ui_ctx *ctx, bool compact) {
    const ps_ui_model *m = ctx->model;
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    if (ps_ui_queue_available(m)) {
        lv_obj_t *start = m3e_button_create(row, "Start Next", M3E_BUTTON_TONAL);
        tune_button(start, compact ? 96 : 140);
        lv_obj_add_event_cb(start, start_next_pressed, LV_EVENT_CLICKED, (void *)m);
        if (m->queue_count == 0)
            lv_obj_add_state(start, LV_STATE_DISABLED);
    }
    lv_obj_t *stats = m3e_button_create(row, compact ? "Stats" : "Statistics", M3E_BUTTON_OUTLINED);
    tune_button(stats, compact ? 68 : 104);
    lv_obj_add_event_cb(stats, stats_pressed, LV_EVENT_CLICKED, (void *)ctx);
}

static void header_controls(lv_obj_t *row, const ps_ui_ctx *ctx, bool compact) {
    int tab = ps_print_tab();
    if (tab == PS_PRINT_TAB_QUEUE)
        queue_actions(row, ctx, compact);
    else if (tab == PS_PRINT_TAB_FILES)
        file_controls(row, compact, ctx->model);
}

lv_obj_t *ps_print_header(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    bool compact = ps_breakpoint_compact(ctx->bp);
    lv_obj_t *wrap = ps_ui_col(parent);
    lv_obj_set_width(wrap, LV_PCT(100));
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t *tabs = ps_ui_row(wrap);
    lv_obj_set_width(tabs, LV_PCT(100));
    tab_bar(tabs, ctx->model);
    header_controls(wrap, ctx, compact);
    return wrap;
}

static lv_obj_t *usb_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    (void)ps_print_header(root, ctx);
    (void)ps_print_usb_page(root, ctx);
    return root;
}

lv_obj_t *ps_screen_print(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_print_state state = ctx->model->snap.state;
    bool active = state == PS_PRINT_PRINTING || state == PS_PRINT_PAUSED;
    if (active)
        return ps_print_active_view(parent, ctx);
    if (ps_print_tab() == PS_PRINT_TAB_USB)
        return usb_page(parent, ctx);
    return ps_print_files_page(parent, ctx);
}
