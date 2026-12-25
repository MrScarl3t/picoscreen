/*
 * Purpose: Print active-job layout: progress ring, layer/ETA, pause/cancel, live thermals and tune.
 * Ownership: Creates children under the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; controls emit intent submissions.
 * Related: ui/screens/ps_print.c, ui/screens/ps_print_screens.h
 */
#include <stdio.h>

#include "ui/ps_overlays.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_exclude.h"
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/widgets/ps_ui_widgets.h"

/* Controls stay inert while the printer is offline, stale, or read-only. */
static bool s_can_control;
static bool print_control_allowed(const ps_ui_model *model) {
    return model && model->control_enabled && model->link_state == PS_LINK_LIVE &&
           !model->link_stale;
}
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
    if (!print_control_allowed(model))
        return;
    if (model->snap.state == PS_PRINT_PAUSED)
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
    if (!print_control_allowed(ps_ui_model_get()))
        return;
    s_cancel_intent = ps_intent_print(PS_INTENT_PRINT_CANCEL);
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(cancel_print), PS_UI_TR(cancel_print_note),
                            PS_UI_TR(cancel_print), PS_UI_TR(keep_printing), cancel_confirmed,
                            NULL);
}

/* code = kind << 1 | direction; kind selects the tune intent. */
static void tune_step(lv_event_t *e) {
    if (!print_control_allowed(ps_ui_model_get()))
        return;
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
    if (!print_control_allowed(ps_ui_model_get()))
        return;
    int32_t direction = (int32_t)(intptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_zoffset(direction > 0 ? 0.02f : -0.02f));
}
static lv_obj_t *step_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *data) {
    lv_obj_t *button = ps_ui_m3_button_create(parent, text, PS_UI_M3_BUTTON_OUTLINED);
    ps_ui_dense(button);
    ps_ui_compact_button(button, ps_ui_m3_scale_px(32));
    lv_obj_set_ext_click_area(button, ps_ui_m3_scale_px(8));
    if (!s_can_control)
        lv_obj_add_state(button, LV_STATE_DISABLED);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}
static void temp_pressed(lv_event_t *event) {
    ps_heater_target heater = (ps_heater_target)(intptr_t)lv_event_get_user_data(event);
    const ps_ui_model *model = ps_ui_model_get();
    if (!model)
        return;
    if (heater == PS_HEATER_BED && !(model->caps.flags & PS_CAP_HEATER_BED))
        return;
    if (heater == PS_HEATER_CHAMBER && !(model->caps.flags & PS_CAP_CHAMBER))
        return;
    ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), ps_heater_target_name(heater), heater, -1);
}
static lv_obj_t *temp_tile(lv_obj_t *parent, const char *name, lv_subject_t *current,
                           lv_subject_t *target, ps_heater_target heater) {
    ps_card_parts tile = ps_ui_card(parent, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_flex_grow(tile.card, 1);
    lv_obj_set_height(tile.card, 78);
    ps_ui_card_inset(&tile, PS_UI_CARD_TILE);
    lv_obj_set_flex_align(tile.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    char title[40];
    snprintf(title, sizeof(title), "%s %s", name, LV_SYMBOL_RIGHT);
    lv_obj_set_clickable(tile.card, true);
    lv_obj_add_event_cb(tile.card, temp_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)heater);
    lv_obj_t *caption = ps_ui_caption(tile.body, title, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    ps_ui_text_center(caption);
    ps_ui_text_font(caption, ps_ui_m3_font_base(10));
    lv_obj_t *value =
        ps_ui_bind_int(tile.body, current, "%d", PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_center(value);
    ps_ui_text_font(value, ps_ui_m3_font_base(16));
    lv_obj_t *tgt = ps_ui_bind_int(tile.body, target, "/ %d", PS_UI_M3_TEXT_LABEL,
                                   PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_center(tgt);
    ps_ui_text_font(tgt, ps_ui_m3_font_base(10));
    return tile.card;
}
/* Shared 40 px card shell: wrapped label on the left, stepper slot on the right. */
static lv_obj_t *step_row(lv_obj_t *parent, const char *label) {
    ps_card_parts row = ps_ui_card(parent, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_width(row.card, LV_PCT(100));
    lv_obj_set_height(row.card, ps_ui_m3_scale_px(40));
    ps_ui_card_inset(&row, PS_UI_CARD_TIGHT);
    lv_obj_set_flex_flow(row.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *text = ps_ui_label(row.body, label, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    /* Keep tuning labels on one line in compact layouts (U17). */
    lv_obj_set_width(text, ps_ui_m3_scale_px(72));
    lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
    lv_obj_set_height(text, LV_SIZE_CONTENT);
    ps_ui_text_font(text, ps_ui_m3_font_base(10));
    lv_obj_t *controls = ps_ui_row(row.body);
    ps_ui_pad(controls, 0, 0, ps_ui_m3_scale_px(3));
    return controls;
}
static void tune_row(lv_obj_t *parent, const char *label, lv_subject_t *subject, const char *fmt,
                     ps_intent_kind kind) {
    lv_obj_t *controls = step_row(parent, label);
    step_button(controls, "-", tune_step, (void *)((uintptr_t)kind << 1));
    lv_obj_t *value =
        ps_ui_bind_int(controls, subject, fmt, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_center(value);
    lv_obj_set_width(value, ps_ui_m3_scale_px(46));
    step_button(controls, "+", tune_step, (void *)(((uintptr_t)kind << 1) | 1u));
}
static void zoffset_row(lv_obj_t *parent) {
    lv_obj_t *controls = step_row(parent, PS_UI_TR(z_offset));
    lv_obj_t *minus = step_button(controls, "-0.02", zoffset_step, (void *)(intptr_t)-1);
    lv_obj_set_width(minus, ps_ui_m3_scale_px(36));
    ps_ui_text_font(lv_obj_get_child(minus, 0), ps_ui_m3_font_base(10));
    lv_obj_t *value = ps_ui_label(controls, "", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_label_bind_text(value, ps_subj_zoffset, "%s mm");
    ps_ui_single_line(value);
    ps_ui_text_center(value);
    lv_obj_set_width(value, ps_ui_m3_scale_px(56));
    ps_ui_text_font(value, ps_ui_m3_font_base(10));
    lv_obj_t *plus = step_button(controls, "+0.02", zoffset_step, (void *)(intptr_t)1);
    lv_obj_set_width(plus, ps_ui_m3_scale_px(36));
    ps_ui_text_font(lv_obj_get_child(plus, 0), ps_ui_m3_font_base(10));
}
static void lock_pressed(lv_event_t *e) {
    bool locked = ps_overlays_locked();
    ps_err_t error = ps_ui_intent_submit(ps_intent_screen_lock(!locked));
    if (error != PS_OK)
        return;
    ps_ui_m3_button_set_label(lv_event_get_target(e),
                              ps_overlays_locked() ? PS_UI_TR(unlock) : PS_UI_TR(lock));
}

static void exclude_pressed(lv_event_t *e) {
    (void)e;
    if (!print_control_allowed(ps_ui_model_get()))
        return;
    ps_modal_exclude(ps_ui_layer(), ps_ui_ctx_get());
}
static void switch_screen(void *data) {
    ps_ui_show_screen((int32_t)(intptr_t)data);
}

static void toolbar_nav(lv_event_t *event) {
    lv_async_call(switch_screen, lv_event_get_user_data(event));
}

static lv_obj_t *job_card(lv_obj_t *root, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    bool stacked = ctx->bp == PS_BP_PORTRAIT;
    bool compact = ps_breakpoint_compact(ctx->bp);
    bool paused = model->snap.state == PS_PRINT_PAUSED;
    ps_card_parts job = ps_ui_card_std(root, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_width(job.card, stacked ? LV_PCT(100) : LV_PCT(compact ? 46 : 44));
    lv_obj_set_hidden(job.header, true);
    lv_obj_set_hidden(job.footer, true);
    ps_ui_m3_allow_child_shadows(job.card, ps_ui_m3_scale_px(18));
    lv_obj_set_flex_align(job.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *head = ps_ui_row(job.body);
    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_pad(head, 0, 0, ps_ui_m3_space(1));
    (void)ps_ui_print_preview(head, model, compact ? 54 : 70);
    lv_obj_t *info = ps_ui_col(head);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    char short_name[PS_FILENAME_MAX];
    ps_print_smart_title(model->snap.filename, short_name, sizeof(short_name));
    lv_obj_t *name = ps_ui_label(info, short_name, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    ps_ui_text_font(name, ps_ui_m3_font_base(12));
    ps_ui_chip(info, paused ? PS_UI_TR(paused_caps) : PS_UI_TR(printing_caps),
               PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH,
               paused ? PS_UI_M3_ROLE_WARNING : PS_UI_M3_ROLE_SUCCESS);

    ps_ui_m3_wavy_progress_bind_value(ps_ui_m3_wavy_progress_create(job.body, 0), ps_subj_progress);
    lv_obj_t *layer = ps_ui_toolbar_row(job.body);
    (void)ps_ui_bind_int(layer, ps_subj_layer, PS_UI_TR(layer_format), PS_UI_M3_TEXT_MICRO,
                         PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    (void)ps_ui_bind_int(layer, ps_subj_progress, "%d%%", PS_UI_M3_TEXT_LABEL,
                         PS_UI_M3_ROLE_ON_SURFACE);

    lv_obj_t *eta_row = ps_ui_row(job.body);
    lv_obj_set_width(eta_row, LV_PCT(100));
    lv_obj_set_flex_align(eta_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(eta_row, 0, 0, 2);
    (void)ps_ui_bind_int(eta_row, ps_subj_eta_min, PS_UI_TR(remaining_format), PS_UI_M3_TEXT_MICRO,
                         PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_label(eta_row, LV_SYMBOL_BULLET, PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_bind_str(eta_row, ps_subj_elapsed_text, PS_UI_M3_TEXT_MICRO,
                   PS_UI_M3_ROLE_ON_SURFACE_VARIANT);

    const ps_ui_m3_toolbar_action_t actions[] = {
        {LV_SYMBOL_HOME, toolbar_nav, (void *)(intptr_t)PS_SCREEN_ID_home, false, false},
        {LV_SYMBOL_PLAY, pause_pressed, NULL, true, !s_can_control || !paused},
        {LV_SYMBOL_PAUSE, pause_pressed, NULL, false, !s_can_control || paused},
        {">_", toolbar_nav, (void *)(intptr_t)PS_SCREEN_ID_console, false, false},
    };
    const ps_ui_m3_toolbar_action_t cancel = {LV_SYMBOL_CLOSE, cancel_pressed, NULL, false,
                                              !s_can_control};
    ps_ui_m3_floating_toolbar_create(job.body, actions, 4, &cancel);
    return job.card;
}

lv_obj_t *ps_print_active_view(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    bool stacked = ctx->bp == PS_BP_PORTRAIT;
    s_can_control = print_control_allowed(model);

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(root, stacked ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(root, stacked);
    if (stacked)
        lv_obj_set_scroll_dir(root, LV_DIR_VER);
    ps_ui_transparent(root);
    ps_ui_pad(root, 0, ps_ui_m3_space(2), ps_ui_m3_space(2));

    (void)job_card(root, ctx);

    lv_obj_t *side = ps_ui_col(root);
    if (stacked) {
        lv_obj_set_width(side, LV_PCT(100));
    } else {
        lv_obj_set_height(side, LV_PCT(100));
        lv_obj_set_flex_grow(side, 1);
    }
    ps_ui_pad(side, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));

    lv_obj_t *temps = ps_ui_row(side);
    lv_obj_set_width(temps, LV_PCT(100));
    ps_ui_pad(temps, 0, 0, ps_ui_m3_space(1));
    (void)temp_tile(temps, PS_UI_TR(nozzle), ps_subj_hotend, ps_subj_hotend_tgt,
                    PS_HEATER_TOOLHEAD);
    if (model->caps.flags & PS_CAP_HEATER_BED)
        (void)temp_tile(temps, PS_UI_TR(bed), ps_subj_bed, ps_subj_bed_tgt, PS_HEATER_BED);
    if (model->caps.flags & PS_CAP_CHAMBER)
        (void)temp_tile(
            temps, ps_breakpoint_compact(ctx->bp) ? PS_UI_TR(chamber_short) : PS_UI_TR(chamber),
            ps_subj_chamber, ps_subj_chamber_tgt, PS_HEATER_CHAMBER);

    (void)tune_row(side, PS_UI_TR(print_speed), ps_subj_speed, "%d%%", PS_INTENT_TUNE_SPEED);
    (void)tune_row(side, PS_UI_TR(print_flow), ps_subj_flow, "%d%%", PS_INTENT_TUNE_FLOW);
    (void)zoffset_row(side);

    lv_obj_t *extra = ps_ui_row(side);
    lv_obj_set_width(extra, LV_PCT(100));
    ps_ui_pad(extra, 0, 0, ps_ui_m3_space(1));
    bool can_exclude = s_can_control && ps_print_state_is_active(model->snap.state) &&
                       (model->caps.flags & PS_CAP_EXCLUDE_OBJECT) != 0u && model->object_count > 0;
    lv_obj_t *exclude = ps_ui_m3_button_create(extra, PS_UI_TR(exclude), PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_set_flex_grow(exclude, 1);
    lv_obj_set_height(exclude, ps_ui_m3_space(10));
    lv_obj_set_ext_click_area(exclude, ps_ui_m3_scale_px(4));
    ps_ui_dense(exclude);
    if (!can_exclude)
        lv_obj_add_state(exclude, LV_STATE_DISABLED);
    lv_obj_add_event_cb(exclude, exclude_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lock = ps_ui_m3_button_create(
        extra, ps_overlays_locked() ? PS_UI_TR(unlock) : PS_UI_TR(lock), PS_UI_M3_BUTTON_TONAL);
    lv_obj_set_flex_grow(lock, 1);
    lv_obj_set_height(lock, ps_ui_m3_space(10));
    lv_obj_set_ext_click_area(lock, ps_ui_m3_scale_px(4));
    ps_ui_dense(lock);
    lv_obj_add_event_cb(lock, lock_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *stats = ps_ui_m3_button_create(extra, PS_UI_TR(stats), PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_set_flex_grow(stats, 1);
    lv_obj_set_height(stats, ps_ui_m3_space(10));
    lv_obj_set_ext_click_area(stats, ps_ui_m3_scale_px(4));
    ps_ui_dense(stats);
    lv_obj_add_event_cb(stats, ps_modal_stats_pressed, LV_EVENT_CLICKED, (void *)ctx);
    if (!s_can_control)
        ps_ui_text_font(ps_ui_chip(side, PS_UI_TR(controls_locked),
                                   PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH,
                                   PS_UI_M3_ROLE_ON_SURFACE_VARIANT),
                        ps_ui_m3_font_base(12));
    return root;
}
