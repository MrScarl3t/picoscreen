/*
 * Purpose: Renders the USB drive tab body: title/mount, file rows, start or empty state.
 * Ownership: Creates widgets under the caller's parent; no retained module state.
 * Threading: Single UI thread only.
 * Lifetime: Borrows bounded usb_files entries from the UI model; widgets LVGL-owned.
 * Related: ui/screens/ps_print.c, ui/screens/ps_print_usb.h, ui/screens/ps_modals.h
 */
#include "ui/screens/ps_print_usb.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

static bool can_print(const ps_ui_model *m) {
    return m && m->control_enabled && m->link_state != PS_LINK_DISCONNECTED &&
           m->link_state != PS_LINK_CONNECTING;
}

static const char *control_caption(const ps_ui_model *m) {
    if (!m || !m->control_enabled)
        return "Read-only session - printing disabled";
    if (m->link_state == PS_LINK_DISCONNECTED || m->link_state == PS_LINK_CONNECTING)
        return "Printer offline - printing unavailable";
    return NULL;
}

static void print_pressed(lv_event_t *e) {
    const ps_ui_file *file = lv_event_get_user_data(e);
    const ps_ui_model *m = ps_ui_model_get();
    lv_event_stop_bubbling(e);
    if (!file || !can_print(m))
        return;
    ps_modal_print(ps_ui_layer(), file->path[0] != '\0' ? file->path : file->name);
}

static void append_part(char *buf, size_t cap, const char *part) {
    size_t len;
    if (!buf || cap == 0 || !part || part[0] == '\0')
        return;
    len = strlen(buf);
    if (len == 0)
        snprintf(buf, cap, "%s", part);
    else if (len + 3 < cap)
        snprintf(buf + len, cap - len, " - %s", part);
}

static void meta_text(const ps_ui_file *file, char *buf, size_t cap) {
    char part[32];
    if (!buf || cap == 0)
        return;
    buf[0] = '\0';
    if (!file)
        return;
    if (file->filament_type[0] != '\0')
        append_part(buf, cap, file->filament_type);
    if (file->grams > 0.05f) {
        snprintf(part, sizeof(part), "%.0f g", (double)file->grams);
        append_part(buf, cap, part);
    }
    if (file->size >= 1024u * 1024u) {
        snprintf(part, sizeof(part), "%.1f MB", (double)file->size / (1024.0 * 1024.0));
        append_part(buf, cap, part);
    } else if (file->size >= 1024u) {
        snprintf(part, sizeof(part), "%u KB", (unsigned)(file->size / 1024u));
        append_part(buf, cap, part);
    } else if (file->size > 0) {
        snprintf(part, sizeof(part), "%u B", (unsigned)file->size);
        append_part(buf, cap, part);
    }
    if (file->minutes > 0) {
        if (file->minutes >= 60u)
            snprintf(part, sizeof(part), "%uh %02um", file->minutes / 60u, file->minutes % 60u);
        else
            snprintf(part, sizeof(part), "%um", file->minutes);
        append_part(buf, cap, part);
    }
}

static void empty_state(lv_obj_t *parent, const char *text) {
    lv_obj_t *label = ps_ui_label(parent, text, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
}

static void header(lv_obj_t *parent, const ps_ui_model *m) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(2));
    lv_obj_t *title = ps_ui_label(row, "USB drive", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    ps_ui_single_line(title);
    if (m->usb_mount[0] == '\0')
        return;
    lv_obj_t *mount = ps_ui_caption(row, m->usb_mount, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_flex_grow(mount, 1);
    lv_obj_set_width(mount, 0);
    ps_ui_text_font(mount, &lv_font_montserrat_10);
    ps_ui_single_line(mount);
}

static lv_obj_t *file_row(lv_obj_t *parent, const ps_ui_file *file, bool enabled) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, 60);
    ps_ui_pad(card.card, 2, 0, m3e_space(1));
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    lv_obj_t *name = ps_ui_label(info, file->name[0] ? file->name : file->path, M3E_TEXT_LABEL,
                                 M3E_ROLE_ON_SURFACE);
    ps_ui_fit(name);
    char meta[96];
    meta_text(file, meta, sizeof(meta));
    if (meta[0] != '\0') {
        lv_obj_t *line = ps_ui_caption(info, meta, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(line, LV_PCT(100));
        ps_ui_text_font(line, &lv_font_montserrat_10);
        ps_ui_fit(line);
    }

    lv_obj_t *print = m3e_button_create(card.body, "Print", M3E_BUTTON_PILL);
    lv_obj_set_size(print, 76, 32);
    ps_ui_button_fit(print);
    lv_obj_set_ext_click_area(print, 8);
    lv_obj_add_event_cb(print, print_pressed, LV_EVENT_CLICKED, (void *)file);
    if (!enabled)
        lv_obj_add_state(print, LV_STATE_DISABLED);
    lv_obj_add_event_cb(card.card, print_pressed, LV_EVENT_CLICKED, (void *)file);
    return card.card;
}

lv_obj_t *ps_print_usb_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx ? ctx->model : NULL;
    lv_obj_t *body = ps_ui_col(parent);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    ps_ui_pad(body, 0, m3e_space(1), 0);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    if (!m || !m->usb_present) {
        empty_state(body, "USB drive disconnected");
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
        empty_state(body, "No files on USB drive");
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
    bool enabled = can_print(m);
    for (uint8_t i = 0; i < m->usb_file_count && i < PS_UI_USB_FILES_MAX; i++)
        (void)file_row(list, &m->usb_files[i], enabled);
    return body;
}
