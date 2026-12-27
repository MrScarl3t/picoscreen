/*
 * Purpose: Shared compact layout helpers for the spool editor modal.
 * Ownership: Creates children under the supplied parent; caller owns widgets.
 * Threading: Single UI thread only.
 * Lifetime: No retained allocations beyond LVGL children.
 * Related: ui/screens/ps_spools_editor.c, ui/widgets/ps_ui_widgets.h.
 */
#include "ui/screens/ps_spools_editor_layout.h"
#include "core/ps_spools.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_spools_color_grid.h"
#include "ui/screens/ps_text_keyboard.h"
#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>

void ps_spools_editor_prepare(lv_obj_t *dialog) {
    lv_obj_t *scrim = lv_obj_get_parent(dialog);
    lv_obj_update_layout(scrim);
    int32_t width = lv_obj_get_width(scrim) - ps_ui_m3_space(2) * 2;
    ps_ui_m3_modal_set_width(dialog, LV_MIN(width, ps_ui_m3_scale_px(720)));
    ps_ui_m3_modal_set_compact(dialog, true);
    bool compact = ps_ui_m3_compact();
    int32_t vpad = compact ? 2 : ps_ui_m3_space(1);
    ps_ui_pad(dialog, compact ? ps_ui_m3_space(1) : ps_ui_m3_space(2), vpad, vpad);
    ps_ui_pad(ps_ui_m3_modal_body(dialog), 0, vpad, compact ? 2 : ps_ui_m3_space(1));
    ps_ui_pad(ps_ui_m3_modal_footer(dialog), 0, vpad, compact ? 2 : ps_ui_m3_space(1));
}

void ps_spools_editor_build_group(lv_obj_t *parent, const char *label, lv_event_cb_t cb,
                                  lv_obj_t **button_out) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad_horizontal(row, ps_ui_m3_space(2));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *caption = ps_ui_label(row, PS_UI_TR(spool_infinite_group), PS_UI_M3_TEXT_CAPTION,
                                    PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, ps_ui_m3_font_base(10));
    lv_obj_t *button = ps_ui_m3_button_create(row, label, PS_UI_M3_BUTTON_TONAL);
    ps_ui_dense(button);
    lv_obj_set_height(button, ps_ui_m3_scale_px(ps_ui_m3_compact() ? 26 : 32));
    ps_ui_text_font(lv_obj_get_child(button, 0), ps_ui_m3_font_base(10));
    lv_obj_set_ext_click_area(button, 8);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, NULL);
    if (button_out)
        *button_out = button;
}

void ps_spools_editor_style_footer(lv_obj_t *button, ps_ui_m3_role_t fg) {
    lv_obj_t *label = button ? lv_obj_get_child(button, 0) : NULL;
    if (button) {
        lv_obj_set_height(button, ps_ui_m3_scale_px(ps_ui_m3_compact() ? 30 : 36));
    }
    if (label) {
        ps_ui_m3_style_apply_fg(label, fg);
        ps_ui_text_font(label, ps_ui_m3_font_base(12));
    }
}

void ps_spools_editor_summary(lv_obj_t *summary, uint32_t rgb, const char *title,
                              const char *material, const char *group, unsigned pct, float grams) {
    lv_obj_clean(summary);
    (void)ps_ui_color_swatch(summary, rgb, 30);
    lv_obj_t *col = ps_ui_col(summary);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_width(col, 0);
    lv_obj_t *name = ps_ui_label(col, title, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(name, ps_ui_m3_font_base(12));
    ps_ui_fit(name);
    char line[96];
    snprintf(line, sizeof(line), "%s • %s • %u%% • %.0f g", material[0] ? material : "PLA", group,
             pct, (double)grams);
    lv_obj_t *detail = ps_ui_caption(col, line, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(detail, ps_ui_m3_font_base(10));
    ps_ui_fit(detail);
}

static lv_obj_t *s_custom_dialog, *s_custom_input;
static void (*s_custom_cb)(const char *);
static void custom_deleted(lv_event_t *e) {
    (void)e;
    s_custom_dialog = s_custom_input = NULL;
    s_custom_cb = NULL;
}
static void custom_done(lv_event_t *e) {
    if (s_custom_cb && s_custom_input)
        s_custom_cb(lv_textarea_get_text(s_custom_input));
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}
void ps_spools_editor_custom_open(const char *material, void (*cb)(const char *)) {
    if (s_custom_dialog)
        return;
    lv_obj_t *dialog = ps_modal_open(ps_ui_layer(), PS_UI_TR(spool_custom_material_title));
    if (!dialog)
        return;
    s_custom_dialog = dialog;
    s_custom_cb = cb;
    lv_obj_add_event_cb(dialog, custom_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    s_custom_input = lv_textarea_create(body);
    lv_textarea_set_one_line(s_custom_input, true);
    lv_textarea_set_max_length(s_custom_input, PS_SPOOL_MATERIAL_MAX - 1);
    lv_textarea_set_text(s_custom_input, material);
    lv_obj_set_width(s_custom_input, LV_PCT(100));
    ps_ui_input_style(s_custom_input);
    if (!ps_text_keyboard(body, s_custom_input)) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *done = ps_modal_footer_button(dialog, PS_UI_TR(done), PS_UI_M3_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, ps_modal_close_cb, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(done, custom_done, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}

void ps_spools_editor_color_grid(lv_obj_t *body, uint32_t rgb, ps_spool_color_pick_cb cb) {
    lv_obj_t *filament = ps_ui_row(body);
    lv_obj_set_width(filament, LV_PCT(100));
    lv_obj_set_flex_align(filament, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_pad(filament, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *caption_col = ps_ui_col(filament);
    lv_obj_set_flex_align(caption_col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *caption_row = ps_ui_row(caption_col);
    ps_ui_text_font(ps_ui_label(caption_row, PS_UI_TR(spool_filament_caption),
                                PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE_VARIANT),
                    ps_ui_m3_font_base(10));
    lv_obj_t *grid_col = ps_ui_col(filament);
    lv_obj_set_flex_grow(grid_col, 1);
    ps_spools_color_grid_build(grid_col, caption_col, rgb, cb, NULL);
    lv_obj_t *first_row = lv_obj_get_child(grid_col, 0);
    lv_obj_t *first_swatch = lv_obj_get_child(first_row, 0);
    lv_obj_update_layout(first_row);
    lv_obj_set_height(caption_row, lv_obj_get_height(first_swatch));
}
