/*
 * Purpose: Spoolman item modal: remaining weight -50g/+50g, slot assign, unmount, edit.
 * Ownership: Creates one modal subtree under parent; no heap allocation.
 * Thread/reentrancy: Single UI thread only; intents submit via ps_ui_intent.
 * Allocation/lifetime: Static dialog/id/weight state cleared on dialog delete.
 * Related: ps_spools_item.h, ps_spools_host.h, ps_spools_editor.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_spools_item.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_host.h"

static lv_obj_t *s_dialog;
static lv_obj_t *s_weight_label;
static uint32_t s_spool_id;
static uint8_t s_slot_index;
static float s_pending_g;
static float s_pct;
static bool s_show_pct;

static const ps_spool *current_spool(void) {
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    if (!ctx || !ctx->model || s_spool_id == 0)
        return NULL;
    return ps_spools_find(&ctx->model->spools, s_spool_id);
}

static bool model_connected(const ps_ui_model *model) {
    return model && ps_spools_host_connected(&model->spools);
}

static bool actions_allowed(void) {
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    const ps_ui_model *model = ctx ? ctx->model : NULL;
    return model_connected(model) && ps_ui_intent_control() && current_spool() != NULL;
}

static void paint_weight(void) {
    if (!s_weight_label)
        return;
    char text[32];
    if (s_show_pct)
        snprintf(text, sizeof(text), "%.0f%%", (double)s_pct);
    else
        snprintf(text, sizeof(text), "%.0f g", (double)s_pending_g);
    lv_label_set_text(s_weight_label, text);
}

static lv_obj_t *compact_btn(lv_obj_t *parent, const char *text, m3e_button_variant_t variant) {
    lv_obj_t *btn = m3e_button_create(parent, text, variant);
    lv_obj_set_height(btn, 32);
    lv_obj_set_ext_click_area(btn, 8);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_width(btn, 0);
    lv_obj_t *label = lv_obj_get_child(btn, 0);
    if (label)
        ps_ui_text_font(label, &lv_font_montserrat_10);
    return btn;
}

static void dialog_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_dialog)
        return;
    s_dialog = NULL;
    s_weight_label = NULL;
    s_spool_id = 0;
}

static void close_pressed(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void edit_pressed(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    uint8_t slot_index = s_slot_index;
    if (dialog)
        m3e_modal_close(dialog);
    ps_spool_editor_open_slot(ps_ui_layer(), ps_ui_ctx_get(), slot_index);
}

static void weight_pressed(lv_event_t *e) {
    int32_t delta = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (!actions_allowed())
        return;
    const ps_spool *spool = current_spool();
    if (!spool)
        return;
    float next = s_pending_g + (float)delta;
    if (next < 0.0f)
        next = 0.0f;
    if (ps_ui_intent_submit(ps_intent_spool_weight(spool->id, next)) != PS_OK)
        return;
    s_pending_g = next;
    s_show_pct = false;
    paint_weight();
}

static void assign_pressed(lv_event_t *e) {
    uint8_t slot_no = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (!actions_allowed())
        return;
    uint32_t id = s_spool_id;
    ps_err_t err = ps_ui_intent_submit(ps_intent_set_spool(id));
    if (err != PS_OK && err != PS_ERR_CONFIRM_REQUIRED)
        return;
    if (s_dialog)
        m3e_modal_close(s_dialog);
    if (err == PS_OK) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Spool #%u assigned to Slot %u", (unsigned)id,
                 (unsigned)slot_no);
        ps_ui_toast_show(msg, 2200, false);
    }
}

static void unmount_pressed(lv_event_t *e) {
    (void)e;
    if (!actions_allowed())
        return;
    ps_err_t err = ps_ui_intent_submit(ps_intent_set_spool(0));
    if (err != PS_OK && err != PS_ERR_CONFIRM_REQUIRED)
        return;
    if (s_dialog)
        m3e_modal_close(s_dialog);
    if (err == PS_OK)
        ps_ui_toast_show("Spool unmounted", 2200, false);
}

static bool spool_is_mounted(const ps_ui_model *model, uint32_t id) {
    const ps_spool *spool = ps_spools_find(&model->spools, id);
    if (spool && spool->active)
        return true;
    if (model->spools.active_id == id)
        return true;
    for (uint8_t i = 0; i < model->spools.lane_count; i++) {
        if ((uint32_t)model->spools.lanes[i].spool_id == id)
            return true;
    }
    return false;
}

static uint8_t slot_count(const ps_ui_model *model) {
    uint8_t slots =
        model->spools.lane_count > 0 ? model->spools.lane_count : ps_spools_host_count();
    if (model->toolheads > slots)
        slots = model->toolheads;
    if (slots == 0)
        slots = 1;
    if (slots > PS_SPOOLS_HOST_MAX)
        slots = PS_SPOOLS_HOST_MAX;
    return slots;
}

static void build_slot_grid(lv_obj_t *body, uint8_t slots, bool enabled) {
    for (uint8_t start = 0; start < slots; start = (uint8_t)(start + 4)) {
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, 36);
        ps_ui_pad(row, 0, 0, 1);
        for (uint8_t c = 0; c < 4 && start + c < slots; c++) {
            uint8_t slot_no = (uint8_t)(start + c + 1);
            char label[16];
            snprintf(label, sizeof(label), "Slot %u", (unsigned)slot_no);
            lv_obj_t *btn = compact_btn(row, label, M3E_BUTTON_TONAL);
            lv_obj_add_event_cb(btn, assign_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)slot_no);
            if (!enabled)
                lv_obj_add_state(btn, LV_STATE_DISABLED);
        }
    }
}

void ps_spools_item_open(lv_obj_t *parent, const ps_ui_ctx *ctx, uint32_t spool_id,
                         uint8_t slot_index) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || !ctx || !ctx->model || spool_id == 0 || s_dialog)
        return;
    const ps_ui_model *model = ctx->model;
    const ps_spool *spool = ps_spools_find(&model->spools, spool_id);
    char title[96];
    if (spool) {
        const char *name = spool->name[0] ? spool->name : spool->material;
        const char *mat = spool->name[0] ? spool->material : "";
        if (mat[0])
            snprintf(title, sizeof(title), "Spoolman #%u • %s %s", (unsigned)spool->id, name, mat);
        else
            snprintf(title, sizeof(title), "Spoolman #%u • %s", (unsigned)spool->id, name);
    } else {
        snprintf(title, sizeof(title), "Spoolman #%u", (unsigned)spool_id);
    }
    lv_obj_t *dialog = ps_modal_open(parent, title);
    if (!dialog)
        return;
    s_dialog = dialog;
    s_spool_id = spool_id;
    s_slot_index = slot_index;
    s_pending_g = spool && spool->remaining_g > 0.0f ? spool->remaining_g : 0.0f;
    s_pct = spool ? spool->remaining_pct : -1.0f;
    s_show_pct = spool && spool->remaining_g <= 0.0f && s_pct >= 0.0f;
    lv_obj_add_event_cb(dialog, dialog_deleted, LV_EVENT_DELETE, NULL);

    bool online = model_connected(model);
    bool can_act = online && ps_ui_intent_control() && spool != NULL;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(body, 0, 1, 1);

    lv_obj_t *rem = ps_ui_row(body);
    lv_obj_set_width(rem, LV_PCT(100));
    ps_ui_pad(rem, 0, 0, 2);
    if (spool && spool->color_rgb != 0)
        (void)ps_ui_color_swatch(rem, spool->color_rgb, 32);
    else
        (void)ps_ui_dot(rem, M3E_ROLE_OUTLINE, 32);
    lv_obj_t *col = ps_ui_col(rem);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_width(col, 0);
    lv_obj_t *caption = ps_ui_caption(col, "Remaining Weight", M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    s_weight_label = ps_ui_label(col, "", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(s_weight_label, &lv_font_montserrat_16);
    paint_weight();

    lv_obj_t *wrow = ps_ui_row(body);
    lv_obj_set_width(wrow, LV_PCT(100));
    ps_ui_pad(wrow, 0, 0, 1);
    lv_obj_t *minus = compact_btn(wrow, "-50g", M3E_BUTTON_TONAL);
    lv_obj_t *plus = compact_btn(wrow, "+50g", M3E_BUTTON_TONAL);
    lv_obj_add_event_cb(minus, weight_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)-50);
    lv_obj_add_event_cb(plus, weight_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)50);
    if (!can_act) {
        lv_obj_add_state(minus, LV_STATE_DISABLED);
        lv_obj_add_state(plus, LV_STATE_DISABLED);
    }

    lv_obj_t *assign = ps_ui_caption(body, "Assign to Slot:", M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(assign, &lv_font_montserrat_10);
    build_slot_grid(body, slot_count(model), can_act);

    if (spool && spool_is_mounted(model, spool_id)) {
        lv_obj_t *unmount = m3e_button_create(body, "Unmount from Slot", M3E_BUTTON_OUTLINED);
        lv_obj_set_width(unmount, LV_PCT(100));
        lv_obj_set_height(unmount, 32);
        lv_obj_set_ext_click_area(unmount, 8);
        lv_obj_t *ulabel = lv_obj_get_child(unmount, 0);
        if (ulabel)
            ps_ui_text_font(ulabel, &lv_font_montserrat_10);
        lv_obj_add_event_cb(unmount, unmount_pressed, LV_EVENT_CLICKED, NULL);
        if (!can_act)
            lv_obj_add_state(unmount, LV_STATE_DISABLED);
    }

    if (!online || !ps_ui_intent_control() || !spool) {
        const char *note = !online
                               ? "Spoolman offline"
                               : (!ps_ui_intent_control() ? "Read-only session" : "Spool missing");
        lv_obj_t *label = ps_ui_caption(body, note, M3E_ROLE_ERROR);
        ps_ui_text_font(label, &lv_font_montserrat_10);
    }

    lv_obj_t *close = ps_modal_footer_button(dialog, "Close", M3E_BUTTON_TEXT);
    if (close) {
        lv_obj_set_ext_click_area(close, 8);
        lv_obj_add_event_cb(close, close_pressed, LV_EVENT_CLICKED, dialog);
    }
    if (ps_spools_host_count() > 0) {
        lv_obj_t *edit = ps_modal_footer_button(dialog, "Edit", M3E_BUTTON_TONAL);
        if (edit) {
            lv_obj_set_ext_click_area(edit, 8);
            lv_obj_add_event_cb(edit, edit_pressed, LV_EVENT_CLICKED, dialog);
        }
    }
    ps_modal_finish(dialog);
}
