/*
 * Purpose: Renders the capability-gated job queue and history tabs.
 * Ownership: Creates widgets under the caller's parent; no retained state.
 * Threading: Single UI thread only.
 * Lifetime: Uses bounded model arrays; no dynamic allocation.
 * Related: ui/screens/ps_print_files.c, ui/ps_ui_util.h
 */
#include "ui/screens/ps_print_screens.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

static void row_thumbnail(lv_obj_t *parent, const ps_ui_model *m, const char *filename) {
    if (!m->thumbnails)
        return;
    char key[PS_THUMB_KEY_MAX];
    ps_thumb_view view;
    ps_ui_job_thumb_key(key, sizeof(key), m->snap.printer.host, m->snap.printer.port, filename);
    const char *source = key;
    if (!ps_thumb_cache_get(ps_ui_thumb_cache(), key, &view)) {
        source = strcmp(m->snap.filename, filename) == 0 ? m->current_thumbnail : "";
        for (uint8_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++)
            if (strcmp(m->files[i].path, filename) == 0 && m->files[i].thumbnail[0]) {
                source = m->files[i].thumbnail;
                break;
            }
    }
    (void)ps_ui_thumb(parent, source, m3e_scale_px(40));
}

static void history_reprint(lv_event_t *e) {
    const ps_ui_history_item *item = lv_event_get_user_data(e);
    if (item && item->name[0] != '\0')
        ps_modal_print(ps_ui_layer(), item->name);
}

static void clear_queue(lv_event_t *event) {
    (void)event;
    const ps_ui_model *model = ps_ui_model_get();
    if (model->queue_count && model->link_state == PS_LINK_LIVE)
        (void)ps_ui_intent_submit(ps_intent_make(PS_INTENT_QUEUE_CLEAR));
}

static lv_obj_t *scroll_list(lv_obj_t *parent) {
    lv_obj_t *list = lv_obj_create(parent);
    lv_obj_set_width(list, LV_PCT(100));
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    ps_ui_transparent(list);
    ps_ui_pad(list, 0, m3e_space(2), 0);
    ps_ui_scrollbar_gutter(list);
    return list;
}

static lv_obj_t *build_queue(lv_obj_t *list, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    if (!ps_ui_queue_available(m)) {
        ps_ui_empty_state(list, "Job queue is not available on this printer");
        return list;
    }
    if (m->queue_count == 0) {
        ps_ui_empty_state(list, "Queue is empty - add files from the Files tab");
        return list;
    }
    for (uint8_t i = 0; i < m->queue_count && i < PS_UI_QUEUE_MAX; i++) {
        const ps_ui_queue_item *item = &m->queue[i];
        ps_card_parts card = ps_ui_card_std(list, NULL, M3E_CARD_STANDARD);
        lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_height(card.body, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(card.body, 0);
        lv_obj_set_hidden(card.header, true);
        lv_obj_set_hidden(card.footer, true);
        ps_ui_card_inset(&card, PS_UI_CARD_TIGHT);
        lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        char pos[8];
        snprintf(pos, sizeof(pos), "%u", (unsigned)(i + 1));
        lv_obj_t *badge = ps_ui_chip(card.body, pos, M3E_ROLE_SECONDARY_CONTAINER,
                                     M3E_ROLE_ON_SECONDARY_CONTAINER);
        (void)badge;
        row_thumbnail(card.body, m, item->name);
        lv_obj_t *info = ps_ui_col(card.body);
        lv_obj_set_flex_grow(info, 1);
        lv_obj_set_width(info, 0);
        lv_obj_t *name = ps_ui_label(info, item->name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_obj_set_width(name, LV_PCT(100));
        ps_ui_single_line(name);
        char meta[48];
        snprintf(meta, sizeof(meta), "%uh %02um", item->minutes / 60, item->minutes % 60);
        ps_ui_caption(info, meta, M3E_ROLE_ON_SURFACE_VARIANT);
    }
    return list;
}

static m3e_role_t status_role(const char *status) {
    if (strcmp(status, "completed") == 0)
        return M3E_ROLE_SUCCESS;
    if (strcmp(status, "cancelled") == 0 || strcmp(status, "failed") == 0 ||
        strcmp(status, "error") == 0)
        return M3E_ROLE_ERROR;
    return M3E_ROLE_SURFACE_CONTAINER_HIGH;
}

static m3e_role_t status_text_role(const char *status) {
    if (strcmp(status, "completed") == 0)
        return M3E_ROLE_ON_SUCCESS;
    if (strcmp(status, "cancelled") == 0 || strcmp(status, "failed") == 0 ||
        strcmp(status, "error") == 0)
        return M3E_ROLE_ON_ERROR;
    return M3E_ROLE_ON_SURFACE;
}

static lv_obj_t *build_history(lv_obj_t *list, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    if (!ps_ui_history_available(m)) {
        ps_ui_empty_state(list, "Print history is not available on this printer");
        return list;
    }
    if (m->history_count == 0) {
        ps_ui_empty_state(list, "No finished prints in history");
        return list;
    }
    for (uint8_t i = 0; i < m->history_count && i < PS_UI_HISTORY_MAX; i++) {
        const ps_ui_history_item *item = &m->history[i];
        ps_card_parts card = ps_ui_card_std(list, NULL, M3E_CARD_STANDARD);
        lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_height(card.body, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(card.body, 0);
        lv_obj_set_hidden(card.header, true);
        lv_obj_set_hidden(card.footer, true);
        ps_ui_card_inset(&card, PS_UI_CARD_TIGHT);
        lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        row_thumbnail(card.body, m, item->name);
        lv_obj_t *info = ps_ui_col(card.body);
        lv_obj_set_flex_grow(info, 1);
        lv_obj_set_width(info, 0);
        const char *leaf = strrchr(item->name, '/');
        lv_obj_t *name =
            ps_ui_label(info, leaf ? leaf + 1 : item->name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_obj_set_width(name, LV_PCT(100));
        ps_ui_single_line(name);
        char meta[64];
        snprintf(meta, sizeof(meta), "%uh %02um - %.1f g", item->minutes / 60, item->minutes % 60,
                 item->grams);
        ps_ui_caption(info, meta, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_t *chip = ps_ui_chip(card.body, item->status, status_role(item->status),
                                    status_text_role(item->status));
        (void)chip;
        lv_obj_t *reprint = m3e_button_create(card.body, PS_UI_TR(reprint), M3E_BUTTON_OUTLINED);
        ps_ui_dense(reprint);
        lv_obj_set_height(reprint, m3e_scale_px(28));
        lv_obj_set_width(reprint, LV_SIZE_CONTENT);
        lv_obj_add_event_cb(reprint, history_reprint, LV_EVENT_CLICKED, (void *)item);
    }
    return list;
}

lv_obj_t *ps_print_queue_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    return build_queue(scroll_list(parent), ctx);
}

lv_obj_t *ps_print_history_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    return build_history(scroll_list(parent), ctx);
}

lv_obj_t *ps_print_queue_history_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *wrap;
    if (!ps_ui_queue_available(ctx->model))
        return ps_print_history_page(parent, ctx);
    wrap = scroll_list(parent);
    lv_obj_t *header = ps_ui_row(wrap);
    lv_obj_set_width(header, LV_PCT(100));
    lv_obj_set_height(header, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_label(header, "Queue", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    if (ctx->model->queue_count > 0) {
        lv_obj_t *clear = m3e_button_create(header, PS_UI_TR(queue_clear), M3E_BUTTON_OUTLINED);
        lv_obj_set_height(clear, m3e_scale_px(28));
        ps_ui_dense(clear);
        lv_obj_set_state(clear, LV_STATE_DISABLED,
                         ctx->model->link_state != PS_LINK_LIVE || !ps_ui_intent_control());
        lv_obj_add_event_cb(clear, clear_queue, LV_EVENT_CLICKED, NULL);
    }
    (void)build_queue(wrap, ctx);
    ps_ui_label(wrap, PS_UI_TR(history), M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    (void)build_history(wrap, ctx);
    return wrap;
}
