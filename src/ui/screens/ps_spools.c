/*
 * Purpose: Composes the Tier 3 Spools screen: compact toolbar, toolhead slot grid, editor.
 * Ownership: Creates widgets under the shell content parent; no retained widget state.
 * Threading: Single UI thread; density/tab state is a static selection index.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation or selection change.
 * Related: ui/ps_ui.h, core/ps_spools.h, ui/screens/ps_spools_editor.h
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_system_pages.h"

#define SLOT_MAX 16

typedef struct slot_view {
    char label[16];
    const char *material;
    uint32_t rgb;
    float grams;
    uint32_t pct;
    bool has_pct;
    bool present;
    bool active;
} slot_view;

static int32_t s_tab = 0;     /* 0 Toolheads, 1 Spoolman */
static int32_t s_density = 0; /* 0 Auto-Fit, 1 List, 2 2x2, 3 4x2 */
static uint32_t slot_pct(float value, bool *known) {
    if (value < 0.0f || value > 100.0f) {
        *known = false;
        return 0;
    }
    *known = true;
    return (uint32_t)(value + 0.5f);
}

static void fill_slot(slot_view *out, uint8_t slot, uint8_t tool, bool present, uint32_t rgb,
                      const char *material, float grams, float percent, bool active) {
    snprintf(out->label, sizeof(out->label), "S%u (T%u)", (unsigned)slot, (unsigned)tool);
    out->material = material && material[0] ? material : (present ? "Loaded" : "Empty");
    out->rgb = rgb;
    out->grams = grams;
    out->pct = slot_pct(percent, &out->has_pct);
    out->present = present;
    out->active = active;
}

/* Local toolhead lanes first, then Spoolman spools, then one empty card per toolhead. */
static uint8_t collect_slots(const ps_ui_model *m, slot_view *out, bool inventory) {
    const ps_spools *sp = &m->spools;
    uint8_t n = 0;
    if (inventory && sp->spool_count > 0) {
        for (uint8_t i = 0; i < sp->spool_count && n < SLOT_MAX; i++) {
            const ps_spool *s = &sp->spools[i];
            uint8_t tool = m->toolheads ? (uint8_t)(i % m->toolheads) : 0;
            bool active = s->active || (sp->active_id != 0 && s->id == sp->active_id);
            fill_slot(&out[n++], (uint8_t)(i + 1), tool, true, s->color_rgb, s->material,
                      s->remaining_g, s->remaining_pct, active);
        }
        return n;
    }
    if (sp->lane_count > 0) {
        for (uint8_t i = 0; i < sp->lane_count && n < SLOT_MAX; i++) {
            const ps_tool_lane *lane = &sp->lanes[i];
            uint8_t slot =
                lane->spool_id > 0 ? (uint8_t)lane->spool_id : (uint8_t)(lane->index + 1);
            bool present = lane->present || lane->material[0] != '\0';
            bool active = lane->spool_id > 0 && (uint32_t)lane->spool_id == sp->active_id;
            fill_slot(&out[n++], slot, lane->index, present, lane->color_rgb, lane->material, 0.0f,
                      present ? lane->remaining_pct : -1.0f, active);
        }
        return n;
    }
    if (sp->spool_count > 0) {
        for (uint8_t i = 0; i < sp->spool_count && n < SLOT_MAX; i++) {
            const ps_spool *s = &sp->spools[i];
            uint8_t tool = m->toolheads ? (uint8_t)(i % m->toolheads) : 0;
            bool active = s->active || (sp->active_id != 0 && s->id == sp->active_id);
            fill_slot(&out[n++], (uint8_t)(i + 1), tool, true, s->color_rgb, s->material,
                      s->remaining_g, s->remaining_pct, active);
        }
        return n;
    }
    uint8_t tools = m->toolheads ? m->toolheads : 1;
    for (uint8_t i = 0; i < tools && n < SLOT_MAX; i++)
        fill_slot(&out[n++], (uint8_t)(i + 1), i, false, 0, NULL, 0.0f, -1.0f, false);
    return n;
}

static void tab_pressed(lv_event_t *e) {
    s_tab = (int32_t)(intptr_t)lv_event_get_user_data(e);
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

static void open_editor(lv_event_t *e) {
    (void)e;
    ps_spool_editor_open(ps_ui_layer(), ps_ui_ctx_get());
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
        lv_obj_set_ext_click_area(btn, 8);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
    return box;
}

static const slot_view *shown_slot(const slot_view *slots, uint8_t count) {
    for (uint8_t i = 0; i < count; i++)
        if (slots[i].active)
            return &slots[i];
    return count > 0 ? &slots[0] : NULL;
}

static void loaded_pill(lv_obj_t *parent, const slot_view *slots, uint8_t count) {
    const slot_view *slot = shown_slot(slots, count);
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

static void build_toolbar(lv_obj_t *parent, const slot_view *slots, uint8_t count) {
    static const char *const tabs[] = {"Toolheads", "Spoolman"};
    static const char *const density[] = {"Auto-Fit", "List", "2x2", "4x2"};
    lv_obj_t *bar = ps_ui_row(parent);
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_height(bar, 30);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(bar, 0, 0, 1);
    lv_obj_set_scrollable(bar, true);
    lv_obj_set_scroll_dir(bar, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(bar, LV_SCROLLBAR_MODE_OFF);
    (void)segment_box(bar, tabs, 2, (uint32_t)s_tab, tab_pressed);
    (void)segment_box(bar, density, 4, (uint32_t)s_density, density_pressed);
    lv_obj_t *spacer = ps_ui_row(bar);
    lv_obj_set_width(spacer, 0);
    lv_obj_set_height(spacer, 1);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_set_clickable(spacer, false);
    loaded_pill(bar, slots, count);
    lv_obj_t *mmu = m3e_button_create(bar, "MMU", M3E_BUTTON_STANDARD);
    lv_obj_set_height(mmu, 28);
    ps_ui_text_font(lv_obj_get_child(mmu, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(mmu, 8);
    lv_obj_add_event_cb(mmu, mmu_pressed, LV_EVENT_CLICKED, NULL);
}

static lv_obj_t *act_pill(lv_obj_t *parent) {
    lv_obj_t *pill = ps_ui_flat_box(parent, 16, M3E_ROLE_PRIMARY, false);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, 16);
    lv_obj_t *label = ps_ui_label(pill, "ACT", M3E_TEXT_MICRO, M3E_ROLE_ON_PRIMARY);
    lv_obj_set_clickable(label, false);
    return pill;
}

static void detail_text(char *buf, size_t cap, const slot_view *slot) {
    if (!slot->present)
        snprintf(buf, cap, "Empty • tap to assign");
    else if (slot->has_pct)
        snprintf(buf, cap, "%s • %.0f g • %u%%", slot->material, (double)slot->grams,
                 (unsigned)slot->pct);
    else
        snprintf(buf, cap, "%s • %.0f g", slot->material, (double)slot->grams);
}

static lv_obj_t *slot_card(lv_obj_t *parent, const slot_view *slot, bool list, bool fill) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_flex_grow(card.card, 1);
    lv_obj_set_height(card.card, fill ? LV_PCT(100) : (list ? 104 : 120));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, 1, 0, 0);
    lv_obj_add_event_cb(card.card, open_editor, LV_EVENT_CLICKED, NULL);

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

    char line[72];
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

static void build_grid(lv_obj_t *parent, const slot_view *slots, uint8_t count) {
    lv_obj_t *grid = ps_ui_col(parent);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_scrollable(grid, true);
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, 1, 0);
    uint32_t cols = grid_cols(count);
    uint32_t rows = count == 0 ? 1 : (count + cols - 1) / cols;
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
            (void)slot_card(row, &slots[i], s_density == 1, fill);
        }
    }
}

lv_obj_t *ps_screen_spools(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, 1, 0);

    slot_view slots[SLOT_MAX];
    uint8_t count = collect_slots(model, slots, s_tab == 1);
    build_toolbar(root, slots, count);
    build_grid(root, slots, count);
    return root;
}
