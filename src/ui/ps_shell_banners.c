#include "ui/ps_shell_banners.h"

#include "m3_tpl_snackbar.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/widgets/ps_ui_widgets.h"

#define CONNECTION_WAIT_MS 30000u
#define CONNECTION_WARNING_MS 6000u

static lv_obj_t *s_status_banner;
static lv_obj_t *s_banner;
static lv_obj_t *s_connection_notice;
static lv_timer_t *s_connection_wait;
static bool s_connection_warned;
static m3_tpl_snackbar_state_t s_connection_state;
static lv_timer_t *s_connection_clock;
static lv_timer_t *s_connection_timeout;

static void open_recovery(void *user_data) {
    (void)user_data;
    const ps_ui_model *m = ps_ui_model_get();
    int32_t from = m ? m->active_screen : -1;
    if (from >= 0 && from != PS_SCREEN_ID_system)
        ps_ui_nav_push(from, ps_ui_screen_subtab(from));
    ps_system_section_set(PS_SYS_RELIABILITY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
}

static void untrack_snackbar_timers(void) {
    if (s_connection_clock) {
        ps_ui_m3_untrack_timer(s_connection_clock);
        s_connection_clock = NULL;
    }
    if (s_connection_timeout) {
        ps_ui_m3_untrack_timer(s_connection_timeout);
        s_connection_timeout = NULL;
    }
}

static void track_snackbar_timers(void) {
    untrack_snackbar_timers();
    s_connection_clock = s_connection_state.clock;
    s_connection_timeout = s_connection_state.timeout;
    ps_ui_m3_track_timer(s_connection_clock);
    ps_ui_m3_track_timer(s_connection_timeout);
}

static void destroy_connection_notice(void) {
    untrack_snackbar_timers();
    if (s_connection_wait) {
        ps_ui_timer_delete(s_connection_wait);
        s_connection_wait = NULL;
    }
    s_connection_notice = NULL;
    if (s_connection_state.root)
        m3_tpl_snackbar_destroy(&s_connection_state);
}

static void connection_dismiss(void *user) {
    (void)user;
    destroy_connection_notice();
}

static void connection_action(void *user) {
    (void)user;
    destroy_connection_notice();
    open_recovery(NULL);
}

static void banner_pressed(lv_event_t *e) {
    (void)e;
    open_recovery(NULL);
}

static void connection_notice_deleted(lv_event_t *e) {
    (void)e;
    s_connection_notice = NULL;
    if (s_connection_wait) {
        ps_ui_timer_delete(s_connection_wait);
        s_connection_wait = NULL;
    }
    untrack_snackbar_timers();
}

static lv_obj_t *show_connection_notice(const char *text, uint32_t duration_ms,
                                        const char *action) {
    if (!text || !text[0])
        return NULL;
    if (s_connection_notice || s_connection_state.root)
        destroy_connection_notice();
    const m3_tpl_snackbar_cfg_t cfg = {
        .message = text,
        .action_label = action,
        .action = action ? connection_action : NULL,
        .dismiss = connection_dismiss,
        .user = NULL,
        .timeout_ms = duration_ms,
        .multiline = false,
        .dismissible = false,
        .docked = true,
    };
    lv_obj_t *notice =
        m3_tpl_snackbar_create(ps_ui_layer(), ps_ui_m3_context(), &s_connection_state, &cfg);
    if (!notice)
        return NULL;
    s_connection_notice = notice;
    if (!lv_obj_add_event_cb(notice, connection_notice_deleted, LV_EVENT_DELETE, NULL)) {
        s_connection_notice = NULL;
        lv_obj_delete(notice);
        return NULL;
    }
    track_snackbar_timers();
    /* Modal dialogs, fault overlays, and command feedback have priority. */
    lv_obj_move_to_index(notice, 0);
    return notice;
}

static void connection_wait_elapsed(lv_timer_t *timer) {
    if (s_connection_wait == timer)
        s_connection_wait = NULL;
    ps_ui_timer_delete(timer);
    destroy_connection_notice();
    s_connection_notice = show_connection_notice(PS_UI_TR(connection_unavailable),
                                                 CONNECTION_WARNING_MS, PS_UI_TR(recovery));
    s_connection_warned = s_connection_notice != NULL;
}

void ps_shell_banners_build(lv_obj_t *content, bool narrow) {
    s_status_banner = ps_ui_label(content, "", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_ERROR);
    lv_obj_set_hidden(s_status_banner, true);
    lv_obj_set_width(s_status_banner, LV_PCT(100));
    ps_ui_m3_num(s_status_banner, LV_STYLE_MIN_HEIGHT,
                 narrow ? ps_ui_m3_scale_px(32) : ps_ui_m3_scale_px(36), 0);
    ps_ui_m3_num(s_status_banner, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_role(s_status_banner, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_ERROR, 0);
    ps_ui_m3_num(s_status_banner, LV_STYLE_PAD_LEFT, ps_ui_m3_space(1), 0);
    ps_ui_m3_num(s_status_banner, LV_STYLE_PAD_RIGHT, ps_ui_m3_space(1), 0);
    ps_ui_m3_num(s_status_banner, LV_STYLE_PAD_TOP, ps_ui_m3_space(1), 0);
    ps_ui_m3_num(s_status_banner, LV_STYLE_PAD_BOTTOM, ps_ui_m3_space(1), 0);
    ps_ui_m3_num(s_status_banner, LV_STYLE_RADIUS, ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_SM), 0);
    ps_ui_text_font(s_status_banner, narrow ? &lv_font_montserrat_10 : &lv_font_montserrat_12);
    lv_label_set_long_mode(s_status_banner, LV_LABEL_LONG_DOT);
    lv_obj_set_clickable(s_status_banner, true);
    lv_obj_set_ext_click_area(s_status_banner, ps_ui_m3_scale_px(8));
    lv_obj_add_event_cb(s_status_banner, banner_pressed, LV_EVENT_CLICKED, NULL);

    s_banner = ps_ui_label(content, "", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_ERROR_CONTAINER);
    lv_obj_set_hidden(s_banner, true);
    lv_obj_set_width(s_banner, LV_PCT(100));
    ps_ui_m3_num(s_banner, LV_STYLE_MIN_HEIGHT, ps_ui_m3_scale_px(48), 0);
    ps_ui_m3_num(s_banner, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_role(s_banner, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_ERROR_CONTAINER, 0);
    ps_ui_m3_num(s_banner, LV_STYLE_PAD_LEFT, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(s_banner, LV_STYLE_PAD_RIGHT, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(s_banner, LV_STYLE_PAD_TOP, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(s_banner, LV_STYLE_PAD_BOTTOM, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(s_banner, LV_STYLE_RADIUS, ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_SM), 0);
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
    set_status_banner(model->klippy_shutdown ? PS_UI_TR(klipper_shutdown_banner) : NULL);
    if (model->klippy_shutdown || model->link_state == PS_LINK_LIVE) {
        destroy_connection_notice();
        s_connection_warned = false;
        return;
    }
    if (!s_status_banner || s_connection_notice || s_connection_warned)
        return;

    s_connection_notice = show_connection_notice(PS_UI_TR(waiting_for_klipper), 0, NULL);
    if (!s_connection_notice)
        return;
    s_connection_wait = ps_ui_timer_create(connection_wait_elapsed, CONNECTION_WAIT_MS, NULL);
    if (!s_connection_wait)
        destroy_connection_notice();
}

void ps_shell_banner(const char *text, bool error) {
    if (!s_banner)
        return;
    if (!text || !text[0]) {
        lv_obj_set_hidden(s_banner, true);
        return;
    }
    lv_label_set_text(s_banner, text);
    ps_ui_m3_role(s_banner, LV_STYLE_BG_COLOR,
                  error ? PS_UI_M3_ROLE_ERROR_CONTAINER : PS_UI_M3_ROLE_PRIMARY_CONTAINER, 0);
    ps_ui_m3_role(s_banner, LV_STYLE_TEXT_COLOR,
                  error ? PS_UI_M3_ROLE_ON_ERROR_CONTAINER : PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER, 0);
    lv_obj_set_hidden(s_banner, false);
}
