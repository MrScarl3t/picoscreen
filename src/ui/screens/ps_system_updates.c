/*
 * Purpose: System > Updates page: Moonraker update list split into available/up-to-date.
 * Ownership: Appends content to the caller's body; owns no heap or persistent state.
 * Threading: Single UI thread; Refresh requests one poll-loop status check.
 * Lifetime: Widgets are LVGL-owned; model pointers are borrowed per build.
 * Related: ps_system_updates_rows.c, net/ps_updates_net.h, core/ps_updates.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "net/ps_updates_net.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_system_updates.h"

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

static void update_all_confirm(void *user_data) {
    const ps_ui_model *model = ps_ui_model_get();
    ps_command_intent intent;
    (void)user_data;
    if (!model || !ps_policy_allow_updates_ui()) {
        return;
    }
    intent = ps_intent_update_all();
    intent.confirmed = true;
    if (ps_ui_intent_submit(intent) == PS_OK) {
        ps_ui_toast_show("Update all requested", 2400, false);
    }
}

static void update_all_pressed(lv_event_t *e) {
    char message[128];
    const ps_ui_model *model = ps_ui_model_get();
    uint8_t pending;
    (void)e;
    if (!model || !ps_policy_allow_updates_ui()) {
        return;
    }
    pending = ps_updates_pending(&model->updates);
    snprintf(message, sizeof(message),
             "Sends update commands for %u available %s. Active prints block updates.",
             (unsigned)pending, pending == 1 ? "component" : "components");
    m3e_confirm_dialog(ps_ui_layer(), "Update all components?", message, "Update all", "Cancel",
                       update_all_confirm, NULL);
}

static uint8_t count_state(const ps_update_status *updates, bool up_to_date) {
    uint8_t count = 0;
    for (uint8_t i = 0; i < updates->count; i++) {
        bool current = updates->components[i].state == PS_UPDATE_UP_TO_DATE;
        if (current == up_to_date) {
            count++;
        }
    }
    return count;
}

static void build_available(lv_obj_t *parent, const ps_update_status *updates, uint8_t available) {
    ps_card_parts card = ps_sys_card(parent);
    lv_obj_t *head = ps_ui_row(card.body);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(head, 0, 0, m3e_space(1));
    heading(head, "Updates Available");
    if (available > 0) {
        (void)action_button(head, "Update All", 96, update_all_pressed, NULL, M3E_BUTTON_FILLED);
    }
    if (available == 0) {
        ps_sys_note(card.body, "All managed components are up to date.");
        return;
    }
    for (uint8_t i = 0; i < updates->count; i++) {
        const ps_update_component *component = &updates->components[i];
        if (component->state != PS_UPDATE_UP_TO_DATE) {
            ps_system_updates_row_available(card.body, i, component);
        }
    }
}

static void build_uptodate(lv_obj_t *parent, const ps_update_status *updates, uint8_t current) {
    ps_card_parts card = ps_sys_card(parent);
    heading(card.body, "Up to Date");
    if (current == 0) {
        ps_sys_note(card.body, "No components reported up to date.");
        return;
    }
    for (uint8_t i = 0; i < updates->count; i++) {
        const ps_update_component *component = &updates->components[i];
        if (component->state == PS_UPDATE_UP_TO_DATE) {
            ps_system_updates_row_uptodate(card.body, component);
        }
    }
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
    uint8_t current;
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
    available = count_state(updates, false);
    current = count_state(updates, true);
    build_toolbar(parent, model, updates, available);
    if (!updates->enabled || !updates->available || updates->count == 0) {
        build_state_note(parent, model, updates);
        return;
    }
    if (model->link_state != PS_LINK_LIVE) {
        build_state_note(parent, model, updates);
    }
    if (updates->truncated && model->link_state == PS_LINK_LIVE) {
        ps_sys_note(parent, "Component list truncated by the bounded update model.");
    }
    build_available(parent, updates, available);
    build_uptodate(parent, updates, current);
}
