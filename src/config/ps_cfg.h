/*
 * Purpose: Parses, serializes, and atomically saves the bounded picoscreen.cfg format.
 * Ownership: Input text, output buffers, and paths are caller-owned; no global state.
 * Threading: Not thread-safe when sharing one ps_settings instance; otherwise reentrant.
 * Lifetime: Results are copied into caller storage; ps_cfg_save allocates a temporary buffer.
 * Related: config/ps_settings.h, config/settings.def.
 */
#ifndef PS_CFG_H
#define PS_CFG_H

#include <stddef.h>

#include "config/ps_settings.h"
#include "core/ps_err.h"

#define PS_CFG_MAX_BYTES 65536
#define PS_CFG_ERROR_MESSAGE_MAX 96

typedef struct ps_cfg_error {
    uint32_t line;
    char key[PS_SETTING_KEY_MAX];
    const char *message;
    char message_text[PS_CFG_ERROR_MESSAGE_MAX];
} ps_cfg_error;

void ps_cfg_error_clear(ps_cfg_error *error);
ps_err_t ps_cfg_parse(const char *text, size_t length, ps_settings *settings, ps_cfg_error *error);
ps_err_t ps_cfg_write(const ps_settings *settings, char *buffer, size_t capacity,
                      size_t *out_length);
ps_err_t ps_cfg_save(const char *path, const ps_settings *settings);

#endif
