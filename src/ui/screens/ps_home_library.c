/*
 * Purpose: Home library card: preview, filename, queue meta, and print actions.
 * Ownership: Creates children under the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; the thumbnail comes from the shared cache.
 * Related: ui/screens/ps_home.c, ui/ps_ui_thumb, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_home_library.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/screens_ids.h"
#include "ui/widgets/ps_ui_widgets.h"

static const ps_ui_file *job_file(const ps_ui_model *m) {
    if (m->snap.filename[0] == '\0')
        return NULL;
    for (uint8_t i = 0; i < m->file_count; i++)
        if (strcmp(m->files[i].name, m->snap.filename) == 0)
            return &m->files[i];
    return NULL;
}

static const char *job_name(const ps_ui_model *m) {
    return m->snap.filename;
}

static const char *thumb_key(const ps_ui_model *m) {
    const ps_ui_file *file;
    if (m->current_thumbnail[0] != '\0')
        return m->current_thumbnail;
    file = job_file(m);
    return file ? file->thumbnail : "";
}

static bool reprint_available(const ps_ui_model *m) {
    return ps_ui_history_available(m) && m->history_count > 0 && m->history[0].name[0] != '\0';
}

static const lv_font_t *pick_font(const lv_font_t *compact, const lv_font_t *regular) {
    return ps_ui_m3_tokens_compact() ? compact : regular;
}

static bool smart_name(const ps_ui_model *m, char *out, size_t cap) {
    ps_print_smart_title(job_name(m), out, cap);
    if (out[0] != '\0')
        return true;
    snprintf(out, cap, "No file selected");
    return false;
}

/* One muted line with the available job time, weight, and material. */
static void meta_text(char *out, size_t cap, const ps_ui_model *m) {
    const ps_ui_file *file = job_file(m);
    float grams = 0.0f;
    unsigned minutes = 0;
    if (m->current_meta_valid && m->current_estimated_s > 0)
        minutes = m->current_estimated_s / 60u;
    else if (file)
        minutes = file->minutes;
    if (m->current_meta_valid && m->current_filament_g > 0.0f)
        grams = m->current_filament_g;
    else if (file)
        grams = file->grams;
    out[0] = '\0';
    if (minutes > 0)
        snprintf(out, cap, "%uh %02um", minutes / 60u, minutes % 60u);
    if (grams > 0.0f) {
        size_t len = strlen(out);
        snprintf(out + len, cap - len, "%s%.1fg", len ? " " LV_SYMBOL_BULLET " " : "",
                 (double)grams);
    }
    if (file && file->filament_type[0] != '\0') {
        size_t len = strlen(out);
        snprintf(out + len, cap - len, "%s%s", len ? " " LV_SYMBOL_BULLET " " : "",
                 file->filament_type);
    }
}

static lv_obj_t *line_label(lv_obj_t *parent, const char *text, ps_ui_m3_role_t role,
                            const lv_font_t *font) {
    lv_obj_t *label = ps_ui_label(parent, text, PS_UI_M3_TEXT_LABEL, role);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, font);
    ps_ui_fit(label);
    ps_ui_text_center(label);
    return label;
}

static void passthrough(lv_obj_t *parent) {
    uint32_t count = lv_obj_get_child_count(parent);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
        lv_obj_set_clickable(child, false);
        lv_obj_set_event_bubble(child, true);
        passthrough(child);
    }
}

static void name_meta(lv_obj_t *parent, const ps_ui_model *m) {
    char title[64];
    char meta[80] = "";
    bool has_name = smart_name(m, title, sizeof(title));
    (void)line_label(parent, title,
                     has_name ? PS_UI_M3_ROLE_ON_SURFACE : PS_UI_M3_ROLE_ON_SURFACE_VARIANT,
                     pick_font(ps_ui_m3_font_base(12), ps_ui_m3_font_base(14)));
    if (has_name)
        meta_text(meta, sizeof(meta), m);
    if (meta[0])
        (void)line_label(parent, meta, PS_UI_M3_ROLE_ON_SURFACE_VARIANT, ps_ui_m3_font_base(10));
}

static void caption_pill(lv_obj_t *parent, const ps_ui_model *m) {
    char title[64];
    char meta[80] = "";
    lv_obj_t *pill = ps_ui_m3_overlay_pill_create(parent);
    if (!pill)
        return;
    if (smart_name(m, title, sizeof(title)))
        meta_text(meta, sizeof(meta), m);
    lv_obj_set_floating(pill, true);
    lv_obj_set_width(pill, LV_PCT(92));
    lv_obj_align(pill, LV_ALIGN_BOTTOM_MID, 0, -ps_ui_m3_scale_px(1));
    (void)line_label(pill, title, PS_UI_M3_ROLE_ON_SURFACE,
                     pick_font(ps_ui_m3_font_base(12), ps_ui_m3_font_base(14)));
    if (meta[0])
        (void)line_label(pill, meta, PS_UI_M3_ROLE_ON_SURFACE_VARIANT, ps_ui_m3_font_base(10));
    passthrough(pill);
}

static void files_pressed(lv_event_t *e) {
    (void)e;
    ps_ui_show_screen(PS_SCREEN_ID_print);
}

static char s_reprint_name[128];

static void reprint_confirmed(void *user_data) {
    (void)user_data;
    if (s_reprint_name[0] != '\0')
        ps_modal_print(ps_ui_layer(), s_reprint_name);
}

static void print_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *m = ps_ui_ctx_get()->model;
    const char *name = NULL;
    if (reprint_available(m))
        name = m->history[0].name;
    else if (ps_ui_queue_available(m) && m->queue_count > 0)
        name = m->queue[0].name;
    if (name && name[0] != '\0') {
        snprintf(s_reprint_name, sizeof(s_reprint_name), "%s", name);
        if (reprint_available(m))
            ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(reprint_last_confirm), s_reprint_name,
                                    PS_UI_TR(reprint), PS_UI_TR(cancel), reprint_confirmed, NULL);
        else
            ps_modal_print(ps_ui_layer(), s_reprint_name);
    } else
        ps_ui_show_screen(PS_SCREEN_ID_print);
}

static lv_obj_t *action_button(lv_obj_t *parent, const char *text,
                               ps_ui_m3_button_variant_t variant, lv_event_cb_t cb) {
    lv_obj_t *btn = ps_ui_m3_button_create(parent, text, variant);
    lv_obj_set_height(btn, ps_ui_m3_scale_px(24));
    lv_obj_set_width(btn, 0);
    lv_obj_set_flex_grow(btn, 1);
    ps_ui_pad(btn, ps_ui_m3_scale_px(1), 0, ps_ui_m3_scale_px(2));
    ps_ui_text_font(lv_obj_get_child(btn, 0),
                    pick_font(ps_ui_m3_font_base(10), ps_ui_m3_font_base(12)));
    ps_ui_button_fit(btn);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    return btn;
}

/* Footer row pinned to the card bottom: standard + primary, side by side. */
static void action_row(lv_obj_t *footer, const ps_ui_model *m, int32_t inset) {
    char left[24];
    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(footer, inset, 0, ps_ui_m3_scale_px(4));
    if (ps_ui_queue_available(m) && m->queue_count > 0)
        snprintf(left, sizeof(left), "Queue (%u)", (unsigned)m->queue_count);
    else
        snprintf(left, sizeof(left), "Print Files");
    (void)action_button(footer, left, PS_UI_M3_BUTTON_STANDARD, files_pressed);
    (void)action_button(footer, reprint_available(m) ? "Reprint Last" : "Start Next",
                        PS_UI_M3_BUTTON_PILL, print_pressed);
}

lv_obj_t *ps_home_library_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card_std(parent, NULL, PS_UI_M3_CARD_STANDARD);
    bool compact = ps_ui_m3_tokens_compact();
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_card_inset(&card, compact ? PS_UI_CARD_TIGHT : PS_UI_CARD_COMPACT);
    ps_ui_pad(card.body, 0, 0, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    (void)ps_ui_thumb_box(card.body, thumb_key(ctx->model), 0, 0);
    caption_pill(card.body, ctx->model);
    action_row(card.footer, ctx->model, compact ? ps_ui_m3_scale_px(2) : 0);
    return card.card;
}

lv_obj_t *ps_home_library_strip(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card_std(parent, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_card_inset(&card, PS_UI_CARD_TILE);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 0, ps_ui_m3_scale_px(4));
    (void)ps_ui_thumb_box(card.body, thumb_key(ctx->model), ps_ui_m3_scale_px(44),
                          ps_ui_m3_scale_px(44));
    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    name_meta(info, ctx->model);
    action_row(card.footer, ctx->model, 0);
    return card.card;
}
