/*
 * Purpose: Camera discovery and preview modal.
 * Ownership: Modal owns preview, asynchronous fetch and local controls.
 * Thread/reentrancy: Single UI thread; callbacks are LVGL event driven.
 * Allocation/lifetime: Preview job released on dialog deletion.
 * Related: ps_modal_camera.h, ui/screens/ps_modals.h, ui/ps_ui_intent.h, libs/m3e/m3e_modal.h
 */
#include "ui/screens/ps_modal_camera.h"
#include "ui/screens/ps_camera_fetch.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

typedef struct camera_state {
    lv_obj_t *dialog;
    lv_obj_t *stream_label;
    lv_obj_t *preview;
    ps_camera_fetch *fetch;
    lv_timer_t *poll;
    lv_obj_t *status_label;
    lv_obj_t *zoom_btn;
    lv_obj_t *rotate_btn;
    lv_obj_t *flip_btn;
    lv_obj_t *mirror_btn;
    lv_obj_t *timelapse_btn;
    int32_t zoom_idx;
    bool rotate;
    bool flip;
    bool mirror;
    bool timelapse_on;
    uint32_t frames;
    uint32_t refreshes;
} camera_state;

static camera_state s_cam;

static void camera_reset(void) {
    s_cam = (camera_state){.timelapse_on = true};
}
static void camera_update_labels(void) {
    static const char *const zooms[] = {"1x", "2x", "4x", "8x"};
    char text[40];
    snprintf(text, sizeof(text), PS_UI_TR(zoom_format), zooms[(uint32_t)s_cam.zoom_idx % 4u]);
    m3e_button_set_label(s_cam.zoom_btn, text);
    m3e_button_set_label(s_cam.rotate_btn,
                         s_cam.rotate ? PS_UI_TR(rotate_on) : PS_UI_TR(rotate_off));
    m3e_button_set_label(s_cam.flip_btn, s_cam.flip ? PS_UI_TR(flip_on) : PS_UI_TR(flip_off));
    m3e_button_set_label(s_cam.mirror_btn,
                         s_cam.mirror ? PS_UI_TR(mirror_on) : PS_UI_TR(mirror_off));
    m3e_button_set_label(s_cam.timelapse_btn,
                         s_cam.timelapse_on ? PS_UI_TR(timelapse_on) : PS_UI_TR(timelapse_off));
    m3e_button_set_checked(s_cam.timelapse_btn, s_cam.timelapse_on);
}

static void close_pressed(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}
static void dialog_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_cam.dialog)
        return;
#ifndef __EMSCRIPTEN__
    ps_overlay_stop_timer(&s_cam.poll);
    if (s_cam.preview)
        lv_image_set_src(s_cam.preview, NULL);
    ps_camera_fetch_destroy(s_cam.fetch);
#endif
    camera_reset();
}

#ifndef __EMSCRIPTEN__
static void camera_poll(lv_timer_t *timer) {
    (void)timer;
    if (!ps_camera_fetch_step(s_cam.fetch))
        return;
    ps_overlay_stop_timer(&s_cam.poll);
    const lv_image_dsc_t *frame = ps_camera_fetch_image(s_cam.fetch);
    if (frame) {
        lv_image_set_src(s_cam.preview, frame);
        lv_obj_set_hidden(s_cam.preview, false);
        lv_obj_set_hidden(s_cam.stream_label, true);
        lv_label_set_text_fmt(s_cam.status_label, "%s (%s)", ps_camera_fetch_name(s_cam.fetch),
                              ps_camera_fetch_status(s_cam.fetch));
    } else
        lv_label_set_text(s_cam.stream_label, ps_camera_fetch_status(s_cam.fetch));
}

static void camera_request(bool next) {
    if (s_cam.poll)
        return;
    lv_image_set_src(s_cam.preview, NULL);
    lv_obj_set_hidden(s_cam.preview, true);
    lv_obj_set_hidden(s_cam.stream_label, false);
    lv_label_set_text(s_cam.stream_label, PS_UI_TR(camera_loading));
    if (ps_camera_fetch_start(s_cam.fetch, next))
        s_cam.poll = ps_ui_timer_create(camera_poll, 50, NULL);
    else
        lv_label_set_text(s_cam.stream_label, ps_camera_fetch_status(s_cam.fetch));
}

static void next_pressed(lv_event_t *e) {
    (void)e;
    camera_request(true);
}
#endif

static void zoom_pressed(lv_event_t *e) {
    (void)e;
    s_cam.zoom_idx = (s_cam.zoom_idx + 1) % 4;
    camera_update_labels();
}

static void rotate_pressed(lv_event_t *e) {
    (void)e;
    s_cam.rotate = !s_cam.rotate;
    camera_update_labels();
}
static void flip_pressed(lv_event_t *e) {
    (void)e;
    s_cam.flip = !s_cam.flip;
    camera_update_labels();
}
static void mirror_pressed(lv_event_t *e) {
    (void)e;
    s_cam.mirror = !s_cam.mirror;
    camera_update_labels();
}

static void refresh_pressed(lv_event_t *e) {
    (void)e;
#ifndef __EMSCRIPTEN__
    if (s_cam.fetch) {
        camera_request(false);
        return;
    }
#endif
    char text[64];
    s_cam.refreshes++;
    snprintf(text, sizeof(text), PS_UI_TR(camera_no_live_stream_refresh),
             (unsigned)s_cam.refreshes);
    lv_label_set_text(s_cam.stream_label, text);
    snprintf(text, sizeof(text), PS_UI_TR(camera_refreshed_at), (unsigned)lv_tick_get());
    lv_label_set_text(s_cam.status_label, text);
    ps_ui_toast_show(PS_UI_TR(camera_refresh_requested), 1800, false);
}

static void timelapse_pressed(lv_event_t *e) {
    (void)e;
    s_cam.timelapse_on = !s_cam.timelapse_on;
    camera_update_labels();
}

static void capture_pressed(lv_event_t *e) {
    (void)e;
    if (!s_cam.timelapse_on) {
        ps_ui_toast_show(PS_UI_TR(camera_enable_timelapse_first), 2000, false);
        return;
    }
    char text[48];
    s_cam.frames++;
    snprintf(text, sizeof(text), PS_UI_TR(camera_captured_frame), (unsigned)s_cam.frames);
    lv_label_set_text(s_cam.status_label, text);
    ps_ui_toast_show(text, 2000, false);
}
static void reset_frames_pressed(lv_event_t *e) {
    (void)e;
    s_cam.frames = 0;
    lv_label_set_text(s_cam.status_label, PS_UI_TR(camera_frames_captured_zero));
    ps_ui_toast_show(PS_UI_TR(camera_frames_reset), 1800, false);
}

static lv_obj_t *row_button(lv_obj_t *parent, const char *label, lv_event_cb_t cb,
                            m3e_button_variant_t variant) {
    lv_obj_t *btn = m3e_button_create(parent, label, variant);
    lv_obj_t *text = lv_obj_get_child(btn, 0);
    lv_obj_set_height(btn, 30);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_width(btn, 0);
    lv_obj_set_ext_click_area(btn, 7);
    if (text) {
        ps_ui_text_font(text, &lv_font_montserrat_10);
        ps_ui_button_fit(btn);
    }
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    return btn;
}
static lv_obj_t *button_row(lv_obj_t *body) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, 30);
    ps_ui_pad(row, 0, 0, 2);
    return row;
}
static void build_sources(lv_obj_t *body) {
#ifndef __EMSCRIPTEN__
    if (s_cam.fetch) {
        (void)row_button(button_row(body), PS_UI_TR(camera_next), next_pressed, M3E_BUTTON_TONAL);
        return;
    }
#endif
    const char *labels[] = {PS_UI_TR(toolhead), PS_UI_TR(camera_overview)};
    ps_ui_segment_fill(ps_ui_segment(body, labels, 2, 0, NULL));
}
static void build_preview(lv_obj_t *body, bool small) {
    lv_obj_t *frame = ps_ui_surface_box(body, small ? 60 : 96, M3E_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(frame, LV_PCT(100));
    lv_obj_set_flex_flow(frame, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(frame, 0, 1, 1);
    s_cam.preview = lv_image_create(frame);
    lv_obj_set_size(s_cam.preview, LV_PCT(100), small ? 40 : 72);
    lv_image_set_inner_align(s_cam.preview, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_hidden(s_cam.preview, true);
    s_cam.stream_label = ps_ui_label(frame, PS_UI_TR(camera_no_live_stream), M3E_TEXT_LABEL,
                                     M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(s_cam.stream_label, &lv_font_montserrat_10);
    s_cam.status_label = ps_ui_label(frame, PS_UI_TR(camera_frames_captured_zero), M3E_TEXT_MICRO,
                                     M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(s_cam.status_label, &lv_font_montserrat_10);
}
static void build_controls(lv_obj_t *body) {
    lv_obj_t *row1 = button_row(body);
    lv_obj_t *row2 = button_row(body);
    char zoom_label[40];
    snprintf(zoom_label, sizeof(zoom_label), PS_UI_TR(zoom_format), "1x");
    s_cam.zoom_btn = row_button(row1, zoom_label, zoom_pressed, M3E_BUTTON_STANDARD);
    s_cam.rotate_btn = row_button(row1, PS_UI_TR(rotate_off), rotate_pressed, M3E_BUTTON_STANDARD);
    s_cam.flip_btn = row_button(row1, PS_UI_TR(flip_off), flip_pressed, M3E_BUTTON_STANDARD);
    s_cam.mirror_btn = row_button(row1, PS_UI_TR(mirror_off), mirror_pressed, M3E_BUTTON_STANDARD);
    (void)row_button(row2, PS_UI_TR(refresh), refresh_pressed, M3E_BUTTON_STANDARD);
    s_cam.timelapse_btn =
        row_button(row2, PS_UI_TR(timelapse_on), timelapse_pressed, M3E_BUTTON_TONAL);
    (void)row_button(row2, PS_UI_TR(capture_frame), capture_pressed, M3E_BUTTON_TONAL);
    (void)row_button(row2, PS_UI_TR(reset_frames), reset_frames_pressed, M3E_BUTTON_STANDARD);
}

static bool live_discovery(const ps_ui_model *model) {
#ifdef __EMSCRIPTEN__
    (void)model;
    return false;
#else
    return model->link_state == PS_LINK_LIVE && !model->mock_host_metrics &&
           model->snap.printer.host[0] && model->snap.printer.port;
#endif
}

bool ps_modal_camera_available(const ps_ui_model *model) {
    return model && ((model->caps.flags & PS_CAP_CAMERA) || live_discovery(model));
}

void ps_modal_camera_open(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!ctx)
        ctx = ps_ui_ctx_get();
    const ps_ui_model *model = ctx ? ctx->model : NULL;
    if (!ps_modal_camera_available(model)) {
        ps_ui_toast_show(PS_UI_TR(camera_no_stream_configured), 2400, false);
        return;
    }
    if (!ps_ui_module_enabled(model, PS_MODULE_CAMERA)) {
        ps_ui_toast_show(PS_UI_TR(camera_disabled), 2400, false);
        return;
    }
    parent = parent ? parent : ps_ui_layer();
    if (!parent || s_cam.dialog)
        return;
    camera_reset();
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(camera));
    if (!dialog)
        return;
    m3e_modal_set_compact(dialog, true);
    s_cam.dialog = dialog;
    lv_obj_add_event_cb(dialog, dialog_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, 1, 1);
    bool small =
        m3e_tokens_compact() || m3e_panel_dp(lv_display_get_vertical_resolution(NULL)) <= 360;
#ifndef __EMSCRIPTEN__
    if (live_discovery(model)) {
        ps_url printer = {.port = model->snap.printer.port};
        snprintf(printer.host, sizeof(printer.host), "%s", model->snap.printer.host);
        s_cam.fetch = ps_camera_fetch_create(&printer);
    }
#endif
    build_sources(body);
    build_preview(body, small);
    build_controls(body);
    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), M3E_BUTTON_TONAL);
    if (close) {
        lv_obj_set_width(close, LV_PCT(30));
        lv_obj_set_ext_click_area(close, 8);
        lv_obj_add_event_cb(close, close_pressed, LV_EVENT_CLICKED, dialog);
    }
    camera_update_labels();
    ps_modal_finish(dialog);
#ifndef __EMSCRIPTEN__
    if (s_cam.fetch)
        camera_request(false);
#endif
}
