/*
 * Purpose: Print active-job layout: progress ring, layer/ETA, pause/cancel, live thermals and tune.
 * Ownership: Creates children under the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; controls emit intent submissions.
 * Related: ui/screens/ps_print.c, ui/screens/ps_print_screens.h
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_progress.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_print_screens.h"

/* Controls stay inert while the printer is offline, reconnecting, or read-only. */
static bool s_can_control;

static uint8_t clamp_percent(int32_t value) {
    if (value < 1)
        return 1;
    if (value > (int32_t)PS_INTENT_MAX_PERCENT)
        return (uint8_t)PS_INTENT_MAX_PERCENT;
    return (uint8_t)value;
}

static void pause_pressed(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    (void)e;
    if (model != NULL && model->snap.state == PS_PRINT_PAUSED)
        (void)ps_ui_intent_submit(ps_intent_print(PS_INTENT_PRINT_RESUME));
    else
        (void)ps_ui_intent_submit(ps_intent_print(PS_INTENT_PRINT_PAUSE));
}

static ps_command_intent s_cancel_intent;

static void cancel_confirmed(void *user_data) {
    (void)user_data;
    s_cancel_intent.confirmed = true;
    (void)ps_ui_intent_submit(s_cancel_intent);
}

static void cancel_pressed(lv_event_t *e) {
    (void)e;
    s_cancel_intent = ps_intent_print(PS_INTENT_PRINT_CANCEL);
    m3e_confirm_dialog(ps_ui_layer(), "Cancel print", "This stops the job and parks the head.",
                       "Cancel print", "Keep printing", cancel_confirmed, NULL);
}

/* code = kind << 1 | direction; kind selects the tune intent. */
static void tune_step(lv_event_t *e) {
    uintptr_t code = (uintptr_t)lv_event_get_user_data(e);
    ps_intent_kind kind = (ps_intent_kind)(code >> 1);
    int32_t percent = kind == PS_INTENT_TUNE_SPEED ? lv_subject_get_int(ps_subj_speed)
                                                   : lv_subject_get_int(ps_subj_flow);
    percent += (code & 1u) != 0 ? 5 : -5;
    (void)ps_ui_intent_submit(kind == PS_INTENT_TUNE_SPEED
                                  ? ps_intent_tune_speed(clamp_percent(percent))
                                  : ps_intent_tune_flow(clamp_percent(percent)));
}

static void zoffset_step(lv_event_t *e) {
    int32_t direction = (int32_t)(intptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_zoffset(direction > 0 ? 0.02f : -0.02f));
}

static lv_obj_t *step_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *data,
                             int32_t size) {
    lv_obj_t *button = m3e_button_create(parent, text, M3E_BUTTON_OUTLINED);
    ps_ui_compact_button(button, size);
    ps_ui_dense(button);
    if (size < 44)
        lv_obj_set_ext_click_area(button, size < 30 ? 10 : 6);
    if (!s_can_control)
        lv_obj_add_state(button, LV_STATE_DISABLED);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

static lv_obj_t *temp_tile(lv_obj_t *parent, const char *name, lv_subject_t *current,
                           lv_subject_t *target) {
    ps_card_parts tile = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_flex_grow(tile.card, 1);
    lv_obj_set_height(tile.card, 78);
    ps_ui_pad(tile.card, 3, 0, 0);
    lv_obj_set_flex_align(tile.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *caption = ps_ui_caption(tile.body, name, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    ps_ui_text_center(caption);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    lv_obj_t *value = ps_ui_bind_int(tile.body, current, "%d", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    ps_ui_text_center(value);
    ps_ui_text_font(value, &lv_font_montserrat_16);
    lv_obj_t *tgt =
        ps_ui_bind_int(tile.body, target, "/ %d", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_center(tgt);
    ps_ui_text_font(tgt, &lv_font_montserrat_10);
    return tile.card;
}

static lv_obj_t *tune_row(lv_obj_t *parent, const char *label, lv_subject_t *subject,
                          const char *fmt, ps_intent_kind kind) {
    ps_card_parts row = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(row.card, LV_PCT(100));
    lv_obj_set_height(row.card, 40);
    ps_ui_pad(row.card, m3e_space(1), 0, 0);
    lv_obj_set_flex_flow(row.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *text = ps_ui_label(row.body, label, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(text, 40);
    lv_obj_set_height(text, 28);
    ps_ui_text_font(text, &lv_font_montserrat_10);
    lv_obj_t *controls = ps_ui_row(row.body);
    ps_ui_pad(controls, 0, 0, 2);
    step_button(controls, "-", tune_step, (void *)((uintptr_t)kind << 1), 24);
    lv_obj_t *value = ps_ui_bind_int(controls, subject, fmt, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_center(value);
    lv_obj_set_width(value, 46);
    step_button(controls, "+", tune_step, (void *)(((uintptr_t)kind << 1) | 1u), 24);
    return row.card;
}

static lv_obj_t *zoffset_row(lv_obj_t *parent) {
    ps_card_parts row = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(row.card, LV_PCT(100));
    lv_obj_set_height(row.card, 40);
    ps_ui_pad(row.card, m3e_space(1), 0, 0);
    lv_obj_set_flex_flow(row.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *text = ps_ui_label(row.body, "Z-\nOffset", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(text, 40);
    lv_obj_set_height(text, 28);
    ps_ui_text_font(text, &lv_font_montserrat_10);
    lv_obj_t *controls = ps_ui_row(row.body);
    ps_ui_pad(controls, 0, 0, 2);
    lv_obj_t *minus = step_button(controls, "-0.02", zoffset_step, (void *)(intptr_t)-1, 24);
    lv_obj_set_width(minus, 44);
    ps_ui_text_font(minus, &lv_font_montserrat_10);
    lv_obj_t *value = ps_ui_label(controls, "", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_label_bind_text(value, ps_subj_zoffset, "%s");
    ps_ui_text_center(value);
    lv_obj_set_width(value, 44);
    ps_ui_text_font(value, &lv_font_montserrat_10);
    lv_obj_t *plus = step_button(controls, "+0.02", zoffset_step, (void *)(intptr_t)1, 24);
    lv_obj_set_width(plus, 44);
    ps_ui_text_font(plus, &lv_font_montserrat_10);
    return row.card;
}

static bool s_locked;

static void lock_pressed(lv_event_t *e) {
    ps_err_t error = ps_ui_intent_submit(ps_intent_screen_lock(!s_locked));
    if (error != PS_OK)
        return;
    s_locked = !s_locked;
    m3e_button_set_label(lv_event_get_target(e), s_locked ? "Unlock" : "Lock");
}

/* No object picker exists, so exclusion stays visible but inert. */
static void disabled_action(lv_obj_t *parent, const char *text) {
    lv_obj_t *button = m3e_button_create(parent, text, M3E_BUTTON_OUTLINED);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 38);
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    lv_obj_add_state(button, LV_STATE_DISABLED);
}

static lv_obj_t *job_card(lv_obj_t *root, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    bool stacked = ctx->bp == PS_BP_PORTRAIT;
    bool compact = ps_breakpoint_compact(ctx->bp);
    bool paused = model->snap.state == PS_PRINT_PAUSED;
    char clock[64];
    ps_card_parts job = ps_ui_card(root, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(job.card, stacked ? LV_PCT(100) : LV_PCT(compact ? 46 : 44));
    if (!stacked)
        lv_obj_set_height(job.card, LV_PCT(100));
    ps_ui_card_fill(&job);
    ps_ui_pad(job.card, m3e_space(2), m3e_space(1), 0);
    lv_obj_set_flex_align(job.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *head = ps_ui_row(job.body);
    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_pad(head, 0, 0, m3e_space(1));
    if (model->current_thumbnail[0] != '\0')
        (void)ps_ui_thumb(head, model->current_thumbnail, 38);
    else
        (void)ps_ui_cube(head, 38);
    lv_obj_t *info = ps_ui_col(head);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    lv_obj_t *name = ps_ui_bind_str(info, ps_subj_filename, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_fit(name);
    ps_ui_text_font(name, &lv_font_montserrat_12);
    ps_ui_chip(info, paused ? "PAUSED" : "PRINTING", M3E_ROLE_SURFACE_CONTAINER_HIGH,
               paused ? M3E_ROLE_WARNING : M3E_ROLE_SUCCESS);

    lv_obj_t *ring = m3e_ring_create(job.body, compact ? 104 : 128);
    m3e_ring_bind_value(ring, ps_subj_progress);
    lv_obj_t *center = ps_ui_col(ring);
    lv_obj_set_align(center, LV_ALIGN_CENTER);
    ps_ui_pad(center, 0, 0, 0);
    lv_obj_t *pct =
        ps_ui_bind_int(center, ps_subj_progress, "%d%%", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    ps_ui_text_center(pct);
    lv_obj_t *layer = ps_ui_row(center);
    ps_ui_pad(layer, 0, 0, 1);
    (void)ps_ui_bind_int(layer, ps_subj_layer, "L%d", M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
    (void)ps_ui_bind_int(layer, ps_subj_layers, "/ %d", M3E_TEXT_MICRO,
                         M3E_ROLE_ON_SURFACE_VARIANT);

    snprintf(clock, sizeof(clock), "Elapsed %uh%02um",
             (unsigned)(model->snap.print_duration_s / 3600u),
             (unsigned)((model->snap.print_duration_s / 60u) % 60u));
    lv_obj_t *eta_row = ps_ui_row(job.body);
    lv_obj_set_width(eta_row, LV_PCT(100));
    lv_obj_set_flex_align(eta_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(eta_row, 0, 0, 2);
    (void)ps_ui_bind_int(eta_row, ps_subj_eta_min, "Remaining %dm", M3E_TEXT_MICRO,
                         M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_label(eta_row, LV_SYMBOL_BULLET, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_label(eta_row, clock, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);

    lv_obj_t *actions = ps_ui_row(job.footer);
    lv_obj_set_width(actions, LV_PCT(100));
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *pause = m3e_button_create(actions, paused ? "Resume" : "Pause", M3E_BUTTON_TONAL);
    lv_obj_t *cancel = m3e_button_create(actions, "Cancel", M3E_BUTTON_OUTLINED);
    lv_obj_set_size(pause, LV_PCT(48), 40);
    lv_obj_set_size(cancel, LV_PCT(48), 40);
    ps_ui_dense(pause);
    ps_ui_dense(cancel);
    if (!s_can_control) {
        lv_obj_add_state(pause, LV_STATE_DISABLED);
        lv_obj_add_state(cancel, LV_STATE_DISABLED);
        lv_obj_t *why = ps_ui_caption(job.footer, "Controls locked: printer offline or read-only",
                                      M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(why, LV_PCT(100));
    }
    lv_obj_add_event_cb(pause, pause_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(cancel, cancel_pressed, LV_EVENT_CLICKED, NULL);
    return job.card;
}

lv_obj_t *ps_print_active_view(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    bool stacked = ctx->bp == PS_BP_PORTRAIT;
    s_can_control = model->control_enabled && model->link_state != PS_LINK_DISCONNECTED &&
                    model->link_state != PS_LINK_CONNECTING;

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(root, stacked ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(root, stacked);
    if (stacked)
        lv_obj_set_scroll_dir(root, LV_DIR_VER);
    ps_ui_transparent(root);
    ps_ui_pad(root, 0, m3e_space(2), m3e_space(2));

    (void)job_card(root, ctx);

    lv_obj_t *side = ps_ui_col(root);
    if (stacked) {
        lv_obj_set_width(side, LV_PCT(100));
    } else {
        lv_obj_set_height(side, LV_PCT(100));
        lv_obj_set_flex_grow(side, 1);
    }
    ps_ui_pad(side, 0, m3e_space(1), m3e_space(1));

    lv_obj_t *temps = ps_ui_row(side);
    lv_obj_set_width(temps, LV_PCT(100));
    ps_ui_pad(temps, 0, 0, m3e_space(1));
    (void)temp_tile(temps, "Nozzle", ps_subj_hotend, ps_subj_hotend_tgt);
    (void)temp_tile(temps, "Bed", ps_subj_bed, ps_subj_bed_tgt);
    (void)temp_tile(temps, ps_breakpoint_compact(ctx->bp) ? "Cham" : "Chamber", ps_subj_chamber,
                    ps_subj_chamber_tgt);

    (void)tune_row(side, "Speed\nFactor", ps_subj_speed, "%d%%", PS_INTENT_TUNE_SPEED);
    (void)tune_row(side, "Flow\nRate", ps_subj_flow, "%d%%", PS_INTENT_TUNE_FLOW);
    (void)zoffset_row(side);

    lv_obj_t *extra = ps_ui_row(side);
    lv_obj_set_width(extra, LV_PCT(100));
    ps_ui_pad(extra, 0, 0, m3e_space(1));
    disabled_action(extra, "Exclude (no data)");
    lv_obj_t *lock = m3e_button_create(extra, s_locked ? "Unlock" : "Lock", M3E_BUTTON_TONAL);
    lv_obj_set_flex_grow(lock, 1);
    lv_obj_set_height(lock, 38);
    ps_ui_dense(lock);
    if (!s_can_control)
        lv_obj_add_state(lock, LV_STATE_DISABLED);
    lv_obj_add_event_cb(lock, lock_pressed, LV_EVENT_CLICKED, NULL);
    return root;
}
