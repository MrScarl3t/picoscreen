#include "ui/ps_ui_util.h"

/* Only app-owned timers belong here. LVGL display/input timers stay live for wake. */
#define PS_UI_TIMER_MAX 32
static lv_timer_t *s_timers[PS_UI_TIMER_MAX];
static bool s_timers_dark;

lv_timer_t *ps_ui_timer_create(lv_timer_cb_t cb, uint32_t period, void *user_data) {
    for (size_t i = 0; i < PS_UI_TIMER_MAX; i++) {
        if (s_timers[i])
            continue;
        lv_timer_t *timer = lv_timer_create(cb, period, user_data);
        if (!timer)
            return NULL;
        if (s_timers_dark)
            lv_timer_pause(timer);
        s_timers[i] = timer;
        return timer;
    }
    return NULL;
}

void ps_ui_timer_delete(lv_timer_t *timer) {
    if (!timer)
        return;
    for (size_t i = 0; i < PS_UI_TIMER_MAX; i++) {
        if (s_timers[i] == timer) {
            s_timers[i] = NULL;
            lv_timer_delete(timer);
            return;
        }
    }
}

void ps_overlay_stop_timer(lv_timer_t **timer) {
    if (*timer) {
        ps_ui_timer_delete(*timer);
        *timer = NULL;
    }
}

void ps_ui_timers_set_dark(bool dark) {
    s_timers_dark = dark;
    for (size_t i = 0; i < PS_UI_TIMER_MAX; i++) {
        lv_timer_t *timer = s_timers[i];
        if (!timer)
            continue;
        if (dark)
            lv_timer_pause(timer);
        else {
            lv_timer_reset(timer);
            lv_timer_resume(timer);
        }
    }
}
