/*
 * Purpose: Builds the five wizard step bodies and wires language, rotation, theme, seed, font.
 * Ownership: Appends LVGL children to the wizard body; callbacks keep only static scalar args.
 * Threading: Single UI thread; settings changes defer rebuilds via lv_async_call.
 * Lifetime: All widgets are LVGL-owned by the wizard body; timers self-delete with labels.
 * Related: ps_wizard.c, ps_wizard_int.h, ui/ps_ui_util.h
 */
#include "ui/screens/ps_wizard_int.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

typedef enum { APPLY_ROTATION, APPLY_THEME, APPLY_SEED, APPLY_FONT } apply_action;

static uint32_t s_seed_arg;
static uint32_t s_greeting_index;

/* ASCII transliterations keep every greeting renderable in the Montserrat subset. */
static const char *const s_greetings[17] = {
    "Welcome",      "Welkom",     "Willkommen",       "Bienvenue",  "Bienvenido",      "Benvenuto",
    "Bem-vindo",    "Vaelkommen", "Velkommen",        "Tervetuloa", "Witamy",          "Vitejte",
    "Hos geldiniz", "Konnichiwa", "Hwanyeonghamnida", "Huanying",   "Ahlan wa Sahlan",
};

static void seed_apply(void) {
    ps_ui_set_seed(s_seed_arg);
}

static void (*const s_apply[])(void) = {ps_ui_rebuild, ps_ui_theme_toggle, seed_apply,
                                        ps_ui_refresh_screen};

static void apply_async(void *arg) {
    s_apply[(intptr_t)arg]();
    ps_wizard_rebuild(NULL);
}

static void greeting_tick(lv_timer_t *timer) {
    lv_obj_t *label = lv_timer_get_user_data(timer);
    s_greeting_index = (s_greeting_index + 1) % 17;
    lv_label_set_text(label, s_greetings[s_greeting_index]);
}

static void greeting_deleted(lv_event_t *e) {
    lv_timer_t *timer = lv_obj_get_user_data(lv_event_get_target(e));
    if (timer)
        lv_timer_delete(timer);
}

static void greeting_add(lv_obj_t *parent) {
    lv_obj_t *label =
        ps_ui_label(parent, s_greetings[0], M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_size(label, LV_PCT(100), 25);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    ps_ui_text_center(label);
    s_greeting_index = 0;
    lv_timer_t *timer = lv_timer_create(greeting_tick, 1600, label);
    lv_obj_set_user_data(label, timer);
    lv_obj_add_event_cb(label, greeting_deleted, LV_EVENT_DELETE, NULL);
}

static lv_obj_t *card_start(lv_obj_t *body, const char *title) {
    ps_card_parts card = ps_ui_card(body, title, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    int32_t pad = m3e_tokens_compact() ? 2 : m3e_space(2);
    ps_ui_pad(card.card, pad, m3e_space(1), m3e_space(1));
    ps_ui_text_font(lv_obj_get_child(card.header, 0), &lv_font_montserrat_14);
    return card.body;
}

static void info_row(lv_obj_t *body, const char *label, const char *value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *left = ps_ui_label(row, label, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(left);
    lv_obj_t *right = ps_ui_label(row, value, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(right, LV_PCT(60));
    lv_label_set_long_mode(right, LV_LABEL_LONG_DOT);
}

static void touch_chips(lv_obj_t *seg) {
    for (uint32_t i = 0; i < lv_obj_get_child_count(seg); i++) {
        lv_obj_set_height(lv_obj_get_child(seg, (int32_t)i), 40);
        lv_obj_set_ext_click_area(lv_obj_get_child(seg, (int32_t)i), 4);
    }
}

static int32_t index_arg(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    return (index >= 0 && index <= 4) ? index : 0;
}

static void language_selected(lv_event_t *e) {
    ps_ui_notify_setting(PS_UI_SETTING_LANGUAGE, index_arg(e));
    lv_async_call(ps_wizard_rebuild, NULL);
}

static void build_welcome(lv_obj_t *body) {
    lv_obj_t *wrap = ps_ui_col(body);
    lv_obj_set_width(wrap, LV_PCT(100));
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(wrap, 0, m3e_space(1), 0);
    lv_obj_t *brand = ps_ui_row(wrap);
    (void)ps_ui_label(brand, "Pico", M3E_TEXT_HEADLINE, M3E_ROLE_WARNING);
    (void)ps_ui_label(brand, "Screen", M3E_TEXT_HEADLINE, M3E_ROLE_PRIMARY);
    greeting_add(wrap);
    lv_obj_t *copy = ps_ui_label(
        wrap, "Choose your language below while hardware auto-detection runs in the background.",
        M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(copy, LV_PCT(90));
    lv_label_set_long_mode(copy, LV_LABEL_LONG_WRAP);
    ps_ui_text_center(copy);
    static const char *const langs[] = {"EN", "NL", "DE", "FR", "ES"};
    int32_t language = ps_ui_model_get()->language;
    language = (language >= 0 && language <= 4) ? language : 0;
    lv_obj_t *seg = ps_ui_segment(wrap, langs, 5, (uint32_t)language, language_selected);
    lv_obj_set_width(seg, LV_SIZE_CONTENT);
    touch_chips(seg);
}

static void rotation_selected(lv_event_t *e) {
    int32_t rotation = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, rotation);
    lv_async_call(apply_async, (void *)(intptr_t)APPLY_ROTATION);
}

static void phone_glyph(lv_obj_t *parent, bool active, m3e_role_t fg) {
    lv_obj_t *phone = lv_obj_create(parent);
    lv_obj_set_scrollable(phone, false);
    lv_obj_set_size(phone, 12, 20);
    ps_ui_pad(phone, 0, 0, 0);
    m3e_style_apply_bg(phone, active ? M3E_ROLE_PRIMARY_CONTAINER : M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(phone, fg);
    m3e_style_apply_shape(phone, M3E_SHAPE_XS);
    lv_obj_t *bar = ps_ui_dot(phone, fg, 2);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -2);
}

static void rotation_card(lv_obj_t *row, int32_t degrees, const char *name, bool active) {
    lv_obj_t *card = lv_obj_create(row);
    lv_obj_set_scrollable(card, false);
    lv_obj_set_clickable(card, true);
    lv_obj_set_height(card, m3e_tokens_compact() ? 84 : 96);
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card, m3e_space(2), m3e_space(1), 0);
    m3e_style_apply_bg(card, active ? M3E_ROLE_PRIMARY_CONTAINER : M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(card, active ? M3E_ROLE_PRIMARY : M3E_ROLE_OUTLINE_VARIANT);
    m3e_role_t fg = active ? M3E_ROLE_ON_PRIMARY_CONTAINER : M3E_ROLE_ON_SURFACE;
    m3e_role_t sub = active ? M3E_ROLE_ON_PRIMARY_CONTAINER : M3E_ROLE_ON_SURFACE_VARIANT;
    phone_glyph(card, active, sub);
    char text[16];
    snprintf(text, sizeof(text), "%d°", (int)degrees);
    lv_obj_t *deg = ps_ui_label(card, text, M3E_TEXT_TITLE, fg);
    ps_ui_text_font(deg, &lv_font_montserrat_20);
    (void)ps_ui_label(card, name, M3E_TEXT_CAPTION, sub);
    lv_obj_add_event_cb(card, rotation_selected, LV_EVENT_CLICKED, (void *)(intptr_t)degrees);
}

static void build_orientation(lv_obj_t *body) {
    lv_obj_t *title = ps_ui_label(body, "Screen Orientation", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_16);
    lv_obj_set_width(title, LV_PCT(100));
    ps_ui_text_center(title);
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, m3e_space(2));
    int32_t rotation = ps_ui_model_get()->rotation;
    if (rotation != 90 && rotation != 180 && rotation != 270)
        rotation = 0;
    static const int32_t degrees[4] = {0, 90, 180, 270};
    static const char *const names[4] = {"Standard", "Portrait", "Inverted", "Portrait"};
    for (int i = 0; i < 4; i++)
        rotation_card(row, degrees[i], names[i], rotation == degrees[i]);
}

static const char *link_name(const ps_ui_model *model) {
    static const char *const names[] = {"Offline", "Connecting", "Connected", "Stale"};
    int32_t link = model->link_state;
    return (link >= PS_LINK_DISCONNECTED && link <= PS_LINK_STALE) ? names[link] : "Offline";
}

static void build_network(lv_obj_t *body) {
    const ps_ui_model *model = ps_ui_model_get();
    lv_obj_t *box = card_start(body, "Network & Moonraker");
    uint16_t port = model->snap.printer.port ? model->snap.printer.port : 80;
    char value[32];
    info_row(box, "Host", model->snap.printer.host[0] ? model->snap.printer.host : "Not set");
    snprintf(value, sizeof(value), "%u", (unsigned)port);
    info_row(box, "Port", value);
    info_row(box, "Link", link_name(model));
    info_row(box, "Printer", model->snap.printer.name[0] ? model->snap.printer.name : "Moonraker");
    info_row(box, "Firmware", ps_firmware_name(model->firmware));
    info_row(box, "Kinematics", model->kinematics[0] ? model->kinematics : "Unknown");
    snprintf(value, sizeof(value), "%u", (unsigned)(model->toolheads ? model->toolheads : 1));
    info_row(box, "Toolheads", value);
}

static void theme_selected(lv_event_t *e) {
    m3e_mode_t target = (m3e_mode_t)(intptr_t)lv_event_get_user_data(e);
    if (target != ps_ui_model_get()->theme)
        lv_async_call(apply_async, (void *)(intptr_t)APPLY_THEME);
}

static void mode_button(lv_obj_t *row, const char *text, bool active, m3e_mode_t mode) {
    lv_obj_t *button =
        m3e_button_create(row, text, active ? M3E_BUTTON_FILLED : M3E_BUTTON_OUTLINED);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 48);
    ps_ui_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_12);
    lv_obj_add_event_cb(button, theme_selected, LV_EVENT_CLICKED, (void *)(intptr_t)mode);
}

static void seed_pressed(lv_event_t *e) {
    s_seed_arg = (uint32_t)(intptr_t)lv_event_get_user_data(e);
    lv_async_call(apply_async, (void *)(intptr_t)APPLY_SEED);
}

static void build_theme(lv_obj_t *body) {
    const ps_ui_model *model = ps_ui_model_get();
    lv_obj_t *box = card_start(body, "Theme & Appearance");
    bool dark = model->theme == M3E_MODE_DARK;
    lv_obj_t *modes = ps_ui_row(box);
    lv_obj_set_width(modes, LV_PCT(100));
    ps_ui_pad(modes, 0, 0, m3e_space(2));
    mode_button(modes, "Night (Dark)", dark, M3E_MODE_DARK);
    mode_button(modes, "Day (Light)", !dark, M3E_MODE_LIGHT);
    lv_obj_t *row = ps_ui_row(box);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, m3e_space(1));
    (void)ps_ui_label(row, "Material 3 Accent Seed:", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    lv_obj_t *swatches = ps_ui_row(row);
    ps_ui_pad(swatches, 0, 0, m3e_space(1));
    size_t count = 0;
    const ps_seed_preset *presets = ps_ui_seed_presets(&count);
    uint32_t current = model->seed & 16777215u;
    for (size_t i = 0; i < count; i++) {
        uint32_t rgb =
            ((uint32_t)presets[i].r << 16) | ((uint32_t)presets[i].g << 8) | (uint32_t)presets[i].b;
        lv_obj_t *button = ps_ui_flat_box(
            swatches, 40, rgb == current ? M3E_ROLE_PRIMARY_CONTAINER : M3E_ROLE_SURFACE_LOW, true);
        lv_obj_set_width(button, 40);
        ps_ui_color_swatch(button, rgb, 24);
        lv_obj_set_ext_click_area(button, 4);
        lv_obj_add_event_cb(button, seed_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)rgb);
    }
}

static void font_selected(lv_event_t *e) {
    ps_ui_notify_setting(PS_UI_SETTING_FONT, index_arg(e));
    lv_async_call(apply_async, (void *)(intptr_t)APPLY_FONT);
}

static void build_finish(lv_obj_t *body) {
    const ps_ui_model *model = ps_ui_model_get();
    lv_obj_t *box = card_start(body, "Typography & Finish");
    (void)ps_ui_label(box, "Typography Font", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    int32_t font = model->font;
    font = (font >= 0 && font <= 4) ? font : 0;
    static const char *const fonts[] = {"Geometric", "Sans", "Mono", "Material", "Condensed"};
    lv_obj_t *seg = ps_ui_segment(box, fonts, 5, (uint32_t)font, font_selected);
    lv_obj_set_width(seg, LV_PCT(100));
    touch_chips(seg);
    lv_obj_t *summary = lv_obj_create(box);
    lv_obj_set_scrollable(summary, false);
    lv_obj_set_width(summary, LV_PCT(100));
    lv_obj_set_height(summary, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(summary, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(summary, m3e_space(2), m3e_space(1), 0);
    m3e_style_apply_bg(summary, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(summary, M3E_ROLE_OUTLINE_VARIANT);
    (void)ps_ui_label(summary, "Detected Summary:", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    uint16_t port = model->snap.printer.port ? model->snap.printer.port : 80;
    char text[128];
    snprintf(text, sizeof(text), "%s • %s • %uT • Moonraker :%u", ps_firmware_name(model->firmware),
             model->kinematics[0] ? model->kinematics : "Unknown",
             (unsigned)(model->toolheads ? model->toolheads : 1), (unsigned)port);
    lv_obj_t *line = ps_ui_label(summary, text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(line, LV_PCT(100));
    lv_label_set_long_mode(line, LV_LABEL_LONG_WRAP);
}

void ps_wizard_build_step(lv_obj_t *body, int32_t step) {
    static void (*const builders[5])(lv_obj_t *) = {build_welcome, build_orientation, build_network,
                                                    build_theme, build_finish};
    if (body)
        builders[(step >= 1 && step <= 5) ? step - 1 : 0](body);
}
