/*
 * Purpose: Builds the fixed Home tile grid: light, fans, colours, alerts, heaters.
 * Ownership: Creates cards under the Home screen; callbacks carry the ps_ui_ctx.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; tile state is copied at build time.
 * Related: ui/ps_home.c, ui/widgets.def, ui/screens_ids.h
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui/screens/ps_home_tiles_int.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens_ids.h"
#include "ui/widgets/ps_ui_widgets.h"

static const char *const s_ids[PS_TILE_COUNT] = {"light",    "fans", "colors",  "alerts",
                                                 "toolhead", "bed",  "chamber", "cooldown"};
static const char *const s_captions[PS_TILE_COUNT] = {"LIGHT",    "FANS", "COLORS",  "ALERTS",
                                                      "TOOLHEAD", "BED",  "CHAMBER", "COOLDOWN"};
static const char *const s_glyphs[PS_TILE_COUNT] = {
    LV_SYMBOL_CHARGE, LV_SYMBOL_REFRESH, LV_SYMBOL_LIST, LV_SYMBOL_BELL,
    LV_SYMBOL_TINT,   LV_SYMBOL_DRIVE,   LV_SYMBOL_HOME, LV_SYMBOL_DOWN,
};

static int tile_id_for_name(const char *name) {
    for (int i = 0; i < PS_TILE_COUNT; i++)
        if (name && strcmp(name, s_ids[i]) == 0)
            return i;
    return -1;
}

static bool tile_layout_active(const ps_layout_tile *tile, const ps_ui_ctx *ctx, int id) {
    const ps_ui_model *m = ctx->model;
    if (!tile || !tile->visible || !tile->known)
        return false;
    if (id == PS_TILE_BED && !(m->caps.flags & PS_CAP_HEATER_BED))
        return false;
    /* Without chamber support this slot renders the MOTORS fallback tile. */
    if (id == PS_TILE_CHAMBER && !(m->caps.flags & PS_CAP_CHAMBER) &&
        strcmp(tile->guard_text, "has(chamber)") == 0)
        return true;
    ps_guard_ctx guard = {m->caps.flags, m->toolheads ? m->toolheads : 1, m->firmware};
    return ps_layout_tile_active(tile, &guard);
}

static uint8_t collect_tiles(const ps_ui_ctx *ctx, int ids[PS_TILE_COUNT]) {
    const ps_ui_model *m = ctx->model;
    uint8_t count = 0;
    if (ctx->layout && ctx->layout->valid) {
        for (uint8_t i = 0; i < ctx->layout->count && count < PS_TILE_COUNT; i++) {
            const ps_layout_tile *tile = &ctx->layout->tiles[i];
            int id = tile_id_for_name(tile->id);
            if (id < 0 || !tile_layout_active(tile, ctx, id))
                continue;
            ids[count++] = id;
        }
        return count;
    }
    for (int id = 0; id < PS_TILE_COUNT && count < PS_TILE_COUNT; id++) {
        if (id == PS_TILE_BED && !(m->caps.flags & PS_CAP_HEATER_BED))
            continue;
        ids[count++] = id;
    }
    return count;
}

static uint32_t parse_rgb(const char *text) {
    if (!text)
        return 0;
    if (*text == '#')
        text++;
    size_t digits = strspn(text, "0123456789abcdefABCDEF");
    if (digits == 0 || digits > 6 || text[digits])
        return 0;
    return (uint32_t)strtol(text, NULL, 16);
}

/* Recompute swatch size when the card receives its final layout. */
static void colors_size_changed(lv_event_t *event) {
    lv_obj_t *body = lv_event_get_target(event);
    if (lv_obj_get_child_count(body) < 2)
        return;
    lv_obj_t *caption = lv_obj_get_child(body, 0);
    uint32_t count = lv_obj_get_child_count(body) - 1; /* caption stays on row one */
    int32_t width = lv_obj_get_content_width(body);
    int32_t height = lv_obj_get_content_height(body);
    int32_t gap = ps_ui_m3_scale_px(2);
    if (caption) {
        int32_t caption_h = lv_obj_get_height(caption);
        if (caption_h <= 0)
            caption_h = lv_font_get_line_height(ps_ui_m3_font_base(10));
        height -= caption_h + gap;
    }
    if (!count || width <= 0)
        return;
    if (height <= 0)
        height = 1;
    int32_t best = 1;
    for (uint32_t cols = 1; cols <= count; cols++) {
        uint32_t rows = (count + cols - 1) / cols;
        int32_t x = (width - (int32_t)(cols - 1) * gap) / (int32_t)cols;
        int32_t y = (height - (int32_t)(rows - 1) * gap) / (int32_t)rows;
        int32_t size = x < y ? x : y;
        if (size > best)
            best = size;
    }
    int32_t limit = ps_ui_m3_scale_px(28);
    if (best > limit)
        best = limit;
    for (uint32_t i = 1; i <= count; i++)
        lv_obj_set_size(lv_obj_get_child(body, (int32_t)i), best, best);
}

static void bind_clickable_tree(lv_obj_t *tile) {
    uint32_t count = lv_obj_get_child_count(tile);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(tile, (int32_t)i);
        lv_obj_set_clickable(child, false);
        lv_obj_set_event_bubble(child, true);
        bind_clickable_tree(child);
    }
}

static lv_obj_t *muted_label(lv_obj_t *parent, const char *text, const lv_font_t *font) {
    lv_obj_t *label =
        ps_ui_label(parent, text, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, font);
    ps_ui_fit(label);
    ps_ui_text_center(label);
    return label;
}

static ps_tile tile_create(lv_obj_t *parent, int id, const ps_ui_ctx *ctx) {
    ps_tile t = {0};
    const ps_ui_model *m = ctx->model;
    bool compact = ps_ui_m3_tokens_compact();
    int32_t badge = compact ? ps_ui_m3_scale_px(24) : ps_ui_m3_scale_px(28);
    bool motors = motors_tile(m, id);
    bool system = id == PS_TILE_LIGHT && !(m->caps.flags & PS_CAP_LIGHT);
    const char *caption = system ? "SYSTEM" : motors ? "MOTORS" : s_captions[id];
    const char *glyph = system ? LV_SYMBOL_SETTINGS : motors ? LV_SYMBOL_POWER : s_glyphs[id];
    t.card = ps_ui_card(parent, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_width(t.card.card, 0);
    lv_obj_set_flex_grow(t.card.card, 1);
    lv_obj_set_height(t.card.card, LV_PCT(100));
    ps_ui_card_fill(&t.card);
    ps_ui_card_inset(&t.card, compact ? PS_UI_CARD_FLUSH : PS_UI_CARD_HOME);
    lv_obj_set_clickable(t.card.card, !motors);
    lv_obj_set_flex_align(t.card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(t.card.body, 0, ps_ui_m3_scale_px(2), 0);
    if (id == PS_TILE_COLORS) {
        t.caption = muted_label(t.card.body, caption, ps_ui_m3_font_base(10));
        lv_obj_set_flex_flow(t.card.body, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_flex_align(t.card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_pad(t.card.body, 0, ps_ui_m3_scale_px(2), ps_ui_m3_scale_px(2));
        uint32_t count = m->color_count < PS_UI_COLORS_MAX ? m->color_count : PS_UI_COLORS_MAX;
        for (uint32_t i = 0; i < count; i++) {
            uint32_t rgb = parse_rgb(m->colors[i]);
            lv_obj_t *swatch = ps_ui_m3_icon_badge_swatch(t.card.body, rgb, badge);
            ps_ui_color_swatch_set(swatch, rgb);
        }
        if (!count)
            ps_ui_m3_icon_badge_glyph(t.card.body, LV_SYMBOL_LIST, badge);
        lv_obj_add_event_cb(t.card.body, colors_size_changed, LV_EVENT_SIZE_CHANGED, NULL);
        bind_clickable_tree(t.card.card);
        return t;
    } else if (id == PS_TILE_CHAMBER && !motors) {
        ps_ui_m3_icon_badge_icon(t.card.body, PS_UI_M3_ICON_CHAMBER, badge);
    } else
        ps_ui_m3_icon_badge_glyph(t.card.body, glyph, badge);
    t.caption = muted_label(t.card.body, caption, ps_ui_m3_font_base(10));
    t.value = ps_ui_label(t.card.body, "-", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(t.value, LV_PCT(100));
    ps_ui_text_font(t.value, compact ? ps_ui_m3_font_base(12) : ps_ui_m3_font_base(14));
    ps_ui_single_line(t.value);
    ps_ui_text_center(t.value);
    t.sub = muted_label(t.card.body, "", ps_ui_m3_font_base(10));
    bind_clickable_tree(t.card.card);
    return t;
}

static void cooldown_confirmed(void *unused) {
    (void)unused;
    ps_command_intent intent = ps_intent_cooldown();
    intent.confirmed = true;
    ps_ui_intent_submit(intent);
}

static void tile_pressed(lv_event_t *e) {
    int id = (int)(intptr_t)lv_event_get_user_data(e);
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    const ps_ui_model *m = ctx->model;

    switch (id) {
    case PS_TILE_LIGHT: {
        if (!(m->caps.flags & PS_CAP_LIGHT)) {
            ps_ui_show_screen(PS_SCREEN_ID_system);
            break;
        }
        int pct = lv_subject_get_int(ps_subj_light_pct);
        (void)ps_ui_intent_submit(
            ps_intent_light(0, m->light_on ? 0 : (uint8_t)(pct > 0 ? pct : 50)));
        break;
    }
    case PS_TILE_FANS:
        ps_modal_fans(ps_ui_layer(), ctx);
        break;
    case PS_TILE_COLORS:
#if PS_TIER_ID >= 3
        ps_ui_show_screen(PS_SCREEN_ID_spools);
#else
        ps_ui_show_screen(PS_SCREEN_ID_print);
#endif
        break;
    case PS_TILE_ALERTS:
        ps_modal_alerts(ps_ui_layer(), ctx);
        break;
    case PS_TILE_TOOLHEAD:
        ps_modal_temp(ps_ui_layer(), ctx, "Toolhead", PS_HEATER_TOOLHEAD,
                      (int)heater_state(m, PS_HEATER_TOOLHEAD)->target_c);
        break;
    case PS_TILE_BED:
        if (!(m->caps.flags & PS_CAP_HEATER_BED))
            break;
        ps_modal_temp(ps_ui_layer(), ctx, "Bed", PS_HEATER_BED,
                      (int)heater_state(m, PS_HEATER_BED)->target_c);
        break;
    case PS_TILE_CHAMBER:
        if (m->caps.flags & PS_CAP_CHAMBER)
            ps_modal_temp(ps_ui_layer(), ctx, "Chamber", PS_HEATER_CHAMBER,
                          (int)m->snap.chamber.target_c);
        break;
    case PS_TILE_COOLDOWN:
        if (!heaters_targeted(m))
            break;
        ps_ui_m3_confirm_dialog(ps_ui_layer(), "Cooldown", "Turns off all heaters.", "Cooldown",
                                "Keep heating", cooldown_confirmed, NULL);
        break;
    default:
        break;
    }
}

void ps_home_tiles(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    int ids[PS_TILE_COUNT];
    uint8_t count = collect_tiles(ctx, ids);
    lv_display_t *disp;
    int32_t disp_w;
    int32_t disp_h;
    uint8_t cols;
    uint8_t rows;
    uint8_t index = 0;
    lv_obj_t *grid;
    if (!count)
        return;

    disp = lv_display_get_default();
    disp_w = ps_ui_m3_panel_dp(lv_display_get_horizontal_resolution(disp));
    disp_h = ps_ui_m3_panel_dp(lv_display_get_vertical_resolution(disp));
    cols = disp_h > disp_w ? 2 : 4;
    rows = (count + cols - 1) / cols;

    grid = ps_ui_col(parent);
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_width(grid, 0);
    lv_obj_set_height(grid, LV_PCT(100));
    ps_ui_pad(grid, 0, ps_ui_m3_scale_px(4), 0);

    for (uint8_t r = 0; r < rows; r++) {
        lv_obj_t *line = ps_ui_row(grid);
        uint8_t c = 0;
        lv_obj_set_width(line, LV_PCT(100));
        lv_obj_set_flex_grow(line, 1);
        ps_ui_pad(line, 0, 0,
                  ps_ui_m3_tokens_compact() ? ps_ui_m3_scale_px(2) : ps_ui_m3_scale_px(3));
        for (; c < cols && index < count; c++, index++) {
            int id = ids[index];
            ps_tile t = tile_create(line, id, ctx);
            ps_home_tile_bind(t, id, ctx->model);
            lv_obj_add_event_cb(t.card.card, tile_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)id);
        }
        /* Reserve empty landscape slots so every row shares the same column widths. */
        for (; cols == 4 && c < cols; c++) {
            lv_obj_t *spacer = ps_ui_row(line);
            lv_obj_set_size(spacer, 0, 0);
            lv_obj_set_flex_grow(spacer, 1);
            lv_obj_set_clickable(spacer, false);
        }
    }
}
