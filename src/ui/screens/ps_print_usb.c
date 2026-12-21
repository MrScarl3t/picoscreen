/*
 * Purpose: Renders the USB drive tab body: toolbar, media file rows, and action popup entry.
 * Ownership: Creates widgets under the caller's parent; no retained module state.
 * Threading: Single UI thread only.
 * Lifetime: Borrows bounded usb_files entries from the UI model; widgets LVGL-owned.
 * Related: ui/screens/ps_print.c, ui/screens/ps_print_usb.h, ui/screens/ps_modals.h
 */
#include "ui/screens/ps_print_usb.h"

#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_actions.h"

static const char *control_caption(const ps_ui_model *m) {
    if (!m || !m->control_enabled)
        return "Read-only session - printing disabled";
    if (m->link_state == PS_LINK_DISCONNECTED || m->link_state == PS_LINK_CONNECTING)
        return "Printer offline - printing unavailable";
    return NULL;
}

static void open_pressed(lv_event_t *e) {
    const ps_ui_file *file = lv_event_get_user_data(e);
    const char *path;
    const char *display;
    if (!file)
        return;
    path = file->path[0] != '\0' ? file->path : file->name;
    display = file->name[0] != '\0' ? file->name : path;
    ps_modal_usb_file(ps_ui_layer(), path, display);
}

static void eject_pressed(lv_event_t *e) {
    lv_event_stop_bubbling(e);
    if (!ps_print_action_can_eject(ps_ui_model_get()) ||
        !ps_ui_request_action(PS_UI_ACTION_EJECT_USB, 0)) {
        ps_ui_toast_show("Could not safely unmount USB drive", 3000, true);
        return;
    }
    ps_ui_toast_show("USB unmount requested", 2400, false);
}

static void refresh_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *model = ps_ui_model_get();
    if (model->link_state != PS_LINK_LIVE || model->usb_refreshing)
        return;
    ps_ui_notify_setting(PS_UI_SETTING_USB_REFRESH, 0);
}

static void header(lv_obj_t *parent, const ps_ui_model *m) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(2));
    lv_obj_t *title = ps_ui_label(row, "USB drive", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    ps_ui_single_line(title);
    lv_obj_t *status = ps_ui_caption(
        row,
        ps_print_action_can_eject(m)
            ? ""
            : (!m->control_enabled ? "Read-only"
               : (m->link_state == PS_LINK_DISCONNECTED || m->link_state == PS_LINK_CONNECTING)
                   ? "Offline"
                   : "Busy printing"),
        M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_flex_grow(status, 1);
    lv_obj_set_width(status, 0);
    ps_ui_text_font(status, &lv_font_montserrat_10);
    ps_ui_text_center(status);
    lv_obj_t *eject = ps_print_action_button(row, "Eject USB", M3E_BUTTON_TONAL);
    lv_obj_set_size(eject, 104, 32);
    lv_obj_set_ext_click_area(eject, 8);
    lv_obj_add_event_cb(eject, eject_pressed, LV_EVENT_CLICKED, NULL);
    if (!ps_print_action_can_eject(m))
        lv_obj_add_state(eject, LV_STATE_DISABLED);
    lv_obj_t *refresh = ps_print_action_button(row, PS_UI_TR(refresh), M3E_BUTTON_OUTLINED);
    lv_obj_set_size(refresh, 86, 32);
    lv_obj_set_ext_click_area(refresh, 8);
    lv_obj_add_event_cb(refresh, refresh_pressed, LV_EVENT_CLICKED, NULL);
    if (m->link_state != PS_LINK_LIVE || m->usb_refreshing)
        lv_obj_add_state(refresh, LV_STATE_DISABLED);
}

static lv_obj_t *file_row(lv_obj_t *parent, const ps_ui_file *file, bool compact) {
    int32_t thumb = compact ? 52 : 64;
    char meta[160];
    ps_card_parts card = ps_print_media_card(parent);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, thumb + m3e_space(4));
    ps_ui_pad(card.card, m3e_space(1), 0, 0);
    lv_obj_set_hidden(card.header, true);
    lv_obj_set_hidden(card.footer, true);
    ps_ui_card_fill(&card);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 0, m3e_space(2));
    (void)ps_ui_thumb(card.body, file->thumbnail, thumb);

    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    ps_ui_pad(info, 0, m3e_space(1), 0);
    lv_obj_t *name = ps_ui_label(info, file->name[0] ? file->name : file->path, M3E_TEXT_LABEL,
                                 M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    ps_ui_text_font(name, &lv_font_montserrat_12);
    ps_ui_fit(name);
    ps_print_action_meta_text(file, meta, sizeof(meta));
    if (meta[0] != '\0') {
        lv_obj_t *line = ps_ui_label(info, meta, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(line, LV_PCT(100));
        ps_ui_text_font(line, &lv_font_montserrat_10);
        ps_ui_fit(line);
    }
    lv_obj_add_event_cb(card.card, open_pressed, LV_EVENT_CLICKED, (void *)file);
    ps_print_media_bind(card.card);
    return card.card;
}

lv_obj_t *ps_print_usb_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx ? ctx->model : NULL;
    bool compact = m3e_tokens_compact();
    lv_obj_t *body = ps_ui_col(parent);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    ps_ui_pad(body, 0, m3e_space(1), 0);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    if (!m || !m->usb_present) {
        ps_ui_text_center(ps_ui_empty_state(body, PS_UI_TR(usb_disconnected)));
        return body;
    }
    header(body, m);
    const char *note = control_caption(m);
    if (note) {
        lv_obj_t *caption = ps_ui_caption(body, note, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(caption, LV_PCT(100));
        ps_ui_fit(caption);
        ps_ui_text_font(caption, &lv_font_montserrat_10);
    }
    if (m->usb_file_count == 0) {
        ps_ui_text_center(ps_ui_empty_state(body, PS_UI_TR(usb_empty)));
        return body;
    }
    lv_obj_t *list = lv_obj_create(body);
    lv_obj_set_scrollable(list, true);
    lv_obj_set_width(list, LV_PCT(100));
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    ps_ui_transparent(list);
    ps_ui_pad(list, 0, m3e_space(1), 0);
    for (uint8_t i = 0; i < m->usb_file_count && i < PS_UI_USB_FILES_MAX; i++)
        (void)file_row(list, &m->usb_files[i], compact);
    return body;
}
