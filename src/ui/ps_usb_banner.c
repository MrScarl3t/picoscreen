/*
 * Purpose: Shows a tappable shell-slot USB hot-plug strip with 5 s auto-hide.
 * Ownership: Module owns static root/timer/insertion state; LVGL owns widgets.
 * Threading: Single UI thread only; timer runs on the LVGL loop.
 * Lifetime: Root/timer self-delete with shell rebuild; delete clears root/timer.
 * Related: ui/ps_usb_banner.h, ui/ps_shell.c, ui/ps_ui.c, ui/screens/ps_print.c
 */
#include "ui/ps_usb_banner.h"

#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/widgets/ps_ui_widgets.h"

#define USB_BANNER_MS 5000u

static lv_obj_t *s_root;
static lv_timer_t *s_timer;
static bool s_seen;
static bool s_visible;
static bool s_click_pending;

static void hide_banner(bool clear_seen) {
    ps_overlay_stop_timer(&s_timer);
    s_visible = false;
    s_click_pending = false;
    if (clear_seen)
        s_seen = false;
    if (s_root) {
        lv_obj_t *root = s_root;
        s_root = NULL;
        lv_obj_delete(root);
    }
    ps_shell_usb_slot_close();
}

static void banner_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_root)
        return;
    ps_overlay_stop_timer(&s_timer);
    s_root = NULL;
    s_visible = false;
}

static void banner_click_async(void *user_data) {
    (void)user_data;
    if (!s_click_pending)
        return;
    s_click_pending = false;
    hide_banner(false);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_print_show_tab(PS_PRINT_TAB_USB);
}

static void banner_clicked(lv_event_t *e) {
    (void)e;
    if (s_click_pending)
        return;
    s_click_pending = true;
    if (lv_async_call(banner_click_async, NULL) != LV_RESULT_OK)
        s_click_pending = false;
}

static void banner_timeout(lv_timer_t *timer) {
    if (s_timer == timer) {
        ps_ui_timer_delete(s_timer);
        s_timer = NULL;
    }
    hide_banner(false);
}

static void create_banner(void) {
    lv_obj_t *slot = ps_shell_usb_slot_open();
    if (!slot || s_root)
        return;
    lv_obj_t *box = lv_obj_create(slot);
    if (!box)
        return;
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, true);
    lv_obj_set_height(box, ps_ui_m3_scale_px(48));
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_style_apply_bg(box, PS_UI_M3_ROLE_PRIMARY_CONTAINER);
    ps_ui_m3_style_apply_shape(box, PS_UI_M3_SHAPE_FULL);
    lv_obj_set_width(box, LV_PCT(100));
    ps_ui_pad(box, ps_ui_m3_space(1), 0, ps_ui_m3_space(1));
    lv_obj_t *label = ps_ui_m3_label_create(box, PS_UI_TR(usb_banner_text), PS_UI_M3_TEXT_LABEL,
                                            PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
    ps_ui_single_line(label);
    lv_obj_add_event_cb(box, banner_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(box, banner_clicked, LV_EVENT_CLICKED, NULL);
    s_root = box;
    if (!s_timer)
        s_timer = ps_ui_timer_create(banner_timeout, USB_BANNER_MS, NULL);
}

void ps_usb_banner_detach(void) {
    s_root = NULL;
}

void ps_usb_banner_attach(void) {
    if (s_visible && !s_root)
        create_banner();
}

void ps_usb_banner_update(bool present) {
    if (!present) {
        hide_banner(true);
        return;
    }
    if (s_seen)
        return;
    s_seen = true;
    s_visible = true;
    create_banner();
}

void ps_usb_banner_reset(void) {
    hide_banner(true);
}
