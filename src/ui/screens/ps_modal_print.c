/*
 * Purpose: Unified File Action popup: preview, metadata, toggles, print/queue/delete/cancel.
 * Ownership: Allocates one bounded callback state freed on dialog delete.
 * Threading: Single UI thread; callbacks fire in the LVGL loop.
 * Lifetime: Modal subtree and its state self-delete with the dialog.
 * Related: ui/screens/ps_modals.h, ps_modal_file.h, ui/ps_ui_intent.h, libs/m3e/m3e_modal.h
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_file.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_actions.h"
#include "ui/screens/ps_print_titles.h"

typedef struct {
    lv_obj_t *dialog;
    char target[PS_UI_PATH_MAX];
    char display[PS_FILENAME_MAX];
    char relative[PS_UI_PATH_MAX];
    bool mesh;
    bool level;
    bool purge;
    bool unsupported;
} print_state;

int32_t ps_modal_file_preview_size(void) {
    if (m3e_tokens_compact())
        return m3e_scale_px(88);
    lv_display_t *disp = lv_display_get_default();
    int32_t height = disp ? lv_display_get_vertical_resolution(disp) : 0;
    return m3e_scale_px(m3e_panel_dp(height) >= 600 ? 120 : 104);
}

static lv_obj_t *preview_create(lv_obj_t *parent, const ps_ui_file *file, int32_t size) {
    if (file && file->thumbnail[0] != '\0') {
        lv_obj_t *thumb = ps_ui_thumb(parent, file->thumbnail, size);
        if (thumb)
            return thumb;
    }
    return ps_ui_cube(parent, size);
}

lv_obj_t *ps_modal_file_head_create(lv_obj_t *parent, const ps_ui_file *file,
                                    const char *display_name, int32_t preview_size) {
    char meta[160];
    const char *title;
    lv_obj_t *head = ps_ui_row(parent);
    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_pad(head, 0, 0, m3e_space(2));
    (void)preview_create(head, file, preview_size);
    lv_obj_t *info = ps_ui_col(head);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    ps_ui_pad(info, 0, m3e_space(1), 0);
    title = (display_name && display_name[0] != '\0') ? display_name
            : (file && file->name[0] != '\0')         ? file->name
            : (file && file->path[0] != '\0')         ? file->path
                                                      : "";
    lv_obj_t *name = ps_ui_label(info, title, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    lv_label_set_long_mode(name, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(name, &lv_font_montserrat_12);
    ps_print_action_meta_text(file, meta, sizeof(meta));
    lv_obj_t *meta_label = ps_ui_label(info, meta, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(meta_label, LV_PCT(100));
    lv_label_set_long_mode(meta_label, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(meta_label, &lv_font_montserrat_10);
    return head;
}

static bool canonical_target(char *out, size_t cap, const char *raw) {
    char rooted[PS_INTENT_PATH_MAX];
    int written;
    if (!out || cap == 0 || !raw || raw[0] == '\0')
        return false;
    if (strncmp(raw, "usb/", 4) == 0)
        return ps_print_action_path(out, cap, "usb", raw);
    if (!ps_print_action_path(rooted, sizeof(rooted), "gcodes", raw))
        return false;
    written = snprintf(out, cap, "%s", rooted + (sizeof("gcodes/") - 1));
    if (written < 0 || (size_t)written >= cap) {
        out[0] = '\0';
        return false;
    }
    return true;
}

static void canonical_relative(char *out, size_t cap, const char *raw) {
    char rooted[PS_INTENT_PATH_MAX];
    int written;
    if (!out || cap == 0)
        return;
    if (raw && ps_print_action_path(rooted, sizeof(rooted), "gcodes", raw))
        written = snprintf(out, cap, "%s", rooted + (sizeof("gcodes/") - 1));
    else
        written = snprintf(out, cap, "%s", raw ? raw : "");
    if (written < 0 || (size_t)written >= cap)
        out[0] = '\0';
}

static const ps_ui_file *find_file(const ps_ui_model *model, const char *path) {
    if (!model || !path)
        return NULL;
    for (uint8_t i = 0; i < model->file_count && i < PS_UI_FILES_MAX; i++) {
        if (strcmp(model->files[i].name, path) == 0 || strcmp(model->files[i].path, path) == 0)
            return &model->files[i];
    }
    return NULL;
}

static void free_print_state(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static void queue_pressed(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    if (!st || st->unsupported)
        return;
    ps_err_t err = ps_ui_intent_submit(ps_intent_queue_add(st->target));
    if (err == PS_OK || err == PS_ERR_CONFIRM_REQUIRED)
        m3e_modal_close(st->dialog);
}

static void print_toggle(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    lv_obj_t *chip = lv_event_get_target(e);
    bool on = lv_obj_has_state(chip, LV_STATE_CHECKED);
    int index = (int)lv_obj_get_index(chip);
    if (index == 0)
        st->mesh = on;
    else if (index == 1)
        st->level = on;
    else
        st->purge = on;
}

static void print_start(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    if (!st || st->unsupported)
        return;
    ps_err_t err =
        ps_ui_intent_submit(ps_intent_print_start_ex(st->target, st->mesh, st->level, st->purge));
    if (err == PS_OK || err == PS_ERR_CONFIRM_REQUIRED)
        m3e_modal_close(st->dialog);
}

static void delete_pressed(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    char relative[PS_UI_PATH_MAX];
    char display[PS_FILENAME_MAX];
    lv_obj_t *dialog;
    if (!st || !ps_print_action_can_delete(model))
        return;
    snprintf(relative, sizeof(relative), "%s", st->relative);
    snprintf(display, sizeof(display), "%s", st->display);
    dialog = st->dialog;
    m3e_modal_close(dialog);
    ps_print_action_confirm_delete(relative, display);
}

static void close_print(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

void ps_modal_print(lv_obj_t *parent, const char *filename) {
    if (!parent || !filename || filename[0] == '\0')
        return;
    bool compact = m3e_tokens_compact();
    const ps_ui_model *model = ps_ui_model_get();
    char canonical[PS_INTENT_PATH_MAX];
    const char *target;
    const ps_ui_file *file;
    if (!canonical_target(canonical, sizeof(canonical), filename))
        snprintf(canonical, sizeof(canonical), "%s", filename);
    target = canonical;
    file = find_file(model, filename);
    if (!file)
        file = find_file(model, target);
    lv_obj_t *dialog = ps_modal_open(parent, "File Actions");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(compact ? 1 : 2), m3e_space(1));

    print_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    snprintf(st->target, sizeof(st->target), "%s", target);
    snprintf(st->display, sizeof(st->display), "%s",
             file && file->name[0] != '\0' ? file->name : filename);
    canonical_relative(st->relative, sizeof(st->relative),
                       file && file->path[0] != '\0'   ? file->path
                       : file && file->name[0] != '\0' ? file->name
                                                       : target);
    st->unsupported = ps_print_file_type_of(st->display) == PS_PRINT_FILE_UNKNOWN;
    lv_obj_add_event_cb(dialog, free_print_state, LV_EVENT_DELETE, st);

    (void)ps_modal_file_head_create(body, file, st->display, ps_modal_file_preview_size());
    if (st->unsupported) {
        lv_obj_t *unsupported = ps_ui_caption(body, "Unsupported file type", M3E_ROLE_ERROR);
        lv_obj_set_width(unsupported, LV_PCT(100));
        ps_ui_fit(unsupported);
    }
    bool printing = model && ps_print_state_is_active(model->snap.state);
    st->mesh = model && (model->caps.flags & PS_CAP_BED_MESH);
    st->level = model && (model->caps.flags & PS_CAP_GCODE_MOVE);
    st->purge = model && (model->caps.flags & PS_CAP_PURGE_LINE);
    lv_obj_t *chips = m3e_filter_bar_create(body);
    const char *labels[] = {PS_UI_TR(bed_mesh), "Level", PS_UI_TR(purge_line)};
    bool selected[] = {st->mesh, st->level, st->purge};
    lv_obj_t *toggles[3];
    for (int i = 0; i < 3; i++)
        toggles[i] = m3e_filter_bar_add(chips, labels[i], selected[i], print_toggle, st);

    lv_obj_t *status = NULL;
    if (printing) {
        char text[192];
        snprintf(text, sizeof(text), "%s %d%% - %.96s", ps_print_state_name(model->snap.state),
                 (int)(model->snap.progress * 100.0f), model->snap.filename);
        status = ps_ui_caption(body, text, M3E_ROLE_ERROR);
        lv_obj_set_width(status, LV_PCT(100));
        ps_ui_fit(status);
    }

    lv_obj_t *del = ps_modal_footer_button(dialog, PS_UI_TR(printer_delete), M3E_BUTTON_OUTLINED);
    lv_obj_add_event_cb(del, delete_pressed, LV_EVENT_CLICKED, st);
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), M3E_BUTTON_TEXT);
    lv_obj_add_event_cb(cancel, close_print, LV_EVENT_CLICKED, dialog);
    char delete_path[PS_INTENT_PATH_MAX];
    bool can_delete =
        ps_print_action_can_delete(model) &&
        ps_print_action_path(delete_path, sizeof(delete_path), "gcodes", st->relative);
    if (del && !can_delete)
        lv_obj_add_state(del, LV_STATE_DISABLED);
    lv_obj_t *queue = NULL;
    if (ps_ui_queue_available(model)) {
        queue = ps_modal_footer_button(dialog, "+ Queue", M3E_BUTTON_TONAL);
        if (queue)
            lv_obj_add_event_cb(queue, queue_pressed, LV_EVENT_CLICKED, st);
    }
    lv_obj_t *start = ps_modal_footer_button(dialog, "Print", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(start, print_start, LV_EVENT_CLICKED, st);
    lv_obj_set_flex_grow(start, 1);
    if (printing || st->unsupported) {
        for (int i = 0; i < 3; i++)
            if (toggles[i])
                lv_obj_add_state(toggles[i], LV_STATE_DISABLED);
        if (queue)
            lv_obj_add_state(queue, LV_STATE_DISABLED);
        lv_obj_add_state(start, LV_STATE_DISABLED);
    }
    if (!model || !(model->caps.flags & PS_CAP_VIRTUAL_SDCARD))
        lv_obj_add_state(start, LV_STATE_DISABLED);
    ps_modal_finish(dialog);
}
