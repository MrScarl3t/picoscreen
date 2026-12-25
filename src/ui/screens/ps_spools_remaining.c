/*
 * Purpose: Implements the Spool Editor remaining-filament row with g/m conversion math.
 * Ownership: Owns static draft state and widgets created under the caller's modal body.
 * Thread/reentrancy: Single UI thread only; invoke change callback inline after edits.
 * Allocation/lifetime: Static scalars/pointers reset on build; widgets self-delete with modal.
 * Related: ps_spools_remaining.h, ps_spools_editor.c, ps_spools_host.h
 */
#include "ui/screens/ps_spools_remaining.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#define PS_FILAMENT_AREA_CM2 0.0240528f
#define PS_FILAMENT_DENSITY_DEFAULT 1.24f
#define PS_REMAINING_MAX_G 100000.0f

static float s_grams;
static float s_total_g = 1000.0f;
static float s_g_per_m;
static uint8_t s_unit; /* 0 = g, 1 = m */
static bool s_touched;
static bool s_updating;
static lv_obj_t *s_input;
static lv_obj_t *s_percent;
static lv_obj_t *s_unit_btns[2];
static ps_spools_remaining_cb s_cb;
static void *s_user;

static float density_for(const char *material) {
    if (!material)
        return PS_FILAMENT_DENSITY_DEFAULT;
    if (strstr(material, "PETG"))
        return 1.27f;
    if (strstr(material, "ABS"))
        return 1.04f;
    if (strstr(material, "ASA"))
        return 1.07f;
    if (strstr(material, "TPU"))
        return 1.21f;
    if (strstr(material, "PLA"))
        return 1.24f;
    return PS_FILAMENT_DENSITY_DEFAULT;
}

float ps_spools_remaining_grams_per_m(const char *material) {
    return 100.0f * PS_FILAMENT_AREA_CM2 * density_for(material);
}

void ps_spools_remaining_derive(const ps_spool_host_slot *slot, const ps_spool *spool, float *grams,
                                float *total) {
    float t = slot && slot->total_g > 0.0f ? slot->total_g : 0.0f;
    if (t <= 0.0f && spool && spool->remaining_g > 0.0f && spool->remaining_pct > 0.0f)
        t = spool->remaining_g * 100.0f / spool->remaining_pct;
    if (t <= 0.0f)
        t = 1000.0f;
    float g;
    if (slot && slot->grams > 0.0f)
        g = slot->grams;
    else if (spool && spool->remaining_g > 0.0f)
        g = spool->remaining_g;
    else if (slot && slot->has_pct)
        g = t * (float)slot->pct / 100.0f;
    else if (spool && spool->remaining_pct >= 0.0f)
        g = t * spool->remaining_pct / 100.0f;
    else
        g = t;
    if (grams)
        *grams = g < 0.0f ? 0.0f : g;
    if (total)
        *total = t > 0.0f ? t : 1000.0f;
}

static float clamp_grams(float grams) {
    if (grams != grams || grams < 0.0f)
        return 0.0f;
    if (grams > PS_REMAINING_MAX_G)
        return PS_REMAINING_MAX_G;
    return grams;
}

static void refresh_unit(void) {
    for (uint8_t i = 0; i < 2; i++)
        if (s_unit_btns[i])
            ps_ui_m3_button_set_checked(s_unit_btns[i], i == s_unit);
}

static void sync_percent(void) {
    if (s_percent && !ps_ui_m3_slider_is_animating(s_percent))
        ps_ui_m3_slider_set_value(s_percent, ps_spools_remaining_pct());
}

static void refresh_input(void) {
    char text[16];
    if (!s_input)
        return;
    if (s_unit == 0)
        snprintf(text, sizeof(text), "%.0f", (double)s_grams);
    else
        snprintf(text, sizeof(text), "%.1f",
                 s_g_per_m > 0.0f ? (double)(s_grams / s_g_per_m) : 0.0);
    s_updating = true;
    lv_textarea_set_text(s_input, text);
    s_updating = false;
    sync_percent();
}

static void notify_changed(void) {
    if (s_cb)
        s_cb(s_user);
}

static void step_pressed(lv_event_t *e) {
    int32_t direction = (int32_t)(intptr_t)lv_event_get_user_data(e);
    float step = s_unit == 0 ? 10.0f : s_g_per_m;
    s_grams = clamp_grams(s_grams + (float)direction * step);
    s_touched = true;
    refresh_input();
    notify_changed();
}

static void input_changed(lv_event_t *e) {
    const char *text;
    char *end = NULL;
    float value;
    if (s_updating || !s_input || lv_event_get_target(e) != s_input)
        return;
    text = lv_textarea_get_text(s_input);
    if (!text || text[0] == '\0')
        return;
    value = strtof(text, &end);
    if (end == text || value != value)
        return;
    if (value < 0.0f)
        value = 0.0f;
    s_grams = clamp_grams(s_unit == 0 ? value : value * s_g_per_m);
    s_touched = true;
    sync_percent();
    notify_changed();
}

static void percent_changed(lv_event_t *event) {
    lv_obj_t *slider = lv_event_get_current_target(event);
    s_grams = clamp_grams(s_total_g * (float)ps_ui_m3_slider_get_value(slider) / 100.0f);
    s_touched = true;
    refresh_input();
    notify_changed();
}

static void unit_pressed(lv_event_t *e) {
    s_unit = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    refresh_unit();
    refresh_input();
}

static void remaining_deleted(lv_event_t *e) {
    (void)e;
    s_input = NULL;
    s_percent = NULL;
    s_unit_btns[0] = NULL;
    s_unit_btns[1] = NULL;
    s_cb = NULL;
    s_user = NULL;
}

static lv_obj_t *compact(lv_obj_t *parent, const char *text, ps_ui_m3_button_variant_t variant) {
    lv_obj_t *btn = ps_ui_m3_button_create(parent, text, variant);
    ps_ui_compact_button(btn, 32);
    lv_obj_set_ext_click_area(btn, 8);
    ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_12);
    return btn;
}

void ps_spools_remaining_build(lv_obj_t *parent, const char *material, float grams, float total_g,
                               ps_spools_remaining_cb cb, void *user) {
    if (!parent)
        return;
    s_g_per_m = ps_spools_remaining_grams_per_m(material);
    s_total_g = total_g > 0.0f ? total_g : 1000.0f;
    s_grams = clamp_grams(grams);
    s_unit = 0;
    s_touched = false;
    s_cb = cb;
    s_user = user;
    s_input = NULL;
    s_percent = NULL;
    s_unit_btns[0] = NULL;
    s_unit_btns[1] = NULL;
    lv_obj_add_event_cb(parent, remaining_deleted, LV_EVENT_DELETE, NULL);

    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *caption = ps_ui_label(row, PS_UI_TR(spool_remaining_caption), PS_UI_M3_TEXT_CAPTION,
                                    PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);

    lv_obj_t *minus = compact(row, "-", PS_UI_M3_BUTTON_TONAL);
    lv_obj_add_event_cb(minus, step_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    s_input = lv_textarea_create(row);
    lv_textarea_set_one_line(s_input, true);
    lv_obj_set_scrollbar_mode(s_input, LV_SCROLLBAR_MODE_OFF);
    lv_textarea_set_accepted_chars(s_input, "0123456789.");
    lv_textarea_set_max_length(s_input, 7);
    ps_ui_input_style(s_input);
    lv_obj_set_size(s_input, 68, 36);
    ps_ui_text_font(s_input, &lv_font_montserrat_12);
    lv_obj_add_event_cb(s_input, input_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *plus = compact(row, "+", PS_UI_M3_BUTTON_TONAL);
    lv_obj_add_event_cb(plus, step_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)1);

    static const char *const units[] = {"g", "m"};
    for (uint8_t i = 0; i < 2; i++) {
        s_unit_btns[i] = compact(row, units[i], PS_UI_M3_BUTTON_TONAL);
        lv_obj_add_event_cb(s_unit_btns[i], unit_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
    lv_obj_update_layout(parent);
    bool inline_slider = lv_obj_get_content_width(parent) >= ps_ui_m3_scale_px(400);
    s_percent = ps_ui_m3_slider_safe_create(inline_slider ? row : parent, 0, 100,
                                            ps_spools_remaining_pct());
    if (inline_slider) {
        lv_obj_t *wrapper = lv_obj_get_parent(s_percent);
        lv_obj_set_width(wrapper, 0);
        lv_obj_set_flex_grow(wrapper, 1);
    }
    lv_obj_add_event_cb(s_percent, percent_changed, LV_EVENT_VALUE_CHANGED, NULL);
    refresh_unit();
    refresh_input();
}

void ps_spools_remaining_set_material(const char *material) {
    s_g_per_m = ps_spools_remaining_grams_per_m(material);
    if (s_unit == 1)
        refresh_input();
}

void ps_spools_remaining_set_values(float grams, float total_g) {
    s_total_g = total_g > 0.0f ? total_g : 1000.0f;
    s_grams = clamp_grams(grams);
    s_touched = false;
    refresh_input();
}

float ps_spools_remaining_grams(void) {
    return s_grams;
}

float ps_spools_remaining_total_g(void) {
    return s_total_g;
}

uint8_t ps_spools_remaining_pct(void) {
    float pct = s_total_g > 0.0f ? s_grams * 100.0f / s_total_g : 0.0f;
    if (pct < 0.0f)
        pct = 0.0f;
    if (pct > 100.0f)
        pct = 100.0f;
    return (uint8_t)(pct + 0.5f);
}

bool ps_spools_remaining_touched(void) {
    return s_touched;
}
