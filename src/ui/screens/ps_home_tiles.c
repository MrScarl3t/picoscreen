/*
 * Purpose: Builds the fixed Home tile grid: light, fans, colours, alerts, heaters.
 * Ownership: Creates cards under the Home screen; callbacks carry the ps_ui_ctx.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; tile state is copied at build time.
 * Related: ui/ps_home.c, ui/widgets.def, ui/screens_ids.h
 */
#include <stdio.h>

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
    PS_TILE_CHAMBER,
    PS_TILE_COOLDOWN,
    PS_TILE_COUNT
};

enum { PS_HEAT_TOOLHEAD = 0, PS_HEAT_BED, PS_HEAT_CHAMBER };

static const char *const s_heat_titles[] = {"Toolhead", "Bed", "Chamber"};

static const char *const s_captions[PS_TILE_COUNT] = {"LIGHT",    "FANS", "COLORS",  "ALERTS",
                                                      "TOOLHEAD", "BED",  "CHAMBER", "COOLDOWN"};

static const char *const s_glyphs[PS_TILE_COUNT] = {
    LV_SYMBOL_EYE_OPEN, LV_SYMBOL_REFRESH, LV_SYMBOL_LIST,  LV_SYMBOL_BELL,
    LV_SYMBOL_UP,       LV_SYMBOL_DOWN,    LV_SYMBOL_DRIVE, LV_SYMBOL_POWER,
};

typedef struct {
    ps_card_parts card;
    lv_obj_t *glyph;
    lv_obj_t *caption;
    lv_obj_t *value;
    lv_obj_t *sub;
    bool inline_text;
} ps_tile;

/* Chamber becomes a motors-off tile when the printer has no chamber sensor. */
static bool motors_tile(const ps_ui_model *m, int id) {
    return id == PS_TILE_CHAMBER && (m->caps.flags & PS_CAP_CHAMBER) == 0u;
}

static const ps_heater_state *heater_state(const ps_ui_model *m, int heat) {
    return heat == PS_HEAT_BED       ? &m->snap.bed
           : heat == PS_HEAT_CHAMBER ? &m->snap.chamber
                                     : &m->snap.hotend;
}

/* Bed and chamber are only tunable with their capability; toolhead always is. */
static bool heater_enabled(const ps_ui_model *m, int heat) {
    if (heat == PS_HEAT_TOOLHEAD)
        return true;
    return (m->caps.flags & (heat == PS_HEAT_BED ? PS_CAP_HEATER_BED : PS_CAP_CHAMBER)) != 0u;
}

/* Registered with the heater index as user data; the ctx comes from the shell. */
static void heater_pressed(lv_event_t *e) {
    int heat = (int)(intptr_t)lv_event_get_user_data(e);
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    ps_modal_temp(ps_ui_layer(), ctx, s_heat_titles[heat], (ps_heater_target)heat,
                  (int)heater_state(ctx->model, heat)->target_c);
}

static void light_pressed(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    int pct = lv_subject_get_int(ps_subj_light_pct);
    (void)ps_ui_intent_submit(
        ps_intent_light(0, ctx->model->light_on ? 0 : (uint8_t)(pct > 0 ? pct : 50)));
}
static void light_hold(lv_event_t *e) {
    ps_modal_light(ps_ui_layer(), lv_event_get_user_data(e));
}
static void fans_pressed(lv_event_t *e) {
    ps_modal_fans(ps_ui_layer(), lv_event_get_user_data(e));
}
static void alerts_pressed(lv_event_t *e) {
    ps_modal_alerts(ps_ui_layer(), lv_event_get_user_data(e));
}
static void colors_pressed(lv_event_t *e) {
    (void)e;
#if PS_TIER_ID >= 3
    ps_ui_show_screen(PS_SCREEN_ID_spools);
#else
    ps_ui_show_screen(PS_SCREEN_ID_print);
#endif
}
static void motors_off_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_motors_off());
}
static void cooldown_confirmed(void *unused) {
    (void)unused;
    ps_ui_intent_submit(ps_intent_cooldown());
}
static void cooldown_pressed(lv_event_t *e) {
    (void)e;
    m3e_confirm_dialog(ps_ui_layer(), "Cooldown", "Turns off all heaters.", "Cooldown",
                       "Keep heating", cooldown_confirmed, NULL);
}

static void add_color_dots(lv_obj_t *box, const ps_ui_model *m, int32_t size) {
    static const m3e_role_t roles[4] = {M3E_ROLE_TERTIARY, M3E_ROLE_PRIMARY, M3E_ROLE_SECONDARY,
                                        M3E_ROLE_ERROR};
    uint8_t dots = m->color_count > 4 ? 4 : m->color_count;
    for (uint8_t i = 0; i < dots; i++)
        ps_ui_dot(box, roles[i], size);
}

static ps_tile tile_create(lv_obj_t *parent, int id, const ps_ui_ctx *ctx) {
    ps_tile t = {0};
    const ps_ui_model *m = ctx->model;
    bool motors = motors_tile(m, id);
    const char *caption = motors ? "MOTORS OFF" : s_captions[id];
    const char *glyph = motors ? LV_SYMBOL_POWER : s_glyphs[id];

    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = lv_display_get_horizontal_resolution(disp);
    int32_t disp_h = lv_display_get_vertical_resolution(disp);
    bool narrow = disp_w <= 480 && disp_h <= 320;
    t.inline_text = narrow || disp_h > disp_w;
    int32_t icon = narrow ? 28 : (disp_w >= 720 ? 36 : 30);

    t.card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(t.card.card, 0);
    lv_obj_set_flex_grow(t.card.card, 1);
    lv_obj_set_height(t.card.card, LV_PCT(100));
    ps_ui_card_fill(&t.card);
    ps_ui_pad(t.card.card, 2, t.inline_text ? 1 : 0, 0);
    lv_obj_set_flex_align(t.card.body, LV_FLEX_ALIGN_CENTER,
                          t.inline_text ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_flex_flow(t.card.body, t.inline_text ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);

    lv_obj_t *box = lv_obj_create(t.card.body);
    lv_obj_set_size(box, icon, icon);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, 0, 1);
    m3e_style_apply_bg(box, M3E_ROLE_PRIMARY_CONTAINER);
    m3e_style_apply_shape(box, M3E_SHAPE_SM);

    if (id == PS_TILE_COLORS)
        add_color_dots(box, m, narrow ? 6 : 7);
    else {
        t.glyph = m3e_label_create(box, glyph, M3E_TEXT_LABEL, M3E_ROLE_ON_PRIMARY_CONTAINER);
        ps_ui_text_font(t.glyph, narrow ? &lv_font_montserrat_12 : &lv_font_montserrat_16);
    }

    lv_obj_t *text = ps_ui_col(t.card.body);
    lv_obj_set_flex_grow(text, 1);
    lv_obj_set_width(text, t.inline_text ? 0 : LV_PCT(100));
    lv_obj_set_flex_align(text, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    t.caption = ps_ui_label(text, caption, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(t.caption, LV_PCT(100));
    ps_ui_text_font(t.caption, &lv_font_montserrat_10);
    ps_ui_fit(t.caption);
    ps_ui_text_center(t.caption);
    t.value = ps_ui_label(text, "-", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(t.value, LV_PCT(100));
    ps_ui_text_font(t.value, &lv_font_montserrat_12);
    ps_ui_single_line(t.value);
    ps_ui_text_center(t.value);
    t.sub = ps_ui_label(text, "", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(t.sub, LV_PCT(100));
    ps_ui_text_font(t.sub, &lv_font_montserrat_10);
    if (t.inline_text)
        lv_obj_set_hidden(t.sub, true);
    else {
        ps_ui_fit(t.sub);
        ps_ui_text_center(t.sub);
    }
    return t;
}

static void tile_dim(ps_tile t) {
    m3e_style_apply_fg(t.value, M3E_ROLE_OUTLINE);
    m3e_style_apply_fg(t.caption, M3E_ROLE_OUTLINE);
    m3e_style_apply_fg(t.sub, M3E_ROLE_OUTLINE);
    if (t.glyph)
        m3e_style_apply_fg(t.glyph, M3E_ROLE_OUTLINE);
    lv_obj_add_state(t.card.card, LV_STATE_DISABLED);
}

static bool fill_heater(ps_tile t, const ps_ui_model *m, int heat) {
    char buf[48];
    const ps_heater_state *h = heater_state(m, heat);
    bool ready = heater_enabled(m, heat);
    snprintf(buf, sizeof(buf), "%d°", (int)h->current_c);
    lv_label_set_text(t.value, buf);
    snprintf(buf, sizeof(buf), "Tgt %d°", (int)h->target_c);
    lv_label_set_text(t.sub, buf);
    if (ready)
        lv_obj_add_event_cb(t.card.body, heater_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)heat);
    return ready;
}

static void tile_fill(ps_tile t, int id, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    char buf[48];
    bool ready = true;

    switch (id) {
    case PS_TILE_LIGHT: {
        ready = m->light_valid || m->snap.light_present || m->light_on;
        if (!ready)
            break;
        int pct = lv_subject_get_int(ps_subj_light_pct);
        snprintf(buf, sizeof(buf), "%d%%", m->light_on ? (pct > 0 ? pct : 50) : 0);
        lv_label_set_text(t.value, buf);
        lv_label_set_text(t.sub, m->light_on ? "Tap: Off" : "Tap: On");
        lv_obj_add_event_cb(t.card.body, light_pressed, LV_EVENT_CLICKED, (void *)ctx);
        lv_obj_add_event_cb(t.card.body, light_hold, LV_EVENT_LONG_PRESSED, (void *)ctx);
        break;
    }
    case PS_TILE_FANS:
        ready = m->fan_count > 0 || (m->caps.flags & PS_CAP_FAN) != 0u;
        if (!ready) {
            lv_label_set_text(t.value, "--");
            break;
        }
        snprintf(buf, sizeof(buf), "P:%d%%", (int)m->fans[0]);
        lv_label_set_text(t.value, buf);
        if (m->fan_count > 1) {
            snprintf(buf, sizeof(buf), "Aux:%d%%", (int)m->fans[1]);
            lv_label_set_text(t.sub, buf);
        } else
            lv_obj_set_hidden(t.sub, true);
        lv_obj_add_event_cb(t.card.body, fans_pressed, LV_EVENT_CLICKED, (void *)ctx);
        break;
    case PS_TILE_COLORS:
        ready = m->color_count > 0;
        lv_label_set_text(t.value,
                          ready ? m->colors[m->active_color < m->color_count ? m->active_color : 0]
                                : "None");
        if (ready) {
            snprintf(buf, sizeof(buf), "T%u loaded", (unsigned)m->color_count);
            lv_label_set_text(t.sub, buf);
            lv_obj_add_event_cb(t.card.body, colors_pressed, LV_EVENT_CLICKED, (void *)ctx);
        }
        break;
    case PS_TILE_ALERTS:
        if (m->alert_count) {
            snprintf(buf, sizeof(buf), "%d Active", (int)m->alert_count);
            m3e_style_apply_fg(t.value, M3E_ROLE_ERROR);
            lv_label_set_text(t.sub, m->alerts[0]);
        } else {
            lv_label_set_text(t.value, "OK");
            lv_label_set_text(t.sub, "No alerts");
        }
        ps_ui_fit(t.value);
        lv_obj_add_event_cb(t.card.body, alerts_pressed, LV_EVENT_CLICKED, (void *)ctx);
        break;
    case PS_TILE_COOLDOWN:
        lv_label_set_text(t.value, "0°C");
        lv_label_set_text(t.sub, "All off");
        lv_obj_add_event_cb(t.card.body, cooldown_pressed, LV_EVENT_CLICKED, (void *)ctx);
        break;
    case PS_TILE_CHAMBER:
        if (motors_tile(m, id)) {
            lv_label_set_text(t.value, "Off");
            lv_label_set_text(t.sub, "Tap: Disable");
            lv_obj_add_event_cb(t.card.body, motors_off_pressed, LV_EVENT_CLICKED, NULL);
            break;
        }
        ready = fill_heater(t, m, PS_HEAT_CHAMBER);
        break;
    case PS_TILE_TOOLHEAD:
        ready = fill_heater(t, m, PS_HEAT_TOOLHEAD);
        break;
    case PS_TILE_BED:
        ready = fill_heater(t, m, PS_HEAT_BED);
        break;
    default:
        ready = fill_heater(t, m, PS_HEAT_TOOLHEAD);
        break;
    }

    if (!ready)
        tile_dim(t);
}

void ps_home_tiles(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = lv_display_get_horizontal_resolution(disp);
    int32_t disp_h = lv_display_get_vertical_resolution(disp);
    bool portrait = disp_h > disp_w;
    uint8_t cols = portrait ? 2 : 4;
    uint8_t rows = (PS_TILE_COUNT + cols - 1) / cols;

    lv_obj_t *grid = ps_ui_col(parent);
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_width(grid, 0);
    lv_obj_set_height(grid, LV_PCT(100));
    ps_ui_pad(grid, 0, 4, 0);

    uint8_t index = 0;
    for (uint8_t r = 0; r < rows; r++) {
        lv_obj_t *line = ps_ui_row(grid);
        lv_obj_set_width(line, LV_PCT(100));
        lv_obj_set_flex_grow(line, 1);
        ps_ui_pad(line, 0, 0, 4);
        for (uint8_t c = 0; c < cols && index < PS_TILE_COUNT; c++, index++) {
            ps_tile t = tile_create(line, (int)index, ctx);
            tile_fill(t, (int)index, ctx);
        }
    }
}
