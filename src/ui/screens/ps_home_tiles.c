/*
 * Purpose: Builds the Home tile grid from layout.toml order and hw_guard results.
 * Ownership: Creates cards under the Home screen; reads layout read-only.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; click callbacks carry the ps_ui_ctx pointer.
 * Related: ui/ps_home.c, ui/widgets.def, layout/ps_layout.h
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

typedef struct {
    ps_card_parts card;
    lv_obj_t *icon_box;
    lv_obj_t *glyph;
    lv_obj_t *caption;
    lv_obj_t *value;
    lv_obj_t *sub;
    bool narrow;
} ps_tile;

enum { PS_HEAT_TOOLHEAD = 0, PS_HEAT_BED, PS_HEAT_CHAMBER };

static const char *const s_heat_titles[] = {"Toolhead", "Bed", "Chamber"};

static int heater_index(const char *id) {
    return strcmp(id, "toolhead") == 0  ? PS_HEAT_TOOLHEAD
           : strcmp(id, "bed") == 0     ? PS_HEAT_BED
           : strcmp(id, "chamber") == 0 ? PS_HEAT_CHAMBER
                                        : -1;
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
    if (pct <= 0)
        pct = 50;
    (void)ps_ui_intent_submit(ps_intent_light(0, ctx->model->light_on ? 0 : (uint8_t)pct));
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
    /* Fifth screens.def entry (balanced); no id lookup helper exists. */
    if (ps_ui_screen_count() > 4)
        ps_ui_show_screen(4);
    else
        ps_toast(ps_ui_layer(), "Spool management unavailable");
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
typedef struct {
    const char *id;
    const char *caption;
    const char *glyph;
} ps_tile_look;

static const ps_tile_look s_looks[] = {
    {"colors", "LOADED", LV_SYMBOL_LIST},    {"bed", "HEATED BED", LV_SYMBOL_DOWN},
    {"chamber", "CHAMBER", LV_SYMBOL_DRIVE}, {"cooldown", "COOLDOWN", LV_SYMBOL_POWER},
    {"fans", "FANS", LV_SYMBOL_REFRESH},     {"light", "LIGHT", LV_SYMBOL_EYE_OPEN},
    {"alerts", "ALERTS", LV_SYMBOL_BELL},    {"toolhead", "TOOLHEAD", LV_SYMBOL_UP},
};

static const ps_tile_look *tile_look(const char *id) {
    for (size_t i = 0; i < sizeof(s_looks) / sizeof(s_looks[0]); i++)
        if (strcmp(id, s_looks[i].id) == 0)
            return &s_looks[i];
    return NULL;
}

static ps_tile tile_create(lv_obj_t *parent, const char *id, bool narrow, bool portrait) {
    const ps_tile_look *look = tile_look(id);
    ps_tile t = {0};
    const char *glyph = look ? look->glyph : LV_SYMBOL_LIST;
    const char *caption = look ? look->caption : id;
    t.narrow = narrow;
    t.card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(t.card.card, 0);
    lv_obj_set_flex_grow(t.card.card, 1);
    lv_obj_set_height(t.card.card, LV_PCT(100));
    ps_ui_card_fill(&t.card);
    ps_ui_pad(t.card.card, 2, narrow ? 1 : 0, 0);
    lv_obj_set_flex_align(t.card.body, LV_FLEX_ALIGN_CENTER,
                          (narrow || portrait) ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_flex_flow(t.card.body,
                         (narrow || portrait) ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);

    lv_display_t *disp = lv_display_get_default();
    bool big = lv_display_get_horizontal_resolution(disp) >= 720;
    t.icon_box = lv_obj_create(t.card.body);
    lv_obj_set_size(t.icon_box, narrow ? 20 : (big ? 24 : 22), narrow ? 20 : (big ? 24 : 22));
    lv_obj_set_scrollable(t.icon_box, false);
    lv_obj_set_flex_flow(t.icon_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(t.icon_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(t.icon_box, 0, 0, 0);
    if (strcmp(id, "colors") != 0) {
        m3e_style_apply_bg(t.icon_box, M3E_ROLE_SURFACE_CONTAINER_HIGH);
        m3e_style_apply_outline(t.icon_box, M3E_ROLE_OUTLINE_VARIANT);
        m3e_style_apply_shape(t.icon_box, M3E_SHAPE_SM);
    }

    lv_obj_t *text = ps_ui_col(t.card.body);
    lv_obj_set_flex_grow(text, 1);
    lv_obj_set_width(text, (narrow || portrait) ? 0 : LV_PCT(100));
    lv_obj_set_flex_align(text, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    if (strcmp(id, "colors") == 0) {
        ps_ui_dot(t.icon_box, M3E_ROLE_TERTIARY, narrow ? 20 : (big ? 24 : 22));
    } else {
        t.glyph = m3e_label_create(t.icon_box, glyph, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_text_font(t.glyph, narrow ? &lv_font_montserrat_10 : &lv_font_montserrat_14);
    }

    t.caption = ps_ui_label(text, caption, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(t.caption, LV_PCT(100));
    ps_ui_text_font(t.caption, &lv_font_montserrat_10);
    ps_ui_fit(t.caption);
    if (!narrow)
        ps_ui_text_center(t.caption);
    t.value = ps_ui_label(text, "-", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(t.value, LV_PCT(100));
    ps_ui_text_font(t.value, &lv_font_montserrat_12);
    ps_ui_single_line(t.value);
    if (!narrow)
        ps_ui_text_center(t.value);
    t.sub = ps_ui_label(text, "", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(t.sub, LV_PCT(100));
    ps_ui_text_font(t.sub, &lv_font_montserrat_10);
    if (narrow)
        lv_obj_set_hidden(t.sub, true);
    else {
        ps_ui_fit(t.sub);
        ps_ui_text_center(t.sub);
    }
    return t;
}

static void tile_fill(ps_tile t, const char *id, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    char buf[48];
    if (strcmp(id, "light") == 0) {
        int pct = lv_subject_get_int(ps_subj_light_pct);
        if (pct <= 0)
            pct = 50;
        snprintf(buf, sizeof(buf), "%d%%", m->light_on ? pct : 0);
        lv_label_set_text(t.value, buf);
        lv_label_set_text(t.sub, m->light_on ? "Tap: Off" : "Tap: On");
        lv_obj_add_event_cb(t.card.body, light_pressed, LV_EVENT_CLICKED, (void *)ctx);
        lv_obj_add_event_cb(t.card.body, light_hold, LV_EVENT_LONG_PRESSED, (void *)ctx);
    } else if (strcmp(id, "fans") == 0) {
        if (m->fan_count == 0)
            lv_label_set_text(t.value, "--");
        else {
            snprintf(buf, sizeof(buf), "P:%d%%", (int)m->fans[0]);
            lv_label_set_text(t.value, buf);
        }
        if (m->fan_count > 1) {
            snprintf(buf, sizeof(buf), "Aux:%d%%", (int)m->fans[1]);
            lv_label_set_text(t.sub, buf);
        } else {
            lv_obj_set_hidden(t.sub, true);
        }
        lv_obj_add_event_cb(t.card.body, fans_pressed, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "colors") == 0) {
        const char *mat = m->color_count > 0 ? m->colors[m->active_color] : "PLA";
        lv_label_set_text(t.value, mat);
        lv_obj_set_hidden(t.caption, t.narrow);
        lv_label_set_text(t.sub, "T0 active");
        lv_obj_add_event_cb(t.card.body, colors_pressed, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "alerts") == 0) {
        if (m->alert_count) {
            snprintf(buf, sizeof(buf), "%d Active", (int)m->alert_count);
            m3e_style_apply_fg(t.value, M3E_ROLE_ERROR);
            m3e_style_apply_bg(t.icon_box, M3E_ROLE_PRIMARY_CONTAINER);
            if (t.glyph)
                m3e_style_apply_fg(t.glyph, M3E_ROLE_ON_PRIMARY_CONTAINER);
        } else {
            snprintf(buf, sizeof(buf), "OK");
        }
        lv_label_set_text(t.value, buf);
        ps_ui_fit(t.value);
        lv_label_set_text(t.sub, m->alert_count ? m->alerts[0] : "No alerts");
        lv_obj_add_event_cb(t.card.body, alerts_pressed, LV_EVENT_CLICKED, (void *)ctx);
    } else if (heater_index(id) >= 0) {
        int heat = heater_index(id);
        const ps_heater_state *h = heater_state(m, heat);
        snprintf(buf, sizeof(buf), "%d°", (int)h->current_c);
        lv_label_set_text(t.value, buf);
        snprintf(buf, sizeof(buf), "Tgt %d°", (int)h->target_c);
        lv_label_set_text(t.sub, buf);
        if (heater_enabled(m, heat))
            lv_obj_add_event_cb(t.card.body, heater_pressed, LV_EVENT_CLICKED,
                                (void *)(intptr_t)heat);
    } else if (strcmp(id, "cooldown") == 0) {
        lv_label_set_text(t.value, "0°C");
        lv_label_set_text(t.sub, "All off");
        lv_obj_add_event_cb(t.card.body, cooldown_pressed, LV_EVENT_CLICKED, (void *)ctx);
    } else {
        lv_label_set_text(t.value, "-");
    }
}

void ps_home_tiles(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = lv_display_get_horizontal_resolution(disp);
    int32_t disp_h = lv_display_get_vertical_resolution(disp);
    bool narrow = disp_w <= 480 && disp_h <= 320;

    const ps_layout_tile *active[PS_LAYOUT_MAX_TILES];
    uint8_t count = 0;
    if (ctx->layout) {
        for (uint8_t i = 0; i < ctx->layout->count && count < PS_LAYOUT_MAX_TILES; i++) {
            const ps_layout_tile *tile = &ctx->layout->tiles[i];
            if (strcmp(tile->id, "quick") == 0 || strcmp(tile->id, "graph") == 0 ||
                strcmp(tile->id, "library") == 0)
                continue;
            if (ps_layout_tile_active(tile, &ctx->guard))
                active[count++] = tile;
        }
    }

    bool portrait = disp_h > disp_w;
    uint8_t cols = (narrow || portrait) ? 2 : 4;
    uint8_t rows = (uint8_t)((count + cols - 1) / cols);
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
        for (uint8_t c = 0; c < cols; c++, index++) {
            if (index < count) {
                ps_tile t = tile_create(line, active[index]->id, narrow, portrait);
                tile_fill(t, active[index]->id, ctx);
            } else {
                lv_obj_t *spacer = ps_ui_col(line);
                lv_obj_set_width(spacer, 0);
                lv_obj_set_height(spacer, LV_PCT(100));
                lv_obj_set_flex_grow(spacer, 1);
                ps_ui_transparent(spacer);
            }
        }
    }
}
