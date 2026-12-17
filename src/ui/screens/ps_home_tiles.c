/*
 * Purpose: Builds the fixed Home tile grid: light, fans, colours, alerts, heaters.
 * Ownership: Creates cards under the Home screen; callbacks carry the ps_ui_ctx.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; tile state is copied at build time.
 * Related: ui/ps_home.c, ui/widgets.def, ui/screens_ids.h
 */
#include <stdint.h>
#include <stdio.h>

#include "m3e/m3e_icon_badge.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens_ids.h"

enum {
    PS_TILE_LIGHT = 0,
    PS_TILE_FANS,
    PS_TILE_COLORS,
    PS_TILE_ALERTS,
    PS_TILE_TOOLHEAD,
    PS_TILE_BED,
    PS_TILE_MOTORS,
    PS_TILE_COOLDOWN,
    PS_TILE_COUNT
};

typedef struct {
    ps_card_parts card;
    lv_obj_t *caption;
    lv_obj_t *value;
    lv_obj_t *sub;
} ps_tile;

static const char *const s_captions[PS_TILE_COUNT] = {"LIGHT",    "FANS", "COLORS",  "ALERTS",
                                                      "TOOLHEAD", "BED",  "CHAMBER", "COOLDOWN"};
static const char *const s_glyphs[PS_TILE_COUNT] = {
    LV_SYMBOL_EYE_OPEN, LV_SYMBOL_REFRESH, LV_SYMBOL_LIST,  LV_SYMBOL_BELL,
    LV_SYMBOL_TINT,     LV_SYMBOL_DRIVE,   LV_SYMBOL_POWER, LV_SYMBOL_MINUS,
};

static bool motors_tile(const ps_ui_model *m, int id) {
    return id == PS_TILE_MOTORS && m && (m->caps.flags & PS_CAP_CHAMBER) == 0u;
}

static uint32_t parse_rgb(const char *text) {
    unsigned value = 0;
    if (text == NULL)
        return 0;
    return sscanf(text[0] == '#' ? text + 1 : text, "%6x", &value) == 1 ? (uint32_t)value : 0;
}

static const ps_heater_state *heater_state(const ps_ui_model *m, int heat) {
    return heat == PS_HEATER_BED       ? &m->snap.bed
           : heat == PS_HEATER_CHAMBER ? &m->snap.chamber
                                       : &m->snap.hotend;
}

static const char *thermal_status(const ps_ui_model *m, const ps_heater_state *h) {
    if (m->link_state != PS_LINK_LIVE)
        return "Stale reading";
    if (h->target_c <= 0.0f)
        return h->current_c > 35.0f ? "Cooling" : "Heater off";
    float diff = h->current_c - h->target_c;
    if (diff < 0.0f)
        diff = -diff;
    if (diff <= 2.0f)
        return "Target reached";
    return h->current_c < h->target_c ? "Heating" : "Cooling";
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
    lv_obj_t *label = ps_ui_label(parent, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, font);
    ps_ui_fit(label);
    ps_ui_text_center(label);
    return label;
}

static ps_tile tile_create(lv_obj_t *parent, int id, const ps_ui_ctx *ctx) {
    ps_tile t = {0};
    const ps_ui_model *m = ctx->model;
    bool compact = m3e_tokens_compact();
    int32_t badge = compact ? m3e_scale_px(24) : m3e_scale_px(28);
    bool motors = motors_tile(m, id);
    const char *caption = motors ? "MOTORS" : s_captions[id];
    const char *glyph = motors ? LV_SYMBOL_POWER : s_glyphs[id];
    t.card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(t.card.card, 0);
    lv_obj_set_flex_grow(t.card.card, 1);
    lv_obj_set_height(t.card.card, LV_PCT(100));
    ps_ui_card_fill(&t.card);
    ps_ui_pad(t.card.card, compact ? 0 : m3e_scale_px(2), m3e_scale_px(2), 0);
    lv_obj_set_clickable(t.card.card, true);
    lv_obj_set_flex_align(t.card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(t.card.body, 0, m3e_scale_px(2), 0);
    if (id == PS_TILE_COLORS) {
        uint32_t rgb =
            m->color_count > 0
                ? parse_rgb(m->colors[m->active_color < m->color_count ? m->active_color : 0])
                : 0;
        (void)(rgb ? m3e_icon_badge_swatch(t.card.body, rgb, badge)
                   : m3e_icon_badge_glyph(t.card.body, LV_SYMBOL_LIST, badge));
    } else
        m3e_icon_badge_glyph(t.card.body, glyph, badge);
    t.caption = muted_label(t.card.body, caption, &lv_font_montserrat_10);
    t.value = ps_ui_label(t.card.body, "-", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(t.value, LV_PCT(100));
    ps_ui_text_font(t.value, compact ? &lv_font_montserrat_12 : &lv_font_montserrat_14);
    ps_ui_single_line(t.value);
    ps_ui_text_center(t.value);
    t.sub = muted_label(t.card.body, "", &lv_font_montserrat_10);
    bind_clickable_tree(t.card.card);
    return t;
}

static void cooldown_confirmed(void *unused) {
    (void)unused;
    ps_ui_intent_submit(ps_intent_cooldown());
}

static void tile_pressed(lv_event_t *e) {
    int id = (int)(intptr_t)lv_event_get_user_data(e);
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    const ps_ui_model *m = ctx->model;
    int heat = id == PS_TILE_BED ? PS_HEATER_BED : PS_HEATER_TOOLHEAD;

    switch (id) {
    case PS_TILE_LIGHT: {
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
    case PS_TILE_BED:
        ps_modal_temp(ps_ui_layer(), ctx, heat == PS_HEATER_BED ? "Bed" : "Toolhead",
                      (ps_heater_target)heat, (int)heater_state(m, heat)->target_c);
        break;
    case PS_TILE_MOTORS:
        if (motors_tile(m, id))
            (void)ps_ui_intent_submit(ps_intent_motors_off());
        else
            ps_modal_temp(ps_ui_layer(), ctx, "Chamber", PS_HEATER_CHAMBER,
                          (int)m->snap.chamber.target_c);
        break;
    case PS_TILE_COOLDOWN:
        m3e_confirm_dialog(ps_ui_layer(), "Cooldown", "Turns off all heaters.", "Cooldown",
                           "Keep heating", cooldown_confirmed, NULL);
        break;
    default:
        break;
    }
}

static void tile_fill(ps_tile t, int id, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    char buf[48];
    int heat = id == PS_TILE_BED ? PS_HEATER_BED : PS_HEATER_TOOLHEAD;
    const ps_heater_state *h;
    bool ready = id == PS_TILE_LIGHT    ? m->light_valid || m->snap.light_present || m->light_on
                 : id == PS_TILE_FANS   ? m->fan_count > 0 || (m->caps.flags & PS_CAP_FAN) != 0u
                 : id == PS_TILE_COLORS ? m->color_count > 0
                 : id == PS_TILE_BED    ? (m->caps.flags & PS_CAP_HEATER_BED) != 0u
                                        : true;

    switch (id) {
    case PS_TILE_LIGHT: {
        int pct = lv_subject_get_int(ps_subj_light_pct);
        snprintf(buf, sizeof(buf), "%d%%", m->light_on ? (pct > 0 ? pct : 50) : 0);
        lv_label_set_text(t.value, buf);
        lv_label_set_text(t.sub, m->light_on ? "On" : "Off");
        break;
    }
    case PS_TILE_FANS:
        if (!ready) {
            lv_label_set_text(t.value, "--");
            lv_label_set_text(t.sub, "Unavailable");
            break;
        }
        snprintf(buf, sizeof(buf), "P:%d%%", (int)m->fans[0]);
        lv_label_set_text(t.value, buf);
        if (m->fan_count > 1) {
            snprintf(buf, sizeof(buf), "Aux:%d%%", (int)m->fans[1]);
            lv_label_set_text(t.sub, buf);
        } else
            lv_label_set_text(t.sub, m->fans[0] ? "Running" : "All off");
        break;
    case PS_TILE_COLORS:
        if (!ready) {
            lv_label_set_text(t.value, "None");
            lv_label_set_text(t.sub, "No filament");
            break;
        }
        lv_label_set_text(t.value,
                          m->colors[m->active_color < m->color_count ? m->active_color : 0]);
        snprintf(buf, sizeof(buf), "%u loaded", (unsigned)m->color_count);
        lv_label_set_text(t.sub, buf);
        ps_ui_fit(t.value);
        ps_ui_text_center(t.value);
        break;
    case PS_TILE_ALERTS:
        if (m->alert_count) {
            snprintf(buf, sizeof(buf), "%d Active", (int)m->alert_count);
            lv_label_set_text(t.value, buf);
            m3e_style_apply_fg(t.value, M3E_ROLE_ERROR);
            lv_label_set_text(t.sub, m->alerts[0]);
        } else {
            m3e_style_apply_fg(t.value, M3E_ROLE_ON_SURFACE);
            lv_label_set_text(t.value, "OK");
            lv_label_set_text(t.sub, "No alerts");
        }
        ps_ui_fit(t.value);
        ps_ui_text_center(t.value);
        break;
    case PS_TILE_MOTORS:
        if (motors_tile(m, id)) {
            lv_label_set_text(t.value, "Off");
            lv_label_set_text(t.sub, "Tap: Disable");
            break;
        }
        heat = PS_HEATER_CHAMBER;
        /* fall through */
    default:
        h = heater_state(m, heat);
        snprintf(buf, sizeof(buf), "%d°", (int)h->current_c);
        lv_label_set_text(t.value, buf);
        lv_label_set_text(t.sub, thermal_status(m, h));
        break;
    case PS_TILE_COOLDOWN:
        lv_label_set_text(t.value, "0°");
        lv_label_set_text(t.sub, "All off");
        break;
    }

    if (!ready) {
        m3e_style_apply_fg(t.value, M3E_ROLE_OUTLINE);
        m3e_style_apply_fg(t.caption, M3E_ROLE_OUTLINE);
        m3e_style_apply_fg(t.sub, M3E_ROLE_OUTLINE);
    }
    lv_obj_add_event_cb(t.card.card, tile_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)id);
}

void ps_home_tiles(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = lv_display_get_horizontal_resolution(disp);
    int32_t disp_h = lv_display_get_vertical_resolution(disp);
    uint8_t cols = disp_h > disp_w ? 2 : 4;
    uint8_t rows = (PS_TILE_COUNT + cols - 1) / cols;

    lv_obj_t *grid = ps_ui_col(parent);
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_width(grid, 0);
    lv_obj_set_height(grid, LV_PCT(100));
    ps_ui_pad(grid, 0, m3e_scale_px(4), 0);

    uint8_t index = 0;
    for (uint8_t r = 0; r < rows; r++) {
        lv_obj_t *line = ps_ui_row(grid);
        lv_obj_set_width(line, LV_PCT(100));
        lv_obj_set_flex_grow(line, 1);
        ps_ui_pad(line, 0, 0, m3e_tokens_compact() ? m3e_scale_px(2) : m3e_scale_px(3));
        for (uint8_t c = 0; c < cols && index < PS_TILE_COUNT; c++, index++) {
            ps_tile t = tile_create(line, (int)index, ctx);
            tile_fill(t, (int)index, ctx);
        }
    }
}
