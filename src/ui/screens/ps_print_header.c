/*
 * Purpose: Builds Print tabs and header controls; owns filter state.
 * Ownership: Creates widgets under the shell content parent; tab/filter state is static.
 * Threading: Single UI thread only.
 * Lifetime: Widgets and filter dialogs are LVGL-owned by their respective parents.
 * Related: ui/screens/ps_print_files.c, ui/screens/ps_print_active.c
 */
#include <stdio.h>

#include "m3_tpl_menu.h"
#include "m3_tpl_search_bar.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_print_usb.h"
#include "ui/widgets/ps_ui_widgets.h"

static ps_file_sort s_sort = PS_FILE_SORT_NEWEST;
static const char *const sort_labels[] = {
    [PS_FILE_SORT_NEWEST] = "Newest",
    [PS_FILE_SORT_OLDEST] = "Oldest",
    [PS_FILE_SORT_NAME] = "A-Z",
    [PS_FILE_SORT_SIZE] = "Size",
};
static char s_query[48];
static lv_obj_t *s_search_modal;
static int32_t s_tab_from = -1;
static bool s_refresh_pending;
static bool s_show_tab_pending;
static int32_t s_pending_tab;

static void schedule_refresh(void);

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
    int32_t previous = ps_print_tab();
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, tab);
    if (m && m->active_screen == PS_SCREEN_ID_print) {
        s_tab_from = previous != tab ? previous : -1;
        if (lv_indev_active() != NULL) {
            s_tab_from = -1;
            schedule_refresh();
            return;
        }
        ps_ui_refresh_screen();
        if (s_tab_from >= 0 && !ps_print_state_is_active(m->snap.state)) {
            lv_obj_t *page = lv_obj_get_child(ps_shell_content(), -1);
            if (page)
                ps_ui_tab_transition(lv_obj_get_child(page, -1));
        }
        s_tab_from = -1;
    }
}

int ps_print_layout_mode(void) {
    const ps_ui_model *m = ps_ui_model_get();
    int mode = m ? (int)m->file_layout : PS_PRINT_LAYOUT_AUTO;
    if (mode < PS_PRINT_LAYOUT_AUTO || mode > PS_PRINT_LAYOUT_4X2)
        mode = PS_PRINT_LAYOUT_AUTO;
    return mode;
}

ps_print_grid ps_print_current_grid(void) {
    lv_display_t *disp = lv_display_get_default();
    int32_t w = disp ? lv_display_get_horizontal_resolution(disp) : 800;
    int32_t h = disp ? lv_display_get_vertical_resolution(disp) : 480;
    return ps_print_grid_resolve(ps_ui_m3_panel_dp(w), ps_ui_m3_panel_dp(h),
                                 (uint8_t)ps_print_layout_mode());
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

static void show_tab_async(void *unused) {
    (void)unused;
    s_show_tab_pending = false;
    ps_print_show_tab(s_pending_tab);
}

static void schedule_show_tab(int32_t tab) {
    s_pending_tab = tab;
    if (s_show_tab_pending)
        return;
    s_show_tab_pending = lv_async_call(show_tab_async, NULL) == LV_RESULT_OK;
}

typedef struct {
    m3_tpl_menu_state_t menu;
    m3_menu_item_t items[4];
} sort_menu_t;

static void sort_menu_free(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static void sort_menu_activate(void *user, uint32_t id) {
    (void)user;
    if (id > PS_FILE_SORT_SIZE)
        return;
    s_sort = (ps_file_sort)id;
    schedule_refresh();
}

static void sort_attach_menu(lv_obj_t *anchor, bool open) {
    static const ps_file_sort options[] = {
        PS_FILE_SORT_NEWEST,
        PS_FILE_SORT_OLDEST,
        PS_FILE_SORT_NAME,
        PS_FILE_SORT_SIZE,
    };
    const size_t count = sizeof(options) / sizeof(options[0]);
    sort_menu_t *sm = lv_malloc_zeroed(sizeof(*sm));
    if (!sm)
        return;
    for (size_t i = 0; i < count; i++) {
        ps_file_sort sort = options[i];
        bool checked = s_sort == sort;
        sm->items[i] = (m3_menu_item_t){
            .id = (uint32_t)sort,
            .label = sort_labels[sort],
            .checked = checked,
            .leading_symbol = M3_MATERIAL_SYMBOL_CHECK,
            .leading_has_symbol = checked,
        };
    }
    const m3_tpl_menu_cfg_t cfg = {
        .variant = M3_MENU_STANDARD,
        .anchor = anchor,
        .items = sm->items,
        .count = count,
        .activate = sort_menu_activate,
        .user = sm,
        .open = open,
    };
    lv_obj_t *root = m3_tpl_menu_create(anchor, ps_ui_m3_context(), &sm->menu, &cfg);
    if (!root || !lv_obj_add_event_cb(root, sort_menu_free, LV_EVENT_DELETE, sm)) {
        m3_tpl_menu_destroy(&sm->menu);
        lv_free(sm);
        return;
    }
    lv_obj_set_user_data(anchor, sm);
}

static void sort_pressed(lv_event_t *e) {
    lv_obj_t *anchor = lv_event_get_current_target(e);
    sort_menu_t *sm = anchor ? lv_obj_get_user_data(anchor) : NULL;
    if (!sm) {
        sort_attach_menu(anchor, true);
        return;
    }
    if (!sm->menu.overlay) {
        lv_obj_set_user_data(anchor, NULL);
        m3_tpl_menu_destroy(&sm->menu);
        sort_attach_menu(anchor, true);
    }
}

static void search_deleted(lv_event_t *e) {
    (void)e;
    s_search_modal = NULL;
}

/* Closing helper; also used as the Cancel handler (event argument unused). */
static void close_search(lv_event_t *e) {
    (void)e;
    if (s_search_modal)
        ps_ui_m3_modal_close(s_search_modal);
    s_search_modal = NULL;
}

static void search_apply(lv_event_t *e) {
    lv_obj_t *textarea = lv_event_get_user_data(e);
    ps_print_set_query(lv_textarea_get_text(textarea));
    close_search(NULL);
    schedule_refresh();
}

static void search_clear(lv_event_t *e) {
    (void)e;
    ps_print_set_query("");
    close_search(NULL);
    schedule_refresh();
}

static void search_pressed(lv_event_t *e) {
    (void)e;
    if (s_search_modal != NULL)
        return;
    s_search_modal = ps_modal_open(ps_ui_layer(), PS_UI_TR(search_files));
    if (!s_search_modal)
        return;
    ps_ui_m3_modal_set_compact(s_search_modal, ps_ui_m3_tokens_compact());
    lv_obj_add_event_cb(s_search_modal, search_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(s_search_modal);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(1), 0);
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_t *textarea = lv_textarea_create(body);
    lv_textarea_set_one_line(textarea, true);
    lv_textarea_set_max_length(textarea, sizeof(s_query) - 1);
    lv_textarea_set_placeholder_text(textarea, PS_UI_TR(name_or_folder));
    lv_textarea_set_text(textarea, s_query);
    lv_obj_set_width(textarea, LV_PCT(100));
    ps_ui_input_style(textarea);
    lv_obj_t *kb = ps_ui_m3_keyboard_create(body, textarea);
    lv_obj_set_width(kb, LV_PCT(100));
    if (ps_ui_m3_tokens_compact() ||
        ps_ui_m3_panel_dp(lv_display_get_vertical_resolution(NULL)) <= 360)
        lv_obj_set_height(kb, ps_ui_m3_scale_px(132));
    lv_obj_t *footer = ps_ui_m3_modal_footer(s_search_modal);
    lv_obj_t *clear = ps_ui_m3_button_create(footer, PS_UI_TR(clear), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *cancel = ps_ui_m3_button_create(footer, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *apply = ps_ui_m3_button_create(footer, PS_UI_TR(apply), PS_UI_M3_BUTTON_FILLED);
    lv_obj_add_event_cb(clear, search_clear, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(cancel, close_search, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(apply, search_apply, LV_EVENT_CLICKED, textarea);
    lv_obj_add_event_cb(textarea, search_apply, LV_EVENT_READY, textarea);
    ps_modal_finish(s_search_modal);
}

static void search_bar_free(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static void search_bar_activate(lv_event_t *e) {
    lv_event_stop_processing(e);
    search_pressed(NULL);
}

static void tab_pressed(lv_event_t *e) {
    int32_t tab = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (ps_ui_subtab_pressed(PS_SCREEN_ID_print, tab))
        return;
    schedule_show_tab(tab);
}

/* Content-sized pill bar that never wraps; the row owns layout instead. */
static lv_obj_t *pill_bar(lv_obj_t *parent, const char *const *labels, uint32_t count,
                          uint32_t active, lv_event_cb_t cb) {
    lv_obj_t *bar = ps_ui_m3_connected_group_create(parent);
    lv_obj_set_width(bar, LV_SIZE_CONTENT);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *button =
            ps_ui_m3_connected_group_add(bar, labels[i], i == active, cb, (void *)(uintptr_t)i);
        lv_obj_set_height(button, ps_ui_m3_scale_px(30));
    }
    return bar;
}

static void tab_bar(lv_obj_t *parent, const ps_ui_model *m) {
    const char *labels[] = {PS_UI_TR(files),
                            ps_ui_queue_available(m) ? PS_UI_TR(queue_history) : PS_UI_TR(history),
                            "USB"};
    uint32_t count = (m && m->usb_present) ? 3u : 2u;
    uint32_t active = (uint32_t)ps_print_tab();
    if (active >= count)
        active = PS_PRINT_TAB_FILES;
    uint32_t initial =
        s_tab_from >= 0 && (uint32_t)s_tab_from < count ? (uint32_t)s_tab_from : active;
    lv_obj_t *tabs = pill_bar(parent, labels, count, initial, tab_pressed);
    if (tabs) {
        if (s_tab_from >= 0)
            ps_ui_m3_connected_group_select(tabs, active, true);
        ps_ui_m3_num(tabs, LV_STYLE_PAD_COLUMN, ps_ui_m3_scale_px(6), 0);
        lv_obj_set_height(tabs, ps_ui_m3_scale_px(30));
        for (uint32_t i = 0; i < lv_obj_get_child_count(tabs); i++)
            lv_obj_set_ext_click_area(lv_obj_get_child(tabs, (int32_t)i), 9);
    }
}

static void tune_button(lv_obj_t *button, int32_t width, bool compact) {
    lv_obj_t *label;
    lv_obj_set_size(button, width, compact ? 30 : ps_ui_m3_space(9));
    ps_ui_button_fit(button);
    label = button ? lv_obj_get_child(button, 0) : NULL;
    if (compact && label)
        ps_ui_text_font(label, ps_ui_m3_font_base(10));
    lv_obj_set_ext_click_area(button, 9);
}

static void file_controls(lv_obj_t *row, bool compact, const ps_ui_model *m) {
    char count_text[20];
    snprintf(count_text, sizeof(count_text), PS_UI_TR(print_file_count),
             (unsigned)(m ? m->file_count : 0));
    ps_ui_chip(row, count_text, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH,
               PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    char sort_text[24];
    snprintf(sort_text, sizeof(sort_text), "%s " LV_SYMBOL_DOWN, sort_labels[s_sort]);
    lv_obj_t *sort = ps_ui_m3_button_create(row, sort_text, PS_UI_M3_BUTTON_OUTLINED);
    if (sort) {
        tune_button(sort, compact ? 80 : ps_ui_m3_space(28), compact);
        lv_obj_t *sort_label = lv_obj_get_child(sort, 0);
        if (sort_label) {
            lv_label_set_long_mode(sort_label, LV_LABEL_LONG_CLIP);
            ps_ui_m3_num(sort_label, LV_STYLE_TEXT_LETTER_SPACE, ps_ui_m3_scale_px(1), 0);
        }
        lv_obj_add_event_cb(sort, sort_pressed, LV_EVENT_CLICKED, NULL);
    }

    m3_tpl_search_bar_state_t *sb = lv_malloc_zeroed(sizeof(*sb));
    if (sb) {
        const m3_tpl_search_bar_cfg_t sb_cfg = {
            .variant = M3_SEARCH_BAR_COLLAPSED,
            .expanded_variant = M3_SEARCH_BAR_COLLAPSED,
            .placeholder = PS_UI_TR(search),
        };
        lv_obj_t *root = m3_tpl_search_bar_create(row, ps_ui_m3_context(), sb, &sb_cfg);
        if (!root || !lv_obj_add_event_cb(root, search_bar_free, LV_EVENT_DELETE, sb)) {
            m3_tpl_search_bar_destroy(sb);
            lv_free(sb);
        } else {
            int32_t h = compact ? 30 : ps_ui_m3_space(9);
            if (s_query[0] != '\0')
                m3_tpl_search_bar_set_query(sb, s_query);
            if (sb->clock)
                lv_timer_pause(sb->clock);
            lv_obj_set_flex_grow(root, 1);
            lv_obj_set_width(root, 0);
            lv_obj_set_height(root, h);
            lv_obj_set_height(sb->header, h);
            lv_obj_set_size(sb->leading, h, h);
            lv_obj_set_height(sb->input, h);
            ps_ui_m3_num(root, LV_STYLE_RADIUS, h / 2, 0);
            ps_ui_m3_num(sb->input, LV_STYLE_RADIUS, h / 2, 0);
            if (compact && sb->text)
                ps_ui_text_font(sb->text, ps_ui_m3_font_base(10));
            lv_obj_set_ext_click_area(sb->input, 9);
            lv_obj_set_ext_click_area(sb->leading, 9);
            lv_obj_add_event_cb(sb->input, search_bar_activate,
                                LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
            lv_obj_add_event_cb(sb->leading, search_bar_activate,
                                LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
        }
    }
    if (s_query[0] != '\0') {
        lv_obj_t *clear = ps_ui_m3_button_create(row, LV_SYMBOL_CLOSE, PS_UI_M3_BUTTON_TONAL);
        ps_ui_compact_button(clear, 30);
        lv_obj_set_size(clear, 30, 30);
        lv_obj_set_ext_click_area(clear, 9);
        lv_obj_add_event_cb(clear, search_clear, LV_EVENT_CLICKED, NULL);
    }
}

static void start_next_pressed(lv_event_t *e) {
    const ps_ui_model *m = lv_event_get_user_data(e);
    if (m && ps_ui_queue_available(m) && m->queue_count > 0 &&
        !ps_print_state_is_active(m->snap.state))
        ps_modal_print(ps_ui_layer(), m->queue[0].name);
}

static void queue_actions(lv_obj_t *row, const ps_ui_ctx *ctx, bool compact) {
    const ps_ui_model *m = ctx->model;
    if (ps_ui_queue_available(m)) {
        lv_obj_t *start = ps_ui_m3_button_create(row, PS_UI_TR(start_next), PS_UI_M3_BUTTON_TONAL);
        tune_button(start, compact ? 82 : 132, compact);
        lv_obj_add_event_cb(start, start_next_pressed, LV_EVENT_CLICKED, (void *)m);
        if (m->queue_count == 0 || ps_print_state_is_active(m->snap.state))
            lv_obj_add_state(start, LV_STATE_DISABLED);
    }
    lv_obj_t *stats = ps_ui_m3_button_create(row, compact ? PS_UI_TR(stats) : PS_UI_TR(statistics),
                                             PS_UI_M3_BUTTON_OUTLINED);
    tune_button(stats, compact ? 52 : 96, compact);
    lv_obj_add_event_cb(stats, ps_modal_stats_pressed, LV_EVENT_CLICKED, (void *)ctx);
}

lv_obj_t *ps_print_header(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    bool compact = ps_breakpoint_compact(ctx->bp);
    int tab = ps_print_tab();
    lv_obj_t *row = ps_ui_toolbar_row(parent);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(1));
    tab_bar(row, ctx->model);
    if (tab == PS_PRINT_TAB_QUEUE)
        queue_actions(row, ctx, compact);
    else if (tab == PS_PRINT_TAB_FILES)
        file_controls(row, compact, ctx->model);
    return row;
}
