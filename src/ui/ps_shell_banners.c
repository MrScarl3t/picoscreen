#include "ui/ps_shell_banners.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages.h"

static lv_obj_t *s_status_banner;
static lv_obj_t *s_banner;

static void banner_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *m = ps_ui_model_get();
    int32_t from = m ? m->active_screen : -1;
    if (from >= 0 && from != PS_SCREEN_ID_system)
        ps_ui_nav_push(from, ps_ui_screen_subtab(from));
    ps_system_section_set(PS_SYS_RELIABILITY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
}

void ps_shell_banners_build(lv_obj_t *content, bool narrow) {
    s_status_banner = ps_ui_label(content, "", M3E_TEXT_LABEL, M3E_ROLE_ON_ERROR);
    lv_obj_set_hidden(s_status_banner, true);
    lv_obj_set_width(s_status_banner, LV_PCT(100));
    lv_obj_set_style_min_height(s_status_banner, narrow ? m3e_scale_px(32) : m3e_scale_px(36), 0);
    lv_obj_set_style_bg_opa(s_status_banner, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_status_banner, m3e_color(M3E_ROLE_ERROR), 0);
    lv_obj_set_style_pad_all(s_status_banner, m3e_space(1), 0);
    lv_obj_set_style_radius(s_status_banner, m3e_shape_radius(M3E_SHAPE_SM), 0);
    ps_ui_text_font(s_status_banner, narrow ? &lv_font_montserrat_10 : &lv_font_montserrat_12);
    lv_label_set_long_mode(s_status_banner, LV_LABEL_LONG_DOT);
    lv_obj_set_clickable(s_status_banner, true);
    lv_obj_set_ext_click_area(s_status_banner, m3e_scale_px(8));
    lv_obj_add_event_cb(s_status_banner, banner_pressed, LV_EVENT_CLICKED, NULL);

    s_banner = ps_ui_label(content, "", M3E_TEXT_LABEL, M3E_ROLE_ON_ERROR_CONTAINER);
    lv_obj_set_hidden(s_banner, true);
    lv_obj_set_width(s_banner, LV_PCT(100));
    lv_obj_set_style_min_height(s_banner, m3e_scale_px(48), 0);
    lv_obj_set_style_bg_opa(s_banner, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_banner, m3e_color(M3E_ROLE_ERROR_CONTAINER), 0);
    lv_obj_set_style_pad_all(s_banner, m3e_space(2), 0);
    lv_obj_set_style_radius(s_banner, m3e_shape_radius(M3E_SHAPE_SM), 0);
    lv_obj_set_clickable(s_banner, true);
    lv_obj_add_event_cb(s_banner, banner_pressed, LV_EVENT_CLICKED, NULL);
}

void ps_shell_status_banner(const char *text) {
    if (!s_status_banner)
        return;
    if (!text || !text[0]) {
        ps_ui_label_set_if_changed(s_status_banner, "");
        lv_obj_set_hidden(s_status_banner, true);
        return;
    }
    ps_ui_label_set_if_changed(s_status_banner, text);
    lv_obj_set_hidden(s_status_banner, false);
}

void ps_shell_banner(const char *text, bool error) {
    if (!s_banner)
        return;
    if (!text || !text[0]) {
        lv_obj_set_hidden(s_banner, true);
        return;
    }
    lv_label_set_text(s_banner, text);
    lv_obj_set_style_bg_color(
        s_banner, m3e_color(error ? M3E_ROLE_ERROR_CONTAINER : M3E_ROLE_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_text_color(
        s_banner, m3e_color(error ? M3E_ROLE_ON_ERROR_CONTAINER : M3E_ROLE_ON_PRIMARY_CONTAINER),
        0);
    lv_obj_set_hidden(s_banner, false);
}
