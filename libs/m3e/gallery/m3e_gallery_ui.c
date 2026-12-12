/*
 * Purpose: deterministic component gallery pages shared by the SDL preview and PNG dumper.
 * Ownership: builds widgets under the caller-supplied root; retains no state.
 * Thread/reentrancy: single LVGL UI thread only.
 * Allocation/lifetime: widgets belong to root and are released with it.
 * Related: m3e.h, gallery/m3e_gallery_ui.h.
 */
#include "m3e_gallery_ui.h"

#include <math.h>
#include <stdio.h>

#include "m3e/m3e.h"

#define GALLERY_PAGES 4

static const char *const s_page_names[GALLERY_PAGES] = {"controls", "data", "overlays", "confirm"};

static void noop_cb(lv_event_t *e) {
    (void)e;
}

static void temp_applied(float value, void *user_data) {
    (void)value;
    (void)user_data;
}

static lv_obj_t *header(lv_obj_t *root, const char *title, m3e_mode_t mode) {
    lv_obj_t *bar = lv_obj_create(root);
    lv_obj_set_scrollable(bar, false);
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_height(bar, 56);
    lv_obj_set_style_pad_hor(bar, 16, 0);
    lv_obj_set_style_pad_ver(bar, 8, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    m3e_style_apply_bg(bar, M3E_ROLE_SURFACE_CONTAINER);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bar, 12, 0);
    m3e_label_create(bar, "PicoScreen  m3e", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_obj_t *spacer = lv_obj_create(bar);
    lv_obj_set_scrollable(spacer, false);
    lv_obj_set_size(spacer, 1, 1);
    lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(spacer, 0, 0);
    lv_obj_set_flex_grow(spacer, 1);
    m3e_label_create(bar, title, M3E_TEXT_BODY, M3E_ROLE_PRIMARY);
    m3e_label_create(bar, mode == M3E_MODE_DARK ? "Dark" : "Light", M3E_TEXT_LABEL,
                     M3E_ROLE_ON_SURFACE_VARIANT);
    return bar;
}

static lv_obj_t *content_area(lv_obj_t *root, m3e_mode_t mode) {
    lv_obj_t *body = lv_obj_create(root);
    lv_obj_set_scrollable(body, false);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);

    m3e_nav_item_t items[] = {
        {"H", "Home"}, {"P", "Print"}, {"F", "Files"}, {"C", "Console"}, {"S", "System"}};
    lv_obj_t *nav = m3e_nav_create(body, items, 5);
    lv_obj_set_width(nav, 112);
    lv_obj_set_height(nav, LV_PCT(100));
    m3e_nav_set_adaptive(nav, false);
    m3e_nav_set_layout(nav, M3E_NAV_RAIL);
    m3e_nav_set_selected(nav, 0);
    (void)mode;

    lv_obj_t *content = lv_obj_create(body);
    lv_obj_set_scrollable(content, false);
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_height(content, LV_PCT(100));
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_pad_left(content, 12, 0);
    lv_obj_set_style_pad_all(content, 12, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content, 8, 0);
    return content;
}

static void build_controls(lv_obj_t *root) {
    lv_obj_t *content = content_area(root, m3e_tokens_mode());
    lv_obj_t *row = lv_obj_create(content);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, 52);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    m3e_button_create(row, "Filled", M3E_BUTTON_FILLED);
    m3e_button_create(row, "Tonal", M3E_BUTTON_TONAL);
    m3e_button_create(row, "Outlined", M3E_BUTTON_OUTLINED);
    m3e_button_create(row, "Text", M3E_BUTTON_TEXT);

    lv_obj_t *row2 = lv_obj_create(content);
    lv_obj_set_scrollable(row2, false);
    lv_obj_set_width(row2, LV_PCT(100));
    lv_obj_set_height(row2, 52);
    lv_obj_set_style_bg_opa(row2, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row2, 0, 0);
    lv_obj_set_style_pad_all(row2, 0, 0);
    lv_obj_set_style_pad_column(row2, 8, 0);
    lv_obj_set_flex_flow(row2, LV_FLEX_FLOW_ROW);
    lv_obj_t *group = m3e_button_group_create(row2);
    m3e_button_group_add(group, m3e_button_create(group, "Day", M3E_BUTTON_TONAL));
    m3e_button_group_add(group, m3e_button_create(group, "Week", M3E_BUTTON_TONAL));
    m3e_button_group_add(group, m3e_button_create(group, "Month", M3E_BUTTON_TONAL));
    m3e_split_button_create(row2, "Start print", "v");
    m3e_hold_button_create(row2, "Hold: E-Stop", noop_cb);
    m3e_button_create(row2, "Danger", M3E_BUTTON_DANGER);

    lv_obj_t *card = m3e_card_create(content, M3E_CARD_OUTLINED);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, 150);
    m3e_card_set_title(card, "Inputs");
    lv_obj_t *card_body = m3e_card_body(card);
    m3e_slider_create(card_body, 0, 300, 205);
    lv_obj_t *input_row = lv_obj_create(card_body);
    lv_obj_set_scrollable(input_row, false);
    lv_obj_set_size(input_row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(input_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(input_row, 0, 0);
    lv_obj_set_style_pad_all(input_row, 0, 0);
    lv_obj_set_style_pad_column(input_row, 8, 0);
    lv_obj_set_flex_flow(input_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(input_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *stepper = m3e_stepper_create(input_row, 0, 300, 205);
    m3e_stepper_set_step(stepper, 5);
    lv_obj_set_flex_grow(stepper, 0);
    lv_obj_t *chips = m3e_chip_bar_create(input_row);
    lv_obj_set_flex_grow(chips, 1);
    m3e_chip_bar_add(chips, "PLA", true, noop_cb, NULL);
    m3e_chip_bar_add(chips, "PETG", false, noop_cb, NULL);
    m3e_chip_bar_add(chips, "ABS", false, noop_cb, NULL);

    lv_obj_t *progress = lv_obj_create(content);
    lv_obj_set_scrollable(progress, false);
    lv_obj_set_width(progress, LV_PCT(100));
    lv_obj_set_flex_grow(progress, 1);
    lv_obj_set_style_bg_opa(progress, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(progress, 0, 0);
    lv_obj_set_style_pad_all(progress, 0, 0);
    lv_obj_set_style_pad_column(progress, 24, 0);
    lv_obj_set_flex_flow(progress, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(progress, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *ring = m3e_ring_create(progress, 104);
    m3e_ring_set_value(ring, 68);
    lv_obj_t *bar_col = lv_obj_create(progress);
    lv_obj_set_scrollable(bar_col, false);
    lv_obj_set_flex_grow(bar_col, 1);
    lv_obj_set_height(bar_col, 64);
    lv_obj_set_style_bg_opa(bar_col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bar_col, 0, 0);
    lv_obj_set_style_pad_all(bar_col, 0, 0);
    lv_obj_set_style_pad_row(bar_col, 8, 0);
    lv_obj_set_flex_flow(bar_col, LV_FLEX_FLOW_COLUMN);
    m3e_label_create(bar_col, "Print progress", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *bar = m3e_bar_create(bar_col);
    m3e_bar_set_value(bar, 68);
}

static void build_data(lv_obj_t *root) {
    lv_obj_t *content = content_area(root, m3e_tokens_mode());
    lv_obj_t *top = lv_obj_create(content);
    lv_obj_set_scrollable(top, false);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_height(top, 200);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_style_pad_all(top, 0, 0);
    lv_obj_set_style_pad_column(top, 8, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);

    lv_obj_t *graph_card = m3e_card_create(top, M3E_CARD_ELEVATED);
    lv_obj_set_width(graph_card, 360);
    lv_obj_set_height(graph_card, LV_PCT(100));
    m3e_card_set_title(graph_card, "Temperature");
    lv_obj_t *graph = m3e_temp_graph_create(m3e_card_body(graph_card), 0, 300);
    for (int i = 0; i < 30; i++) {
        int v = 205 + (int)(18.0 * sin((double)i / 3.0));
        m3e_temp_graph_push(graph, v);
    }

    lv_obj_t *mesh_card = m3e_card_create(top, M3E_CARD_STANDARD);
    lv_obj_set_flex_grow(mesh_card, 1);
    lv_obj_set_height(mesh_card, LV_PCT(100));
    m3e_card_set_title(mesh_card, "Bed mesh");
    lv_obj_t *mesh = m3e_mesh_create(m3e_card_body(mesh_card), 5, 5);
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 5; c++) {
            float z = 0.35f * sinf((float)c * 0.9f) + 0.25f * cosf((float)r * 0.7f);
            m3e_mesh_set_point(mesh, c, r, z);
        }
    }

    lv_obj_t *bottom = lv_obj_create(content);
    lv_obj_set_scrollable(bottom, false);
    lv_obj_set_width(bottom, LV_PCT(100));
    lv_obj_set_flex_grow(bottom, 1);
    lv_obj_set_style_bg_opa(bottom, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bottom, 0, 0);
    lv_obj_set_style_pad_all(bottom, 0, 0);
    lv_obj_set_style_pad_column(bottom, 8, 0);
    lv_obj_set_flex_flow(bottom, LV_FLEX_FLOW_ROW);

    lv_obj_t *kb_card = m3e_card_create(bottom, M3E_CARD_OUTLINED);
    lv_obj_set_width(kb_card, 380);
    lv_obj_set_height(kb_card, LV_PCT(100));
    m3e_card_set_title(kb_card, "Console");
    lv_obj_t *kb = m3e_keyboard_create(m3e_card_body(kb_card), NULL);
    lv_obj_set_height(kb, 140);

    lv_obj_t *spool_card = m3e_card_create(bottom, M3E_CARD_STANDARD);
    lv_obj_set_flex_grow(spool_card, 1);
    lv_obj_set_height(spool_card, LV_PCT(100));
    m3e_card_set_title(spool_card, "Spool");
    lv_obj_t *spool = m3e_spool_ring_create(m3e_card_body(spool_card), 96);
    m3e_spool_ring_set_value(spool, 72);
    lv_obj_set_style_pad_top(spool, 4, 0);
}

static void build_overlays(lv_obj_t *root) {
    lv_obj_t *content = content_area(root, m3e_tokens_mode());
    m3e_label_create(content, "Modal temperature keypad and toast", M3E_TEXT_TITLE,
                     M3E_ROLE_ON_SURFACE);
    m3e_temp_dialog_create(root, "Toolhead", 205, temp_applied, NULL);
    lv_obj_t *toast = m3e_toast_create(root, "Settings saved", 8000);
    lv_obj_align(toast, LV_ALIGN_TOP_RIGHT, -16, 68);
}

static void build_confirm(lv_obj_t *root) {
    lv_obj_t *content = content_area(root, m3e_tokens_mode());
    m3e_label_create(content, "Destructive action confirmation", M3E_TEXT_TITLE,
                     M3E_ROLE_ON_SURFACE);
    m3e_confirm_dialog(root, "Stop print?", "The current job will be cancelled.", "Stop",
                       "Keep printing", NULL, NULL);
    m3e_toast_create(root, "Heater target updated", 8000);
}

int m3e_gallery_page_count(void) {
    return GALLERY_PAGES;
}

const char *m3e_gallery_page_name(int page) {
    return page >= 0 && page < GALLERY_PAGES ? s_page_names[page] : "unknown";
}

void m3e_gallery_build(lv_obj_t *root, int page, m3e_mode_t mode) {
    if (!root)
        return;
    lv_obj_clean(root);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_radius(root, 0, 0);
    m3e_style_apply_bg(root, M3E_ROLE_SURFACE);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);

    header(root, m3e_gallery_page_name(page), mode);
    switch (page) {
    case 1:
        build_data(root);
        break;
    case 2:
        build_overlays(root);
        break;
    case 3:
        build_confirm(root);
        break;
    case 0:
    default:
        build_controls(root);
        break;
    }
}
