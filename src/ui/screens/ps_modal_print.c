/*
 * Purpose: Unified File Action popup: preview, metadata, toggles, print/queue/delete/cancel.
 * Ownership: Allocates one bounded callback state freed on dialog delete.
 * Threading: Single UI thread; callbacks fire in the LVGL loop.
 * Lifetime: Modal subtree and its state self-delete with the dialog.
 * Related: ui/screens/ps_modals.h, ps_modal_file.h, ui/ps_ui_intent.h, ui/widgets/ps_ui_modal.h
 */
#include <stdio.h>
#include <string.h>

#include "m3_tpl_segmented_button.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_file.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_actions.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/widgets/ps_ui_widgets.h"

enum {
    PRINT_BED_MESH = 1u << 0,
    PRINT_LEVEL = 1u << 1,
    PRINT_PURGE_LINE = 1u << 2,
    PRINT_OPTION_COUNT = 3,
};

typedef struct {
    lv_obj_t *dialog;
    m3_tpl_segmented_button_state_t toggles;
    char target[PS_UI_PATH_MAX];
    char display[PS_FILENAME_MAX];
    char relative[PS_UI_PATH_MAX];
    uint32_t options;
    bool unsupported;
} print_state;

int32_t ps_modal_file_preview_size(void) {
    if (ps_ui_m3_tokens_compact())
        return ps_ui_m3_scale_px(88);
    lv_display_t *disp = lv_display_get_default();
    int32_t height = disp ? lv_display_get_vertical_resolution(disp) : 0;
    return ps_ui_m3_scale_px(ps_ui_m3_panel_dp(height) >= 600 ? 120 : 104);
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
    ps_ui_pad(head, 0, 0, ps_ui_m3_space(2));
    (void)preview_create(head, file, preview_size);
    lv_obj_t *info = ps_ui_col(head);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    ps_ui_pad(info, 0, ps_ui_m3_space(1), 0);
    title = (display_name && display_name[0] != '\0') ? display_name
            : (file && file->name[0] != '\0')         ? file->name
            : (file && file->path[0] != '\0')         ? file->path
                                                      : "";
    lv_obj_t *name = ps_ui_label(info, title, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    lv_label_set_long_mode(name, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(name, ps_ui_m3_font_base(12));
    ps_print_action_meta_text(file, meta, sizeof(meta));
    lv_obj_t *meta_label =
        ps_ui_label(info, meta, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(meta_label, LV_PCT(100));
    lv_label_set_long_mode(meta_label, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(meta_label, ps_ui_m3_font_base(10));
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
    print_state *st = lv_event_get_user_data(e);
    ps_ui_m3_untrack_timer(st->toggles.clock);
    m3_tpl_segmented_button_destroy(&st->toggles);
    lv_free(st);
}

static void queue_pressed(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    if (!st || st->unsupported || !ps_print_action_can_queue(model, st->target))
        return;
    ps_err_t err = ps_ui_intent_submit(ps_intent_queue_add(st->target));
    if (err == PS_OK || err == PS_ERR_CONFIRM_REQUIRED)
        ps_ui_m3_modal_close(st->dialog);
}

static uint32_t print_options_supported(const ps_ui_model *model) {
    uint32_t caps = model ? model->caps.flags : 0;
    return ((caps & PS_CAP_BED_MESH) ? PRINT_BED_MESH : 0u) |
           ((caps & PS_CAP_GCODE_MOVE) ? PRINT_LEVEL : 0u) |
           ((caps & PS_CAP_PURGE_LINE) ? PRINT_PURGE_LINE : 0u);
}

static void print_toggle(uint32_t selected, void *user) {
    print_state *st = user;
    const ps_ui_model *model = ps_ui_model_get();
    uint32_t allowed = !st->unsupported && ps_print_action_can_start(model, st->target)
                           ? print_options_supported(model)
                           : 0;
    st->options = (st->options & ~allowed) | (selected & allowed);
    if (selected != st->options) {
        m3_tpl_segmented_button_cfg_t cfg = st->toggles.cfg;
        cfg.selected = st->options;
        m3_tpl_segmented_button_sync(&st->toggles, &cfg);
    }
}

static void print_toggle_pressed(lv_event_t *e) {
    /* A suspended ripple cannot finish, so leave it idle while motion is off. */
    if (ps_ui_m3_motion_suspended())
        lv_event_stop_processing(e);
}

static void print_options_create(lv_obj_t *body, print_state *st, const ps_ui_model *model,
                                 bool can_print) {
    st->options = print_options_supported(model);
    lv_obj_update_layout(body);
    const m3_tpl_segmented_button_cfg_t cfg = {
        .items =
            {
                {.label = PS_UI_TR(bed_mesh),
                 .disabled = !can_print || !(st->options & PRINT_BED_MESH)},
                {.label = "Level", .disabled = !can_print || !(st->options & PRINT_LEVEL)},
                {.label = PS_UI_TR(purge_line),
                 .disabled = !can_print || !(st->options & PRINT_PURGE_LINE)},
            },
        .count = PRINT_OPTION_COUNT,
        .selected = st->options,
        .segment_width_dp =
            (uint16_t)LV_MAX(48, lv_obj_get_content_width(body) / PRINT_OPTION_COUNT),
        .multiple = true,
        .change = print_toggle,
        .user = st,
    };
    if (!m3_tpl_segmented_button_create(body, ps_ui_m3_context(), &st->toggles, &cfg))
        return;
    ps_ui_m3_track_timer(st->toggles.clock);
    for (size_t i = 0; i < cfg.count; ++i)
        lv_obj_add_event_cb(st->toggles.segments[i].touch, print_toggle_pressed,
                            LV_EVENT_PRESSED | LV_EVENT_PREPROCESS, NULL);
}

static void print_start(lv_event_t *e) {
    print_state *st = lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    if (!st || st->unsupported || !ps_print_action_can_start(model, st->target))
        return;
    uint32_t options = st->options & print_options_supported(model);
    ps_err_t err = ps_ui_intent_submit(
        ps_intent_print_start_ex(st->target, (options & PRINT_BED_MESH) != 0,
                                 (options & PRINT_LEVEL) != 0, (options & PRINT_PURGE_LINE) != 0));
    if (err == PS_OK || err == PS_ERR_CONFIRM_REQUIRED)
        ps_ui_m3_modal_close(st->dialog);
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
    ps_ui_m3_modal_close(dialog);
    ps_print_action_confirm_delete(relative, display);
}

static void close_print(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

void ps_modal_print(lv_obj_t *parent, const char *filename) {
    if (!parent || !filename || filename[0] == '\0')
        return;
    bool compact = ps_ui_m3_tokens_compact();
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
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(compact ? 1 : 2), ps_ui_m3_space(1));

    print_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        ps_ui_m3_modal_close(dialog);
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
    st->unsupported = ps_print_file_type_of(st->display) == PS_PRINT_FILE_UNKNOWN ||
                      !ps_print_action_is_gcode(st->target);
    if (!lv_obj_add_event_cb(dialog, free_print_state, LV_EVENT_DELETE, st)) {
        lv_free(st);
        ps_ui_m3_modal_close(dialog);
        return;
    }

    bool can_control = ps_print_action_can_control(model);
    bool can_print = !st->unsupported && ps_print_action_can_start(model, st->target);
    bool can_queue = !st->unsupported && ps_print_action_can_queue(model, st->target);
    bool printing = model && ps_print_state_is_active(model->snap.state);
    (void)ps_modal_file_head_create(body, file, st->display, ps_modal_file_preview_size());
    if (st->unsupported) {
        lv_obj_t *unsupported = ps_ui_caption(body, "Unsupported file type", PS_UI_M3_ROLE_ERROR);
        lv_obj_set_width(unsupported, LV_PCT(100));
        ps_ui_fit(unsupported);
    } else if (!can_control) {
        const char *note = (!model || !model->control_enabled) ? PS_UI_TR(read_only_session)
                           : model->link_stale                 ? PS_UI_TR(stale)
                                                               : PS_UI_TR(offline);
        lv_obj_t *locked = ps_ui_caption(body, note, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(locked, LV_PCT(100));
        ps_ui_fit(locked);
    }
    print_options_create(body, st, model, can_print);

    lv_obj_t *status = NULL;
    if (printing) {
        char text[192];
        snprintf(text, sizeof(text), "%s %d%% - %.96s", ps_print_state_name(model->snap.state),
                 (int)(model->snap.progress * 100.0f), model->snap.filename);
        status = ps_ui_caption(body, text, PS_UI_M3_ROLE_ERROR);
        lv_obj_set_width(status, LV_PCT(100));
        ps_ui_fit(status);
    }

    lv_obj_set_flex_flow(ps_ui_m3_modal_footer(dialog), LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_t *del =
        ps_modal_footer_button(dialog, PS_UI_TR(printer_delete), PS_UI_M3_BUTTON_OUTLINED);
    if (del) {
        lv_obj_t *face = ps_ui_m3_button_face(del);
        ps_ui_m3_num(del, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
        ps_ui_m3_num(face, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
        ps_ui_m3_num(face, LV_STYLE_BG_OPA, LV_OPA_10, LV_STATE_PRESSED);
        ps_ui_m3_num(face, LV_STYLE_BG_OPA, LV_OPA_TRANSP, LV_STATE_DISABLED);
        ps_ui_m3_role(face, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_ERROR, 0);
        ps_ui_m3_role(lv_obj_get_child(del, 0), LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ERROR, 0);
        lv_obj_add_event_cb(del, delete_pressed, LV_EVENT_CLICKED, st);
        char delete_path[PS_INTENT_PATH_MAX];
        if (!ps_print_action_can_delete(model) ||
            !ps_print_action_path(delete_path, sizeof(delete_path), "gcodes", st->relative))
            lv_obj_add_state(del, LV_STATE_DISABLED);
    }
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    if (cancel) {
        ps_ui_m3_role(lv_obj_get_child(cancel, 0), LV_STYLE_TEXT_COLOR,
                      PS_UI_M3_ROLE_ON_SURFACE_VARIANT, 0);
        lv_obj_add_event_cb(cancel, close_print, LV_EVENT_CLICKED, dialog);
    }
    if (ps_ui_queue_available(model)) {
        lv_obj_t *queue = ps_modal_footer_button(dialog, "+ Queue", PS_UI_M3_BUTTON_TONAL);
        if (queue) {
            lv_obj_add_event_cb(queue, queue_pressed, LV_EVENT_CLICKED, st);
            if (!can_queue)
                lv_obj_add_state(queue, LV_STATE_DISABLED);
        }
    }
    lv_obj_t *start = ps_modal_footer_button(dialog, "Print", PS_UI_M3_BUTTON_FILLED);
    if (start) {
        lv_obj_add_event_cb(start, print_start, LV_EVENT_CLICKED, st);
        lv_obj_set_flex_grow(start, 1);
        if (!can_print)
            lv_obj_add_state(start, LV_STATE_DISABLED);
    }
    ps_ui_pad(dialog, ps_ui_m3_scale_px(compact ? 16 : 24), ps_ui_m3_space(2), ps_ui_m3_space(2));
    ps_modal_finish(dialog);
}
