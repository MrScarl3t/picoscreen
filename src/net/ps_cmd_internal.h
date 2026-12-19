/*
 * Purpose: Exposes internal bounded G-code serialization helpers.
 * Ownership: Writes only into the supplied script buffer.
 * Threading: Pure; called by the session owner thread.
 * Lifetime: Script text lives in the caller's buffer.
 * Related: net/ps_cmd.c, net/ps_cmd_gcode.c.
 */
#ifndef PS_CMD_INTERNAL_H
#define PS_CMD_INTERNAL_H

#include "net/ps_cmd.h"

void ps_cmd_script_format(char *script, size_t capacity, const char *format, ...);
ps_err_t ps_cmd_encode_gcode(const ps_command_intent *intent, const ps_capabilities *caps,
                             char *script, size_t capacity);

#endif /* PS_CMD_INTERNAL_H */
