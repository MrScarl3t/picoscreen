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
#include "ui/ps_ui_intent.h"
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
    lv_obj_t *icon;
    lv_obj_t *caption;
    lv_obj_t *value;
    lv_obj_t *sub;
    bool compact;
    bool roomy;
} ps_tile;

static ps_tile tile_create(lv_obj_t *parent, const char *caption, const ps_tile_style *style,
                           bool compact, bool roomy) {
    ps_tile t = {0};
    t.card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    if (style->width_pct == 0) {
        lv_obj_set_width(t.card.card, 0);
        lv_obj_set_flex_grow(t.card.card, 1);
    } else {
        lv_obj_set_width(t.card.card, LV_PCT(style->width_pct));
    }
    if (style->height_px > 0)
        lv_obj_set_height(t.card.card, style->height_px);
    else
        lv_obj_set_height(t.card.card, LV_PCT(style->height_pct));
    ps_ui_pad(t.card.card, style->pad, style->pad, style->pad);
    ps_ui_pad(t.card.body, 0, 1, 0);
    ps_ui_card_fill(&t.card);
    lv_obj_set_flex_align(t.card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    t.compact = compact;
    t.roomy = roomy;
    t.icon = m3e_label_create(t.card.body, "", M3E_TEXT_LABEL, M3E_ROLE_PRIMARY);
    t.caption = ps_ui_caption(t.card.body, caption, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(t.caption);
    t.value = ps_ui_label(t.card.body, "", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    ps_ui_single_line(t.value);
    t.sub = ps_ui_caption(t.card.body, "", M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(t.sub);
    if (!roomy || compact)
        lv_obj_set_hidden(t.sub, true);
    /* 4 narrow columns at 532 px cannot hold a caption line; keep icon + value. */
    if (compact) {
        lv_obj_set_hidden(t.caption, true);
        lv_obj_set_hidden(t.icon, true);
    }
    return t;
}

static void set_icon(ps_tile t, const char *symbol) {
    lv_label_set_text(t.icon, symbol);
}

static void set_sub(ps_tile t, const char *text) {
    lv_label_set_text(t.sub, text);
}

static void bind_int(ps_tile t, lv_subject_t *subject, const char *fmt) {
    lv_label_bind_text(t.value, subject, fmt);
}

static void bind_sub(ps_tile t, lv_subject_t *subject, const char *fmt) {
    if (t.roomy)
        lv_label_bind_text(t.sub, subject, fmt);
}

static void open_temp(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    ps_modal_temp(ps_ui_layer(), ctx, "Toolhead", (int)ctx->model->snap.hotend.target_c);
}

static void open_bed(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    ps_modal_temp(ps_ui_layer(), ctx, "Bed", (int)ctx->model->snap.bed.target_c);
}

static void open_chamber(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    ps_modal_temp(ps_ui_layer(), ctx, "Chamber", (int)ctx->model->snap.chamber.target_c);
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
    (void)ps_ui_intent_submit(ps_intent_cooldown());
}

static void pop_value(ps_tile t, const char *text) {
    lv_label_set_text(t.value, text);
}

static void tile_fill(ps_tile t, const char *id, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    if (strcmp(id, "light") == 0) {
        set_icon(t, LV_SYMBOL_EYE_OPEN);
        ps_ui_bind_bool_text(t.value, ps_subj_light, "ON", "OFF");
        set_sub(t, "Toggle");
        lv_obj_add_event_cb(t.card.card, open_light, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "fans") == 0) {
        set_icon(t, LV_SYMBOL_REFRESH);
        bind_int(t, ps_subj_fan0, "%d%%");
        set_sub(t, "Cooling");
        lv_obj_add_event_cb(t.card.card, open_fans, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "colors") == 0) {
        m3e_role_t role = M3E_ROLE_PRIMARY;
        if (m->active_color == 1)
            role = M3E_ROLE_TERTIARY;
        else if (m->active_color == 2)
            role = M3E_ROLE_ERROR;
        else if (m->active_color == 3)
            role = M3E_ROLE_SUCCESS;
        lv_obj_set_hidden(t.icon, true);
        lv_obj_t *dot = ps_ui_dot(t.card.body, role, 14);
        lv_obj_move_to_index(dot, 0);
        pop_value(t, (m->color_count && m->active_color < m->color_count &&
                      m->active_color < PS_UI_COLORS_MAX)
                         ? m->colors[m->active_color]
                         : "PLA");
        set_sub(t, "T0 active");
        lv_obj_add_event_cb(t.card.card, open_colors, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "alerts") == 0) {
        set_icon(t, LV_SYMBOL_WARNING);
        bind_int(t, ps_subj_alert_count, "%d");
        set_sub(t, m->alert_count ? "Active" : "Clear");
        lv_obj_add_event_cb(t.card.card, open_alerts, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "toolhead") == 0) {
        set_icon(t, LV_SYMBOL_UP);
        bind_int(t, ps_subj_hotend, "%d C");
        bind_sub(t, ps_subj_hotend_tgt, "Tgt %d");
        lv_obj_add_event_cb(t.card.card, open_temp, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "bed") == 0) {
        set_icon(t, LV_SYMBOL_DOWN);
        bind_int(t, ps_subj_bed, "%d C");
        bind_sub(t, ps_subj_bed_tgt, "Tgt %d");
        lv_obj_add_event_cb(t.card.card, open_bed, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "chamber") == 0) {
        set_icon(t, LV_SYMBOL_DRIVE);
        bind_int(t, ps_subj_chamber, "%d C");
        bind_sub(t, ps_subj_chamber_tgt, "Tgt %d");
        if (m->caps.flags & PS_CAP_CHAMBER)
            lv_obj_add_event_cb(t.card.card, open_chamber, LV_EVENT_CLICKED, (void *)ctx);
    } else if (strcmp(id, "cooldown") == 0) {
        set_icon(t, LV_SYMBOL_POWER);
        pop_value(t, "0 C");
        set_sub(t, "Off");
        lv_obj_add_event_cb(t.card.card, cooldown_pressed, LV_EVENT_CLICKED, (void *)ctx);
    } else {
        set_icon(t, LV_SYMBOL_LIST);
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

    bool roomy = wide;
    uint8_t cols = wide ? 4 : 2;
    uint8_t rows = (uint8_t)((count + cols - 1) / cols);
    uint8_t max_rows = compact ? 2 : (uint8_t)(wide ? 2 : 4);
    if (rows > max_rows)
        rows = max_rows;

    lv_obj_t *grid = ps_ui_col(parent);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    ps_ui_pad(grid, 0, compact ? 6 : m3e_space(2), 0);

    ps_tile_style style = {0, 100, 0, compact ? 2 : (wide ? 10 : 8)};
    uint8_t index = 0;
    for (uint8_t r = 0; r < rows; r++) {
        lv_obj_t *line = ps_ui_row(grid);
        lv_obj_set_width(line, LV_PCT(100));
        if (compact)
            lv_obj_set_height(line, 44);
        else
            lv_obj_set_height(line, wide ? LV_PCT(50) : LV_PCT(24));
        ps_ui_pad(line, 0, 0, m3e_space(2));
        for (uint8_t c = 0; c < cols && index < count; c++, index++) {
            ps_tile t = tile_create(line, tile_title(active[index]->id), &style, compact, roomy);
            tile_fill(t, active[index]->id, ctx);
        }
    }
}
