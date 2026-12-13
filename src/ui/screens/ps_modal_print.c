/*
 * Purpose: Start Print confirmation with thumbnail, metadata, option toggles and queue/start.
 * Ownership: Allocates one bounded callback state freed on dialog delete.
 * Threading: Single UI thread; callbacks fire in the LVGL loop.
 * Lifetime: Modal subtree and its state self-delete with the dialog.
 * Related: ui/screens/ps_modals.h, ui/ps_ui_intent.h, libs/m3e/m3e_modal.h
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
#include "ui/screens/ps_modals.h"

typedef struct {
    lv_obj_t *dialog;
    char name[PS_FILENAME_MAX];
    bool mesh;
    bool level;
    bool purge;
} print_state;

static const ps_ui_file *find_file(const ps_ui_model *model, const char *path) {
    if (!model)
        return NULL;
    for (uint8_t i = 0; i < model->file_count; i++) {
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
    if (ps_ui_intent_submit(ps_intent_queue_add(st->name)) == PS_OK)
        m3e_modal_close(st->dialog);
    else
        ps_toast(ps_ui_layer(), "Queue is unavailable");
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
    if (ps_ui_intent_submit(ps_intent_print_start_ex(st->name, st->mesh, st->level, st->purge)) ==
        PS_OK)
        m3e_modal_close(st->dialog);
    else
        ps_toast(ps_ui_layer(), "Print start rejected");
}

static void close_print(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static lv_obj_t *file_preview(lv_obj_t *body, const ps_ui_file *file, int32_t size) {
    if (file && file->thumbnail[0] != '\0')
        return ps_ui_thumb(body, file->thumbnail, size);
    return ps_ui_cube(body, size);
}

void ps_modal_print(lv_obj_t *parent, const char *filename) {
    if (!parent || !filename || filename[0] == '\0')
        return;
    bool compact = m3e_tokens_compact();
    const ps_ui_model *model = ps_ui_model_get();
    const ps_ui_file *file = find_file(model, filename);
    lv_obj_t *dialog = ps_modal_open(parent, "Start Print");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, compact ? 6 : 10, compact ? 6 : 8);

    print_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    snprintf(st->name, sizeof(st->name), "%s", filename);
    lv_obj_add_event_cb(dialog, free_print_state, LV_EVENT_DELETE, st);

    bool printing = model && ps_print_state_is_active(model->snap.state);
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_width(head, LV_PCT(100));
    ps_ui_pad(head, 0, 0, compact ? 6 : 10);
    file_preview(head, file, compact ? 40 : 56);
    lv_obj_t *info = ps_ui_col(head);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    lv_obj_t *name =
        ps_ui_label(info, filename, compact ? M3E_TEXT_LABEL : M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    ps_ui_fit(name);
    char meta[96];
    if (file) {
        const char *type = file->filament_type[0] ? " / " : "";
        snprintf(meta, sizeof(meta), "%uh %02um / %.0f g%s%s", (unsigned)(file->minutes / 60u),
                 (unsigned)(file->minutes % 60u), (double)file->grams, type, file->filament_type);
    } else {
        snprintf(meta, sizeof(meta), "Ready to print");
    }
    lv_obj_t *meta_label = ps_ui_label(info, meta, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(meta_label);

    st->mesh = model && (model->caps.flags & PS_CAP_BED_MESH);
    st->level = model && (model->caps.flags & PS_CAP_GCODE_MOVE);
    st->purge = model && (model->caps.flags & PS_CAP_PURGE_LINE);
    lv_obj_t *chips = m3e_chip_bar_create(body);
    lv_obj_set_width(chips, LV_PCT(100));
    lv_obj_t *mesh = m3e_chip_bar_add(chips, "Bed Mesh", st->mesh, print_toggle, st);
    lv_obj_t *level = m3e_chip_bar_add(chips, "Level", st->level, print_toggle, st);
    lv_obj_t *purge = m3e_chip_bar_add(chips, "Purge Line", st->purge, print_toggle, st);
    lv_obj_t *toggles[3] = {mesh, level, purge};
    for (int i = 0; i < 3; i++) {
        if (!toggles[i])
            continue;
        ps_ui_dense(toggles[i]);
        lv_obj_set_height(toggles[i], compact ? 30 : 36);
    }

    lv_obj_t *status = NULL;
    if (printing) {
        char text[192];
        snprintf(text, sizeof(text), "%s %d%% - %.96s", ps_print_state_name(model->snap.state),
                 (int)(model->snap.progress * 100.0f), model->snap.filename);
        status = ps_ui_caption(body, text, M3E_ROLE_ERROR);
        lv_obj_set_width(status, LV_PCT(100));
        ps_ui_fit(status);
    }

    lv_obj_t *cancel = ps_modal_footer_button(dialog, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *queue = ps_modal_footer_button(dialog, "+ Queue", M3E_BUTTON_TONAL);
    lv_obj_t *start = ps_modal_footer_button(dialog, "Start Print", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_print, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(queue, queue_pressed, LV_EVENT_CLICKED, st);
    lv_obj_add_event_cb(start, print_start, LV_EVENT_CLICKED, st);
    lv_obj_set_flex_grow(start, 1);
    if (printing) {
        for (int i = 0; i < 3; i++)
            if (toggles[i])
                lv_obj_add_state(toggles[i], LV_STATE_DISABLED);
        lv_obj_add_state(queue, LV_STATE_DISABLED);
        lv_obj_add_state(start, LV_STATE_DISABLED);
    }
    if (!model || !(model->caps.flags & PS_CAP_VIRTUAL_SDCARD))
        lv_obj_add_state(start, LV_STATE_DISABLED);
    if (!model || !(model->caps.flags & PS_CAP_JOB_QUEUE))
        lv_obj_add_state(queue, LV_STATE_DISABLED);
    ps_modal_finish(dialog);
}
