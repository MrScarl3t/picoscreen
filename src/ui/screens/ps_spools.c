/*
 * Purpose: Composes the Tier 3 Spools screen: toolbar, tool filters, slot grid, editor entry.
 * Ownership: Creates widgets under the shell content parent; no retained widget state.
 * Threading: Single UI thread; tab/filter state are static selection indices.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation or selection change.
 * Related: ui/ps_ui.h, core/ps_spools.h, ui/screens/ps_spools_host.h
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_spools_cards.h"
#include "ui/screens/ps_spools_dryer.h"
#include "ui/screens/ps_spools_filter.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_system_pages.h"

static int32_t s_tab_from = -1;

static int32_t spools_tab(void) {
    return ps_ui_screen_subtab(PS_SCREEN_ID_spools) == 1 ? 1 : 0;
}

static void tab_pressed(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (ps_ui_subtab_pressed(PS_SCREEN_ID_spools, index))
        return;
    int32_t previous = spools_tab();
    s_tab_from = previous != index ? previous : -1;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, index);
    ps_spools_filter_reset();
    ps_ui_refresh_screen();
    s_tab_from = -1;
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

static lv_obj_t *toolbar_button(lv_obj_t *parent, const char *label, m3e_button_variant_t variant,
                                lv_event_cb_t cb) {
    lv_obj_t *btn = m3e_button_create(parent, label, variant);
    ps_ui_dense(btn);
    lv_obj_set_height(btn, m3e_scale_px(32));
    ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(btn, 8);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    return btn;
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

static void build_toolbar(lv_obj_t *parent, uint8_t slot_total, uint8_t tools,
                          const ps_ui_ctx *ctx) {
    static const char *const tabs[] = {"Toolheads", "Spoolman"};
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_size(row, LV_PCT(100), m3e_scale_px(34));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, m3e_space(1));
    lv_obj_set_scrollable(row, true);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *bar = m3e_connected_group_create(row);
    lv_obj_set_width(bar, LV_SIZE_CONTENT);
    int32_t initial = s_tab_from >= 0 ? s_tab_from : spools_tab();
    for (int32_t i = 0; i < 2; ++i) {
        lv_obj_t *button =
            m3e_connected_group_add(bar, tabs[i], i == initial, tab_pressed, (void *)(intptr_t)i);
        lv_obj_set_height(button, m3e_scale_px(30));
    }
    if (s_tab_from >= 0)
        m3e_connected_group_select(bar, (uint32_t)spools_tab(), true);
    if ((ctx->model->caps.flags & (PS_CAP_MMU | PS_CAP_AFC)) != 0u)
        (void)toolbar_button(row, "MMU", M3E_BUTTON_STANDARD, mmu_pressed);
    (void)ps_spools_dryer_button(row, ctx);
    if (tools > 1)
        ps_spools_filter_build(row, slot_total, tools);
}

static uint32_t grid_cols(uint8_t count, uint8_t layout) {
    if (layout == PS_PRINT_LAYOUT_LIST)
        return 1;
    if (layout == PS_PRINT_LAYOUT_2X2)
        return 2;
    if (layout == PS_PRINT_LAYOUT_4X2)
        return 4;
    if (count <= 1)
        return 1;
    return count <= 4 ? count : 4;
}

static int32_t ring_px(uint32_t cols, bool fill, uint8_t layout) {
    if (layout == PS_PRINT_LAYOUT_LIST)
        return 60;
    if (!fill)
        return cols >= 4 ? 68 : 76;
    if (cols <= 1)
        return 120;
    return cols == 2 ? 96 : (cols == 3 ? 80 : 68);
}

static void build_grid(lv_obj_t *parent, const ps_spool_host_slot *const *slots, uint8_t count,
                       const char *empty_text, uint8_t total, uint8_t layout) {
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
    uint32_t cols = grid_cols(count, layout);
    uint32_t rows = (count + cols - 1) / cols;
    bool single_tool = spools_tab() == 0 && total == 1 && count == 1;
    bool fill = single_tool || (layout == PS_PRINT_LAYOUT_AUTO && rows == 1);
    uint32_t total_cols = grid_cols(total, layout);
    int32_t ring =
        ring_px(total_cols, layout == PS_PRINT_LAYOUT_AUTO && total <= total_cols, layout);
    for (uint32_t r = 0; r < rows; r++) {
        lv_obj_t *row = ps_ui_row(grid);
        lv_obj_set_width(row, LV_PCT(100));
        if (single_tool) {
            lv_obj_set_height(row, 0);
            lv_obj_set_flex_grow(row, 1);
        } else {
            lv_obj_set_height(row, fill ? ring + m3e_scale_px(64)
                                        : m3e_scale_px(layout == PS_PRINT_LAYOUT_LIST ? 104 : 120));
        }
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        ps_ui_pad(row, 0, 0, 4);
        for (uint32_t c = 0; c < cols; c++) {
            uint32_t i = r * cols + c;
            if (i >= count)
                break;
            (void)ps_spools_card_create(row, slots[i], layout == PS_PRINT_LAYOUT_LIST, fill,
                                        spools_tab() == 1, ring);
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
    build_toolbar(root, total, tools, ctx);
    if (tab == 1)
        build_inventory_bar(root, model);
    const char *empty = "No slots match this tool";
    if (tab == 1 && total == 0)
        empty =
            ps_spools_host_connected(&model->spools) ? "No spools in Spoolman" : "Spoolman offline";
    build_grid(root, shown, shown_count, empty, total, model->file_layout);
    if (s_tab_from >= 0)
        ps_ui_tab_transition(lv_obj_get_child(root, -1));
    return root;
}
