/*
 * Purpose: Home library card: preview, filename, queue meta, and print actions.
 * Ownership: Creates children under the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; the thumbnail comes from the shared cache.
 * Related: ui/screens/ps_home.c, ui/ps_ui_thumb.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_home_library.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

static void browse_pressed(lv_event_t *e) {
    (void)e;
    ps_ui_show_screen(1);
}

static void start_next_pressed(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    const ps_ui_model *m = ctx->model;
    const char *name = NULL;
    if (m->queue_count > 0)
        name = m->queue[0].name;
    else if (m->file_count > 0)
        name = m->files[0].name;
    else
        name = m->snap.filename;
    if (name[0] == '\0') {
        ps_toast(ps_ui_layer(), "No file selected");
        return;
    }
    ps_modal_print(ps_ui_layer(), name);
}

static void meta_text(char *out, size_t cap, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    const char *mat = "PLA";
    if (m->file_count > 0 && m->files[0].filament_type[0])
        mat = m->files[0].filament_type;
    else if (m->color_count > 0 && m->active_color < m->color_count)
        mat = m->colors[m->active_color];
    unsigned minutes = 0;
    if (m->queue_count > 0)
        minutes = m->queue[0].minutes;
    else if (m->file_count > 0)
        minutes = m->files[0].minutes;
    if (minutes > 0)
        snprintf(out, cap,
                 "Print queue " LV_SYMBOL_BULLET " Up next " LV_SYMBOL_BULLET
                 " %uh %02um " LV_SYMBOL_BULLET " %s",
                 minutes / 60, minutes % 60, mat);
    else
        snprintf(out, cap, "Print queue / Up next / %s", mat);
}

static lv_obj_t *library_build(lv_obj_t *parent, const ps_ui_ctx *ctx, bool strip) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, 4, 2, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = lv_display_get_horizontal_resolution(disp);
    int32_t disp_h = lv_display_get_vertical_resolution(disp);
    bool stacked = disp_w <= 480 && disp_h <= 320;
    int32_t thumb = disp_w >= 800 ? 72 : 30;

    if (strip) {
        lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_pad(card.body, 0, 0, 6);
        const char *hash = ctx->model->file_count > 0 ? ctx->model->files[0].thumbnail : "";
        if (hash && hash[0] != '\0')
            ps_ui_thumb(card.body, hash, 56);
        else
            ps_ui_cube(card.body, 56);
        lv_obj_t *info = ps_ui_col(card.body);
        lv_obj_set_flex_grow(info, 1);
        lv_obj_set_width(info, 0);
        const char *name =
            ctx->model->file_count > 0 ? ctx->model->files[0].name : ctx->model->snap.filename;
        lv_obj_t *file = ps_ui_label(info, name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
        lv_obj_set_width(file, LV_PCT(100));
        ps_ui_text_font(file, &lv_font_montserrat_12);
        ps_ui_fit(file);
        char meta[96];
        meta_text(meta, sizeof(meta), ctx);
        lv_obj_t *sub = ps_ui_label(info, meta, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(sub, LV_PCT(100));
        ps_ui_text_font(sub, &lv_font_montserrat_10);
        ps_ui_fit(sub);
        bool stack = disp_w <= 480;
        lv_obj_t *actions = stack ? ps_ui_col(card.body) : ps_ui_row(card.body);
        lv_obj_set_width(actions, stack ? 170 : 190);
        ps_ui_pad(actions, 0, stack ? 3 : 0, 4);
        lv_obj_t *queue = m3e_button_create(actions, "Queue", M3E_BUTTON_TONAL);
        lv_obj_t *start = m3e_button_create(actions, "Start Next", M3E_BUTTON_FILLED);
        ps_ui_dense(queue);
        ps_ui_dense(start);
        lv_obj_set_height(queue, 34);
        lv_obj_set_height(start, 34);
        if (stack) {
            lv_obj_set_width(queue, LV_PCT(100));
            lv_obj_set_width(start, LV_PCT(100));
        } else {
            lv_obj_set_flex_grow(queue, 1);
            lv_obj_set_flex_grow(start, 1);
            lv_obj_set_width(queue, 0);
            lv_obj_set_width(start, 0);
        }
        ps_ui_button_fit(queue);
        ps_ui_button_fit(start);
        char label[24];
        snprintf(label, sizeof(label), "Queue (%u)", (unsigned)ctx->model->queue_count);
        m3e_button_set_label(queue, label);
        lv_obj_add_event_cb(queue, browse_pressed, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(start, start_next_pressed, LV_EVENT_CLICKED, (void *)ctx);
        return card.card;
    }

    lv_obj_t *preview = ps_ui_col(card.body);
    lv_obj_set_width(preview, LV_PCT(100));
    lv_obj_set_flex_grow(preview, 1);
    lv_obj_set_flex_align(preview, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    const char *hash = ctx->model->file_count > 0 ? ctx->model->files[0].thumbnail : "";
    if (hash && hash[0] != '\0')
        ps_ui_thumb(preview, hash, thumb);
    else
        ps_ui_cube(preview, thumb);

    const char *name =
        ctx->model->file_count > 0 ? ctx->model->files[0].name : ctx->model->snap.filename;
    lv_obj_t *file = ps_ui_label(card.body, name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(file, LV_PCT(100));
    ps_ui_text_font(file, &lv_font_montserrat_10);
    ps_ui_fit(file);
    ps_ui_text_center(file);

    char meta[96];
    meta_text(meta, sizeof(meta), ctx);
    lv_obj_t *sub = ps_ui_label(card.body, meta, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(sub, LV_PCT(100));
    ps_ui_text_font(sub, &lv_font_montserrat_10);
    ps_ui_fit(sub);
    ps_ui_text_center(sub);

    lv_obj_t *actions = stacked ? ps_ui_col(card.body) : ps_ui_row(card.body);
    lv_obj_set_width(actions, LV_PCT(100));
    ps_ui_pad(actions, 0, 2, 2);
    lv_obj_t *queue = m3e_button_create(actions, "Queue", M3E_BUTTON_TONAL);
    lv_obj_t *start = m3e_button_create(actions, "Start Next", M3E_BUTTON_FILLED);
    ps_ui_dense(queue);
    ps_ui_dense(start);
    lv_obj_set_height(queue, 24);
    lv_obj_set_height(start, 24);
    ps_ui_button_fit(queue);
    ps_ui_button_fit(start);
    if (stacked) {
        lv_obj_set_width(queue, LV_PCT(100));
        lv_obj_set_width(start, LV_PCT(100));
    } else {
        lv_obj_set_flex_grow(queue, 1);
        lv_obj_set_flex_grow(start, 1);
        lv_obj_set_width(queue, 0);
        lv_obj_set_width(start, 0);
    }
    char queue_label[24];
    snprintf(queue_label, sizeof(queue_label), "Queue (%u)", (unsigned)ctx->model->queue_count);
    m3e_button_set_label(queue, queue_label);
    lv_obj_add_event_cb(queue, browse_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(start, start_next_pressed, LV_EVENT_CLICKED, (void *)ctx);
    return card.card;
}

lv_obj_t *ps_home_library_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    return library_build(parent, ctx, false);
}

lv_obj_t *ps_home_library_strip(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    return library_build(parent, ctx, true);
}

static void close_dialog(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void power_reboot(void *user_data) {
    (void)user_data;
    (void)ps_ui_intent_submit(ps_intent_host_reboot());
}

static void power_shutdown(void *user_data) {
    (void)user_data;
    (void)ps_ui_intent_submit(ps_intent_host_shutdown());
}

static void firmware_restart(lv_event_t *e) {
    (void)ps_ui_intent_submit(ps_intent_firmware_restart());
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
    lv_obj_t *dialog = m3e_modal_create(parent, "Power");
    lv_obj_t *body = m3e_modal_body(dialog);
    const ps_ui_model *model = ps_ui_model_get();
    bool busy = model && ps_print_state_is_active(model->snap.state);
    if (busy) {
        lv_obj_t *why =
            ps_ui_caption(body, "Host actions are rejected while printing", M3E_ROLE_ERROR);
        lv_obj_set_width(why, LV_PCT(100));
    }
    lv_obj_t *column = ps_ui_col(body);
    lv_obj_set_width(column, LV_PCT(100));
    lv_obj_t *fw = m3e_button_create(column, "Firmware restart", M3E_BUTTON_OUTLINED);
    lv_obj_set_width(fw, LV_PCT(100));
    lv_obj_add_event_cb(fw, firmware_restart, LV_EVENT_CLICKED, dialog);
    lv_obj_t *reboot = m3e_button_create(column, "Reboot host", M3E_BUTTON_OUTLINED);
    lv_obj_set_width(reboot, LV_PCT(100));
    lv_obj_add_event_cb(reboot, reboot_confirm, LV_EVENT_CLICKED, dialog);
    lv_obj_t *off = m3e_button_create(column, "Shutdown host", M3E_BUTTON_DANGER);
    lv_obj_set_width(off, LV_PCT(100));
    lv_obj_add_event_cb(off, shutdown_confirm, LV_EVENT_CLICKED, dialog);
    if (busy) {
        lv_obj_add_state(fw, LV_STATE_DISABLED);
        lv_obj_add_state(reboot, LV_STATE_DISABLED);
        lv_obj_add_state(off, LV_STATE_DISABLED);
    }
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_add_event_cb(m3e_button_create(footer, "Close", M3E_BUTTON_TEXT), close_dialog,
                        LV_EVENT_CLICKED, dialog);
}
