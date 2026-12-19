/*
 * Purpose: System > Updates page: Moonraker update list split into available/up-to-date.
 * Ownership: Appends content to the caller's body; owns no heap or persistent state.
 * Threading: Single UI thread; Refresh requests one poll-loop status check.
 * Lifetime: Widgets are LVGL-owned; model pointers are borrowed per build.
 * Related: ps_system_updates_rows.c, net/ps_updates_net.h, core/ps_updates.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "core/ps_err.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "net/ps_updates_net.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_system_updates.h"
#include "ui/screens/ps_system_updates_pico.h"

static void heading(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_label(body, text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
}

static int32_t dense_button_width(lv_obj_t *button, const char *label, int32_t min_width) {
    int32_t width = m3e_scale_px(min_width);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text && label) {
        const lv_font_t *font = lv_obj_get_style_text_font(text, LV_PART_MAIN);
        lv_point_t size = {0, 0};
        if (font) {
            lv_text_get_size(&size, label, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            int32_t needed = size.x + 2 * 8 + 2; /* ps_ui_dense pad + rounding slack */
            if (needed > width)
                width = needed;
        }
    }
    return width;
}

static lv_obj_t *action_button(lv_obj_t *parent, const char *label, int32_t min_width,
                               lv_event_cb_t cb, void *data, m3e_button_variant_t variant) {
    lv_obj_t *button = m3e_button_create(parent, label, variant);
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    lv_obj_set_size(button, dense_button_width(button, label, min_width), m3e_scale_px(34));
    lv_obj_set_ext_click_area(button, 8);
    if (cb) {
        lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    }
    return button;
}

static void refresh_pressed(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    (void)e;
    if (!ps_policy_allow_updates_ui())
        return;
    ps_updates_request_refresh();
    if (!model || model->link_state != PS_LINK_LIVE) {
        ps_ui_toast_show("Offline - check queued until Moonraker connects", 2400, true);
        return;
    }
    if (model->control_enabled && ps_ui_intent_control() &&
        (model->caps.flags & PS_CAP_UPDATE) != 0 &&
        ps_ui_intent_submit(ps_intent_update_refresh()) != PS_OK) {
        /* Submit already surfaced the specific failure reason. */
        return;
    }
    ps_ui_toast_show("Checking for updates...", 1800, false);
}

static const char *state_summary(const ps_ui_model *model, const ps_update_status *updates,
                                 uint8_t pending, char *text, size_t cap) {
    bool live = model->link_state == PS_LINK_LIVE;
    if (!updates->enabled || !updates->available) {
        if (!live) {
            snprintf(text, cap, "Offline");
        } else if ((model->caps.flags & PS_CAP_UPDATE) == 0) {
            snprintf(text, cap, "Not supported by this printer");
        } else {
            snprintf(text, cap, "Waiting for status");
        }
        return text;
    }
    if (pending > 0) {
        snprintf(text, cap, "%u %s available", (unsigned)pending,
                 pending == 1 ? "update" : "updates");
    } else {
        snprintf(text, cap, "All components up to date");
    }
    return text;
}

static void build_toolbar(lv_obj_t *parent, const ps_ui_model *model,
                          const ps_update_status *updates, uint8_t pending) {
    char summary[64];
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, m3e_space(2));
    lv_obj_t *info = ps_ui_col(row);
    lv_obj_set_flex_grow(info, 1);
    ps_ui_pad(info, 0, 0, 0);
    lv_obj_t *title = ps_ui_label(info, "Update Manager", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    ps_ui_fit(title);
    lv_obj_t *status =
        ps_ui_caption(info, state_summary(model, updates, pending, summary, sizeof(summary)),
                      M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(status, &lv_font_montserrat_10);
    ps_ui_fit(status);
    (void)action_button(row, "Refresh", 80, refresh_pressed, NULL, M3E_BUTTON_TONAL);
}

static void build_state_note(lv_obj_t *parent, const ps_ui_model *model,
                             const ps_update_status *updates) {
    ps_card_parts card = ps_sys_card(parent);
    bool live = model->link_state == PS_LINK_LIVE;
    if (!updates->enabled || !updates->available) {
        if (!live) {
            ps_sys_note(card.body, "Moonraker is offline. Update status appears after the "
                                   "connection is live.");
        } else if ((model->caps.flags & PS_CAP_UPDATE) == 0) {
            ps_sys_note(card.body, "Moonraker's update manager is not available on this printer.");
        } else {
            ps_sys_note(card.body, "Waiting for Moonraker update status. Tap Refresh to check.");
        }
        return;
    }
    if (updates->count == 0) {
        ps_sys_note(card.body, "Moonraker reported no managed update components.");
        return;
    }
    ps_sys_note(card.body, "Offline - showing the last known update status.");
    if (updates->truncated) {
        ps_sys_note(card.body, "Moonraker reported more components than this bounded view stores.");
    }
}

void ps_system_build_updates_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model;
    const ps_update_status *updates;
    uint8_t available;
    if (!parent || !ctx || !ctx->model) {
        return;
    }
    if (!ps_policy_allow_updates_ui()) {
        ps_card_parts card = ps_sys_card(parent);
        heading(card.body, "Software Updates");
        ps_sys_note(card.body, "Software updates are disabled by OEM policy.");
        return;
    }
    model = ctx->model;
    updates = &model->updates;
    available = ps_updates_pending(updates);
    build_toolbar(parent, model, updates, available);
    ps_card_parts card = ps_sys_card(parent);
    heading(card.body, "Components");
    char channel[16] = "0";
    (void)ps_ui_cfg_get("updates.channel", channel, sizeof(channel));
    int managed = -1;
    if (channel[0] == '0' && updates->enabled && updates->available) {
        for (uint8_t i = 0; i < updates->count; i++) {
            if (strcmp(updates->components[i].name, "picoscreen") == 0) {
                managed = i;
                break;
            }
        }
    }
    if (managed >= 0) {
        const ps_update_component *component = &updates->components[managed];
        if (component->state == PS_UPDATE_UP_TO_DATE)
            ps_system_updates_row_uptodate(card.body, component);
        else
            ps_system_updates_row_available(card.body, (uint8_t)managed, component);
    }
    ps_system_updates_build_pico(card.body, model, managed >= 0);
    for (uint8_t i = 0; i < updates->count; i++) {
        const ps_update_component *component = &updates->components[i];
        if (strcmp(component->name, "picoscreen") == 0)
            continue;
        if (component->state == PS_UPDATE_UP_TO_DATE)
            ps_system_updates_row_uptodate(card.body, component);
        else
            ps_system_updates_row_available(card.body, i, component);
    }
    if (!updates->enabled || !updates->available || updates->count == 0 ||
        model->link_state != PS_LINK_LIVE)
        build_state_note(parent, model, updates);
}
