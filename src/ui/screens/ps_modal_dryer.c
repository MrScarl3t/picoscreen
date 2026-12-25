/*
 * Purpose: Filament dryer modal with 4 presets, drying state, and bounded gcode intents.
 * Ownership: Creates one modal subtree under parent; owns session state across reopen.
 * Thread/reentrancy: Single UI thread only; callbacks are LVGL event driven.
 * Allocation/lifetime: No heap; widgets self-delete; drying state is static until reset.
 * Related: ps_modal_dryer.h, ui/screens/ps_spools_dryer.c, ui/ps_ui_intent.h,
 * libs/m3e/ps_ui_m3_modal.h
 */
#include "ui/screens/ps_modal_dryer.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct dryer_preset {
    const char *name;
    int32_t temp_c;
    int32_t duration_min;
    int32_t hours;
} dryer_preset;

static const dryer_preset s_presets[] = {
    {"PLA", 45, 240, 4},
    {"PETG/TPU", 55, 360, 6},
    {"ABS/ASA", 65, 360, 6},
    {"PA/PC", 75, 480, 8},
};
#define DRYER_PRESET_COUNT ((int32_t)(sizeof(s_presets) / sizeof(s_presets[0])))

static const char *preset_label(int32_t index) {
    switch (index) {
    case 0:
        return PS_UI_TR(dryer_preset_pla);
    case 1:
        return PS_UI_TR(dryer_preset_petg);
    case 2:
        return PS_UI_TR(dryer_preset_abs);
    case 3:
        return PS_UI_TR(dryer_preset_pa);
    default:
        return "";
    }
}

static lv_obj_t *s_dialog;
static lv_obj_t *s_preset_btns[DRYER_PRESET_COUNT];
static int32_t s_selected;
static bool s_drying;
static int32_t s_temp_c;
static int32_t s_preset_idx = -1;
static int32_t s_pending_preset = -1;
static uint32_t s_pending_tag;
static bool s_refresh_pending;

static void preset_update(void) {
    for (int32_t i = 0; i < DRYER_PRESET_COUNT; i++)
        if (s_preset_btns[i])
            ps_ui_m3_button_set_checked(s_preset_btns[i], i == s_selected);
}

static void refresh_async(void *unused) {
    (void)unused;
    s_refresh_pending = false;
    ps_ui_refresh_screen();
}

static void close_pressed(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void dialog_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_dialog)
        return;
    s_dialog = NULL;
    memset(s_preset_btns, 0, sizeof(s_preset_btns));
}

static void preset_pressed(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index >= DRYER_PRESET_COUNT)
        return;
    s_selected = index;
    preset_update();
}

void ps_modal_dryer_command_completed(uint32_t tag, ps_err_t error) {
    if (tag == 0 || tag != s_pending_tag)
        return;
    s_pending_tag = 0;
    if (error != PS_OK) {
        ps_ui_toast_show(error == PS_ERR_UNCERTAIN ? PS_UI_TR(dryer_outcome_uncertain)
                                                   : PS_UI_TR(dryer_command_failed),
                         2600, true);
        return;
    }
    s_preset_idx = s_pending_preset;
    s_drying = s_preset_idx >= 0;
    s_temp_c = s_drying ? s_presets[s_preset_idx].temp_c : 0;
    if (s_drying) {
        const dryer_preset *preset = &s_presets[s_preset_idx];
        char toast[96];
        snprintf(toast, sizeof(toast), PS_UI_TR(dryer_started_format), preset->name,
                 (int)preset->temp_c, (int)preset->hours);
        ps_ui_toast_show(toast, 2600, false);
    } else {
        ps_ui_toast_show(PS_UI_TR(dryer_stopped), 2400, false);
    }
    if (!s_refresh_pending)
        s_refresh_pending = lv_async_call(refresh_async, NULL) == LV_RESULT_OK;
}

static void submit_dryer(const char *gcode, int32_t preset) {
    if (s_pending_tag != 0)
        return;
    ps_command_intent intent = ps_intent_gcode(gcode);
    intent.completion_tag = ps_ui_intent_next_completion_tag();
    if (ps_ui_intent_submit(intent) != PS_OK)
        return;
    s_pending_tag = intent.completion_tag;
    s_pending_preset = preset;
    if (s_dialog)
        ps_ui_m3_modal_close(s_dialog);
    ps_ui_toast_show(PS_UI_TR(dryer_waiting), 2600, false);
}

static void start_pressed(lv_event_t *e) {
    (void)e;
    if (s_selected < 0 || s_selected >= DRYER_PRESET_COUNT)
        return;
    const dryer_preset *preset = &s_presets[s_selected];
    char gcode[PS_GCODE_MAX];
    snprintf(gcode, sizeof(gcode), "DRYER_START TEMP=%d DURATION=%d", (int)preset->temp_c,
             (int)preset->duration_min);
    submit_dryer(gcode, s_selected);
}

static void stop_pressed(lv_event_t *e) {
    (void)e;
    submit_dryer("DRYER_STOP", -1);
}

static void build_presets(lv_obj_t *body) {
    lv_obj_t *hint = ps_ui_label(body, PS_UI_TR(dryer_hint), PS_UI_M3_TEXT_LABEL,
                                 PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(hint, &lv_font_montserrat_10);
    for (int32_t row_idx = 0; row_idx < 2; row_idx++) {
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, 48);
        ps_ui_pad(row, 0, 0, 4);
        for (int32_t col = 0; col < 2; col++) {
            int32_t idx = row_idx * 2 + col;
            lv_obj_t *btn =
                ps_ui_m3_button_create(row, preset_label(idx), PS_UI_M3_BUTTON_STANDARD);
            lv_obj_t *text = lv_obj_get_child(btn, 0);
            lv_obj_set_height(btn, 48);
            lv_obj_set_flex_grow(btn, 1);
            lv_obj_set_width(btn, 0);
            lv_obj_set_ext_click_area(btn, 4);
            if (text) {
                ps_ui_text_font(text, &lv_font_montserrat_12);
                ps_ui_button_fit(btn);
            }
            s_preset_btns[idx] = btn;
            lv_obj_add_event_cb(btn, preset_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
        }
    }
    preset_update();
}

static void build_drying(lv_obj_t *body) {
    lv_obj_t *card = ps_ui_surface_box(body, 72, PS_UI_M3_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(card, 4, 2, 2);
    const dryer_preset *preset =
        (s_preset_idx >= 0 && s_preset_idx < DRYER_PRESET_COUNT) ? &s_presets[s_preset_idx] : NULL;
    char title[64];
    char detail[64];
    if (preset) {
        snprintf(title, sizeof(title), PS_UI_TR(dryer_drying_format), preset->name);
        snprintf(detail, sizeof(detail), "%d°C - %dh", (int)preset->temp_c, (int)preset->hours);
    } else {
        snprintf(title, sizeof(title), "%s", PS_UI_TR(dryer_drying));
        snprintf(detail, sizeof(detail), "%d°C", (int)s_temp_c);
    }
    lv_obj_t *t = ps_ui_label(card, title, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(t, &lv_font_montserrat_12);
    lv_obj_t *d = ps_ui_label(card, detail, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(d, &lv_font_montserrat_10);
    lv_obj_t *note = ps_ui_label(body, PS_UI_TR(dryer_active_note), PS_UI_M3_TEXT_LABEL,
                                 PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(note, &lv_font_montserrat_10);
}

void ps_modal_dryer_open(lv_obj_t *parent) {
    if (!parent)
        parent = ps_ui_layer();
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    const ps_ui_model *model = ctx ? ctx->model : NULL;
    if (!model || (model->caps.flags & PS_CAP_DRYER) == 0u) {
        ps_ui_toast_show(PS_UI_TR(dryer_no_config), 2400, false);
        return;
    }
    if (s_pending_tag != 0) {
        ps_ui_toast_show(PS_UI_TR(dryer_waiting), 2600, false);
        return;
    }
    if (!parent || s_dialog)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(dryer_title));
    if (!dialog)
        return;
    ps_ui_m3_modal_set_compact(dialog, true);
    s_dialog = dialog;
    memset(s_preset_btns, 0, sizeof(s_preset_btns));
    lv_obj_add_event_cb(dialog, dialog_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, 2, 2);
    if (s_drying)
        build_drying(body);
    else
        build_presets(body);

    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    if (cancel) {
        lv_obj_set_ext_click_area(cancel, 8);
        lv_obj_add_event_cb(cancel, close_pressed, LV_EVENT_CLICKED, dialog);
    }
    if (s_drying) {
        lv_obj_t *stop =
            ps_modal_footer_button(dialog, PS_UI_TR(dryer_stop), PS_UI_M3_BUTTON_FILLED);
        if (stop) {
            lv_obj_set_ext_click_area(stop, 8);
            lv_obj_add_event_cb(stop, stop_pressed, LV_EVENT_CLICKED, dialog);
        }
    } else {
        lv_obj_t *start =
            ps_modal_footer_button(dialog, PS_UI_TR(dryer_start), PS_UI_M3_BUTTON_FILLED);
        if (start) {
            lv_obj_set_ext_click_area(start, 8);
            lv_obj_add_event_cb(start, start_pressed, LV_EVENT_CLICKED, dialog);
        }
    }
    ps_modal_finish(dialog);
}

bool ps_modal_dryer_is_drying(void) {
    return s_drying;
}

int32_t ps_modal_dryer_temp_c(void) {
    return s_temp_c;
}

void ps_modal_dryer_reset(void) {
    s_pending_tag = 0;
    if (s_refresh_pending) {
        lv_async_call_cancel(refresh_async, NULL);
        s_refresh_pending = false;
    }
    if (s_dialog) {
        lv_obj_t *dialog = s_dialog;
        s_dialog = NULL;
        ps_ui_m3_modal_close(dialog);
    }
    memset(s_preset_btns, 0, sizeof(s_preset_btns));
    s_selected = 0;
    s_drying = false;
    s_temp_c = 0;
    s_preset_idx = -1;
}
