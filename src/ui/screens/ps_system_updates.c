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

static bool bulk_update_allowed(const ps_ui_model *model) {
    return model && ps_policy_allow_updates_ui() && model->link_state == PS_LINK_LIVE &&
           model->control_enabled && ps_ui_intent_control() &&
           (model->caps.flags & PS_CAP_UPDATE) != 0 && !model->link_stale &&
           !model->updates_refreshing && !model->updates_installing && !model->updates.busy &&
           !ps_print_state_is_active(model->snap.state) &&
           !(model->self_install_phase >= PS_UI_INSTALL_PREPARING &&
             model->self_install_phase <= PS_UI_INSTALL_ACCEPTED);
}

static void update_all_pressed(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    (void)e;
    if (bulk_update_allowed(model) && ps_updates_pending(&model->updates) > 0)
        (void)ps_ui_intent_submit(ps_intent_update_all());
}

static void heading(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_label(body, text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
}

static void refresh_pressed(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    (void)e;
    if (!ps_policy_allow_updates_ui() || (model && model->updates_refreshing))
        return;
    ps_updates_request_refresh();
    bool checking = ps_ui_request_action(PS_UI_ACTION_UPDATE_CHECK, 0);
    if (!model || model->link_state != PS_LINK_LIVE) {
        ps_ui_toast_show(checking ? "Checking PicoScreen. Moonraker refresh queued."
                                  : "Offline - Moonraker refresh queued",
                         2400, false);
        return;
    }
    if (model->control_enabled && ps_ui_intent_control() &&
        (model->caps.flags & PS_CAP_UPDATE) != 0 &&
        ps_ui_intent_submit(ps_intent_update_refresh()) != PS_OK) {
        /* Submit already surfaced the specific failure reason. */
        return;
    }
    /* No live update intent was submitted when control is unavailable. */
    if (model->control_enabled && ps_ui_intent_control() &&
        (model->caps.flags & PS_CAP_UPDATE) != 0)
        ps_ui_toast_show("Checking for updates...", 1800, false);
}

static const char *state_summary(const ps_ui_model *model, const ps_update_status *updates,
                                 uint8_t pending, char *text, size_t cap) {
    bool live = model->link_state == PS_LINK_LIVE;
    if (!pending && (!updates->enabled || !updates->available)) {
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
    char summary[80];
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, m3e_space(2));
    lv_obj_t *info = ps_ui_col(row);
    lv_obj_set_flex_grow(info, 1);
    ps_ui_pad(info, 0, 0, 0);
    lv_obj_t *status =
        ps_ui_caption(info,
                      model->updates_refreshing
                          ? PS_UI_TR(network_checking)
                          : state_summary(model, updates, pending, summary, sizeof(summary)),
                      M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(status, &lv_font_montserrat_10);
    ps_ui_fit(status);
    lv_obj_t *refresh = ps_system_updates_action(
        row, model->updates_refreshing ? PS_UI_TR(refreshing) : PS_UI_TR(refresh), 80,
        M3E_BUTTON_TONAL, refresh_pressed, NULL);
    if (model->updates_refreshing)
        lv_obj_add_state(refresh, LV_STATE_DISABLED);
    if (pending >= 2) {
        lv_obj_t *all = ps_system_updates_action(row, PS_UI_TR(update_all), 92, M3E_BUTTON_FILLED,
                                                 update_all_pressed, NULL);
        if (!bulk_update_allowed(model) || ps_updates_pending(updates) == 0)
            lv_obj_add_state(all, LV_STATE_DISABLED);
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
    if (!live)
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
        ps_sys_note(card.body, "Software updates are disabled by OEM policy.");
        return;
    }
    model = ctx->model;
    updates = &model->updates;
    available = ps_system_updates_count(model);
    build_toolbar(parent, model, updates, available);
    lv_obj_t *gap = ps_ui_surface_box(parent, m3e_space(2), M3E_ROLE_SURFACE, false);
    ps_ui_transparent(gap);
    lv_obj_set_clickable(gap, false);
    ps_card_parts card = ps_sys_card(parent);
    if (model->update_restart_required) {
        lv_obj_t *notice = ps_sys_tile(card.body, M3E_ROLE_SECONDARY_CONTAINER);
        ps_sys_note(notice, PS_UI_TR(update_restart_notice));
    }
    if (ps_print_state_is_active(model->snap.state))
        ps_sys_note(card.body, PS_UI_TR(update_wait_idle));
    heading(card.body, "Components");
    int managed = ps_system_updates_managed(updates);
    if (managed >= 0 && !ps_system_updates_stable_selected())
        ps_sys_note(card.body, "Moonraker-managed PicoScreen updates use Stable releases.");
    if (managed >= 0) {
        const ps_update_component *component = &updates->components[managed];
        if (component->state == PS_UPDATE_UP_TO_DATE)
            ps_system_updates_row_uptodate(card.body, component);
        else
            ps_system_updates_row_available(card.body, (uint8_t)managed, component);
    } else {
        ps_system_updates_build_pico(card.body, model);
    }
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
        model->link_state != PS_LINK_LIVE || updates->truncated)
        build_state_note(parent, model, updates);
}
