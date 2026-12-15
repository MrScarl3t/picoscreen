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
#include "ui/screens/ps_spools_dryer.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_filter.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_system_pages.h"

static int32_t s_tab = 0;     /* 0 Toolheads, 1 Spoolman */
static int32_t s_density = 0; /* 0 Auto-Fit, 1 List, 2 2x2, 3 4x2 */

static void tab_pressed(lv_event_t *e) {
    s_tab = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_spools_filter_reset();
    ps_ui_refresh_screen();
}

static void density_pressed(lv_event_t *e) {
    s_density = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_refresh_screen();
}

static void mmu_pressed(lv_event_t *e) {
    (void)e;
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_MMU);
}

static void path_pressed(lv_event_t *e) {
    (void)e;
    ps_modal_mmu_path_open(ps_ui_layer(), ps_ui_ctx_get());
}

static void open_editor(lv_event_t *e) {
    uint8_t index = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    ps_spool_editor_open_slot(ps_ui_layer(), ps_ui_ctx_get(), index);
}

static lv_obj_t *segment_box(lv_obj_t *parent, const char *const *labels, uint32_t count,
                             uint32_t active, lv_event_cb_t cb) {
    lv_obj_t *box = ps_ui_flat_box(parent, 30, M3E_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(box, LV_SIZE_CONTENT);
    lv_obj_set_height(box, 30);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    ps_ui_pad(box, 0, 0, 1);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *btn =
            m3e_button_create(box, labels[i], i == active ? M3E_BUTTON_TONAL : M3E_BUTTON_TEXT);
        lv_obj_set_height(btn, 28);
        ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(btn, 10);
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
    lv_obj_t *pill = ps_ui_flat_box(parent, 26, M3E_ROLE_SURFACE_CONTAINER, true);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, 26);
    ps_ui_pad(pill, 0, 0, 1);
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
    lv_obj_set_height(label, 14);
}

static void build_toolbar(lv_obj_t *parent, const ps_spool_host_slot *const *slots, uint8_t count,
                          const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    static const char *const tabs[] = {"Toolheads", "Spoolman"};
    static const char *const density[] = {"Auto-Fit", "List", "2x2", "4x2"};
    lv_obj_t *bar = ps_ui_col(parent);
    lv_obj_set_width(bar, LV_PCT(100));
    ps_ui_pad(bar, 0, 1, 0);
    lv_obj_t *row1 = ps_ui_row(bar);
    lv_obj_set_width(row1, LV_PCT(100));
    lv_obj_set_height(row1, 30);
    lv_obj_set_flex_align(row1, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row1, 0, 0, 1);
    (void)segment_box(row1, tabs, 2, (uint32_t)s_tab, tab_pressed);
    (void)segment_box(row1, density, 4, (uint32_t)s_density, density_pressed);
    lv_obj_t *row2 = ps_ui_row(bar);
    lv_obj_set_width(row2, LV_PCT(100));
    lv_obj_set_height(row2, 30);
    lv_obj_set_flex_align(row2, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row2, 0, 0, 1);
    loaded_pill(row2, slots, count);
    (void)ps_spools_dryer_button(row2, ctx);
    bool mmu_cap = (model->caps.flags & (PS_CAP_MMU | PS_CAP_AFC)) != 0;
    if (mmu_cap) {
        lv_obj_t *path = m3e_button_create(row2, "Path", M3E_BUTTON_STANDARD);
        lv_obj_set_height(path, 28);
        ps_ui_text_font(lv_obj_get_child(path, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(path, 10);
        lv_obj_add_event_cb(path, path_pressed, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_t *mmu = m3e_button_create(row2, "MMU", M3E_BUTTON_STANDARD);
    lv_obj_set_height(mmu, 28);
    ps_ui_text_font(lv_obj_get_child(mmu, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(mmu, 10);
    lv_obj_add_event_cb(mmu, mmu_pressed, LV_EVENT_CLICKED, NULL);
}

static void detail_text(char *buf, size_t cap, const ps_spool_host_slot *slot) {
    if (!slot->present) {
        snprintf(buf, cap, "Empty • tap to assign");
        return;
    }
    const char *material = slot->material[0] ? slot->material : "Loaded";
    bool grouped = slot->group != PS_SPOOL_GROUP_OFF;
    const char *group = ps_spools_host_group_label(slot->group);
    if (grouped && slot->has_pct)
        snprintf(buf, cap, "%s • %s • %u%%", material, group, (unsigned)slot->pct);
    else if (grouped)
        snprintf(buf, cap, "%s • %s", material, group);
    else if (slot->has_pct && slot->grams > 0.0f)
        snprintf(buf, cap, "%s • %.0f g • %u%%", material, (double)slot->grams,
                 (unsigned)slot->pct);
    else if (slot->has_pct)
        snprintf(buf, cap, "%s • %u%%", material, (unsigned)slot->pct);
    else
        snprintf(buf, cap, "%s • %.0f g", material, (double)slot->grams);
}

static lv_obj_t *act_pill(lv_obj_t *parent) {
    lv_obj_t *pill = ps_ui_flat_box(parent, 16, M3E_ROLE_PRIMARY, false);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, 16);
    lv_obj_t *label = ps_ui_label(pill, "ACT", M3E_TEXT_MICRO, M3E_ROLE_ON_PRIMARY);
    lv_obj_set_clickable(label, false);
    return pill;
}

static lv_obj_t *slot_card(lv_obj_t *parent, const ps_spool_host_slot *slot, bool list, bool fill) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_flex_grow(card.card, 1);
    lv_obj_set_height(card.card, fill ? LV_PCT(100) : (list ? 104 : 120));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, 1, 0, 0);
    lv_obj_add_event_cb(card.card, open_editor, LV_EVENT_CLICKED, (void *)(uintptr_t)slot->index);

    lv_obj_set_flex_flow(card.header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *title = ps_ui_label(card.header, slot->label, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_10);
    ps_ui_single_line(title);
    if (slot->active)
        (void)act_pill(card.header);

    lv_obj_set_flex_flow(card.body, list ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 1, 1);

    lv_obj_t *ring_box = ps_ui_row(card.body);
    lv_obj_set_size(ring_box, 80, 80);
    lv_obj_t *ring = m3e_spool_ring_create(ring_box, 80);
    m3e_spool_ring_set_value(ring, slot->has_pct ? (int32_t)slot->pct : 0);
    if (slot->present && slot->rgb != 0) {
        lv_obj_t *core = ps_ui_color_swatch(ring_box, slot->rgb, 44);
        lv_obj_center(core);
    }

    char line[80];
    detail_text(line, sizeof(line), slot);
    lv_obj_t *detail = ps_ui_label(card.body, line, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(detail, &lv_font_montserrat_10);
    if (list) {
        lv_obj_set_flex_grow(detail, 1);
        ps_ui_single_line(detail);
    } else {
        lv_obj_set_width(detail, LV_PCT(100));
        ps_ui_text_center(detail);
        lv_label_set_long_mode(detail, LV_LABEL_LONG_DOT);
    }
    return card.card;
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

static void build_grid(lv_obj_t *parent, const ps_spool_host_slot *const *slots, uint8_t count) {
    lv_obj_t *grid = ps_ui_col(parent);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_scrollable(grid, true);
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, 1, 0);
    if (count == 0) {
        lv_obj_t *empty = ps_ui_label(grid, "No slots match this tool", M3E_TEXT_BODY,
                                      M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
        ps_ui_text_center(empty);
        return;
    }
    uint32_t cols = grid_cols(count);
    uint32_t rows = (count + cols - 1) / cols;
    bool fill = s_density == 0 && rows == 1;
    for (uint32_t r = 0; r < rows; r++) {
        lv_obj_t *row = ps_ui_row(grid);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, fill ? LV_PCT(100) : (s_density == 1 ? 104 : 120));
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        ps_ui_pad(row, 0, 0, 1);
        for (uint32_t c = 0; c < cols; c++) {
            uint32_t i = r * cols + c;
            if (i >= count)
                break;
            (void)slot_card(row, slots[i], s_density == 1, fill);
        }
    }
}

lv_obj_t *ps_screen_spools(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, 1, 0);
    if (!ctx || !ctx->model)
        return root;
    const ps_ui_model *model = ctx->model;
    ps_spools_host_sync(&model->spools, model->toolheads, s_tab == 1);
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
    build_toolbar(root, shown, shown_count, ctx);
    if (tools > 1)
        ps_spools_filter_build(root, total, tools);
    build_grid(root, shown, shown_count);
    return root;
}
