/*
 * Purpose: Parses and serializes the bounded picoscreen.cfg compatibility format.
 * Ownership: Input text and output buffers are caller-owned; no global state.
 * Threading: Not thread-safe when sharing one ps_settings instance; otherwise reentrant.
 * Lifetime: Results are copied into caller storage; no pointers are retained.
 * Related: config/ps_settings.h, config/settings.def.
 */
#ifndef PS_CFG_H
#define PS_CFG_H

#include <stddef.h>

#include "config/ps_settings.h"
#include "core/ps_err.h"

#define PS_CFG_MAX_BYTES 65536

typedef struct ps_cfg_error {
    uint32_t line;
    char key[PS_SETTING_KEY_MAX];
    const char *message;
} ps_cfg_error;

void ps_cfg_error_clear(ps_cfg_error *error);
ps_err_t ps_cfg_parse(const char *text, size_t length, ps_settings *settings, ps_cfg_error *error);
ps_err_t ps_cfg_write(const ps_settings *settings, char *buffer, size_t capacity,
                      size_t *out_length);

#endif
