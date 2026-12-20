/*
 * Purpose: Compact HSL filament colour picker modal (hue/saturation/lightness + preview).
 * Ownership: Modal scrim self-deletes; only modal state is heap allocated and freed on delete.
 * Thread/reentrancy: Single UI thread; Apply closes first, then invokes the callback once.
 * Allocation/lifetime: State freed on dialog delete; widgets are LVGL-owned.
 * Related: ps_modal_spool_color.h, ui/screens/ps_modals.h, libs/m3e/m3e_inputs.h
 */
#include "ui/screens/ps_modal_spool_color.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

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

static uint8_t unit_u8(double value) {
    double scaled = value * 255.0 + 0.5;
    if (scaled < 0.0)
        return 0;
    if (scaled > 255.0)
        return 255;
    return (uint8_t)scaled;
}

static double hue_channel(double p, double q, double t) {
    if (t < 0.0)
        t += 1.0;
    if (t > 1.0)
        t -= 1.0;
    if (t < 1.0 / 6.0)
        return p + (q - p) * 6.0 * t;
    if (t < 0.5)
        return q;
    if (t < 2.0 / 3.0)
        return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
    return p;
}

static uint32_t hsl_to_rgb(int32_t hue, int32_t sat, int32_t light) {
    hue = ((hue % 360) + 360) % 360;
    sat = clamp_int(sat, 0, 100);
    light = clamp_int(light, 0, 100);
    double h = (double)hue / 360.0;
    double s = (double)sat / 100.0;
    double l = (double)light / 100.0;
    if (s <= 0.0) {
        uint32_t value = unit_u8(l);
        return (value << 16) | (value << 8) | value;
    }
    double q = l < 0.5 ? l * (1.0 + s) : l + s - l * s;
    double p = 2.0 * l - q;
    uint8_t r = unit_u8(hue_channel(p, q, h + 1.0 / 3.0));
    uint8_t g = unit_u8(hue_channel(p, q, h));
    uint8_t b = unit_u8(hue_channel(p, q, h - 1.0 / 3.0));
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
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
    return hsl_to_rgb(m3e_slider_get_value(st->hue_slider), m3e_slider_get_value(st->sat_slider),
                      m3e_slider_get_value(st->light_slider));
}

static void update_preview(spool_color_state *st) {
    int32_t hue = m3e_slider_get_value(st->hue_slider);
    int32_t sat = m3e_slider_get_value(st->sat_slider);
    int32_t light = m3e_slider_get_value(st->light_slider);
    uint32_t rgb = current_rgb(st);
    char text[24];
    snprintf(text, sizeof(text), "Hue: %d", (int)hue);
    lv_label_set_text(st->hue_label, text);
    snprintf(text, sizeof(text), "Saturation: %d%%", (int)sat);
    lv_label_set_text(st->sat_label, text);
    snprintf(text, sizeof(text), "Lightness: %d%%", (int)light);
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
        m3e_modal_close(dialog);
}

static void apply_clicked(lv_event_t *e) {
    spool_color_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    uint32_t rgb = current_rgb(st);
    ps_spool_color_apply_cb cb = st->on_apply;
    void *user = st->user;
    lv_obj_t *dialog = st->dialog;
    m3e_modal_close(dialog);
    if (cb)
        cb(rgb, user);
}

static lv_obj_t *color_slider(lv_obj_t *parent, int32_t min, int32_t max, int32_t value,
                              spool_color_state *st, lv_obj_t **label_out, lv_obj_t **slider_out) {
    lv_obj_t *label = ps_ui_label(parent, "", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, &lv_font_montserrat_10);
    lv_obj_t *slider = m3e_slider_create(parent, min, max, value);
    lv_obj_set_ext_click_area(slider, 12);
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
    lv_obj_t *dialog = ps_modal_open(parent, "Custom Filament Color");
    if (!dialog)
        return;
    spool_color_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->on_apply = on_apply;
    st->user = user;
    s_dialog = dialog;
    lv_obj_add_event_cb(dialog, state_deleted, LV_EVENT_DELETE, st);

    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));

    lv_obj_t *preview = ps_ui_row(body);
    lv_obj_set_width(preview, LV_PCT(100));
    lv_obj_set_flex_align(preview, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(preview, 0, 0, m3e_space(2));
    st->swatch_box = ps_ui_flat_box(preview, 36, M3E_ROLE_SURFACE_LOW, true);
    lv_obj_set_size(st->swatch_box, 44, 36);
    lv_obj_set_clickable(st->swatch_box, false);
    st->swatch = ps_ui_color_swatch(st->swatch_box, 0, 24);
    st->hex_label = ps_ui_label(preview, "", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(st->hex_label, &lv_font_montserrat_16);

    int32_t hue = 0;
    int32_t sat = 0;
    int32_t light = 0;
    rgb_to_hsl(initial_rgb, &hue, &sat, &light);

    (void)color_slider(body, 0, 360, hue, st, &st->hue_label, &st->hue_slider);
    (void)color_slider(body, 0, 100, sat, st, &st->sat_label, &st->sat_slider);
    (void)color_slider(body, 0, 100, light, st, &st->light_label, &st->light_slider);

    lv_obj_t *cancel = ps_modal_footer_button(dialog, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *apply = ps_modal_footer_button(dialog, "Apply", M3E_BUTTON_FILLED);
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
