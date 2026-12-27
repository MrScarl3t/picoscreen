/*
 * Purpose: Implements intent confirmation, toast feedback, and sink dispatch.
 * Ownership: Each confirmation owns its intent copy. The toast and sink are static.
 * Threading: Single UI thread; never blocks or performs I/O itself.
 * Lifetime: Confirmation intent copies are freed when their dialogs close.
 * Related: ui/ps_ui_intent.h, ui/ps_shell.c, ui/widgets/ps_ui_modal.h.
 */
#include "ui/ps_ui_intent.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/screens/ps_console_commands.h"
#include "ui/screens/ps_modal_dryer.h"
#include "ui/widgets/ps_ui_widgets.h"

static ps_intent_sink_fn s_sink;
static void *s_sink_user;
static bool s_control;
static uint64_t s_sink_generation;
static uint32_t s_next_completion_tag;
static lv_obj_t *s_toast;

#define TOAST_SUCCESS_MS 2400
#define TOAST_ERROR_MS 3200

static void toast_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) == s_toast)
        s_toast = NULL;
}

static void clear_toast(void) {
    lv_obj_t *toast = s_toast;
    s_toast = NULL;
    if (toast)
        lv_obj_delete(toast);
}

void ps_ui_toast_show(const char *text, uint32_t duration_ms, bool error) {
    lv_obj_t *layer = ps_ui_layer();
    if (layer == NULL) {
        ps_shell_banner(text, error);
        return;
    }
    clear_toast();
    s_toast = ps_ui_m3_toast_create(layer, text, duration_ms);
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
        feedback(PS_UI_TR(intent_command_sent), false);
        return;
    case PS_ERR_STALE:
        feedback(PS_UI_TR(intent_snapshot_stale), true);
        return;
    case PS_ERR_READ_ONLY:
        feedback(PS_UI_TR(intent_session_read_only), true);
        return;
    case PS_ERR_UNSUPPORTED:
        feedback(PS_UI_TR(intent_command_unsupported), true);
        return;
    case PS_ERR_INVALID:
        feedback(PS_UI_TR(intent_command_rejected), true);
        return;
    case PS_ERR_UNCERTAIN:
        feedback(PS_UI_TR(intent_outcome_uncertain), true);
        return;
    case PS_ERR_IO:
        feedback(PS_UI_TR(intent_not_connected), true);
        return;
    case PS_ERR_BUSY:
        feedback(PS_UI_TR(intent_queue_busy), true);
        return;
    default:
        snprintf(message, sizeof(message), PS_UI_TR(intent_command_failed), ps_err_name(error));
        feedback(message, true);
        return;
    }
}

static void record_firmware_result(ps_intent_kind kind, ps_err_t error) {
    if (kind != PS_INTENT_FIRMWARE_RESTART)
        return;
    if (error == PS_OK)
        ps_ui_events_record(PS_UI_TR(event_firmware_recovery),
                            PS_UI_TR(event_firmware_restart_requested));
    else
        ps_ui_events_record(PS_UI_TR(event_firmware_recovery_failed), ps_err_name(error));
}

uint32_t ps_ui_intent_next_completion_tag(void) {
    if (++s_next_completion_tag == 0)
        ++s_next_completion_tag;
    return s_next_completion_tag;
}

void ps_ui_intent_command_completed(uint32_t tag, ps_err_t error) {
    ps_console_command_completed(tag, error);
    ps_modal_dryer_command_completed(tag, error);
}

static ps_err_t deliver(ps_command_intent *intent, bool track_console) {
    ps_err_t error;
    if (s_sink == NULL) {
        error = PS_ERR_UNSUPPORTED;
        record_firmware_result(intent->kind, error);
        feedback(PS_UI_TR(feedback_control_unavailable), true);
        return error;
    }
    if (track_console)
        intent->completion_tag =
            ps_console_command_begin(intent, ps_ui_model_get(), ps_ui_intent_next_completion_tag());
    error = s_sink(intent, s_sink_user);
    if (track_console && error != PS_OK)
        ps_console_command_completed(intent->completion_tag, error);
    record_firmware_result(intent->kind, error);
    if (error == PS_OK && intent->kind == PS_INTENT_ESTOP)
        ps_overlays_raise_fault(PS_UI_TR(fault_estop_restart));
    report(error);
    return error;
}

static void confirm_message(const ps_command_intent *intent, char *title, size_t title_cap,
                            char *message, size_t message_cap) {
    switch (intent->kind) {
    case PS_INTENT_PRINT_START:
        snprintf(title, title_cap, "%s", PS_UI_TR(confirm_start_print));
        snprintf(message, message_cap, PS_UI_TR(confirm_start_print_body),
                 intent->data.print_start.filename);
        break;
    case PS_INTENT_PRINT_CANCEL:
        snprintf(title, title_cap, "%s", PS_UI_TR(confirm_cancel_print));
        snprintf(message, message_cap, "%s", PS_UI_TR(confirm_cancel_print_body));
        break;
    case PS_INTENT_MOTORS_OFF:
        snprintf(title, title_cap, "%s", PS_UI_TR(confirm_disable_motors));
        snprintf(message, message_cap, "%s", PS_UI_TR(confirm_disable_motors_body));
        break;
    case PS_INTENT_ESTOP:
        snprintf(title, title_cap, "%s", PS_UI_TR(confirm_estop));
        snprintf(message, message_cap, "%s", PS_UI_TR(confirm_estop_body));
        break;
    case PS_INTENT_FIRMWARE_RESTART:
        snprintf(title, title_cap, "%s", PS_UI_TR(confirm_firmware_restart));
        snprintf(message, message_cap, "%s", PS_UI_TR(confirm_firmware_restart_body));
        break;
    case PS_INTENT_GCODE:
        snprintf(title, title_cap, "%s", PS_UI_TR(confirm_run_gcode));
        snprintf(message, message_cap, "%s", PS_UI_TR(confirm_run_gcode_body));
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
        snprintf(title, title_cap, "%s", PS_UI_TR(confirm_command));
        snprintf(message, message_cap, PS_UI_TR(confirm_command_body),
                 ps_intent_kind_name(intent->kind));
        break;
    }
}

typedef struct pending_confirmation {
    ps_command_intent intent;
    uint64_t sink_generation;
    bool track_console;
} pending_confirmation;

static void confirmed(void *user_data) {
    pending_confirmation *pending = user_data;
    if (!pending)
        return;
    if (pending->sink_generation != s_sink_generation) {
        feedback(PS_UI_TR(feedback_session_changed), true);
    } else if (s_control) {
        pending->intent.confirmed = true;
        (void)deliver(&pending->intent, pending->track_console);
    } else {
        feedback(PS_UI_TR(intent_session_read_only), true);
    }
}

void ps_ui_intent_set_sink(ps_intent_sink_fn sink, void *user_data) {
    if (s_sink != sink || s_sink_user != user_data) {
        s_sink_generation++;
        ps_console_commands_cancel_pending();
    }
    s_sink = sink;
    s_sink_user = user_data;
}

void ps_ui_intent_set_control(bool enabled) {
    s_control = enabled;
}

bool ps_ui_intent_control(void) {
    return s_control;
}

static ps_err_t submit(ps_command_intent intent, bool confirm, bool track_console) {
    const ps_ui_model *model = ps_ui_model_get();
    char title[64];
    char message[192];
    if (intent.kind == PS_INTENT_SCREEN_LOCK) {
        ps_overlays_set_locked(intent.data.lock.locked);
        return PS_OK;
    }
    if (s_sink == NULL) {
        record_firmware_result(intent.kind, PS_ERR_UNSUPPORTED);
        feedback(PS_UI_TR(feedback_control_unavailable), true);
        return PS_ERR_UNSUPPORTED;
    }
    if (!s_control) {
        record_firmware_result(intent.kind, PS_ERR_READ_ONLY);
        feedback(PS_UI_TR(intent_session_read_only), true);
        return PS_ERR_READ_ONLY;
    }
    intent.snapshot_gen = model == NULL ? 0 : model->generation;
    if (!intent.confirmed &&
        (confirm ||
         ps_intent_needs_confirm(&intent, model == NULL ? PS_PRINT_UNKNOWN : model->snap.state))) {
        /* Release earlier command feedback before allocating the confirmation modal. */
        clear_toast();
        pending_confirmation *pending = lv_malloc(sizeof(*pending));
        if (!pending)
            return PS_ERR_NOMEM;
        *pending = (pending_confirmation){
            .intent = intent, .sink_generation = s_sink_generation, .track_console = track_console};
        confirm_message(&intent, title, sizeof(title), message, sizeof(message));
        if (track_console && intent.kind == PS_INTENT_GCODE)
            snprintf(message, sizeof(message), PS_UI_TR(confirm_gcode_console),
                     intent.data.gcode.text);
        if (!ps_ui_m3_confirm_dialog_owned(ps_ui_layer(), title, message, PS_UI_TR(confirm),
                                           PS_UI_TR(cancel), confirmed, pending, lv_free))
            return PS_ERR_NOMEM;
        return PS_ERR_CONFIRM_REQUIRED;
    }
    return deliver(&intent, track_console);
}

ps_err_t ps_ui_intent_submit(ps_command_intent intent) {
    return submit(intent, false, false);
}

ps_err_t ps_ui_intent_submit_console_gcode(const char *text, bool confirm) {
    return submit(ps_intent_gcode(text), confirm, true);
}
