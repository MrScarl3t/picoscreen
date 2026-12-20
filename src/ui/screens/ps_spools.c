/*
 * Purpose: Composes the Tier 3 Spools screen: toolbar, tool filters, slot grid, editor entry.
 * Ownership: Creates widgets under the shell content parent; no retained widget state.
 * Threading: Single UI thread; density/tab/filter state are static selection indices.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation or selection change.
 * Related: ui/ps_ui.h, core/ps_spools.h, ui/screens/ps_spools_host.h
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_mmu_path.h"
#include "ui/screens/ps_spools_cards.h"
#include "ui/screens/ps_spools_dryer.h"
#include "ui/screens/ps_spools_filter.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_system_pages.h"

static int32_t s_density = 0; /* 0 Auto-Fit, 1 List, 2 2x2, 3 4x2 */

static int32_t spools_tab(void) {
    return ps_ui_screen_subtab(PS_SCREEN_ID_spools) == 1 ? 1 : 0;
}

static void tab_pressed(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (ps_ui_subtab_pressed(PS_SCREEN_ID_spools, index))
        return;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, index);
    ps_spools_filter_reset();
    ps_ui_refresh_screen();
}

static void density_pressed(lv_event_t *e) {
    s_density = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_refresh_screen();
}

static void sort_pressed(lv_event_t *e) {
    ps_spools_host_set_sort((ps_spools_sort_mode)(intptr_t)lv_event_get_user_data(e));
    ps_ui_refresh_screen();
}

static void build_inventory_bar(lv_obj_t *parent, const ps_ui_model *model) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, m3e_scale_px(32));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, 4);
    static const char *const sorts[] = {"ID", "Rem%", "Mat", "Color"};
    (void)ps_ui_segment_compact(row, sorts, 4, (uint8_t)ps_spools_host_sort(), sort_pressed);
    uint32_t mounted = 0;
    if (model->spools.lane_count > 0) {
        for (uint8_t i = 0; i < model->spools.lane_count; i++)
            if (model->spools.lanes[i].present && model->spools.lanes[i].spool_id > 0)
                mounted++;
    } else {
        for (uint8_t i = 0; i < model->spools.spool_count && i < PS_SPOOL_MAX; i++)
            if (model->spools.spools[i].active)
                mounted++;
    }
    char text[32];
    snprintf(text, sizeof(text), "Mounted %u/%u", (unsigned)mounted,
             (unsigned)model->spools.spool_count);
    lv_obj_t *label = ps_ui_label(row, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, &lv_font_montserrat_10);
}

static void mmu_pressed(lv_event_t *e) {
    (void)e;
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_MMU);
}

static void path_pressed(lv_event_t *e) {
    (void)e;
    ps_modal_mmu_path_open(ps_ui_layer(), ps_ui_ctx_get());
}

static lv_obj_t *toolbar_button(lv_obj_t *parent, const char *label, m3e_button_variant_t variant,
                                lv_event_cb_t cb) {
    lv_obj_t *btn = m3e_button_create(parent, label, variant);
    lv_obj_set_height(btn, m3e_scale_px(32));
    ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(btn, 8);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    return btn;
}

static lv_obj_t *segment_box(lv_obj_t *parent, const char *const *labels, uint32_t count,
                             uint32_t active, lv_event_cb_t cb) {
    lv_obj_t *box = ps_ui_flat_box(parent, 34, M3E_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(box, LV_SIZE_CONTENT);
    lv_obj_set_height(box, m3e_scale_px(34));
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, 0, 4);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *btn =
            m3e_button_create(box, labels[i], i == active ? M3E_BUTTON_TONAL : M3E_BUTTON_TEXT);
        lv_obj_set_height(btn, m3e_scale_px(32));
        ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(btn, 8);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
    return box;
}

static uint8_t tool_count(const ps_ui_model *model) {
    uint8_t tools = model->toolheads ? model->toolheads : 1;
    uint8_t count = ps_spools_host_count();
    for (uint8_t i = 0; i < count; i++) {
        const ps_spool_host_slot *slot = ps_spools_host_at(i);
        if (slot && (uint16_t)slot->tool + 1u > tools)
            tools = (uint8_t)(slot->tool + 1u);
    }
    return tools;
}

static const ps_spool_host_slot *shown_slot(const ps_spool_host_slot *const *slots, uint8_t count) {
    for (uint8_t i = 0; i < count; i++)
        if (slots[i]->active)
            return slots[i];
    return count > 0 ? slots[0] : NULL;
}

static void loaded_pill(lv_obj_t *parent, const ps_spool_host_slot *const *slots, uint8_t count) {
    const ps_spool_host_slot *slot = shown_slot(slots, count);
    lv_obj_t *pill = ps_ui_flat_box(parent, 28, M3E_ROLE_SURFACE_CONTAINER, true);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, m3e_scale_px(28));
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(pill, 0, 0, 4);
    if (slot && slot->present && slot->rgb != 0)
        (void)ps_ui_color_swatch(pill, slot->rgb, 8);
    else
        (void)ps_ui_dot(pill, M3E_ROLE_OUTLINE, 8);
    char text[40];
    if (slot == NULL)
        snprintf(text, sizeof(text), "No slots");
    else
        snprintf(text, sizeof(text), "%s", slot->label);
    lv_obj_t *label = ps_ui_label(pill, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, &lv_font_montserrat_10);
    lv_obj_set_height(label, m3e_scale_px(14));
}

static void build_toolbar(lv_obj_t *parent, const ps_spool_host_slot *const *slots, uint8_t count,
                          uint8_t slot_total, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    static const char *const tabs[] = {"Toolheads", "Spoolman"};
    static const char *const density[] = {"Auto-Fit", "List", "2x2", "4x2"};
    lv_obj_t *bar = ps_ui_col(parent);
    lv_obj_set_width(bar, LV_PCT(100));
    ps_ui_pad(bar, 0, 4, 4);
    lv_obj_t *row1 = ps_ui_row(bar);
    lv_obj_set_width(row1, LV_PCT(100));
    lv_obj_set_height(row1, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row1, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row1, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row1, 0, 0, 4);
    (void)segment_box(row1, tabs, 2, (uint32_t)spools_tab(), tab_pressed);
    if (slot_total > 1)
        (void)segment_box(row1, density, 4, (uint32_t)s_density, density_pressed);
    (void)toolbar_button(row1, "MMU", M3E_BUTTON_STANDARD, mmu_pressed);

    lv_obj_t *row2 = ps_ui_row(bar);
    lv_obj_set_width(row2, LV_PCT(100));
    lv_obj_set_height(row2, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row2, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row2, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row2, 0, 0, 4);
    loaded_pill(row2, slots, count);
    (void)ps_spools_dryer_button(row2, ctx);
    bool mmu_cap = (model->caps.flags & (PS_CAP_MMU | PS_CAP_AFC)) != 0;
    if (mmu_cap)
        (void)toolbar_button(row2, "Path", M3E_BUTTON_STANDARD, path_pressed);
}

static uint32_t grid_cols(uint8_t count) {
    if (s_density == 1)
        return 1;
    if (s_density == 2)
        return 2;
    if (s_density == 3)
        return 4;
    if (count <= 1)
        return 1;
    return count <= 4 ? count : 4;
}

static int32_t ring_px(uint32_t cols, bool fill) {
    if (s_density == 1)
        return 60;
    if (!fill)
        return cols >= 4 ? 68 : 76;
    if (cols <= 1)
        return 120;
    return cols == 2 ? 96 : (cols == 3 ? 80 : 68);
}

static void build_grid(lv_obj_t *parent, const ps_spool_host_slot *const *slots, uint8_t count,
                       const char *empty_text) {
    lv_obj_t *grid = ps_ui_col(parent);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_scrollable(grid, true);
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, 4, 4);
    if (count == 0) {
        lv_obj_t *empty = ps_ui_label(grid, empty_text, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
        ps_ui_text_center(empty);
        return;
    }
    uint32_t cols = grid_cols(count);
    uint32_t rows = (count + cols - 1) / cols;
    bool fill = s_density == 0 && rows == 1;
    int32_t ring = ring_px(cols, fill);
    for (uint32_t r = 0; r < rows; r++) {
        lv_obj_t *row = ps_ui_row(grid);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, fill ? LV_PCT(100) : m3e_scale_px(s_density == 1 ? 104 : 120));
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        ps_ui_pad(row, 0, 0, 4);
        for (uint32_t c = 0; c < cols; c++) {
            uint32_t i = r * cols + c;
            if (i >= count)
                break;
            (void)ps_spools_card_create(row, slots[i], s_density == 1, fill, spools_tab() == 1,
                                        ring);
        }
    }
}

lv_obj_t *ps_screen_spools(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, 4, 4);
    if (!ctx || !ctx->model)
        return root;
    const ps_ui_model *model = ctx->model;
    int32_t tab = spools_tab();
    ps_spools_host_sync(&model->spools, model->toolheads, tab == 1);
    uint8_t total = ps_spools_host_count();
    uint8_t tools = tool_count(model);
    int32_t filter = ps_spools_filter_selected();
    if (filter >= (int32_t)tools) {
        ps_spools_filter_reset();
        filter = -1;
    }
    const ps_spool_host_slot *shown[PS_SPOOLS_HOST_MAX];
    uint8_t shown_count = 0;
    for (uint8_t i = 0; i < total; i++) {
        const ps_spool_host_slot *slot = ps_spools_host_at(i);
        if (!slot)
            continue;
        if (filter < 0 || slot->tool == (uint8_t)filter)
            shown[shown_count++] = slot;
    }
    build_toolbar(root, shown, shown_count, total, ctx);
    if (tab == 1)
        build_inventory_bar(root, model);
    if (tools > 1)
        ps_spools_filter_build(root, total, tools);
    const char *empty = "No slots match this tool";
    if (tab == 1 && total == 0)
        empty =
            ps_spools_host_connected(&model->spools) ? "No spools in Spoolman" : "Spoolman offline";
    build_grid(root, shown, shown_count, empty);
    return root;
}
