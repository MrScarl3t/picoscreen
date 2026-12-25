/*
 * Purpose: Synchronizes session, peripheral and update state into the UI model.
 * Ownership: Mutates caller-owned app state and UI model.
 * Threading: Single poll-loop and UI owner.
 * Lifetime: App owns model storage; no new allocation.
 * Related: app/ps_app_loop.c, app/ps_app_loop_internal.h.
 */
#include "app/ps_app_loop_internal.h"

#include <stddef.h>
#include <string.h>

#include "app/ps_app_self_update_manifest.h"
#include "app/ps_app_sync.h"
#include "core/ps_time.h"
#include "platform/ps_host_metrics.h"
#include "ps_build_config.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens_ids.h"

#define PS_USB_MOUNT_POLL_MS 1000
#define PS_HASH_OFFSET 1469598103934665603ULL
#define PS_HASH_PRIME 1099511628211ULL

void ps_app_model_observe_print(ps_app *app);
bool ps_app_model_sync_alerts(ps_ui_model *model);

uint64_t ps_app_loop_model_fingerprint(ps_ui_model *model) {
    uint64_t sequence = model->snap.sequence;
    int64_t updated = model->snap.updated_monotonic_ms;
    const uint8_t *bytes = (const uint8_t *)model;
    uint64_t hash = PS_HASH_OFFSET;
    size_t index;
    /* Sequence/timestamp change on every status frame even when values repeat. */
    model->snap.sequence = 0;
    model->snap.updated_monotonic_ms = 0;
    for (index = 0; index < sizeof(*model); index++) {
        hash ^= bytes[index];
        hash *= PS_HASH_PRIME;
    }
    model->snap.sequence = sequence;
    model->snap.updated_monotonic_ms = updated;
    return hash;
}

static void apply_ui_model(ps_app *app, bool refresh, uint64_t hash) {
    ps_ui_set_model(&app->model);
    app->ui_model_hash = hash;
    app->ui_model_hash_valid = true;
    if (refresh) {
        ps_ui_refresh_screen();
    }
}

#if PS_TIER_ID >= 3
bool ps_app_install_ui_enabled(void) {
    return true;
}

ps_err_t ps_app_install_prepare(ps_app *app, int64_t now) {
    if (!app) {
        return PS_ERR_INVALID;
    }
    ps_app_update_offer offer;
    ps_err_t error = ps_app_updates_install_offer(&app->updates, &app->options, &offer);
    return error == PS_OK ? ps_app_update_flow_request(&app->update_install, &offer, now) : error;
}

ps_err_t ps_app_install_confirm(ps_app *app, int32_t offer_id, int64_t now, bool allow_unknown) {
    if (!app) {
        return PS_ERR_INVALID;
    }
    ps_app_update_offer offer;
    ps_err_t error = ps_app_updates_install_offer(&app->updates, &app->options, &offer);
    return error == PS_OK ? ps_app_update_flow_accept(app->update_install, &offer, offer_id, now,
                                                      allow_unknown)
                          : error;
}

void ps_app_install_copy_model(ps_app *app) {
    const ps_app_update_progress progress = ps_app_update_flow_progress(app->update_install);
    static const ps_ui_install_phase phases[] = {
        [PS_APP_UPDATE_IDLE] = PS_UI_INSTALL_IDLE,
        [PS_APP_UPDATE_PREPARING] = PS_UI_INSTALL_PREPARING,
        [PS_APP_UPDATE_CONFIRMATION] = PS_UI_INSTALL_CONFIRM_READY,
        [PS_APP_UPDATE_CONFIRMING] = PS_UI_INSTALL_CONFIRMING,
        [PS_APP_UPDATE_LAUNCHING] = PS_UI_INSTALL_LAUNCHING,
        [PS_APP_UPDATE_ACCEPTED] = PS_UI_INSTALL_ACCEPTED,
        [PS_APP_UPDATE_FAILED] = PS_UI_INSTALL_FAILED,
        [PS_APP_UPDATE_UNKNOWN] = PS_UI_INSTALL_UNKNOWN,
    };
    ps_app_update_offer offer;
    app->model.self_install_can_request =
        ps_app_install_ui_enabled() &&
        ps_app_updates_install_offer(&app->updates, &app->options, &offer) == PS_OK &&
        (progress.stage == PS_APP_UPDATE_IDLE || progress.stage == PS_APP_UPDATE_FAILED ||
         progress.stage == PS_APP_UPDATE_UNKNOWN);
    app->model.self_install_offer_id = progress.offer_id;
    app->model.self_install_allow_unknown =
        progress.stage == PS_APP_UPDATE_CONFIRMATION && progress.requires_unknown_consent;
    app->model.self_install_error = progress.error;
    app->model.self_install_phase = phases[progress.stage];
}

static void sync_install(ps_app *app, int64_t now) {
    if (!app->update_install) {
        return;
    }
    ps_app_update_offer offer;
    const ps_app_update_offer *current =
        ps_app_updates_install_offer(&app->updates, &app->options, &offer) == PS_OK ? &offer : NULL;
    if (!ps_app_update_flow_step(app->update_install, current, now)) {
        return;
    }
    ps_app_install_copy_model(app);
    app->ui_refresh_pending = true;
    ps_app_update_progress progress = ps_app_update_flow_progress(app->update_install);
    if (progress.stage == PS_APP_UPDATE_ACCEPTED) {
        ps_ui_toast_show("Update accepted. Waiting for the service to restart.", 3200, false);
    } else if (progress.stage == PS_APP_UPDATE_UNKNOWN) {
        ps_ui_toast_show("Update outcome could not be confirmed. Check the update log.", 4500,
                         true);
    } else if (progress.stage == PS_APP_UPDATE_FAILED) {
        const char *message = progress.error == PS_ERR_BUSY
                                  ? "Printer is busy or its state could not be verified."
                                  : "Update cancelled. Check again before installing.";
        ps_ui_toast_show(message, 3200, true);
    }
}
#endif

void ps_app_loop_sync_ui(ps_app *app) {
    bool ui_changed = false;
    bool refresh_screen = false;
    const ps_session_status *status = ps_session_status_get(&app->session);
    bool live = status != NULL && status->state == PS_SESSION_LIVE;
    int64_t now = ps_now_ms();
    ps_app_seed_console(app, live, now);
    if (ps_app_seed_config(app, live, now)) {
        const ps_calibration *live_cal = ps_session_calibration_get(&app->session);
        if (live_cal != NULL && live_cal->seen) {
            app->model.cal = *live_cal;
        }
        ui_changed = true;
        refresh_screen = true;
    }
    if (app->session_ready && ps_app_model_sync(&app->model, &app->session, now, &app->sequence,
                                                &app->link_seen, &app->stale_seen)) {
        ui_changed = true;
        (void)ps_app_files_reapply(&app->files, &app->model);
        (void)ps_app_usb_reapply(&app->usb, &app->model);
    }
    ps_app_model_observe_print(app);
    if (ps_app_model_sync_alerts(&app->model)) {
        ui_changed = true;
        refresh_screen = true;
    }
    if (live && (!app->caps_live || ui_changed))
        app->caps_live = ps_app_caps_persist(app, true);
    else if (!live)
        app->caps_live = false;
    if (app->session_ready) {
        uint32_t dirty = ps_session_take_dirty(&app->session);
        if (dirty != 0)
            ps_app_files_note_dirty(&app->files, dirty);
    }
    if (now >= app->next_usb_poll_ms) {
        app->next_usb_poll_ms = now + PS_USB_MOUNT_POLL_MS;
        if (ps_usb_mount_poll(&app->usb_mount)) {
            bool changed = app->model.usb_present != app->usb_mount.present ||
                           strcmp(app->model.usb_mount, app->usb_mount.mount) != 0;
            app->model.usb_present = app->usb_mount.present;
            snprintf(app->model.usb_mount, sizeof(app->model.usb_mount), "%s",
                     app->usb_mount.mount);
            if (!app->usb_mount.present) {
                memset(app->model.usb_files, 0, sizeof(app->model.usb_files));
                app->model.usb_file_count = 0;
            }
            if (changed) {
                app->usb.next_list_ms = 0;
                ui_changed = true;
                refresh_screen = true;
            }
        }
    }
#if PS_TIER_ID >= 3
    if (app->session_ready && ps_app_spools_step(&app->spools, live, now, &app->model.spools)) {
        ui_changed = true;
        refresh_screen = true;
    }
#endif
#if PS_TIER_ID >= 3
    if (ps_app_updates_check_step(&app->updates, &app->options.settings, now)) {
        ps_app_updates_copy_check_model(&app->updates, &app->model);
        ps_app_install_copy_model(app);
        ui_changed = true;
        refresh_screen = true;
    }
    sync_install(app, now);
    if (app->session_ready) {
        bool rpc_pending = ps_session_intent_pending(&app->session, PS_INTENT_UPDATE_REFRESH);
        bool changed = ps_app_updates_step(&app->updates, live, rpc_pending, now,
                                           &app->model.updates, &app->model.power);
        bool refreshing = live && (rpc_pending || ps_app_updates_refreshing(&app->updates));
        bool installing = ps_session_intent_pending(&app->session, PS_INTENT_UPDATE_ALL) ||
                          ps_session_intent_pending(&app->session, PS_INTENT_UPDATE_COMPONENT);
        if (changed || refreshing != app->model.updates_refreshing ||
            installing != app->model.updates_installing) {
            app->model.update_pending = ps_updates_pending(&app->model.updates);
            app->model.updates_refreshing = refreshing;
            app->model.updates_installing = installing;
            ui_changed = true;
            refresh_screen = true;
        }
    }
#endif
    if (now >= app->next_diag_ms) {
#if PS_TIER_ID >= 3
        bool restart_required =
            ps_app_update_identity_restart_required(PS_BUILD_ISA, PS_BUILD_TIER);
        if (restart_required != app->model.update_restart_required) {
            app->model.update_restart_required = restart_required;
            refresh_screen = true;
            ui_changed = true;
        }
#endif
        const ps_ui_model *ui_model = ps_ui_model_get();
        bool visible = ui_model != NULL && !app->display_dark &&
                       ((ui_model->active_screen == PS_SCREEN_ID_system &&
                         ps_system_section_current() == PS_SYS_HEALTH)
#if !PS_OEM_LOCK_DEV
                        || ui_model->active_screen == PS_SCREEN_ID_dev
#endif
                       );
        app->next_diag_ms = now + 3000;
        if (visible) {
            if (ui_model->active_screen == PS_SCREEN_ID_system)
                ps_host_metrics_start();
            ps_diag_inputs inputs;
            ps_diag previous = app->model.diag;
            memset(&inputs, 0, sizeof(inputs));
            inputs.flush_count = app->flushes;
            inputs.elapsed_ms = (uint64_t)(now - app->started_ms);
            if (status != NULL) {
                inputs.ws_reconnects = status->reconnect_count;
                inputs.ws_rtt_ms = status->last_rtt_ms;
                inputs.ws_messages = (uint32_t)status->sequence;
            }
            ps_diag_sample(&app->diag, &inputs);
            app->model.diag = app->diag;
            if (memcmp(&previous, &app->model.diag, sizeof(previous)) != 0) {
                ui_changed = true;
                refresh_screen = true;
            }
        }
    }
    if (ps_host_metrics_poll(&app->model.host_metrics)) {
        ui_changed = true;
        if (ps_ui_model_get()->active_screen == PS_SCREEN_ID_system &&
            ps_system_section_current() == PS_SYS_HEALTH)
            refresh_screen = true;
    }
    if (ps_app_files_step(&app->files, &app->model, live, now)) {
        ui_changed = true;
        refresh_screen = true;
    }
    bool usb_changed = ps_app_usb_step(&app->usb, &app->model, live, now);
    bool usb_refreshing = ps_app_usb_fd(&app->usb) >= 0;
    if (usb_changed || usb_refreshing != app->model.usb_refreshing) {
        app->model.usb_refreshing = usb_refreshing;
        ui_changed = true;
        refresh_screen = true;
    }
    if (ui_changed || refresh_screen) {
        uint64_t hash = ps_app_loop_model_fingerprint(&app->model);
        bool changed = !app->ui_model_hash_valid || hash != app->ui_model_hash;
        if (changed || refresh_screen) {
            apply_ui_model(app, refresh_screen, hash);
        }
    }
}
