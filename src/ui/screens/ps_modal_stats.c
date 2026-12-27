/*
 * Purpose: Live job metrics and bounded print history summary.
 * Ownership: Creates modal chrome and widgets under the supplied parent layer.
 * Threading: Single UI thread only; close button removes the modal subtree.
 * Lifetime: The current job card owns its bindings and releases them on delete.
 * Related: ui/screens/ps_print.c, ui/screens/ps_modals.c, ui/ps_ui_types.h
 */
#include "ui/screens/ps_modal_stats.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui/ps_subjects.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct stats_summary {
    uint32_t total;
    uint32_t completed;
    uint32_t success;
    uint32_t minutes;
    uint32_t average_minutes;
    double grams;
} stats_summary;

typedef struct current_stats {
    lv_obj_t *state;
    lv_obj_t *percent;
    lv_obj_t *progress;
    lv_obj_t *metrics;
    lv_obj_t *elapsed;
    lv_obj_t *remaining;
    lv_obj_t *filament;
    int32_t shown_progress;
} current_stats;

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

static bool stats_shallow(lv_obj_t *obj) {
    return lv_display_get_vertical_resolution(lv_obj_get_display(obj)) <= 320;
}

static lv_obj_t *metric_row(lv_obj_t *body) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(1));
    return row;
}

static lv_obj_t *metric(lv_obj_t *row, const char *name, const char *value) {
    lv_obj_t *column = ps_ui_col(row);
    lv_obj_set_width(column, 0);
    lv_obj_set_flex_grow(column, 1);
    if (stats_shallow(row))
        ps_ui_m3_num(column, LV_STYLE_PAD_ROW, ps_ui_m3_space(1), 0);
    lv_obj_t *label =
        ps_ui_label(column, name, PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_t *result = ps_ui_label(column, value, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(result, LV_PCT(100));
    return result;
}

static ps_card_parts stats_card(lv_obj_t *body, ps_ui_m3_card_variant_t variant) {
    ps_card_parts card = ps_ui_card_std(body, NULL, variant);
    ps_ui_card_inset(&card, ps_ui_m3_compact() ? PS_UI_CARD_TIGHT : PS_UI_CARD_COMPACT);
    lv_obj_set_hidden(card.header, true);
    lv_obj_set_hidden(card.footer, true);
    lv_obj_set_clickable(card.card, false);
    lv_obj_set_clickable(card.body, false);
    return card;
}

static const char *job_state(const ps_ui_model *m) {
    if (!m || m->link_state != PS_LINK_LIVE || m->link_stale)
        return PS_UI_TR(job_state_offline);
    switch (m->snap.state) {
    case PS_PRINT_PRINTING:
        return PS_UI_TR(job_state_printing);
    case PS_PRINT_PAUSED:
        return PS_UI_TR(job_state_paused);
    case PS_PRINT_COMPLETE:
        return PS_UI_TR(job_state_complete);
    case PS_PRINT_CANCELLED:
        return PS_UI_TR(job_state_cancelled);
    case PS_PRINT_ERROR:
        return PS_UI_TR(job_state_error);
    case PS_PRINT_STANDBY:
        return PS_UI_TR(job_state_standby);
    default:
        return PS_UI_TR(job_state_unavailable);
    }
}

static void set_text(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text) != 0)
        lv_label_set_text(label, text);
}

static void show_job(current_stats *view, const ps_ui_model *m) {
    set_text(view->state, job_state(m));
    bool live = m && m->link_state == PS_LINK_LIVE && !m->link_stale;
    bool active = live && ps_print_state_is_active(m->snap.state);
    bool complete = live && m->snap.state == PS_PRINT_COMPLETE;
    bool show_details = active || complete;
    lv_obj_set_hidden(view->percent, !show_details);
    if (view->progress)
        lv_obj_set_hidden(view->progress, !show_details);
    lv_obj_set_hidden(view->metrics, !show_details);
    ps_ui_m3_wavy_progress_set_paused(view->progress, !active || m->snap.state == PS_PRINT_PAUSED);
    if (!show_details)
        return;

    char text[32];
    float reported = isfinite(m->snap.progress) ? m->snap.progress : 0.0f;
    int32_t percent = complete ? 100 : (int32_t)(LV_CLAMP(0.0f, reported, 1.0f) * 100.0f + 0.5f);
    if (percent != view->shown_progress) {
        snprintf(text, sizeof(text), "%d%%", (int)percent);
        set_text(view->percent, text);
        ps_ui_m3_wavy_progress_set_value(view->progress, percent);
        view->shown_progress = percent;
    }

    format_duration(m->snap.print_duration_s / 60u, text, sizeof(text));
    set_text(view->elapsed, text);
    if (complete || m->eta_s > 0) {
        format_duration(complete ? 0u : (m->eta_s - 1u) / 60u + 1u, text, sizeof(text));
        set_text(view->remaining, text);
    } else {
        set_text(view->remaining, PS_UI_TR(unknown));
    }
    if (m->snap.filament_used_valid && isfinite(m->snap.filament_used_mm) &&
        m->snap.filament_used_mm >= 0.0f) {
        snprintf(text, sizeof(text), "%.2f m", (double)m->snap.filament_used_mm / 1000.0);
        set_text(view->filament, text);
    } else {
        set_text(view->filament, PS_UI_TR(unknown));
    }
}

static void refresh_job(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    show_job(lv_observer_get_user_data(observer), ps_ui_model_get());
}

static void free_job(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static void current_job(lv_obj_t *body, const ps_ui_model *m) {
    current_stats *view = lv_malloc_zeroed(sizeof(*view));
    if (!view)
        return;
    ps_card_parts card = stats_card(body, PS_UI_M3_CARD_STANDARD);
    ps_ui_m3_style_apply_fill(card.card, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
    lv_obj_t *heading = metric_row(card.body);
    lv_obj_set_flex_align(heading, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    view->state = ps_ui_label(heading, "", PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_ON_SURFACE);
    view->percent = ps_ui_label(heading, "", PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_PRIMARY);
    view->progress = ps_ui_m3_wavy_progress_create(card.body, 0);
    view->metrics = metric_row(card.body);
    view->elapsed = metric(view->metrics, PS_UI_TR(metric_elapsed), "");
    view->remaining = metric(view->metrics, PS_UI_TR(metric_remaining), "");
    view->filament = metric(view->metrics, PS_UI_TR(metric_filament), "");
    view->shown_progress = -1;
    show_job(view, m);
    if (m && m == ps_ui_model_get() && ps_subj_print_stats)
        lv_subject_add_observer_obj(ps_subj_print_stats, refresh_job, card.card, view);
    lv_obj_add_event_cb(card.card, free_job, LV_EVENT_DELETE, view);
}

static void recent_history(lv_obj_t *body, const ps_ui_model *m) {
    ps_card_parts card = stats_card(body, PS_UI_M3_CARD_OUTLINED);
    ps_ui_label(card.body, PS_UI_TR(recent_print_history), PS_UI_M3_TEXT_LABEL,
                PS_UI_M3_ROLE_ON_SURFACE);
    if (!m || !ps_ui_history_available(m) || m->history_count == 0) {
        const char *message = ps_ui_history_available(m) ? PS_UI_TR(no_print_history)
                                                         : PS_UI_TR(print_history_unavailable);
        lv_obj_t *empty = ps_ui_caption(card.body, message, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
        return;
    }

    char total[16];
    char completed[16];
    char success[16];
    char duration[24];
    char filament[24];
    char average[24];
    stats_summary s;
    summarize(m, &s);
    snprintf(total, sizeof(total), "%u", (unsigned)s.total);
    snprintf(completed, sizeof(completed), "%u", (unsigned)s.completed);
    snprintf(success, sizeof(success), "%u%%", (unsigned)s.success);
    format_duration(s.minutes, duration, sizeof(duration));
    snprintf(filament, sizeof(filament), "%.1f g", s.grams);
    format_duration(s.average_minutes, average, sizeof(average));

    lv_obj_t *row = metric_row(card.body);
    metric(row, PS_UI_TR(metric_completed), completed);
    metric(row, PS_UI_TR(metric_total_jobs), total);
    metric(row, PS_UI_TR(metric_success_rate), success);
    row = metric_row(card.body);
    metric(row, PS_UI_TR(metric_total_time), duration);
    metric(row, PS_UI_TR(metric_avg_duration), average);
    metric(row, PS_UI_TR(metric_filament_used), filament);
}

static void close_stats(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

void ps_modal_stats_pressed(lv_event_t *e) {
    ps_modal_stats(ps_ui_layer(), lv_event_get_user_data(e));
}

void ps_modal_stats(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx ? ctx->model : ps_ui_model_get();
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(print_statistics));
    if (!dialog)
        return;
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    if (stats_shallow(dialog))
        ps_ui_m3_num(body, LV_STYLE_PAD_ROW, ps_ui_m3_space(1), 0);
    current_job(body, m);
    recent_history(body, m);
    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), PS_UI_M3_BUTTON_TEXT);
    if (close)
        lv_obj_add_event_cb(close, close_stats, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}
