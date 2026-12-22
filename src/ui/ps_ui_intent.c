/*
 * Purpose: Implements intent confirmation, toast feedback, and sink dispatch.
 * Ownership: Each confirmation owns its intent copy. The toast and sink are static.
 * Threading: Single UI thread; never blocks or performs I/O itself.
 * Lifetime: Confirmation intent copies are freed when their dialogs close.
 * Related: ui/ps_ui_intent.h, ui/ps_shell.c, libs/m3e/m3e_modal.h.
 */
#include "ui/ps_ui_intent.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_modal.h"

#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"

static ps_intent_sink_fn s_sink;
static void *s_sink_user;
static bool s_control;
static uint64_t s_sink_generation;
static lv_obj_t *s_toast;

#define TOAST_SUCCESS_MS 2400
#define TOAST_ERROR_MS 3200

static void toast_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) == s_toast)
        s_toast = NULL;
}

void ps_ui_toast_show(const char *text, uint32_t duration_ms, bool error) {
    lv_obj_t *layer = ps_ui_layer();
    if (layer == NULL) {
        ps_shell_banner(text, error);
        return;
    }
    if (s_toast) {
        lv_obj_delete(s_toast);
        s_toast = NULL;
    }
    s_toast = m3e_toast_create(layer, text, duration_ms);
    if (s_toast == NULL) {
        ps_shell_banner(text, error);
        return;
    }
    lv_obj_add_event_cb(s_toast, toast_deleted, LV_EVENT_DELETE, NULL);
}

static void feedback(const char *text, bool error) {
    ps_ui_toast_show(text, error ? TOAST_ERROR_MS : TOAST_SUCCESS_MS, error);
}

static void report(ps_err_t error) {
    char message[96];
    switch (error) {
    case PS_OK:
        feedback("Command sent to Moonraker", false);
        return;
    case PS_ERR_STALE:
        feedback("Snapshot stale - wait for the next update", true);
        return;
    case PS_ERR_READ_ONLY:
        feedback("Session is read-only; control is disabled", true);
        return;
    case PS_ERR_UNSUPPORTED:
        feedback("Command not supported by this printer", true);
        return;
    case PS_ERR_INVALID:
        feedback("Command rejected by safety checks", true);
        return;
    case PS_ERR_UNCERTAIN:
        feedback("Outcome uncertain - verify the printer before retrying", true);
        return;
    case PS_ERR_IO:
        feedback("Not connected to Moonraker", true);
        return;
    case PS_ERR_BUSY:
        feedback("Command queue is busy; try again", true);
        return;
    default:
        snprintf(message, sizeof(message), "Command failed: %s", ps_err_name(error));
        feedback(message, true);
        return;
    }
}

static void record_firmware_result(ps_intent_kind kind, ps_err_t error) {
    if (kind != PS_INTENT_FIRMWARE_RESTART)
        return;
    if (error == PS_OK)
        ps_ui_events_record("Firmware recovery", "Firmware restart requested");
    else
        ps_ui_events_record("Firmware recovery failed", ps_err_name(error));
}

static ps_err_t deliver(const ps_command_intent *intent) {
    ps_err_t error;
    if (s_sink == NULL) {
        error = PS_ERR_UNSUPPORTED;
        record_firmware_result(intent->kind, error);
        feedback("Control is unavailable in this session", true);
        return error;
    }
    error = s_sink(intent, s_sink_user);
    record_firmware_result(intent->kind, error);
    if (error == PS_OK && intent->kind == PS_INTENT_ESTOP)
        ps_overlays_raise_fault("Emergency stop - restart required");
    report(error);
    return error;
}

static void confirm_message(const ps_command_intent *intent, char *title, size_t title_cap,
                            char *message, size_t message_cap) {
    switch (intent->kind) {
    case PS_INTENT_PRINT_START:
        snprintf(title, title_cap, "Start print?");
        snprintf(message, message_cap, "Start %s? Heaters and motion will be commanded.",
                 intent->data.print_start.filename);
        break;
    case PS_INTENT_PRINT_CANCEL:
        snprintf(title, title_cap, "Cancel print?");
        snprintf(message, message_cap, "The current job will stop and cannot be resumed.");
        break;
    case PS_INTENT_MOTORS_OFF:
        snprintf(title, title_cap, "Disable motors?");
        snprintf(message, message_cap, "The printer will lose position during an active print.");
        break;
    case PS_INTENT_ESTOP:
        snprintf(title, title_cap, "Emergency stop?");
        snprintf(message, message_cap, "This immediately halts motion and heaters.");
        break;
    case PS_INTENT_FIRMWARE_RESTART:
        snprintf(title, title_cap, "Firmware restart?");
        snprintf(message, message_cap, "Restart printer firmware? Active prints will stop.");
        break;
    case PS_INTENT_GCODE:
        snprintf(title, title_cap, "Run G-code?");
        snprintf(message, message_cap, "Send the entered command to the printer?");
        break;
    case PS_INTENT_QUEUE_CLEAR:
        snprintf(title, title_cap, "%s", PS_UI_TR(queue_clear_confirm));
        snprintf(message, message_cap, "%s", PS_UI_TR(queue_clear_note));
        break;
    case PS_INTENT_UPDATE_ALL:
        snprintf(title, title_cap, "%s", PS_UI_TR(update_all_confirm));
        snprintf(message, message_cap, "%s", PS_UI_TR(update_all_managed));
        break;
    default:
        snprintf(title, title_cap, "Confirm command?");
        snprintf(message, message_cap, "%s will be sent to the printer.",
                 ps_intent_kind_name(intent->kind));
        break;
    }
}

typedef struct pending_confirmation {
    ps_command_intent intent;
    uint64_t sink_generation;
} pending_confirmation;

static void confirmed(void *user_data) {
    pending_confirmation *pending = user_data;
    if (!pending)
        return;
    if (pending->sink_generation != s_sink_generation) {
        feedback("Printer session changed - submit the command again", true);
    } else if (s_control) {
        pending->intent.confirmed = true;
        (void)deliver(&pending->intent);
    } else {
        feedback("Session is read-only; control is disabled", true);
    }
}

void ps_ui_intent_set_sink(ps_intent_sink_fn sink, void *user_data) {
    if (s_sink != sink || s_sink_user != user_data)
        s_sink_generation++;
    s_sink = sink;
    s_sink_user = user_data;
}

void ps_ui_intent_set_control(bool enabled) {
    s_control = enabled;
}

bool ps_ui_intent_control(void) {
    return s_control;
}

static ps_err_t submit(ps_command_intent intent, bool confirm) {
    const ps_ui_model *model = ps_ui_model_get();
    char title[64];
    char message[192];
    if (intent.kind == PS_INTENT_SCREEN_LOCK) {
        ps_overlays_set_locked(intent.data.lock.locked);
        return PS_OK;
    }
    if (s_sink == NULL) {
        record_firmware_result(intent.kind, PS_ERR_UNSUPPORTED);
        feedback("Control is unavailable in this session", true);
        return PS_ERR_UNSUPPORTED;
    }
    if (!s_control) {
        record_firmware_result(intent.kind, PS_ERR_READ_ONLY);
        feedback("Session is read-only; control is disabled", true);
        return PS_ERR_READ_ONLY;
    }
    intent.snapshot_gen = model == NULL ? 0 : model->generation;
    if (!intent.confirmed &&
        (confirm ||
         ps_intent_needs_confirm(&intent, model == NULL ? PS_PRINT_UNKNOWN : model->snap.state))) {
        pending_confirmation *pending = lv_malloc(sizeof(*pending));
        if (!pending)
            return PS_ERR_NOMEM;
        *pending = (pending_confirmation){.intent = intent, .sink_generation = s_sink_generation};
        confirm_message(&intent, title, sizeof(title), message, sizeof(message));
        if (!m3e_confirm_dialog_owned(ps_ui_layer(), title, message, "Confirm", "Cancel", confirmed,
                                      pending, lv_free))
            return PS_ERR_NOMEM;
        return PS_ERR_CONFIRM_REQUIRED;
    }
    return deliver(&intent);
}

ps_err_t ps_ui_intent_submit(ps_command_intent intent) {
    return submit(intent, false);
}

ps_err_t ps_ui_intent_submit_with_confirmation(ps_command_intent intent) {
    intent.confirmed = false;
    return submit(intent, true);
}
