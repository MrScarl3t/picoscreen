/*
 * Purpose: Routes UI command intents through confirmation and an optional sink.
 * Ownership: Module owns one sink pointer and one pending confirmed intent.
 * Threading: Single UI thread only; sink is called inline from LVGL events.
 * Lifetime: Pending intent is a static value; no heap and no owned widgets.
 * Related: core/ps_intent.h, ui/ps_shell.c, sim/ps_live.c.
 */
#ifndef PS_UI_INTENT_H
#define PS_UI_INTENT_H

#include <stdbool.h>

#include "core/ps_err.h"
#include "core/ps_intent.h"

typedef ps_err_t (*ps_intent_sink_fn)(const ps_command_intent *intent, void *user_data);

void ps_ui_intent_set_sink(ps_intent_sink_fn sink, void *user_data);
void ps_ui_intent_set_control(bool enabled);
bool ps_ui_intent_control(void);

/* Stamps the model generation; may open a confirm dialog and return CONFIRM_REQUIRED. */
ps_err_t ps_ui_intent_submit(ps_command_intent intent);

#endif /* PS_UI_INTENT_H */
