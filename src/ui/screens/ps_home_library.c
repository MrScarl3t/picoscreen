/*
 * Purpose: Home library card: preview, filename, queue meta, and print actions.
 * Ownership: Creates children under the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; the thumbnail comes from the shared cache.
 * Related: ui/screens/ps_home.c, ui/ps_ui_thumb.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_home_library.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens_ids.h"

static const char *job_name(const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    if (m->snap.filename[0] != '\0')
        return m->snap.filename;
    if (m->file_count > 0 && m->files[0].name[0] != '\0')
        return m->files[0].name;
    return "";
}

static bool last_file_available(const ps_ui_ctx *ctx) {
    return ctx->model->history_count > 0 && ctx->model->history[0].name[0] != '\0';
}

static void files_pressed(lv_event_t *e) {
    (void)e;
    ps_ui_show_screen(PS_SCREEN_ID_print);
}

/* Reuses the print-confirm modal, so a reprint can still be queued. */
static void reprint_pressed(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    if (!last_file_available(ctx))
        return;
    ps_modal_print(ps_ui_layer(), ctx->model->history[0].name);
}

static const char *job_thumb(const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    if (m->current_thumbnail[0] != '\0')
        return m->current_thumbnail;
    if (m->file_count > 0 && m->files[0].thumbnail[0] != '\0')
        return m->files[0].thumbnail;
    return "";
}

/* Wrapper is only created when the current job has a thumbnail key. */
static lv_obj_t *preview_add(lv_obj_t *parent, const ps_ui_ctx *ctx, int32_t size) {
    const char *key = job_thumb(ctx);
    if (key[0] == '\0')
        return NULL;
    lv_obj_t *wrap = ps_ui_col(parent);
    lv_obj_set_size(wrap, size, size);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_transparent(wrap);
    ps_thumb_view view;
    if (ps_thumb_cache_get(ps_ui_thumb_cache(), key, &view))
        ps_ui_thumb(wrap, key, size);
    else
        ps_ui_cube(wrap, size);
    return wrap;
}

static void meta_text(char *out, size_t cap, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    const char *mat = "PLA";
    if (m->file_count > 0 && m->files[0].filament_type[0])
        mat = m->files[0].filament_type;
    else if (m->color_count > 0 && m->active_color < m->color_count)
        mat = m->colors[m->active_color];
    if (m->current_meta_valid && m->current_estimated_s > 0) {
        unsigned est = m->current_estimated_s / 60u;
        if (m->current_filament_g > 0)
            snprintf(out, cap, "%uh %02um " LV_SYMBOL_BULLET " %ug " LV_SYMBOL_BULLET " %s",
                     est / 60, est % 60, (unsigned)m->current_filament_g, mat);
        else
            snprintf(out, cap, "%uh %02um " LV_SYMBOL_BULLET " %s", est / 60, est % 60, mat);
        return;
    }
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

static void name_and_meta(lv_obj_t *parent, const ps_ui_ctx *ctx, const lv_font_t *name_font,
                          bool centered) {
    const char *name = job_name(ctx);
    lv_obj_t *file = ps_ui_label(parent, name[0] ? name : "No file selected", M3E_TEXT_LABEL,
                                 name[0] ? M3E_ROLE_ON_SURFACE : M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(file, LV_PCT(100));
    ps_ui_text_font(file, name_font);
    ps_ui_fit(file);
    if (centered)
        ps_ui_text_center(file);

    char meta[96];
    meta_text(meta, sizeof(meta), ctx);
    lv_obj_t *sub = ps_ui_label(parent, meta, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(sub, LV_PCT(100));
    ps_ui_text_font(sub, &lv_font_montserrat_10);
    ps_ui_fit(sub);
    if (centered)
        ps_ui_text_center(sub);
}

static void action_buttons(lv_obj_t *parent, const ps_ui_ctx *ctx, bool row, int32_t height) {
    lv_obj_t *actions = row ? ps_ui_row(parent) : ps_ui_col(parent);
    lv_obj_set_width(actions, row ? 190 : LV_PCT(100));
    ps_ui_pad(actions, 0, 2, 4);
    lv_obj_t *files = m3e_button_create(actions, "Print Files", M3E_BUTTON_TONAL);
    lv_obj_t *reprint = m3e_button_create(actions, "Reprint Last", M3E_BUTTON_FILLED);
    ps_ui_dense(files);
    ps_ui_dense(reprint);
    lv_obj_set_height(files, height);
    lv_obj_set_height(reprint, height);
    ps_ui_button_fit(files);
    ps_ui_button_fit(reprint);
    if (row) {
        lv_obj_set_flex_grow(files, 1);
        lv_obj_set_width(files, 0);
        lv_obj_set_flex_grow(reprint, 1);
        lv_obj_set_width(reprint, 0);
    } else {
        lv_obj_set_width(files, LV_PCT(100));
        lv_obj_set_width(reprint, LV_PCT(100));
    }
    lv_obj_add_event_cb(files, files_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(reprint, reprint_pressed, LV_EVENT_CLICKED, (void *)ctx);
    if (!last_file_available(ctx))
        lv_obj_add_state(reprint, LV_STATE_DISABLED);
}

static lv_obj_t *library_strip(lv_obj_t *parent, const ps_ui_ctx *ctx, int32_t disp_w) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, 4, 2, 0);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 0, 6);

    (void)preview_add(card.body, ctx, 56);
    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    name_and_meta(info, ctx, &lv_font_montserrat_12, false);
    action_buttons(card.body, ctx, disp_w > 480, 34);
    return card.card;
}

static lv_obj_t *library_card(lv_obj_t *parent, const ps_ui_ctx *ctx, int32_t disp_w) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, 4, 2, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    bool stacked = disp_w <= 480;
    lv_obj_t *preview = preview_add(card.body, ctx, disp_w >= 800 ? 72 : 30);
    if (preview)
        lv_obj_set_flex_grow(preview, 1);
    name_and_meta(card.body, ctx, &lv_font_montserrat_10, true);
    action_buttons(card.body, ctx, !stacked, stacked ? 24 : 26);
    return card.card;
}

lv_obj_t *ps_home_library_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_display_t *disp = lv_display_get_default();
    return library_card(parent, ctx, lv_display_get_horizontal_resolution(disp));
}

lv_obj_t *ps_home_library_strip(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_display_t *disp = lv_display_get_default();
    return library_strip(parent, ctx, lv_display_get_horizontal_resolution(disp));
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
