/*
 * Purpose: Implements intent confirmation, banner feedback, and sink dispatch.
 * Ownership: Holds a static pending intent and caller-provided sink pointers.
 * Threading: Single UI thread; never blocks or performs I/O itself.
 * Lifetime: No allocation; dialogs copy their strings and self-delete.
 * Related: ui/ps_ui_intent.h, ui/ps_shell.c, libs/m3e/m3e_modal.h.
 */
#include "ui/ps_ui_intent.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_modal.h"

#include "ui/ps_shell.h"
#include "ui/ps_ui.h"

static ps_intent_sink_fn s_sink;
static void *s_sink_user;
static bool s_control;
static ps_command_intent s_pending;

static void report(ps_err_t error) {
    char message[96];
    switch (error) {
    case PS_OK:
        ps_shell_banner("Command sent to Moonraker", false);
        return;
    case PS_ERR_STALE:
        ps_shell_banner("Snapshot stale - wait for the next update", true);
        return;
    case PS_ERR_READ_ONLY:
        ps_shell_banner("Session is read-only; control is disabled", true);
        return;
    case PS_ERR_UNSUPPORTED:
        ps_shell_banner("Command not supported by this printer", true);
        return;
    case PS_ERR_INVALID:
        ps_shell_banner("Command rejected by safety checks", true);
        return;
    case PS_ERR_UNCERTAIN:
        ps_shell_banner("Outcome uncertain - verify the printer before retrying", true);
        return;
    case PS_ERR_IO:
        ps_shell_banner("Not connected to Moonraker", true);
        return;
    case PS_ERR_BUSY:
        ps_shell_banner("Command queue is busy; try again", true);
        return;
    default:
        snprintf(message, sizeof(message), "Command failed: %s", ps_err_name(error));
        ps_shell_banner(message, true);
        return;
    }
}

static ps_err_t deliver(const ps_command_intent *intent) {
    ps_err_t error;
    if (s_sink == NULL) {
        ps_shell_banner("Control is unavailable in this session", true);
        return PS_ERR_UNSUPPORTED;
    }
    error = s_sink(intent, s_sink_user);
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
    default:
        snprintf(title, title_cap, "Confirm command?");
        snprintf(message, message_cap, "%s will be sent to the printer.",
                 ps_intent_kind_name(intent->kind));
        break;
    }
}

static void confirmed(void *user_data) {
    (void)user_data;
    s_pending.confirmed = true;
    (void)deliver(&s_pending);
}

void ps_ui_intent_set_sink(ps_intent_sink_fn sink, void *user_data) {
    s_sink = sink;
    s_sink_user = user_data;
}

void ps_ui_intent_set_control(bool enabled) {
    s_control = enabled;
}

bool ps_ui_intent_control(void) {
    return s_control;
}

ps_err_t ps_ui_intent_submit(ps_command_intent intent) {
    const ps_ui_model *model = ps_ui_model_get();
    char title[64];
    char message[192];
    if (s_sink == NULL) {
        ps_shell_banner("Control is unavailable in this session", true);
        return PS_ERR_UNSUPPORTED;
    }
    if (!s_control) {
        ps_shell_banner("Session is read-only; control is disabled", true);
        return PS_ERR_READ_ONLY;
    }
    intent.snapshot_gen = model == NULL ? 0 : model->generation;
    if (!intent.confirmed &&
        ps_intent_needs_confirm(&intent, model == NULL ? PS_PRINT_UNKNOWN : model->snap.state)) {
        s_pending = intent;
        confirm_message(&intent, title, sizeof(title), message, sizeof(message));
        m3e_confirm_dialog(ps_ui_layer(), title, message, "Confirm", "Cancel", confirmed, NULL);
        return PS_ERR_CONFIRM_REQUIRED;
    }
    return deliver(&intent);
}
