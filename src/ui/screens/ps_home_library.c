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

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_overlay.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/screens_ids.h"

static const ps_ui_file *job_file(const ps_ui_model *m) {
    for (uint8_t i = 0; m->snap.filename[0] != '\0' && i < m->file_count; i++)
        if (strcmp(m->files[i].name, m->snap.filename) == 0)
            return &m->files[i];
    return m->file_count > 0 ? &m->files[0] : NULL;
}

static const char *job_name(const ps_ui_model *m) {
    const ps_ui_file *file;
    if (m->snap.filename[0] != '\0')
        return m->snap.filename;
    file = job_file(m);
    return file && file->name[0] != '\0' ? file->name : "";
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
    return m3e_tokens_compact() ? compact : regular;
}

static bool smart_name(const ps_ui_model *m, char *out, size_t cap) {
    ps_print_smart_title(job_name(m), out, cap);
    if (out[0] != '\0')
        return true;
    snprintf(out, cap, "No file selected");
    return false;
}

/* One muted line: job time/weight/material or the queue-up-next hint. */
static void meta_text(char *out, size_t cap, const ps_ui_model *m) {
    const ps_ui_file *file = job_file(m);
    const char *mat = file && file->filament_type[0] ? file->filament_type : "PLA";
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
    if (minutes == 0 && grams <= 0.0f) {
        snprintf(out, cap, "Print queue " LV_SYMBOL_BULLET " Up next " LV_SYMBOL_BULLET " %s", mat);
        return;
    }
    if (grams > 0.0f)
        snprintf(out, cap, "%uh %02um " LV_SYMBOL_BULLET " %.1fg " LV_SYMBOL_BULLET " %s",
                 minutes / 60u, minutes % 60u, (double)grams, mat);
    else
        snprintf(out, cap, "%uh %02um " LV_SYMBOL_BULLET " %s", minutes / 60u, minutes % 60u, mat);
}

static lv_obj_t *line_label(lv_obj_t *parent, const char *text, m3e_role_t role,
                            const lv_font_t *font) {
    lv_obj_t *label = ps_ui_label(parent, text, M3E_TEXT_LABEL, role);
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
    char meta[80];
    bool has_name = smart_name(m, title, sizeof(title));
    (void)line_label(parent, title, has_name ? M3E_ROLE_ON_SURFACE : M3E_ROLE_ON_SURFACE_VARIANT,
                     pick_font(&lv_font_montserrat_12, &lv_font_montserrat_14));
    meta_text(meta, sizeof(meta), m);
    (void)line_label(parent, meta, M3E_ROLE_ON_SURFACE_VARIANT, &lv_font_montserrat_10);
}

static void caption_pill(lv_obj_t *parent, const ps_ui_model *m) {
    char title[64];
    char meta[80];
    lv_obj_t *pill = m3e_overlay_pill_create(parent);
    if (!pill)
        return;
    smart_name(m, title, sizeof(title));
    meta_text(meta, sizeof(meta), m);
    lv_obj_set_floating(pill, true);
    lv_obj_set_width(pill, LV_PCT(92));
    lv_obj_align(pill, LV_ALIGN_BOTTOM_MID, 0, -m3e_scale_px(1));
    (void)line_label(pill, title, M3E_ROLE_ON_SURFACE,
                     pick_font(&lv_font_montserrat_12, &lv_font_montserrat_14));
    (void)line_label(pill, meta, M3E_ROLE_ON_SURFACE_VARIANT, &lv_font_montserrat_10);
    passthrough(pill);
}

static void files_pressed(lv_event_t *e) {
    (void)e;
    ps_ui_show_screen(PS_SCREEN_ID_print);
}

static void print_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *m = ps_ui_ctx_get()->model;
    const char *name = NULL;
    if (reprint_available(m))
        name = m->history[0].name;
    else if (ps_ui_queue_available(m) && m->queue_count > 0)
        name = m->queue[0].name;
    if (name && name[0] != '\0')
        ps_modal_print(ps_ui_layer(), name);
    else
        ps_ui_show_screen(PS_SCREEN_ID_print);
}

static lv_obj_t *action_button(lv_obj_t *parent, const char *text, m3e_button_variant_t variant,
                               lv_event_cb_t cb) {
    lv_obj_t *btn = m3e_button_create(parent, text, variant);
    lv_obj_set_height(btn, m3e_scale_px(24));
    lv_obj_set_width(btn, 0);
    lv_obj_set_flex_grow(btn, 1);
    ps_ui_pad(btn, m3e_scale_px(1), 0, m3e_scale_px(2));
    ps_ui_text_font(btn, pick_font(&lv_font_montserrat_10, &lv_font_montserrat_12));
    ps_ui_text_font(lv_obj_get_child(btn, 0),
                    pick_font(&lv_font_montserrat_10, &lv_font_montserrat_12));
    ps_ui_button_fit(btn);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    return btn;
}

/* Footer row pinned to the card bottom: standard + primary, side by side. */
static void action_row(lv_obj_t *footer, const ps_ui_model *m) {
    char left[24];
    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(footer, 0, 0, m3e_scale_px(4));
    if (ps_ui_queue_available(m) && m->queue_count > 0)
        snprintf(left, sizeof(left), "Queue (%u)", (unsigned)m->queue_count);
    else
        snprintf(left, sizeof(left), "Print Files");
    (void)action_button(footer, left, M3E_BUTTON_STANDARD, files_pressed);
    (void)action_button(footer, reprint_available(m) ? "Reprint Last" : "Start Next",
                        M3E_BUTTON_PILL, print_pressed);
}

lv_obj_t *ps_home_library_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_scale_px(3), m3e_scale_px(1), 0);
    ps_ui_pad(card.body, 0, 0, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    (void)ps_ui_thumb_box(card.body, thumb_key(ctx->model), 0, 0);
    caption_pill(card.body, ctx->model);
    action_row(card.footer, ctx->model);
    return card.card;
}

lv_obj_t *ps_home_library_strip(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_scale_px(4), m3e_scale_px(1), 0);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 0, m3e_scale_px(4));
    (void)ps_ui_thumb_box(card.body, thumb_key(ctx->model), m3e_scale_px(44), m3e_scale_px(44));
    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    name_meta(info, ctx->model);
    action_row(card.footer, ctx->model);
    return card.card;
}

static void close_dialog(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void power_reboot(void *user_data) {
    (void)user_data;
    ps_command_intent intent = ps_intent_host_reboot();
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void power_shutdown(void *user_data) {
    (void)user_data;
    ps_command_intent intent = ps_intent_host_shutdown();
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void firmware_confirmed(void *user_data) {
    (void)user_data;
    ps_command_intent intent = ps_intent_firmware_restart();
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void firmware_restart(lv_event_t *e) {
    m3e_confirm_dialog(
        ps_ui_layer(), "Restart firmware?",
        "Firmware restart will reconnect the printer and interrupt current activity.",
        "Restart firmware", "Cancel", firmware_confirmed, NULL);
    m3e_modal_close(lv_event_get_user_data(e));
}

static void reboot_confirm(lv_event_t *e) {
    m3e_confirm_dialog(ps_ui_layer(), "Reboot host?", "The printer host will restart.", "Reboot",
                       "Cancel", power_reboot, NULL);
    m3e_modal_close(lv_event_get_user_data(e));
}

static void shutdown_confirm(lv_event_t *e) {
    m3e_confirm_dialog(ps_ui_layer(), "Shutdown host?", "The printer UI will go offline.",
                       "Shutdown", "Cancel", power_shutdown, NULL);
    m3e_modal_close(lv_event_get_user_data(e));
}

void ps_modal_power(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    lv_obj_t *dialog = ps_modal_open(parent, "Power & Host Control");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));
    const ps_ui_model *model = ps_ui_model_get();
    bool busy = model && ps_print_state_is_active(model->snap.state);
    if (busy) {
        lv_obj_t *why =
            ps_ui_caption(body, "Host actions are rejected while printing", M3E_ROLE_ERROR);
        lv_obj_set_width(why, LV_PCT(100));
    }
    lv_obj_t *column = ps_ui_col(body);
    lv_obj_set_width(column, LV_PCT(100));
    lv_obj_t *fw = m3e_button_create(column, "Firmware Restart", M3E_BUTTON_OUTLINED);
    lv_obj_set_width(fw, LV_PCT(100));
    lv_obj_add_event_cb(fw, firmware_restart, LV_EVENT_CLICKED, dialog);
    lv_obj_t *reboot = m3e_button_create(column, "Reboot Host", M3E_BUTTON_OUTLINED);
    lv_obj_set_width(reboot, LV_PCT(100));
    lv_obj_add_event_cb(reboot, reboot_confirm, LV_EVENT_CLICKED, dialog);
    lv_obj_t *off = m3e_button_create(column, "Shutdown Host", M3E_BUTTON_DANGER);
    lv_obj_set_width(off, LV_PCT(100));
    lv_obj_add_event_cb(off, shutdown_confirm, LV_EVENT_CLICKED, dialog);
    if (busy) {
        lv_obj_add_state(fw, LV_STATE_DISABLED);
        lv_obj_add_state(reboot, LV_STATE_DISABLED);
        lv_obj_add_state(off, LV_STATE_DISABLED);
    }
    lv_obj_t *close = ps_modal_footer_button(dialog, "Close", M3E_BUTTON_TEXT);
    if (close)
        lv_obj_add_event_cb(close, close_dialog, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}
