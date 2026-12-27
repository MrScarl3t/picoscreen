/*
 * Purpose: Composes the Tier 3 Spools screen: toolbar, tool filters, slot grid, editor entry.
 * Ownership: Creates widgets under the shell content parent; no retained widget state.
 * Threading: Single UI thread; tab/filter state are static selection indices.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation or selection change.
 * Related: ui/ps_ui.h, core/ps_spools.h, ui/screens/ps_spools_host.h
 */
#include <stdio.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_spools_cards.h"
#include "ui/screens/ps_spools_dryer.h"
#include "ui/screens/ps_spools_filter.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/widgets/ps_ui_widgets.h"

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

static void mounted_label(lv_obj_t *parent, const ps_ui_model *model) {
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
    snprintf(text, sizeof(text), PS_UI_TR(spool_mounted_format), (unsigned)mounted,
             (unsigned)model->spools.spool_count);
    lv_obj_t *label =
        ps_ui_label(parent, text, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, ps_ui_m3_font_base(10));
}

static void mmu_pressed(lv_event_t *e) {
    (void)e;
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_MMU);
}

static lv_obj_t *toolbar_button(lv_obj_t *parent, const char *label,
                                ps_ui_m3_button_variant_t variant, lv_event_cb_t cb) {
    lv_obj_t *btn = ps_ui_m3_button_create(parent, label, variant);
    ps_ui_dense(btn);
    lv_obj_set_height(btn, ps_ui_m3_scale_px(32));
    ps_ui_text_font(lv_obj_get_child(btn, 0), ps_ui_m3_font_base(10));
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

static void toolbar_divider(lv_obj_t *row) {
    lv_obj_t *bar =
        ps_ui_surface_box(row, ps_ui_m3_scale_px(18), PS_UI_M3_ROLE_OUTLINE_VARIANT, false);
    if (!bar)
        return;
    lv_obj_set_width(bar, ps_ui_m3_scale_px(2));
    lv_obj_set_clickable(bar, false);
}

static void build_toolbar(lv_obj_t *parent, uint8_t slot_total, uint8_t tools,
                          const ps_ui_ctx *ctx) {
    const char *const tabs[] = {PS_UI_TR(toolheads), PS_UI_TR(spoolman)};
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_m3_num(row, LV_STYLE_MIN_HEIGHT, ps_ui_m3_scale_px(34), 0);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(1));
    lv_obj_set_scrollable(row, true);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *bar = ps_ui_m3_connected_group_create(row);
    lv_obj_set_width(bar, LV_SIZE_CONTENT);
    int32_t initial = s_tab_from >= 0 ? s_tab_from : spools_tab();
    for (int32_t i = 0; i < 2; ++i) {
        lv_obj_t *button = ps_ui_m3_connected_group_add(bar, tabs[i], i == initial, tab_pressed,
                                                        (void *)(intptr_t)i);
        lv_obj_set_height(button, ps_ui_m3_scale_px(30));
    }
    if (s_tab_from >= 0)
        ps_ui_m3_connected_group_select(bar, (uint32_t)spools_tab(), true);
    if ((ctx->model->caps.flags & (PS_CAP_MMU | PS_CAP_AFC)) != 0u)
        (void)toolbar_button(row, PS_UI_TR(spool_toolbar_mmu), PS_UI_M3_BUTTON_STANDARD,
                             mmu_pressed);
    if (spools_tab() == 1) {
        static const char *const sorts[] = {"ID", "Rem%", "Mat", "Color"};
        toolbar_divider(row);
        lv_obj_t *sorts_bar =
            ps_ui_option_bar(row, sorts, 4, (uint32_t)ps_spools_host_sort(), sort_pressed);
        if (sorts_bar) {
            lv_obj_set_width(sorts_bar, LV_SIZE_CONTENT);
            for (uint32_t i = 0; i < lv_obj_get_child_count(sorts_bar); i++) {
                lv_obj_t *item = lv_obj_get_child(sorts_bar, (int32_t)i);
                lv_obj_set_flex_grow(item, 0);
                lv_obj_set_size(item, LV_SIZE_CONTENT, ps_ui_m3_scale_px(30));
                ps_ui_pad_horizontal(item, ps_ui_m3_space(2));
                lv_obj_t *label = lv_obj_get_child(item, 0);
                if (label)
                    lv_obj_set_width(label, LV_SIZE_CONTENT);
            }
        }
    }
    if (spools_tab() == 1)
        mounted_label(row, ctx->model);
    (void)ps_spools_dryer_button(row, ctx);
    if (tools > 1) {
        toolbar_divider(row);
        ps_spools_filter_build(row, slot_total, tools);
    }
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

static void grid_spacer(lv_obj_t *row) {
    lv_obj_t *spacer = ps_ui_row(row);
    if (!spacer)
        return;
    lv_obj_set_width(spacer, 0);
    lv_obj_set_height(spacer, 1);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_set_clickable(spacer, false);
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
        (void)ps_ui_empty_state(grid, empty_text);
        return;
    }
    uint32_t cols = grid_cols(total, layout);
    if (cols == 0)
        cols = 1;
    uint32_t rows = (count + cols - 1) / cols;
    bool single_tool = spools_tab() == 0 && total == 1 && count == 1;
    bool fill = single_tool || (layout == PS_PRINT_LAYOUT_AUTO && rows == 1 && total <= cols);
    int32_t ring = ring_px(cols, layout == PS_PRINT_LAYOUT_AUTO && total <= cols, layout);
    for (uint32_t r = 0; r < rows; r++) {
        lv_obj_t *row = ps_ui_row(grid);
        lv_obj_set_width(row, LV_PCT(100));
        if (single_tool) {
            lv_obj_set_height(row, 0);
            lv_obj_set_flex_grow(row, 1);
        } else {
            lv_obj_set_height(row,
                              fill ? ring + ps_ui_m3_scale_px(64)
                                   : ps_ui_m3_scale_px(layout == PS_PRINT_LAYOUT_LIST ? 104 : 120));
        }
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        ps_ui_pad(row, 0, 0, 4);
        for (uint32_t c = 0; c < cols; c++) {
            uint32_t i = r * cols + c;
            if (i >= count) {
                grid_spacer(row);
                continue;
            }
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
    const char *empty = PS_UI_TR(spool_no_slots_match);
    if (tab == 1 && total == 0)
        empty = ps_spools_host_connected(&model->spools) ? PS_UI_TR(spool_no_spools_spoolman)
                                                         : PS_UI_TR(spoolman_offline);
    build_grid(root, shown, shown_count, empty, total, model->file_layout);
    if (s_tab_from >= 0)
        ps_ui_tab_transition(lv_obj_get_child(root, -1));
    return root;
}
