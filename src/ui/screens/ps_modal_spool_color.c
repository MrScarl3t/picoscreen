/*
 * Purpose: Compact HSL filament colour picker modal (hue/saturation/lightness + preview).
 * Ownership: Modal scrim self-deletes; only modal state is heap allocated and freed on delete.
 * Thread/reentrancy: Single UI thread; Apply closes first, then invokes the callback once.
 * Allocation/lifetime: State freed on dialog delete; widgets are LVGL-owned.
 * Related: ps_modal_spool_color.h, ui/screens/ps_modals.h, libs/m3e/ps_ui_m3_inputs.h
 */
#include "ui/screens/ps_modal_spool_color.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct spool_color_state {
    lv_obj_t *dialog;
    lv_obj_t *swatch_box;
    lv_obj_t *swatch;
    lv_obj_t *hex_label;
    lv_obj_t *hue_label;
    lv_obj_t *sat_label;
    lv_obj_t *light_label;
    lv_obj_t *hue_slider;
    lv_obj_t *sat_slider;
    lv_obj_t *light_slider;
    ps_spool_color_apply_cb on_apply;
    void *user;
} spool_color_state;

static lv_obj_t *s_dialog;

static int32_t clamp_int(int32_t value, int32_t low, int32_t high) {
    if (value < low)
        return low;
    if (value > high)
        return high;
    return value;
}

static void rgb_to_hsl(uint32_t rgb, int32_t *hue, int32_t *sat, int32_t *light) {
    double r = (double)((rgb >> 16) & 255u) / 255.0;
    double g = (double)((rgb >> 8) & 255u) / 255.0;
    double b = (double)(rgb & 255u) / 255.0;
    double mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    double mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    double l = (mx + mn) / 2.0;
    double h = 0.0;
    double s = 0.0;
    if (mx != mn) {
        double d = mx - mn;
        s = l > 0.5 ? d / (2.0 - mx - mn) : d / (mx + mn);
        if (mx == r)
            h = (g - b) / d + (g < b ? 6.0 : 0.0);
        else if (mx == g)
            h = (b - r) / d + 2.0;
        else
            h = (r - g) / d + 4.0;
        h /= 6.0;
    }
    *hue = ((int32_t)(h * 360.0 + 0.5)) % 360;
    *sat = clamp_int((int32_t)(s * 100.0 + 0.5), 0, 100);
    *light = clamp_int((int32_t)(l * 100.0 + 0.5), 0, 100);
}

static uint32_t current_rgb(const spool_color_state *st) {
    return ps_ui_m3_hsl_to_rgb(ps_ui_m3_slider_get_value(st->hue_slider),
                               ps_ui_m3_slider_get_value(st->sat_slider),
                               ps_ui_m3_slider_get_value(st->light_slider));
}

static void update_preview(spool_color_state *st) {
    int32_t hue = ps_ui_m3_slider_get_value(st->hue_slider);
    int32_t sat = ps_ui_m3_slider_get_value(st->sat_slider);
    int32_t light = ps_ui_m3_slider_get_value(st->light_slider);
    uint32_t rgb = current_rgb(st);
    char text[24];
    snprintf(text, sizeof(text), PS_UI_TR(hue_format), (int)hue);
    lv_label_set_text(st->hue_label, text);
    snprintf(text, sizeof(text), PS_UI_TR(saturation_format), (int)sat);
    lv_label_set_text(st->sat_label, text);
    snprintf(text, sizeof(text), PS_UI_TR(lightness_format), (int)light);
    lv_label_set_text(st->light_label, text);
    snprintf(text, sizeof(text), "#%02X%02X%02X", (unsigned)((rgb >> 16) & 255u),
             (unsigned)((rgb >> 8) & 255u), (unsigned)(rgb & 255u));
    lv_label_set_text(st->hex_label, text);
    ps_ui_color_swatch_set(st->swatch, rgb);
}

static void slider_changed(lv_event_t *e) {
    spool_color_state *st = lv_event_get_user_data(e);
    if (st)
        update_preview(st);
}

static void state_deleted(lv_event_t *e) {
    spool_color_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    if (s_dialog == st->dialog)
        s_dialog = NULL;
    lv_free(st);
}

static void cancel_clicked(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    if (dialog)
        ps_ui_m3_modal_close(dialog);
}

static void apply_clicked(lv_event_t *e) {
    spool_color_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    uint32_t rgb = ps_ui_m3_hsl_to_rgb(ps_ui_m3_slider_get_target(st->hue_slider),
                                       ps_ui_m3_slider_get_target(st->sat_slider),
                                       ps_ui_m3_slider_get_target(st->light_slider));
    ps_spool_color_apply_cb cb = st->on_apply;
    void *user = st->user;
    lv_obj_t *dialog = st->dialog;
    ps_ui_m3_modal_close(dialog);
    if (cb)
        cb(rgb, user);
}

static lv_obj_t *color_slider(lv_obj_t *parent, int32_t min, int32_t max, int32_t value,
                              spool_color_state *st, lv_obj_t **label_out, lv_obj_t **slider_out) {
    lv_obj_t *label =
        ps_ui_label(parent, "", PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, &lv_font_montserrat_10);
    lv_obj_t *slider = ps_ui_m3_slider_safe_create(parent, min, max, value);
    lv_obj_add_event_cb(slider, slider_changed, LV_EVENT_VALUE_CHANGED, st);
    *label_out = label;
    *slider_out = slider;
    return slider;
}

void ps_modal_spool_color_open(lv_obj_t *parent, uint32_t initial_rgb,
                               ps_spool_color_apply_cb on_apply, void *user) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || s_dialog)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(spool_custom_filament_color));
    if (!dialog)
        return;
    spool_color_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->on_apply = on_apply;
    st->user = user;
    s_dialog = dialog;
    lv_obj_add_event_cb(dialog, state_deleted, LV_EVENT_DELETE, st);

    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));

    lv_obj_t *preview = ps_ui_row(body);
    lv_obj_set_width(preview, LV_PCT(100));
    lv_obj_set_flex_align(preview, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(preview, 0, 0, ps_ui_m3_space(2));
    st->swatch_box = ps_ui_surface_box(preview, 36, PS_UI_M3_ROLE_SURFACE_LOW, true);
    lv_obj_set_size(st->swatch_box, 44, 36);
    lv_obj_set_clickable(st->swatch_box, false);
    st->swatch = ps_ui_color_swatch(st->swatch_box, 0, 24);
    st->hex_label = ps_ui_label(preview, "", PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(st->hex_label, &lv_font_montserrat_16);

    int32_t hue = 0;
    int32_t sat = 0;
    int32_t light = 0;
    rgb_to_hsl(initial_rgb, &hue, &sat, &light);

    (void)color_slider(body, 0, 360, hue, st, &st->hue_label, &st->hue_slider);
    (void)color_slider(body, 0, 100, sat, st, &st->sat_label, &st->sat_slider);
    (void)color_slider(body, 0, 100, light, st, &st->light_label, &st->light_slider);

    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *apply = ps_modal_footer_button(dialog, PS_UI_TR(apply), PS_UI_M3_BUTTON_FILLED);
    if (cancel) {
        lv_obj_set_ext_click_area(cancel, 8);
        lv_obj_add_event_cb(cancel, cancel_clicked, LV_EVENT_CLICKED, dialog);
    }
    if (apply) {
        lv_obj_set_ext_click_area(apply, 8);
        lv_obj_add_event_cb(apply, apply_clicked, LV_EVENT_CLICKED, st);
    }
    update_preview(st);
    ps_modal_finish(dialog);
}
