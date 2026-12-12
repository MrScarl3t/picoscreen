/*
 * Purpose: Builds the Home tile grid from layout.toml order and hw_guard results.
 * Ownership: Creates cards under the Home screen; reads layout read-only.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; click callbacks carry the ps_ui_ctx pointer.
 * Related: ui/ps_home.c, ui/widgets.def, layout/ps_layout.h
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

typedef struct ps_tile_style {
    int32_t width_pct;
    int32_t height_pct;
    int32_t height_px;
    int32_t pad;
} ps_tile_style;

typedef struct {
    ps_card_parts card;
    lv_obj_t *caption;
    lv_obj_t *value;
    lv_obj_t *sub;
} ps_tile;

static ps_tile tile_create(lv_obj_t *parent, const char *caption, const ps_tile_style *style) {
    ps_tile t = {0};
    t.card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(t.card.card, LV_PCT(style->width_pct));
    if (style->height_px > 0)
        lv_obj_set_height(t.card.card, style->height_px);
    else
        lv_obj_set_height(t.card.card, LV_PCT(style->height_pct));
    ps_ui_pad(t.card.card, style->pad, style->pad, style->pad);
    ps_ui_pad(t.card.body, 0, 1, 0);
    ps_ui_card_fill(&t.card);
    lv_obj_set_flex_align(t.card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    t.caption = ps_ui_caption(t.card.body, caption, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(t.caption);
    t.value = ps_ui_label(t.card.body, "", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    ps_ui_single_line(t.value);
    t.sub = NULL;
    return t;
}

static void bind_int(ps_tile t, lv_subject_t *subject, const char *fmt) {
    lv_label_bind_text(t.value, subject, fmt);
}

static void open_temp(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    ps_modal_temp(ps_ui_layer(), ctx, "Toolhead", (int)ctx->model->snap.hotend.target_c);
}

static void open_bed(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    ps_modal_temp(ps_ui_layer(), ctx, "Bed", (int)ctx->model->snap.bed.target_c);
}

static void open_light(lv_event_t *e) {
    ps_modal_light(ps_ui_layer(), lv_event_get_user_data(e));
}

static void open_fans(lv_event_t *e) {
    ps_modal_fans(ps_ui_layer(), lv_event_get_user_data(e));
}

static void open_alerts(lv_event_t *e) {
    ps_modal_alerts(ps_ui_layer(), lv_event_get_user_data(e));
}

static void open_colors(lv_event_t *e) {
    (void)e;
    ps_toast(ps_ui_layer(), "Loaded colour mapping is preview-only in M2");
}

static void cooldown_pressed(lv_event_t *e) {
    (void)e;
    ps_modal_confirm(ps_ui_layer(), "Turn off heaters?",
                     "Hotend and bed targets will be set to 0 C. Requires M4 intents.", "Cooldown");
}

static void pop_value(ps_tile t, const char *text) {
    lv_label_set_text(t.value, text);
}

static void tile_fill(ps_tile t, const char *id, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    if (strcmp(id, "light") == 0) {
        ps_ui_bind_bool_text(t.value, ps_subj_light, "ON", "OFF");
        lv_obj_add_event_cb(t.card.card, open_light, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "fans") == 0) {
        bind_int(t, ps_subj_fan0, "%d%%");
        lv_obj_add_event_cb(t.card.card, open_fans, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "colors") == 0) {
        pop_value(t, (m->color_count && m->active_color < m->color_count &&
                      m->active_color < PS_UI_COLORS_MAX)
                         ? m->colors[m->active_color]
                         : "PLA");
        lv_obj_add_event_cb(t.card.card, open_colors, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "alerts") == 0) {
        bind_int(t, ps_subj_alert_count, "%d active");
        lv_obj_add_event_cb(t.card.card, open_alerts, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "toolhead") == 0) {
        bind_int(t, ps_subj_hotend, "%d C");
        lv_obj_add_event_cb(t.card.card, open_temp, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "bed") == 0) {
        bind_int(t, ps_subj_bed, "%d C");
        lv_obj_add_event_cb(t.card.card, open_bed, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "chamber") == 0) {
        bind_int(t, ps_subj_chamber, "%d C");
    } else if (strcmp(id, "cooldown") == 0) {
        pop_value(t, "0 C");
        lv_obj_add_event_cb(t.card.card, cooldown_pressed, LV_EVENT_CLICKED, (void *)ctx);
    } else {
        pop_value(t, "-");
    }
}

static const char *tile_title(const char *id) {
    const char *title = id;
#define X(wid, wtitle, guard_expr, tier) \
    if (strcmp(id, #wid) == 0)           \
        title = wtitle;
#include "ui/widgets.def"
#undef X
    return title;
}

void ps_home_tiles(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_layout *layout = ctx->layout;
    bool compact = ps_breakpoint_compact(ctx->bp);
    bool wide = !(ctx->bp == PS_BP_PORTRAIT || ctx->bp == PS_BP_TINY);

    const ps_layout_tile *active[PS_LAYOUT_MAX_TILES];
    uint8_t count = 0;
    if (layout) {
        for (uint8_t i = 0; i < layout->count && count < PS_LAYOUT_MAX_TILES; i++) {
            const ps_layout_tile *tile = &layout->tiles[i];
            if (strcmp(tile->id, "quick") == 0 || strcmp(tile->id, "graph") == 0 ||
                strcmp(tile->id, "library") == 0)
                continue;
            if (ps_layout_tile_active(tile, &ctx->guard))
                active[count++] = tile;
        }
    }

    if (compact) {
        ps_tile_style style = {23, 0, 44, 2};
        for (uint8_t row = 0; row < 2; row++) {
            lv_obj_t *line = ps_ui_row(parent);
            lv_obj_set_width(line, LV_PCT(100));
            lv_obj_set_height(line, 44);
            ps_ui_pad(line, 0, 0, 6);
            for (uint8_t c = 0; c < 4; c++) {
                uint8_t idx = (uint8_t)(row * 4 + c);
                if (idx >= count)
                    break;
                ps_tile t = tile_create(line, tile_title(active[idx]->id), &style);
                tile_fill(t, active[idx]->id, ctx);
            }
        }
        return;
    }

    ps_tile_style style = {wide ? 23 : 47, wide ? 46 : 24, 0, wide ? 10 : 8};
    lv_obj_t *grid = lv_obj_create(parent);
    lv_obj_set_scrollable(grid, false);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, m3e_space(2), m3e_space(2));

    for (uint8_t i = 0; i < count; i++) {
        ps_tile t = tile_create(grid, tile_title(active[i]->id), &style);
        tile_fill(t, active[i]->id, ctx);
        (void)t;
    }
}
