/*
 * Purpose: Print statistics summary modal derived from bounded model history entries.
 * Ownership: Creates modal chrome and widgets under the supplied parent layer.
 * Threading: Single UI thread only; close button removes the modal subtree.
 * Lifetime: No heap state; widgets belong to the LVGL tree and self-delete on close.
 * Related: ui/screens/ps_print.c, ui/screens/ps_modals.c, ui/ps_ui_types.h
 */
#include "ui/screens/ps_modal_stats.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

typedef struct stats_summary {
    uint32_t total;
    uint32_t completed;
    uint32_t success;
    uint32_t minutes;
    uint32_t average_minutes;
    double grams;
} stats_summary;

static void format_duration(uint32_t minutes, char *out, size_t cap) {
    snprintf(out, cap, "%uh %02um", (unsigned)(minutes / 60u), (unsigned)(minutes % 60u));
}

static void summarize(const ps_ui_model *m, stats_summary *s) {
    uint32_t total = 0;
    uint32_t completed = 0;
    uint32_t minutes = 0;
    double grams = 0.0;
    memset(s, 0, sizeof(*s));
    if (!m)
        return;
    for (uint8_t i = 0; i < m->history_count && i < PS_UI_HISTORY_MAX; i++) {
        const ps_ui_history_item *item = &m->history[i];
        total++;
        if (strcmp(item->status, "completed") == 0)
            completed++;
        minutes += item->minutes;
        if (item->grams > 0.0f)
            grams += (double)item->grams;
    }
    s->total = total;
    s->completed = completed;
    s->minutes = minutes;
    s->average_minutes = total > 0 ? (minutes + total / 2u) / total : 0;
    s->success = total > 0 ? (completed * 100u + total / 2u) / total : 0;
    s->grams = grams;
}

static void close_stats(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static lv_obj_t *stat_tile(lv_obj_t *parent, const char *caption, const char *value, bool compact) {
    ps_card_parts tile = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_t *name;
    lv_obj_t *text;
    lv_obj_set_width(tile.card, 0);
    lv_obj_set_flex_grow(tile.card, 1);
    lv_obj_set_height(tile.card, compact ? 44 : 52);
    ps_ui_card_inset(&tile, PS_UI_CARD_HOME);
    lv_obj_set_flex_align(tile.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    name = ps_ui_caption(tile.body, caption, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(name, LV_PCT(100));
    ps_ui_single_line(name);
    ps_ui_text_font(name, &lv_font_montserrat_10);
    text = ps_ui_label(tile.body, value, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(text, LV_PCT(100));
    ps_ui_single_line(text);
    ps_ui_text_font(text, compact ? &lv_font_montserrat_12 : &lv_font_montserrat_14);
    return tile.card;
}

static void stat_row(lv_obj_t *body, const char *c1, const char *v1, const char *c2, const char *v2,
                     bool compact) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    (void)stat_tile(row, c1, v1, compact);
    (void)stat_tile(row, c2, v2, compact);
}

void ps_modal_stats(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx ? ctx->model : ps_ui_model_get();
    bool compact = m3e_tokens_compact();
    char total[16];
    char completed[16];
    char success[16];
    char duration[24];
    char filament[24];
    char average[24];
    char note[96];
    lv_obj_t *dialog = ps_modal_open(parent, "Print statistics");
    lv_obj_t *body;
    lv_obj_t *close;
    stats_summary s;

    if (!dialog)
        return;
    body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), 0);
    if (!m || !ps_ui_history_available(m)) {
        lv_obj_t *empty = ps_ui_label(body, "Print history is not available on this printer",
                                      M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
    } else if (m->history_count == 0) {
        lv_obj_t *empty =
            ps_ui_label(body, "No print history yet", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
    } else {
        summarize(m, &s);
        snprintf(total, sizeof(total), "%u", (unsigned)s.total);
        snprintf(completed, sizeof(completed), "%u", (unsigned)s.completed);
        snprintf(success, sizeof(success), "%u%%", (unsigned)s.success);
        format_duration(s.minutes, duration, sizeof(duration));
        snprintf(filament, sizeof(filament), "%.1f g", s.grams);
        format_duration(s.average_minutes, average, sizeof(average));
        stat_row(body, "Total jobs", total, "Completed", completed, compact);
        stat_row(body, "Success rate", success, "Total time", duration, compact);
        stat_row(body, "Filament used", filament, "Avg duration", average, compact);
        snprintf(note, sizeof(note), "Most recent %u jobs (history holds up to %u)",
                 (unsigned)s.total, (unsigned)PS_UI_HISTORY_MAX);
        lv_obj_t *note_label = ps_ui_caption(body, note, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(note_label, LV_PCT(100));
        ps_ui_text_font(note_label, &lv_font_montserrat_10);
    }
    close = ps_modal_footer_button(dialog, "Close", M3E_BUTTON_TEXT);
    if (close)
        lv_obj_add_event_cb(close, close_stats, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}
