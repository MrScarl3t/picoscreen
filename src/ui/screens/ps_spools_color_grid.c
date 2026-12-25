/*
 * Purpose: Implements the 13 filament preset swatches and Custom colour modal entry.
 * Ownership: Module owns transient static button pointers and pick callback for one editor.
 * Thread/reentrancy: Single UI thread only; widgets belong to the caller's editor modal.
 * Allocation/lifetime: No heap; static bounded array reset on each build.
 * Related: ps_spools_color_grid.h, ps_modal_spool_color.h, ui/ps_ui_util.h
 */
#include "ui/screens/ps_spools_color_grid.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_spool_color.h"
#include "ui/widgets/ps_ui_widgets.h"

#define COLOR_GRID_COUNT 13
#define RGB8(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))

static const uint32_t k_presets[] = {
    RGB8(239, 68, 68),   RGB8(249, 115, 22), RGB8(245, 158, 11), RGB8(234, 179, 8),
    RGB8(132, 204, 22),  RGB8(16, 185, 129), RGB8(6, 182, 212),  RGB8(59, 130, 246),
    RGB8(99, 102, 241),  RGB8(139, 92, 246), RGB8(236, 72, 153), RGB8(248, 250, 252),
    RGB8(100, 116, 139),
};

static lv_obj_t *s_swatches[COLOR_GRID_COUNT];
static lv_obj_t *s_custom_btn;
static uint32_t s_rgb;
static ps_spool_color_pick_cb s_cb;
static void *s_user;

static bool preset_index(uint32_t rgb, uint8_t *index) {
    for (uint8_t i = 0; i < COLOR_GRID_COUNT; i++) {
        if (k_presets[i] == rgb) {
            if (index)
                *index = i;
            return true;
        }
    }
    return false;
}

static void refresh_checks(void) {
    uint8_t match = 0;
    bool found = preset_index(s_rgb, &match);
    for (uint8_t i = 0; i < COLOR_GRID_COUNT; i++)
        if (s_swatches[i])
            ps_ui_m3_button_set_checked(s_swatches[i], found && i == match);
    if (s_custom_btn)
        ps_ui_m3_button_set_checked(s_custom_btn, !found);
}

void ps_spools_color_grid_select(uint32_t rgb) {
    s_rgb = rgb;
    if (s_custom_btn)
        refresh_checks();
}

static void notify_pick(uint32_t rgb) {
    s_rgb = rgb;
    refresh_checks();
    if (s_cb)
        s_cb(rgb, s_user);
}

static void swatch_pressed(lv_event_t *e) {
    notify_pick((uint32_t)(uintptr_t)lv_event_get_user_data(e));
}

static uintptr_t s_grid_generation;

static void custom_applied(uint32_t rgb, void *user) {
    if ((uintptr_t)user == s_grid_generation)
        notify_pick(rgb);
}

static void custom_pressed(lv_event_t *e) {
    (void)e;
    ps_modal_spool_color_open(ps_ui_layer(), s_rgb, custom_applied, (void *)s_grid_generation);
}

static void color_grid_deleted(lv_event_t *e) {
    (void)e;
    s_grid_generation++;
    for (uint8_t i = 0; i < COLOR_GRID_COUNT; i++)
        s_swatches[i] = NULL;
    s_custom_btn = NULL;
    s_cb = NULL;
    s_user = NULL;
}

uint32_t ps_spools_color_grid_default(void) {
    return k_presets[0];
}

void ps_spools_color_grid_build(lv_obj_t *parent, lv_obj_t *custom_parent, uint32_t initial_rgb,
                                ps_spool_color_pick_cb on_pick, void *user) {
    if (!parent || !custom_parent)
        return;
    s_rgb = initial_rgb;
    s_cb = on_pick;
    s_user = user;
    s_custom_btn = NULL;
    lv_obj_add_event_cb(parent, color_grid_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *row = NULL;
    for (uint8_t i = 0; i < COLOR_GRID_COUNT; i++) {
        if (i % 7 == 0) {
            row = ps_ui_row(parent);
            lv_obj_set_width(row, LV_PCT(100));
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            ps_ui_pad(row, 0, 1, 1);
        }
        lv_obj_t *btn = ps_ui_m3_button_create(row, "", PS_UI_M3_BUTTON_TEXT);
        ps_ui_compact_button(btn, ps_ui_m3_scale_px(32));
        ps_ui_min_height(btn, 0);
        ps_ui_pad(btn, 0, 0, 0);
        lv_obj_set_ext_click_area(btn, 9);
        lv_obj_t *label = lv_obj_get_child(btn, 0);
        if (label)
            lv_obj_set_hidden(label, true);
        lv_obj_t *swatch = ps_ui_color_swatch(btn, k_presets[i], ps_ui_m3_scale_px(20));
        lv_obj_set_clickable(swatch, false);
        lv_obj_add_event_cb(btn, swatch_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)k_presets[i]);
        s_swatches[i] = btn;
    }
    s_custom_btn =
        ps_ui_m3_button_create(custom_parent, PS_UI_TR(spool_custom), PS_UI_M3_BUTTON_OUTLINED);
    ps_ui_dense(s_custom_btn);
    lv_obj_set_height(s_custom_btn, ps_ui_m3_scale_px(32));
    ps_ui_text_font(lv_obj_get_child(s_custom_btn, 0), ps_ui_m3_font_base(10));
    lv_obj_set_ext_click_area(s_custom_btn, 9);
    lv_obj_add_event_cb(s_custom_btn, custom_pressed, LV_EVENT_CLICKED, NULL);
    refresh_checks();
}
