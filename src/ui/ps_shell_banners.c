#include "ui/ps_shell_banners.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages.h"

#define CONNECTION_WAIT_MS 30000u
#define CONNECTION_WARNING_MS 6000u

static lv_obj_t *s_status_banner;
static lv_obj_t *s_banner;
static lv_obj_t *s_connection_notice;
static lv_timer_t *s_connection_wait;
static bool s_connection_warned;

static void open_recovery(void *user_data) {
    (void)user_data;
    const ps_ui_model *m = ps_ui_model_get();
    int32_t from = m ? m->active_screen : -1;
    if (from >= 0 && from != PS_SCREEN_ID_system)
        ps_ui_nav_push(from, ps_ui_screen_subtab(from));
    ps_system_section_set(PS_SYS_RELIABILITY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
}

static void banner_pressed(lv_event_t *e) {
    (void)e;
    open_recovery(NULL);
}

static void connection_notice_deleted(lv_event_t *e) {
    (void)e;
    s_connection_notice = NULL;
    if (s_connection_wait) {
        lv_timer_delete(s_connection_wait);
        s_connection_wait = NULL;
    }
}

static lv_obj_t *show_connection_notice(const char *text, uint32_t duration_ms,
                                        const char *action) {
    lv_obj_t *notice =
        m3e_snackbar_create(ps_ui_layer(), text, duration_ms, action, open_recovery, NULL);
    if (!notice)
        return NULL;
    if (!lv_obj_add_event_cb(notice, connection_notice_deleted, LV_EVENT_DELETE, NULL)) {
        lv_obj_delete(notice);
        return NULL;
    }
    lv_obj_set_clickable(notice, false);
    /* Modal dialogs, fault overlays, and command feedback have priority. */
    lv_obj_move_to_index(notice, 0);
    return notice;
}

static void connection_wait_elapsed(lv_timer_t *timer) {
    (void)timer;
    s_connection_wait = NULL;
    lv_obj_delete(s_connection_notice);
    s_connection_notice = show_connection_notice(PS_UI_TR(connection_unavailable),
                                                 CONNECTION_WARNING_MS, PS_UI_TR(recovery));
    s_connection_warned = s_connection_notice != NULL;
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

static void set_status_banner(const char *text) {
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

void ps_shell_banners_update(const ps_ui_model *model) {
    set_status_banner(
        model->klippy_shutdown ? "Klipper shutdown - tap to open Reliability & Recovery" : NULL);
    if (model->klippy_shutdown || model->link_state == PS_LINK_LIVE) {
        if (s_connection_notice)
            lv_obj_delete(s_connection_notice);
        s_connection_warned = false;
        return;
    }
    if (!s_status_banner || s_connection_notice || s_connection_warned)
        return;

    s_connection_notice = show_connection_notice(PS_UI_TR(waiting_for_klipper), 0, NULL);
    if (!s_connection_notice)
        return;
    s_connection_wait = lv_timer_create(connection_wait_elapsed, CONNECTION_WAIT_MS, NULL);
    if (s_connection_wait)
        lv_timer_set_repeat_count(s_connection_wait, 1);
    else
        lv_obj_delete(s_connection_notice);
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
