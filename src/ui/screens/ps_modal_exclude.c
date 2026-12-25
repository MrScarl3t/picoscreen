/*
 * Purpose: Exclude Object modal with 2D build-plate map, object list, and confirmation.
 * Ownership: Creates one modal subtree under the layer; static pending object name.
 * Threading: Single UI thread only; callbacks fire in the LVGL loop.
 * Lifetime: Widgets self-delete; pending name is bounded static storage.
 * Related: ps_modal_exclude.h, ps_modals.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_modal_exclude.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/widgets/ps_ui_widgets.h"

static lv_obj_t *s_dialog;
static const ps_ui_model *s_model;
static char s_pending_name[PS_NAME_MAX];

static bool object_excluded(const ps_ui_model *model, const char *name) {
    for (uint8_t i = 0; i < model->excluded_count && i < PS_UI_EXCLUDED_MAX; i++) {
        if (strcmp(model->excluded[i], name) == 0)
            return true;
    }
    return false;
}

static void refresh_async(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
}

static void close_pressed(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void dialog_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) == s_dialog) {
        s_dialog = NULL;
        s_model = NULL;
    }
}

static void exclude_confirmed(void *user_data) {
    (void)user_data;
    ps_command_intent intent = ps_intent_exclude_object(s_pending_name);
    intent.confirmed = true;
    if (ps_ui_intent_submit(intent) == PS_OK) {
        if (s_dialog)
            ps_ui_m3_modal_close(s_dialog);
        lv_async_call(refresh_async, NULL);
    }
    s_pending_name[0] = '\0';
}

static void object_pressed(lv_event_t *e) {
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    const ps_ui_model *model = s_model ? s_model : ps_ui_model_get();
    if (!model || index >= model->object_count || index >= PS_UI_OBJECTS_MAX)
        return;
    const char *name = model->objects[index];
    if (name[0] == '\0')
        return;
    if (object_excluded(model, name)) {
        char text[128];
        snprintf(text, sizeof(text), PS_UI_TR(exclude_already_format), name);
        ps_ui_toast_show(text, 2200, false);
        return;
    }
    snprintf(s_pending_name, sizeof(s_pending_name), "%s", name);
    char message[PS_NAME_MAX + 128];
    snprintf(message, sizeof(message), PS_UI_TR(exclude_confirm_body_format), name);
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(exclude_confirm_title), message,
                            PS_UI_TR(exclude), PS_UI_TR(cancel), exclude_confirmed, NULL);
}

static void map_tile(lv_obj_t *map, const ps_ui_model *model, uint8_t index, int32_t width_pct) {
    const char *name = model->objects[index];
    bool gone = object_excluded(model, name);
    lv_obj_t *tile = ps_ui_action_button(map, name, PS_UI_M3_BUTTON_STANDARD, false, object_pressed,
                                         (void *)(uintptr_t)index);
    ps_ui_compact_button(tile, ps_ui_m3_tokens_compact() ? 40 : 48);
    lv_obj_set_width(tile, LV_PCT(width_pct));
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(tile, ps_ui_m3_space(1), 0, 0);
    lv_obj_t *label = lv_obj_get_child(tile, 0);
    ps_ui_text_font(label, ps_ui_m3_font_base(10));
    if (gone)
        ps_ui_m3_style_apply_fg(label, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(label);
    ps_ui_text_center(label);
    lv_obj_t *status = ps_ui_label(
        tile, gone ? PS_UI_TR(exclude_status_excluded) : PS_UI_TR(exclude_status_active),
        PS_UI_M3_TEXT_MICRO, gone ? PS_UI_M3_ROLE_ON_SURFACE_VARIANT : PS_UI_M3_ROLE_PRIMARY);
    ps_ui_text_font(status, ps_ui_m3_font_base(10));
    ps_ui_text_center(status);
}

static void list_row(lv_obj_t *list, const ps_ui_model *model, uint8_t index) {
    const char *name = model->objects[index];
    bool gone = object_excluded(model, name);
    lv_obj_t *row = ps_ui_action_button(list, name, PS_UI_M3_BUTTON_STANDARD, false, object_pressed,
                                        (void *)(uintptr_t)index);
    ps_ui_compact_button(row, ps_ui_m3_tokens_compact() ? 32 : 44);
    lv_obj_set_ext_click_area(row, ps_ui_m3_scale_px(8));
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, ps_ui_m3_space(1), 0, ps_ui_m3_space(2));
    lv_obj_t *label = lv_obj_get_child(row, 0);
    lv_obj_t *dot = ps_ui_dot(row, gone ? PS_UI_M3_ROLE_OUTLINE : PS_UI_M3_ROLE_PRIMARY, 8);
    lv_obj_move_to_index(dot, 0);
    if (gone)
        ps_ui_m3_style_apply_fg(label, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_flex_grow(label, 1);
    ps_ui_fit(label);
    lv_obj_set_width(label, 0);
    lv_obj_t *chip =
        ps_ui_chip(row, gone ? PS_UI_TR(exclude_status_excluded) : PS_UI_TR(exclude_status_active),
                   gone ? PS_UI_M3_ROLE_SURFACE_CONTAINER : PS_UI_M3_ROLE_PRIMARY_CONTAINER,
                   gone ? PS_UI_M3_ROLE_ON_SURFACE_VARIANT : PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
    ps_ui_text_font(chip, ps_ui_m3_font_base(10));
}

static void section_caption(lv_obj_t *parent, const char *text) {
    lv_obj_t *label = ps_ui_caption(parent, text, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, ps_ui_m3_font_base(10));
}

static void build_map(lv_obj_t *body, const ps_ui_model *model, uint8_t count) {
    section_caption(body, PS_UI_TR(exclude_map_caption));
    lv_obj_t *plate = ps_ui_surface_box(body, LV_SIZE_CONTENT, PS_UI_M3_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(plate, LV_PCT(100));
    ps_ui_m3_style_apply_shape(plate, PS_UI_M3_SHAPE_MD);
    lv_obj_set_flex_flow(plate, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(plate, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(plate, ps_ui_m3_space(1), ps_ui_m3_space(1), ps_ui_m3_space(1));
    uint8_t cols = count <= 3 ? count : count == 4 ? 2 : count <= 9 ? 3 : 4;
    int32_t pct = cols == 1 ? 100 : cols == 2 ? 44 : cols == 3 ? 29 : 21;
    for (uint8_t i = 0; i < count; i++)
        map_tile(plate, model, i, pct);
}

static void build_list(lv_obj_t *body, const ps_ui_model *model, uint8_t count) {
    char title[96];
    snprintf(title, sizeof(title), PS_UI_TR(exclude_list_caption_format), (unsigned)count);
    section_caption(body, title);
    for (uint8_t i = 0; i < count; i++)
        list_row(body, model, i);
}

static void empty_state(lv_obj_t *body, bool cap_ok) {
    const char *message =
        cap_ok ? PS_UI_TR(exclude_empty_no_objects) : PS_UI_TR(exclude_empty_unsupported);
    lv_obj_t *label = ps_ui_empty_state(body, message);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(label, ps_ui_m3_font_base(12));
}

void ps_modal_exclude(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!ctx || !ctx->model)
        return;
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || s_dialog)
        return;
    const ps_ui_model *model = ctx->model;
    bool compact = ps_ui_m3_tokens_compact();
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(exclude_modal_title));
    if (!dialog)
        return;
    ps_ui_m3_modal_set_compact(dialog, true);
    s_dialog = dialog;
    s_model = model;
    lv_obj_add_event_cb(dialog, dialog_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, compact ? ps_ui_m3_space(1) : ps_ui_m3_space(2),
              compact ? ps_ui_m3_space(1) : ps_ui_m3_space(2));
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);

    bool cap_ok = (model->caps.flags & PS_CAP_EXCLUDE_OBJECT) != 0u;
    uint8_t count = model->object_count;
    if (count > PS_UI_OBJECTS_MAX)
        count = PS_UI_OBJECTS_MAX;
    if (!cap_ok || count == 0) {
        empty_state(body, cap_ok);
    } else {
        build_map(body, model, count);
        build_list(body, model, count);
    }
    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), PS_UI_M3_BUTTON_TONAL);
    if (close) {
        lv_obj_set_width(close, LV_PCT(30));
        lv_obj_set_ext_click_area(close, 8);
        lv_obj_add_event_cb(close, close_pressed, LV_EVENT_CLICKED, dialog);
    }
    ps_ui_pad_horizontal(body, lv_obj_get_style_width(body, LV_PART_SCROLLBAR) + ps_ui_m3_space(1));
    ps_modal_finish(dialog);
}
