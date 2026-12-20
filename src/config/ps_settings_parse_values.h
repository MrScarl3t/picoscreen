/* Purpose: Parse bounded decimal and hexadecimal setting values. */
/* Ownership: Outputs belong to the caller. */
/* Threading: Pure, reentrant helpers. */
/* Lifetime: No allocation or retained state. */
/* Related: config/ps_settings_parse.c. */
#ifndef PS_SETTINGS_PARSE_VALUES_H
#define PS_SETTINGS_PARSE_VALUES_H

#include "core/ps_err.h"
#include <stddef.h>
#include <stdint.h>

ps_err_t ps_settings_parse_color(const char *text, uint32_t *out);
ps_err_t ps_settings_parse_tenths(const char *text, int32_t *out);

#endif
