/*
 * Purpose: Tracks acknowledged Console commands and provides available quick commands.
 * Ownership: Caller owns the optional settings table and notification context.
 * Threading: Single UI and session owner thread.
 * Lifetime: Attaching a table borrows it until detached; rank results borrow its names.
 * Related: ui/ps_ui_intent.h, ui/screens/ps_console_macros.h.
 */
#ifndef PS_CONSOLE_COMMANDS_H
#define PS_CONSOLE_COMMANDS_H

#include "config/ps_command_usage.h"
#include "core/ps_intent.h"
#include "ui/ps_ui_types.h"

#define PS_CONSOLE_QUICK_MAX 10

void ps_console_commands_attach(ps_command_usage *usage, void (*changed)(void *), void *context);
void ps_console_commands_cancel_pending(void);
uint32_t ps_console_command_begin(const ps_command_intent *intent, const ps_ui_model *model,
                                  uint32_t tag);
void ps_console_command_completed(uint32_t tag, ps_err_t error);
uint8_t ps_console_commands_rank(const ps_ui_model *model, const char *names[PS_CONSOLE_QUICK_MAX]);

#endif
