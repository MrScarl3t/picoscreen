/*
 * Purpose: Implements shared Print/USB path safety, action gating, and delete modal.
 * Ownership: Module owns one static pending delete path and active dialog pointer.
 * Threading: Single UI thread only; callbacks fire from LVGL events.
 * Lifetime: Static bounded buffers; modal self-deletes and clears the pointer.
 * Related: ui/screens/ps_print_actions.h, ui/ps_ui_intent.h, ui/widgets/ps_ui_modal.h
 */
#include "ui/screens/ps_print_actions.h"

#include <stdio.h>
#include <string.h>

#include "core/ps_intent.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#define META_DOT " \xE2\x80\xA2 "

static char s_delete_path[PS_INTENT_PATH_MAX];
static lv_obj_t *s_delete_dialog;

static char lower_char(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool ends_with_ci(const char *text, const char *suffix) {
    size_t tlen;
    size_t slen;
    if (!text || !suffix)
        return false;
    tlen = strlen(text);
    slen = strlen(suffix);
    if (slen == 0 || slen > tlen)
        return false;
    for (size_t i = 0; i < slen; i++) {
        if (lower_char(text[tlen - slen + i]) != lower_char(suffix[i]))
            return false;
    }
    return true;
}

static bool safe_relative(const char *path) {
    size_t segment = 0;
    if (!path || path[0] == '\0')
        return false;
    for (size_t i = 0;; i++) {
        char c = path[i];
        if (c == '\0' || c == '/') {
            size_t len = i - segment;
            if (len == 0 || (len == 1 && path[segment] == '.') ||
                (len == 2 && path[segment] == '.' && path[segment + 1] == '.'))
                return false;
            if (c == '\0')
                break;
            segment = i + 1;
            continue;
        }
        unsigned char value = (unsigned char)c;
        if (value < 0x20u || value == 0x7fu || c == '\\' || c == '"' || c == ':')
            return false;
    }
    return true;
}

static bool normalize_relative(char *out, size_t cap, const char *root, const char *raw) {
    size_t root_len;
    int written;
    if (!out || cap == 0 || !root || root[0] == '\0' || !raw)
        return false;
    out[0] = '\0';
    root_len = strlen(root);
    while (*raw == '/')
        raw++;
    if (strncmp(raw, root, root_len) == 0 && raw[root_len] == '/')
        raw += root_len + 1;
    if (!safe_relative(raw))
        return false;
    written = snprintf(out, cap, "%s", raw);
    if (written < 0 || (size_t)written >= cap) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool ps_print_action_path(char *out, size_t cap, const char *root, const char *relative) {
    char rel[PS_INTENT_PATH_MAX];
    int written;
    if (!out || cap == 0 || !root || root[0] == '\0')
        return false;
    out[0] = '\0';
    if (!normalize_relative(rel, sizeof(rel), root, relative))
        return false;
    written = snprintf(out, cap, "%s/%s", root, rel);
    if (written < 0 || (size_t)written >= cap) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool ps_print_action_copy_paths(char *source, size_t source_cap, char *dest, size_t dest_cap,
                                const char *relative) {
    char rel[PS_INTENT_PATH_MAX];
    int source_len;
    int dest_len;
    if (!source || !dest || !normalize_relative(rel, sizeof(rel), "usb", relative))
        return false;
    source_len = snprintf(source, source_cap, "usb/%s", rel);
    dest_len = snprintf(dest, dest_cap, "gcodes/%s", rel);
    if (source_len < 0 || (size_t)source_len >= source_cap || dest_len < 0 ||
        (size_t)dest_len >= dest_cap) {
        if (source && source_cap)
            source[0] = '\0';
        if (dest && dest_cap)
            dest[0] = '\0';
        return false;
    }
    return true;
}

bool ps_print_action_is_gcode(const char *path) {
    if (!path || path[0] == '\0')
        return false;
    return ends_with_ci(path, ".gcode") || ends_with_ci(path, ".gco") || ends_with_ci(path, ".g");
}

static bool link_ready(const ps_ui_model *model) {
    return model && model->control_enabled && model->link_state == PS_LINK_LIVE &&
           !model->link_stale;
}

static bool print_busy(const ps_ui_model *model) {
    return model &&
           (model->snap.state == PS_PRINT_PRINTING || model->snap.state == PS_PRINT_PAUSED);
}

bool ps_print_action_can_control(const ps_ui_model *model) {
    return link_ready(model);
}

bool ps_print_action_can_start(const ps_ui_model *model, const char *path) {
    if (!link_ready(model) || print_busy(model) || !ps_print_action_is_gcode(path))
        return false;
    return (model->caps.flags & PS_CAP_VIRTUAL_SDCARD) != 0u;
}

bool ps_print_action_can_queue(const ps_ui_model *model, const char *path) {
    if (!link_ready(model) || print_busy(model) || !ps_print_action_is_gcode(path))
        return false;
    return ps_ui_queue_available(model);
}

bool ps_print_action_can_delete(const ps_ui_model *model) {
    if (!link_ready(model) || print_busy(model))
        return false;
    return model->snap.state != PS_PRINT_UNKNOWN;
}

bool ps_print_action_can_copy(const ps_ui_model *model) {
    return link_ready(model);
}

bool ps_print_action_can_eject(const ps_ui_model *model) {
    return link_ready(model) && !print_busy(model);
}

lv_obj_t *ps_print_action_button(lv_obj_t *parent, const char *label,
                                 ps_ui_m3_button_variant_t variant) {
    lv_obj_t *button = ps_ui_m3_button_create(parent, label, variant);
    lv_obj_t *text;
    if (!button)
        return NULL;
    ps_ui_button_fit(button);
    text = lv_obj_get_child(button, 0);
    if (text)
        ps_ui_text_font(text, &lv_font_montserrat_10);
    return button;
}

lv_obj_t *ps_print_action_sized_button(lv_obj_t *parent, const char *label,
                                       ps_ui_m3_button_variant_t variant, int32_t width,
                                       int32_t height) {
    lv_obj_t *button = ps_print_action_button(parent, label, variant);
    lv_obj_set_size(button, width, height);
    lv_obj_set_ext_click_area(button, 4);
    return button;
}

static void delete_confirmed(void *user_data) {
    char path[PS_INTENT_PATH_MAX];
    ps_command_intent intent;
    (void)user_data;
    snprintf(path, sizeof(path), "%s", s_delete_path);
    s_delete_path[0] = '\0';
    if (path[0] == '\0')
        return;
    intent = ps_intent_file_delete(path);
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void delete_dialog_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) == s_delete_dialog)
        s_delete_dialog = NULL;
}

void ps_print_action_confirm_delete(const char *relative_path, const char *display_name) {
    char path[PS_INTENT_PATH_MAX];
    char message[PS_INTENT_PATH_MAX + 48];
    const char *name;
    lv_obj_t *layer;
    if (!ps_print_action_path(path, sizeof(path), "gcodes", relative_path)) {
        ps_ui_toast_show(PS_UI_TR(invalid_file_path), 2400, true);
        return;
    }
    layer = ps_ui_layer();
    if (!layer || s_delete_dialog)
        return;
    snprintf(s_delete_path, sizeof(s_delete_path), "%s", path);
    name = (display_name && display_name[0] != '\0') ? display_name : path;
    snprintf(message, sizeof(message), PS_UI_TR(delete_file_format), name);
    s_delete_dialog =
        ps_ui_m3_confirm_dialog(layer, PS_UI_TR(delete_file_question), message, PS_UI_TR(delete),
                                PS_UI_TR(cancel), delete_confirmed, NULL);
    if (!s_delete_dialog) {
        s_delete_path[0] = '\0';
        return;
    }
    ps_ui_m3_modal_set_compact(s_delete_dialog, true);
    lv_obj_add_event_cb(s_delete_dialog, delete_dialog_deleted, LV_EVENT_DELETE, NULL);
}

ps_card_parts ps_print_media_card(lv_obj_t *parent, int32_t inset) {
    ps_card_parts card = ps_ui_card_std(parent, NULL, PS_UI_M3_CARD_STANDARD);
    ps_ui_pad_media_card(&card, inset);
    return card;
}

static void bind_tree(lv_obj_t *root) {
    uint32_t count = lv_obj_get_child_count(root);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(root, (int32_t)i);
        lv_obj_set_clickable(child, false);
        lv_obj_set_event_bubble(child, true);
        bind_tree(child);
    }
}

void ps_print_media_bind(lv_obj_t *root) {
    if (root)
        bind_tree(root);
}

static void append_meta(char *buf, size_t cap, const char *part) {
    size_t len;
    if (!buf || cap == 0 || !part || part[0] == '\0')
        return;
    len = strlen(buf);
    if (len == 0)
        snprintf(buf, cap, "%s", part);
    else if (len + 3 < cap)
        snprintf(buf + len, cap - len, "%s%s", META_DOT, part);
}

void ps_print_action_meta_text(const ps_ui_file *file, char *out, size_t cap) {
    char part[32];
    if (!out || cap == 0)
        return;
    out[0] = '\0';
    if (!file) {
        snprintf(out, cap, "%s", PS_UI_TR(ready_to_print));
        return;
    }
    if (file->minutes > 0) {
        if (file->minutes >= 60u)
            snprintf(part, sizeof(part), "%uh %02um", file->minutes / 60u, file->minutes % 60u);
        else
            snprintf(part, sizeof(part), "%um", file->minutes);
        append_meta(out, cap, part);
    }
    if (file->grams > 0.05f) {
        snprintf(part, sizeof(part), "%.0f g", (double)file->grams);
        append_meta(out, cap, part);
    }
    if (file->filament_type[0] != '\0')
        append_meta(out, cap, file->filament_type);
    if (file->size >= 1024u * 1024u) {
        snprintf(part, sizeof(part), "%.1f MB", (double)file->size / (1024.0 * 1024.0));
        append_meta(out, cap, part);
    } else if (file->size >= 1024u) {
        snprintf(part, sizeof(part), "%u KB", (unsigned)(file->size / 1024u));
        append_meta(out, cap, part);
    } else if (file->size > 0) {
        snprintf(part, sizeof(part), "%u B", (unsigned)file->size);
        append_meta(out, cap, part);
    }
    if (out[0] == '\0')
        snprintf(out, cap, "%s", PS_UI_TR(ready_to_print));
}
