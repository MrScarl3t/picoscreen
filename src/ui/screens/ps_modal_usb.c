/*
 * Purpose: USB tailored File Action popup: preview/metadata, Print, Copy, Cancel.
 * Ownership: Allocates one bounded callback state freed on dialog delete.
 * Threading: Single UI thread; callbacks fire in the LVGL loop.
 * Lifetime: Modal subtree and its state self-delete with the dialog.
 * Related: ui/screens/ps_modals.h, ps_modal_file.h, ui/ps_ui_intent.h, ps_print_actions.h
 */
#include <stdio.h>
#include <string.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_file.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_actions.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct {
    lv_obj_t *dialog;
    char target[PS_UI_PATH_MAX];
    char display[PS_FILENAME_MAX];
} usb_modal_state;

static bool usb_path_matches(const char *candidate, const char *raw, const char *canonical) {
    char normalized[PS_UI_PATH_MAX];
    if (!candidate || candidate[0] == '\0')
        return false;
    if (raw && strcmp(candidate, raw) == 0)
        return true;
    if (canonical && strcmp(candidate, canonical) == 0)
        return true;
    return canonical && ps_print_action_path(normalized, sizeof(normalized), "usb", candidate) &&
           strcmp(normalized, canonical) == 0;
}

static const ps_ui_file *find_usb_file(const ps_ui_model *model, const char *raw,
                                       const char *canonical, const char *display_name) {
    if (!model)
        return NULL;
    for (uint8_t i = 0; i < model->usb_file_count && i < PS_UI_USB_FILES_MAX; i++) {
        const ps_ui_file *file = &model->usb_files[i];
        if (usb_path_matches(file->path, raw, canonical) ||
            usb_path_matches(file->name, raw, canonical) ||
            (display_name &&
             (strcmp(file->name, display_name) == 0 || strcmp(file->path, display_name) == 0)))
            return file;
    }
    return NULL;
}

static bool can_print_usb(const ps_ui_model *model, const char *path) {
    return model && model->control_enabled && model->link_state != PS_LINK_DISCONNECTED &&
           model->link_state != PS_LINK_CONNECTING &&
           (model->caps.flags & PS_CAP_VIRTUAL_SDCARD) != 0 &&
           !ps_print_state_is_active(model->snap.state) && ps_print_action_is_gcode(path);
}

static void free_usb_state(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static void close_usb(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void usb_print_pressed(lv_event_t *e) {
    usb_modal_state *st = lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    if (!st || !can_print_usb(model, st->target))
        return;
    ps_err_t err = ps_ui_intent_submit(ps_intent_print_start_ex(st->target, false, false, false));
    if (err == PS_OK || err == PS_ERR_CONFIRM_REQUIRED)
        ps_ui_m3_modal_close(st->dialog);
}

static void usb_copy_pressed(lv_event_t *e) {
    usb_modal_state *st = lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    char source[PS_INTENT_PATH_MAX];
    char dest[PS_INTENT_PATH_MAX];
    if (!st || !ps_print_action_can_copy(model))
        return;
    if (!ps_print_action_is_gcode(st->target) ||
        !ps_print_action_copy_paths(source, sizeof(source), dest, sizeof(dest), st->target)) {
        ps_ui_toast_show(PS_UI_TR(usb_copy_unavailable), 2400, true);
        return;
    }
    ps_err_t err = ps_ui_intent_submit(ps_intent_file_copy(source, dest));
    if (err == PS_OK || err == PS_ERR_CONFIRM_REQUIRED)
        ps_ui_m3_modal_close(st->dialog);
}

void ps_modal_usb_file(lv_obj_t *parent, const char *path, const char *display_name) {
    const char *raw = (path && path[0] != '\0')                   ? path
                      : (display_name && display_name[0] != '\0') ? display_name
                                                                  : "";
    char canonical[PS_UI_PATH_MAX];
    const char *target;
    if (!parent || raw[0] == '\0')
        return;
    if (!ps_print_action_path(canonical, sizeof(canonical), "usb", raw))
        snprintf(canonical, sizeof(canonical), "%s", raw);
    target = canonical;
    const ps_ui_model *model = ps_ui_model_get();
    const ps_ui_file *file = find_usb_file(model, raw, target, display_name);
    const char *shown = (display_name && display_name[0] != '\0')
                            ? display_name
                            : (file && file->name[0] != '\0' ? file->name : raw);
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(usb_modal_title));
    if (!dialog)
        return;
    bool compact = ps_ui_m3_tokens_compact();
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(compact ? 1 : 2), ps_ui_m3_space(1));

    usb_modal_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    snprintf(st->target, sizeof(st->target), "%s", target);
    snprintf(st->display, sizeof(st->display), "%s", shown);
    lv_obj_add_event_cb(dialog, free_usb_state, LV_EVENT_DELETE, st);
    (void)ps_modal_file_head_create(body, file, st->display, ps_modal_file_preview_size());

    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_add_event_cb(cancel, close_usb, LV_EVENT_CLICKED, dialog);
    char source[PS_INTENT_PATH_MAX];
    char dest[PS_INTENT_PATH_MAX];
    bool can_copy =
        ps_print_action_can_copy(model) && ps_print_action_is_gcode(st->target) &&
        ps_print_action_copy_paths(source, sizeof(source), dest, sizeof(dest), st->target);
    lv_obj_t *copy =
        ps_modal_footer_button(dialog, PS_UI_TR(usb_copy_to_internal), PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_add_event_cb(copy, usb_copy_pressed, LV_EVENT_CLICKED, st);
    if (copy && !can_copy)
        lv_obj_add_state(copy, LV_STATE_DISABLED);
    lv_obj_t *print =
        ps_modal_footer_button(dialog, PS_UI_TR(usb_print_action), PS_UI_M3_BUTTON_FILLED);
    lv_obj_add_event_cb(print, usb_print_pressed, LV_EVENT_CLICKED, st);
    lv_obj_set_flex_grow(print, 1);
    if (print && !can_print_usb(model, st->target))
        lv_obj_add_state(print, LV_STATE_DISABLED);
    ps_modal_finish(dialog);
}
