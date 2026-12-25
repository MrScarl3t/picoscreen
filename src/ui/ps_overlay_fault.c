/*
 * Purpose: Full-screen red fault overlay with tap-to-acknowledge and attention animation.
 * Ownership: Static widget/timer/reason state owned by this module; LVGL-owned trees.
 * Threading: Single UI thread only; attention timer runs only while visible.
 * Allocation/lifetime: LVGL objects/timers; delete callback clears static pointers.
 * Related: ui/ps_overlays.c, ui/ps_ui_intent.c, ui/ps_ui.c
 */
#include "ui/ps_overlay_fault_internal.h"
#include "ui/ps_overlays.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#define FAULT_REASON_MAX 128
#define FAULT_TEXT_MAX 192
#define FAULT_PULSE_MS 150u
#define FAULT_GLOW_MS 50u

static lv_obj_t *s_layer;
static lv_obj_t *s_root;
static lv_obj_t *s_label;
static lv_timer_t *s_timer;
static bool s_active;
static void copy_ascii_reason(char *dst, size_t capacity, const char *source);
static int32_t s_attention = 1;
static int32_t s_pulse_step;
static char s_reason[FAULT_REASON_MAX];
static char s_suppressed[FAULT_REASON_MAX];

static void attention_tick(lv_timer_t *timer) {
    (void)timer;
    if (!s_root || !s_active) {
        ps_overlay_stop_timer(&s_timer);
        return;
    }
    if (s_attention == 2) {
        lv_opa_t opa = (s_pulse_step % 2 == 0) ? (lv_opa_t)140 : LV_OPA_COVER;
        ps_ui_m3_num(s_root, LV_STYLE_BG_OPA, opa, 0);
        s_pulse_step++;
        if (s_pulse_step >= 6) {
            ps_overlay_stop_timer(&s_timer);
            ps_ui_m3_num(s_root, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
        }
    } else if (s_attention == 3) {
        uint32_t phase = lv_tick_get() % 1200u;
        uint32_t tri = phase < 600u ? phase * 95u / 600u : (1200u - phase) * 95u / 600u;
        ps_ui_m3_num(s_root, LV_STYLE_BG_OPA, (int32_t)(160u + tri), 0);
    }
}

static void start_attention(void) {
    ps_overlay_stop_timer(&s_timer);
    s_pulse_step = 0;
    if (!s_root)
        return;
    ps_ui_m3_num(s_root, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    if (s_attention == 2)
        s_timer = ps_ui_timer_create(attention_tick, FAULT_PULSE_MS, NULL);
    else if (s_attention == 3)
        s_timer = ps_ui_timer_create(attention_tick, FAULT_GLOW_MS, NULL);
}

static int32_t clamp_attention(int32_t value) {
    if (value < 0)
        return 0;
    if (value > 3)
        return 3;
    return value;
}

static void rollback_root(void) {
    ps_overlay_stop_timer(&s_timer);
    s_root = NULL;
    s_label = NULL;
    s_active = false;
    s_pulse_step = 0;
    s_reason[0] = '\0';
    ps_overlays_sync_motion();
}

static void fault_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_root)
        return;
    rollback_root();
}

static void fault_clicked(lv_event_t *e) {
    (void)e;
    if (!s_active)
        return;
    snprintf(s_suppressed, sizeof(s_suppressed), "%s", s_reason);
    s_active = false;
    ps_overlays_sync_motion();
    ps_overlay_stop_timer(&s_timer);
    if (s_root) {
        lv_obj_t *root = s_root;
        lv_obj_delete(root);
    }
}

static bool create_root(void) {
    const ps_ui_model *model;
    char text[FAULT_TEXT_MAX];
    if (!s_layer)
        return false;
    if (s_root) {
        s_active = true;
        return true;
    }
    model = ps_ui_model_get();
    s_attention = clamp_attention(model ? model->fault_attention : 1);
    s_root = ps_overlay_create_root(s_layer);
    if (!s_root) {
        rollback_root();
        return false;
    }
    ps_ui_m3_style_apply_fill(s_root, PS_UI_M3_ROLE_ERROR);
    ps_ui_m3_num(s_root, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(s_root, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_RADIUS, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_LEFT, ps_ui_m3_space(4), 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_RIGHT, ps_ui_m3_space(4), 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_TOP, ps_ui_m3_space(4), 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_BOTTOM, ps_ui_m3_space(4), 0);
    lv_obj_set_flex_flow(s_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (!lv_obj_add_event_cb(s_root, fault_deleted, LV_EVENT_DELETE, NULL)) {
        lv_obj_t *root = s_root;
        s_root = NULL;
        lv_obj_delete(root);
        rollback_root();
        return false;
    }
    if (!lv_obj_add_event_cb(s_root, fault_clicked, LV_EVENT_CLICKED, NULL)) {
        lv_obj_delete(s_root);
        rollback_root();
        return false;
    }

    snprintf(text, sizeof(text), "%s\n\nTouch screen to acknowledge",
             s_reason[0] ? s_reason : "Printer fault");
    s_label = ps_ui_m3_label_create(s_root, text, PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_ON_ERROR);
    if (!s_label) {
        lv_obj_delete(s_root);
        rollback_root();
        return false;
    }
    lv_obj_set_width(s_label, LV_PCT(80));
    lv_label_set_long_mode(s_label, LV_LABEL_LONG_WRAP);
    ps_ui_m3_num(s_label, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    ps_ui_text_font(s_label, &lv_font_montserrat_20);

    s_active = true;
    start_attention();
    lv_obj_move_foreground(s_root);
    return true;
}

static void raise_internal(const char *reason) {
    if (!reason || !reason[0] || s_active)
        return;
    copy_ascii_reason(s_reason, sizeof(s_reason), reason);
    if (s_suppressed[0] && strcmp(s_suppressed, s_reason) == 0)
        return;
    if (!s_layer) {
        s_active = true;
        return;
    }
    (void)create_root();
}

static bool contains_ci(const char *hay, const char *needle) {
    size_t needle_len;
    if (!hay || !needle)
        return false;
    needle_len = strlen(needle);
    if (needle_len == 0)
        return true;
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < needle_len && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == needle_len)
            return true;
    }
    return false;
}

static void copy_ascii_reason(char *dst, size_t capacity, const char *source) {
    size_t out = 0;
    if (!dst || capacity == 0)
        return;
    if (!source)
        source = "";
    while (*source && out + 1 < capacity) {
        if ((unsigned char)source[0] == 0xe2 && (unsigned char)source[1] == 0x80 &&
            ((unsigned char)source[2] == 0x93 || (unsigned char)source[2] == 0x94)) {
            dst[out++] = '-';
            source += 3;
        } else {
            dst[out++] = *source++;
        }
    }
    dst[out] = '\0';
}

static bool runout_condition(const ps_ui_model *model) {
    uint8_t count;
    if (!model || model->snap.state != PS_PRINT_ERROR)
        return false;
    if (contains_ci(model->snap.message, "runout") || contains_ci(model->snap.message, "filament"))
        return true;
    count = model->alert_count;
    if (count > PS_UI_ALERTS_MAX)
        count = PS_UI_ALERTS_MAX;
    for (uint8_t i = 0; i < count; i++) {
        if (contains_ci(model->alerts[i], "runout") || contains_ci(model->alerts[i], "filament"))
            return true;
    }
    return false;
}

void ps_overlay_fault_attach(lv_obj_t *layer) {
    if (!layer)
        return;
    s_layer = layer;
    if (s_active && !s_root)
        create_root();
}

void ps_overlay_fault_update(const ps_ui_model *model) {
    int32_t attention;
    if (!model)
        return;
    attention = clamp_attention(model->fault_attention);
    if (s_root && attention != s_attention) {
        s_attention = attention;
        start_attention();
    }
    if (s_suppressed[0] && !model->klippy_shutdown && model->snap.state != PS_PRINT_ERROR)
        s_suppressed[0] = '\0';
    if (s_active)
        return;
    if (model->klippy_shutdown) {
        raise_internal("Firmware shutdown - restart required");
        return;
    }
    if (runout_condition(model))
        raise_internal("Filament runout - reload and resume");
}

void ps_overlay_fault_raise(const char *reason) {
    raise_internal(reason);
}

bool ps_overlay_fault_is_active(void) {
    return s_active;
}

void ps_overlay_fault_front(void) {
    if (s_root)
        lv_obj_move_foreground(s_root);
}
