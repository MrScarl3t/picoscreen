/*
 * Purpose: Routes UI command intents through confirmation and single-active toasts.
 * Ownership: Module owns the sink and active toast; dialogs own pending intents.
 * Threading: Single UI thread only; sink is called inline from LVGL events.
 * Lifetime: A dialog frees its pending intent when closed.
 * Related: core/ps_intent.h, ui/ps_shell.c, ui/ps_ui.c.
 */
#ifndef PS_UI_INTENT_H
#define PS_UI_INTENT_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "core/ps_intent.h"

typedef ps_err_t (*ps_intent_sink_fn)(const ps_command_intent *intent, void *user_data);

void ps_ui_intent_set_sink(ps_intent_sink_fn sink, void *user_data);
void ps_ui_intent_set_control(bool enabled);
bool ps_ui_intent_control(void);

/* Replaces any active toast in the UI layer; falls back to ps_shell_banner. */
void ps_ui_toast_show(const char *text, uint32_t duration_ms, bool error);

/* Stamps the model generation; may open a confirm dialog and return CONFIRM_REQUIRED. */
ps_err_t ps_ui_intent_submit(ps_command_intent intent);
/* Also requires confirmation for a caller that submits user-entered commands. */
ps_err_t ps_ui_intent_submit_with_confirmation(ps_command_intent intent);

#endif /* PS_UI_INTENT_H */
