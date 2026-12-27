/*
 * Purpose: Compact HSL custom seed-colour modal and seven-swatch seed picker row.
 * Ownership: Modal scrim self-deletes; only modal slider state is heap allocated.
 * Threading: Single UI thread; Apply defers retheme/save through lv_async_call.
 * Lifetime: Modal state freed on dialog delete; widgets are LVGL-owned.
 * Related: ps_modal_color.h, ps_modals.h, ps_wizard.h, ui/ps_ui_m3.h
 */
#include "ui/screens/ps_modal_color.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_wizard.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct color_modal_state {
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
    bool apply_pending;
} color_modal_state;

static lv_obj_t *s_color_dialog;
static uint32_t s_apply_rgb;
static uint32_t s_seed_arg;

static int32_t clamp_int(int32_t value, int32_t low, int32_t high) {
    if (value < low)
        return low;
    if (value > high)
        return high;
    return value;
}

static void rgb_to_hsl(uint32_t rgb, int32_t *hue, int32_t *sat, int32_t *light) {
    double r = (double)((rgb >> 16) & 0xFFu) / 255.0;
    double g = (double)((rgb >> 8) & 0xFFu) / 255.0;
    double b = (double)(rgb & 0xFFu) / 255.0;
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

static bool seed_color_allowed(void) {
    return ps_policy_setting_key_allowed("theme.seed_color");
}

static void update_preview(color_modal_state *st) {
    int32_t hue = ps_ui_m3_slider_get_value(st->hue_slider);
    int32_t sat = ps_ui_m3_slider_get_value(st->sat_slider);
    int32_t light = ps_ui_m3_slider_get_value(st->light_slider);
    uint32_t rgb = ps_ui_m3_hsl_to_rgb(hue, sat, light);
    char text[64];
    snprintf(text, sizeof(text), PS_UI_TR(hue_format), (int)hue);
    lv_label_set_text(st->hue_label, text);
    snprintf(text, sizeof(text), PS_UI_TR(saturation_format), (int)sat);
    lv_label_set_text(st->sat_label, text);
    snprintf(text, sizeof(text), PS_UI_TR(lightness_format), (int)light);
    lv_label_set_text(st->light_label, text);
    snprintf(text, sizeof(text), "#%02X%02X%02X", (unsigned)((rgb >> 16) & 0xFFu),
             (unsigned)((rgb >> 8) & 0xFFu), (unsigned)(rgb & 0xFFu));
    lv_label_set_text(st->hex_label, text);
    ps_ui_color_swatch_set(st->swatch, rgb);
}

static void slider_changed(lv_event_t *e) {
    color_modal_state *st = lv_event_get_user_data(e);
    if (st)
        update_preview(st);
}

static void state_deleted(lv_event_t *e) {
    color_modal_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    if (s_color_dialog == st->dialog)
        s_color_dialog = NULL;
    lv_free(st);
}

static void cancel_clicked(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    if (dialog)
        ps_ui_m3_modal_close(dialog);
}

static void color_apply_async(void *unused) {
    (void)unused;
    if (!seed_color_allowed())
        return;
    uint32_t rgb = s_apply_rgb;
    ps_ui_set_seed(rgb);
    (void)ps_ui_request_action(PS_UI_ACTION_SAVE_CONFIG, 0);
    if (ps_wizard_active())
        ps_wizard_show_step(ps_wizard_step());
}

static void apply_color(color_modal_state *st) {
    if (!seed_color_allowed()) {
        ps_ui_m3_modal_close(st->dialog);
        return;
    }
    s_apply_rgb = ps_ui_m3_hsl_to_rgb(ps_ui_m3_slider_get_value(st->hue_slider),
                                      ps_ui_m3_slider_get_value(st->sat_slider),
                                      ps_ui_m3_slider_get_value(st->light_slider));
    ps_ui_m3_modal_close(st->dialog);
    lv_async_call(color_apply_async, NULL);
}

static bool color_gliding(const color_modal_state *st) {
    return ps_ui_m3_slider_is_animating(st->hue_slider) ||
           ps_ui_m3_slider_is_animating(st->sat_slider) ||
           ps_ui_m3_slider_is_animating(st->light_slider);
}

static void color_ready(lv_event_t *event) {
    color_modal_state *st = lv_event_get_user_data(event);
    if (st->apply_pending && !color_gliding(st))
        apply_color(st);
}

static void apply_clicked(lv_event_t *e) {
    color_modal_state *st = lv_event_get_user_data(e);
    if (color_gliding(st)) {
        st->apply_pending = true;
        return;
    }
    apply_color(st);
}

static void advanced_clicked(lv_event_t *e) {
    lv_obj_t *controls = lv_event_get_user_data(e);
    bool visible = lv_obj_is_visible(controls);
    lv_obj_set_hidden(controls, visible);
    if (!visible)
        ps_modal_finish(s_color_dialog);
}

static lv_obj_t *color_label(lv_obj_t *parent) {
    lv_obj_t *label =
        ps_ui_label(parent, "", PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_font(label, ps_ui_m3_font_base(10));
    return label;
}

static lv_obj_t *color_slider(lv_obj_t *parent, int32_t min, int32_t max, int32_t value,
                              color_modal_state *st, lv_obj_t **label_out, lv_obj_t **slider_out) {
    *label_out = color_label(parent);
    lv_obj_t *slider = ps_ui_m3_slider_safe_create(parent, min, max, value);
    lv_obj_add_event_cb(slider, color_ready, LV_EVENT_READY, st);
    lv_obj_add_event_cb(slider, slider_changed, LV_EVENT_VALUE_CHANGED, st);
    *slider_out = slider;
    return slider;
}

void ps_modal_color_open(lv_obj_t *parent) {
    if (!seed_color_allowed())
        return;
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || s_color_dialog)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(custom_seed_color));
    if (!dialog)
        return;
    color_modal_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    s_color_dialog = dialog;
    lv_obj_add_event_cb(dialog, state_deleted, LV_EVENT_DELETE, st);

    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));

    lv_obj_t *preview = ps_ui_row(body);
    lv_obj_set_width(preview, LV_PCT(100));
    ps_ui_pad(preview, 0, 0, ps_ui_m3_space(2));
    st->swatch_box = ps_ui_surface_box(preview, 36, PS_UI_M3_ROLE_SURFACE_LOW, true);
    lv_obj_set_size(st->swatch_box, 44, 36);
    lv_obj_set_clickable(st->swatch_box, false);
    st->swatch = ps_ui_color_swatch(st->swatch_box, 0, 24);
    st->hex_label = ps_ui_label(preview, "", PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(st->hex_label, ps_ui_m3_font_base(16));

    uint32_t seed = ps_ui_model_get()->seed ? ps_ui_model_get()->seed : ps_ui_m3_tokens_seed();
    int32_t hue = 0;
    int32_t sat = 0;
    int32_t light = 0;
    rgb_to_hsl(seed & 16777215u, &hue, &sat, &light);

    (void)color_slider(body, 0, 360, hue, st, &st->hue_label, &st->hue_slider);
    lv_obj_t *advanced = body;
    if (lv_display_get_vertical_resolution(lv_obj_get_display(parent)) <= 320) {
        lv_obj_t *toggle =
            ps_ui_m3_button_create(body, PS_UI_TR(color_details), PS_UI_M3_BUTTON_OUTLINED);
        lv_obj_set_width(toggle, LV_PCT(100));
        advanced = ps_ui_col(body);
        lv_obj_set_width(advanced, LV_PCT(100));
        ps_ui_pad(advanced, 0, ps_ui_m3_space(1), 0);
        lv_obj_set_hidden(advanced, true);
        lv_obj_add_event_cb(toggle, advanced_clicked, LV_EVENT_CLICKED, advanced);
    }
    (void)color_slider(advanced, 0, 100, sat, st, &st->sat_label, &st->sat_slider);
    (void)color_slider(advanced, 0, 100, light, st, &st->light_label, &st->light_slider);

    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *apply = ps_modal_footer_button(dialog, PS_UI_TR(apply), PS_UI_M3_BUTTON_FILLED);
    if (cancel) {
        lv_obj_add_event_cb(cancel, cancel_clicked, LV_EVENT_CLICKED, dialog);
    }
    if (apply) {
        lv_obj_add_event_cb(apply, apply_clicked, LV_EVENT_CLICKED, st);
    }
    update_preview(st);
    ps_modal_finish(dialog);
}

static void seed_async(void *unused) {
    (void)unused;
    if (!seed_color_allowed())
        return;
    ps_ui_set_seed(s_seed_arg);
    if (ps_wizard_active())
        ps_wizard_show_step(ps_wizard_step());
}

static void seed_pressed(lv_event_t *e) {
    if (!seed_color_allowed())
        return;
    s_seed_arg = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    lv_async_call(seed_async, NULL);
}

static void rainbow_pressed(lv_event_t *e) {
    (void)e;
    if (!seed_color_allowed())
        return;
    ps_modal_color_open(ps_ui_layer());
}

static lv_obj_t *seed_button(lv_obj_t *parent, int32_t size, bool active, const char *label) {
    lv_obj_t *button = ps_ui_m3_button_create(parent, label, PS_UI_M3_BUTTON_TONAL);
    ps_ui_compact_button(button, size + ps_ui_m3_scale_px(12));
    int32_t spacing = ps_ui_m3_scale_px(4);
    int32_t padding = ps_ui_m3_scale_px(8);
    ps_ui_pad(button, spacing, spacing, 0);
    ps_ui_pad_horizontal(button, padding);
    lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    ps_ui_text_font(text, ps_ui_m3_font_base(10));
    int32_t label_width = text ? lv_obj_get_self_width(text) : 0;
    lv_obj_set_width(button, LV_MAX(ps_ui_m3_scale_px(58), label_width + 2 * padding));
    ps_ui_m3_num(button, LV_STYLE_MIN_WIDTH, ps_ui_m3_scale_px(58), 0);
    lv_obj_set_flex_grow(button, 1);
    ps_ui_m3_button_set_checked(button, active);
    return button;
}

lv_obj_t *ps_modal_color_seed_row(lv_obj_t *parent, int32_t button_size, int32_t swatch_size,
                                  bool wrap) {
    if (!parent)
        return NULL;
    if (wrap)
        lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW_WRAP);
    uint32_t current = ps_ui_model_get()->seed & 16777215u;
    bool matched = false;
    bool locked = !seed_color_allowed();
    size_t count = 0;
    const ps_seed_preset *presets = ps_ui_seed_presets(&count);
    for (size_t i = 0; i < count; i++) {
        uint32_t rgb =
            ((uint32_t)presets[i].r << 16) | ((uint32_t)presets[i].g << 8) | (uint32_t)presets[i].b;
        if (rgb == current)
            matched = true;
        lv_obj_t *button = seed_button(parent, button_size, rgb == current, presets[i].name);
        lv_obj_t *swatch = ps_ui_color_swatch(button, rgb, swatch_size);
        ps_ui_m3_num(swatch, LV_STYLE_BORDER_WIDTH, 0, 0);
        lv_obj_set_clickable(swatch, false);
        lv_obj_set_event_bubble(swatch, true);
        lv_obj_add_event_cb(button, seed_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)rgb);
        if (locked)
            lv_obj_add_state(button, LV_STATE_DISABLED);
    }
    lv_obj_t *rainbow = seed_button(parent, button_size, !matched && current != 0, PS_UI_TR(hue));
    lv_obj_t *pill = ps_ui_m3_rainbow_pill_create(rainbow, swatch_size, swatch_size);
    lv_obj_set_clickable(pill, false);
    lv_obj_set_event_bubble(pill, true);
    lv_obj_add_event_cb(rainbow, rainbow_pressed, LV_EVENT_CLICKED, NULL);
    if (locked)
        lv_obj_add_state(rainbow, LV_STATE_DISABLED);
    return parent;
}
