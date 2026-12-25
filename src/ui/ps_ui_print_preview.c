/*
 * Purpose: Shows the cached finished-part thumbnail and live print-layer reveal.
 * Ownership: LVGL owns the preview; its delete event releases the timer and state.
 * Threading: Single UI thread only.
 * Lifetime: Borrows thumbnail pixels through the shared cache; allocates no image buffers.
 * Related: ui/ps_subjects.h, ui/ps_ui_thumb.c, ui/ps_ui_timers.c
 */
#include "ui/ps_ui_util.h"

#include <stdlib.h>

#include "ui/ps_subjects.h"
#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct {
    lv_timer_t *timer;
    int32_t revealed;
    uint8_t pulse;
} layer_reveal;

static int32_t reveal_target(void) {
    int32_t total = lv_subject_get_int(ps_subj_layers);
    int32_t layer = lv_subject_get_int(ps_subj_layer);
    if (total > 0 && layer > 0)
        return layer >= total ? 1000 : (int32_t)(((int64_t)layer * 1000) / total);
    int32_t progress = lv_subject_get_int(ps_subj_progress);
    return progress < 0 ? 0 : (progress > 100 ? 1000 : progress * 10);
}

static void reveal_draw(lv_event_t *event) {
    const layer_reveal *reveal = lv_event_get_user_data(event);
    if (reveal->revealed == 0 || reveal->revealed >= 1000)
        return;
    lv_obj_t *preview = lv_event_get_target(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(preview, &area);
    int32_t last = area.y2;
    int32_t shown = (lv_area_get_height(&area) * reveal->revealed) / 1000;
    area.y2 -= shown;
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = ps_ui_m3_role_color(PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
    rect.bg_opa = LV_OPA_30;
    rect.radius = ps_ui_m3_shape_card_radius();
    lv_draw_rect(layer, &rect, &area);

    /* A one-pixel highlight follows the boundary and pulses without changing layer. */
    area.y1 = area.y2;
    if (area.y2 < last)
        area.y2++;
    rect.bg_color = ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY);
    rect.radius = 0;
    rect.bg_opa = (lv_opa_t)(105 + 7 * reveal->pulse);
    lv_draw_rect(layer, &rect, &area);
}

static void paint_initial_shade(lv_obj_t *preview, int32_t revealed) {
    lv_obj_t *image = lv_obj_get_child(preview, 0);
    if (image)
        ps_ui_m3_num(image, LV_STYLE_OPA, revealed == 0 ? LV_OPA_70 : LV_OPA_COVER, 0);
}

static bool reveal_terminal(int32_t target) {
    return target <= 0 || target >= 1000;
}

static void scan_tick(lv_timer_t *timer) {
    lv_obj_t *preview = lv_timer_get_user_data(timer);
    layer_reveal *reveal = preview ? lv_obj_get_user_data(preview) : NULL;
    int32_t target;
    int32_t delta;
    bool terminal;
    if (!reveal)
        return;
    target = reveal_target();
    delta = target - reveal->revealed;
    terminal = reveal_terminal(target);
    if (delta != 0) {
        reveal->revealed += delta / 3 + (delta > 0 ? 1 : -1);
        if ((delta > 0 && reveal->revealed > target) || (delta < 0 && reveal->revealed < target))
            reveal->revealed = target;
        paint_initial_shade(preview, reveal->revealed);
        if (reveal->revealed == target && terminal) {
            reveal->pulse = 0;
            lv_obj_invalidate(preview);
            ps_overlay_stop_timer(&reveal->timer);
            return;
        }
    } else if (terminal) {
        reveal->pulse = 0;
        ps_overlay_stop_timer(&reveal->timer);
        return;
    }
    unsigned phase = (unsigned)(lv_tick_get() % 1600u) / 50u;
    reveal->pulse = (uint8_t)(phase < 16 ? phase : 31u - phase);
    lv_obj_invalidate(preview);
}

static void reveal_sync(lv_obj_t *preview, layer_reveal *reveal) {
    int32_t target;
    bool active;
    if (!preview || !reveal)
        return;
    target = reveal_target();
    active = target != reveal->revealed || (target > 0 && target < 1000);
    if (!active) {
        ps_overlay_stop_timer(&reveal->timer);
        return;
    }
    if (!reveal->timer)
        reveal->timer = ps_ui_timer_create(scan_tick, 50, preview);
}

static void reveal_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *preview = lv_observer_get_target_obj(observer);
    layer_reveal *reveal = lv_observer_get_user_data(observer);
    reveal_sync(preview, reveal);
}

static void reveal_delete(lv_event_t *event) {
    layer_reveal *reveal = lv_event_get_user_data(event);
    if (!reveal)
        return;
    ps_overlay_stop_timer(&reveal->timer);
    free(reveal);
}

lv_obj_t *ps_ui_print_preview(lv_obj_t *parent, const ps_ui_model *model, int32_t size) {
    lv_obj_t *preview = ps_ui_thumb_box(parent, model->current_thumbnail, ps_ui_m3_scale_px(size),
                                        ps_ui_m3_scale_px(size));
    if (!preview || !model->animations || model->motion_level != 2 ||
        ps_ui_m3_motion_mode() != PS_UI_M3_MOTION_EXPRESSIVE ||
        model->snap.state != PS_PRINT_PRINTING)
        return preview;

    layer_reveal *reveal = calloc(1, sizeof(*reveal));
    if (!reveal)
        return preview;
    if (!lv_obj_add_event_cb(preview, reveal_delete, LV_EVENT_DELETE, reveal)) {
        free(reveal);
        return preview;
    }
    reveal->revealed = reveal_target();
    if (lv_obj_add_event_cb(preview, reveal_draw, LV_EVENT_DRAW_POST, reveal)) {
        paint_initial_shade(preview, reveal->revealed);
        lv_obj_set_user_data(preview, reveal);
        (void)lv_subject_add_observer_obj(ps_subj_layers, reveal_changed, preview, reveal);
        (void)lv_subject_add_observer_obj(ps_subj_layer, reveal_changed, preview, reveal);
        (void)lv_subject_add_observer_obj(ps_subj_progress, reveal_changed, preview, reveal);
        reveal_sync(preview, reveal);
    }
    return preview;
}
