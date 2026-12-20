/*
 * Purpose: Builds the five wizard step bodies and wires language, rotation, theme, seed, font.
 * Ownership: Appends LVGL children to the wizard body; callbacks keep only static scalar args.
 * Threading: Single UI thread; settings changes defer rebuilds via lv_async_call.
 * Lifetime: All widgets are LVGL-owned by the wizard body; timers self-delete with labels.
 * Related: ps_wizard.c, ps_wizard_int.h, ui/ps_ui_util.h
 */
#include "ui/screens/ps_wizard_int.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_color.h"
#include "ui/screens/ps_wizard.h"
#include "ui/screens/ps_wizard_orientation.h"

static uint32_t s_greeting_index;

/* ASCII transliterations keep every greeting renderable in the Montserrat subset. */
static const char *const s_greetings[17] = {
    "Welcome",      "Welkom",     "Willkommen",       "Bienvenue",  "Bienvenido",      "Benvenuto",
    "Bem-vindo",    "Vaelkommen", "Velkommen",        "Tervetuloa", "Witamy",          "Vitejte",
    "Hos geldiniz", "Konnichiwa", "Hwanyeonghamnida", "Huanying",   "Ahlan wa Sahlan",
};

static bool (*s_wizard_active)(void);
static void (*s_wizard_rebuild)(void *);

static void apply_theme_async(void *arg) {
    (void)arg;
    if (!s_wizard_active())
        return;
    ps_ui_theme_toggle();
    s_wizard_rebuild(NULL);
}

static void greeting_tick(lv_timer_t *timer) {
    lv_obj_t *label = lv_timer_get_user_data(timer);
    s_greeting_index = (s_greeting_index + 1) % 17;
    lv_label_set_text(label, s_greetings[s_greeting_index]);
}

static void greeting_deleted(lv_event_t *e) {
    lv_timer_t *timer = lv_obj_get_user_data(lv_event_get_target(e));
    if (timer)
        ps_ui_timer_delete(timer);
}

static void greeting_add(lv_obj_t *parent) {
    lv_obj_t *label =
        ps_ui_label(parent, s_greetings[0], M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_size(label, LV_PCT(100), 25);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    ps_ui_text_center(label);
    s_greeting_index = 0;
    lv_timer_t *timer = ps_ui_timer_create(greeting_tick, 1600, label);
    lv_obj_set_user_data(label, timer);
    if (timer && !lv_obj_add_event_cb(label, greeting_deleted, LV_EVENT_DELETE, NULL)) {
        ps_ui_timer_delete(timer);
        lv_obj_set_user_data(label, NULL);
    }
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
    if (!ps_policy_setting_key_allowed("ui.language"))
        return;
    ps_ui_notify_setting(PS_UI_SETTING_LANGUAGE, index_arg(e));
    lv_async_call(s_wizard_rebuild, NULL);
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
    if (ps_policy_setting_key_allowed("ui.language")) {
        static const char *const langs[] = {"EN", "NL", "DE", "FR", "ES"};
        const ps_ui_model *model = ps_ui_model_get();
        int32_t language = model != NULL ? model->language : 0;
        language = (language >= 0 && language <= 4) ? language : 0;
        lv_obj_t *seg = ps_ui_segment(wrap, langs, 5, (uint32_t)language, language_selected);
        lv_obj_set_width(seg, LV_SIZE_CONTENT);
        touch_chips(seg);
    }
    lv_obj_t *note =
        ps_ui_caption(wrap, "Software UI - E-STOP does not replace a physical power switch.",
                      M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(note, LV_PCT(90));
    lv_label_set_long_mode(note, LV_LABEL_LONG_CLIP);
    ps_ui_text_center(note);
    ps_ui_text_font(note, &lv_font_montserrat_10);
}

static const char *link_name(const ps_ui_model *model) {
    static const char *const names[] = {"Offline", "Connecting", "Connected", "Stale"};
    int32_t link = model->link_state;
    return (link >= PS_LINK_DISCONNECTED && link <= PS_LINK_STALE) ? names[link] : "Offline";
}

static void build_network(lv_obj_t *body) {
    const ps_ui_model *model = ps_ui_model_get();
    if (!model)
        return;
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
    if (!ps_policy_setting_key_allowed("theme.theme_mode"))
        return;
    const ps_ui_model *model = ps_ui_model_get();
    if (model != NULL && target != model->theme)
        lv_async_call(apply_theme_async, NULL);
}

static void mode_button(lv_obj_t *row, const char *text, bool active, m3e_mode_t mode) {
    lv_obj_t *button =
        m3e_button_create(row, text, active ? M3E_BUTTON_FILLED : M3E_BUTTON_OUTLINED);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 48);
    ps_ui_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_12);
    lv_obj_add_event_cb(button, theme_selected, LV_EVENT_CLICKED, (void *)(intptr_t)mode);
}

static void build_theme(lv_obj_t *body) {
    const ps_ui_model *model = ps_ui_model_get();
    if (!model)
        return;
    lv_obj_t *box = card_start(body, "Theme & Appearance");
    bool dark = model->theme == M3E_MODE_DARK;
    bool mode_ok = ps_policy_setting_key_allowed("theme.theme_mode");
    bool seed_ok = ps_policy_setting_key_allowed("theme.seed_color");
    if (!mode_ok && !seed_ok) {
        (void)ps_ui_label(box, "Theme is locked by OEM policy.", M3E_TEXT_CAPTION,
                          M3E_ROLE_ON_SURFACE_VARIANT);
        return;
    }
    if (mode_ok) {
        lv_obj_t *modes = ps_ui_row(box);
        lv_obj_set_width(modes, LV_PCT(100));
        ps_ui_pad(modes, 0, 0, m3e_space(2));
        mode_button(modes, "Night (Dark)", dark, M3E_MODE_DARK);
        mode_button(modes, "Day (Light)", !dark, M3E_MODE_LIGHT);
    }
    if (seed_ok) {
        (void)ps_ui_label(box, "Material 3 Accent Seed:", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
        lv_obj_t *swatches = ps_ui_row(box);
        lv_obj_set_width(swatches, LV_PCT(100));
        lv_obj_set_flex_flow(swatches, LV_FLEX_FLOW_ROW_WRAP);
        ps_ui_pad(swatches, 0, 0, m3e_space(1));
        (void)ps_modal_color_seed_row(swatches, 40, 24, true);
    }
}

static void font_selected(lv_event_t *e) {
    if (!ps_policy_setting_key_allowed("theme.font"))
        return;
    ps_ui_notify_setting(PS_UI_SETTING_FONT, index_arg(e) == 1 ? 2 : 1);
    lv_async_call(s_wizard_rebuild, NULL);
}

static void build_finish(lv_obj_t *body) {
    const ps_ui_model *model = ps_ui_model_get();
    if (!model)
        return;
    lv_obj_t *box = card_start(body, "Typography & Finish");
    if (ps_policy_setting_key_allowed("theme.font")) {
        (void)ps_ui_label(box, "Typography Font", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
        static const char *const fonts[] = {"Sans", "Mono"};
        lv_obj_t *seg = ps_ui_segment(box, fonts, 2, model->font == 2 ? 1u : 0u, font_selected);
        lv_obj_set_width(seg, LV_PCT(100));
        touch_chips(seg);
    } else {
        (void)ps_ui_label(box, "Typography is locked by OEM policy.", M3E_TEXT_CAPTION,
                          M3E_ROLE_ON_SURFACE_VARIANT);
    }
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
    ps_wizard_build_finish_details(summary);
}

void ps_wizard_build_step(lv_obj_t *body, int32_t step, bool (*active)(void),
                          void (*rebuild)(void *)) {
    s_wizard_active = active;
    s_wizard_rebuild = rebuild;
    static void (*const builders[5])(lv_obj_t *) = {build_welcome, ps_wizard_build_orientation_step,
                                                    build_network, build_theme, build_finish};
    if (body)
        builders[(step >= 1 && step <= 5) ? step - 1 : 0](body);
}
