/*
 * Purpose: Parses picoscreen CLI flags and loads picoscreen.cfg over defaults.
 * Ownership: Fills the caller's options; file contents are freed before return.
 * Threading: Single-threaded, called once before the runtime starts.
 * Lifetime: All strings are copied into fixed arrays; no pointers retained.
 * Related: app/ps_app.h, config/ps_cfg.h, config/settings.def.
 */
#ifndef PS_APP_CLI_H
#define PS_APP_CLI_H

#include <stdio.h>

#include "app/ps_app.h"
#include "core/ps_err.h"

void ps_app_cli_usage(const char *program);
/* Reads a caller-owned config stream. Replaces settings only on success. */
void ps_app_cli_read_config(FILE *file, const char *path, ps_settings *settings);
/* Returns PS_OK, PS_ERR_INVALID for bad flags; --help sets options->help. */
ps_err_t ps_app_cli_parse(int argc, char **argv, ps_app_options *options);

#endif /* PS_APP_CLI_H */
