/*
 * Purpose: Encodes validated command intents into Moonraker JSON-RPC requests.
 * Ownership: Caller owns output buffers; encoder retains no pointers.
 * Threading: Pure functions; safe to call from the single session owner thread.
 * Lifetime: Output strings are valid until the caller's buffer is reused.
 * Related: core/ps_intent.h, net/ps_session_cmd.c, net/ps_session.c.
 */
#ifndef PS_CMD_H
#define PS_CMD_H

#include <stddef.h>

#include "core/ps_err.h"
#include "core/ps_intent.h"
#include "core/ps_types.h"

#define PS_CMD_PARAMS_MAX 1024u
#define PS_CMD_SCRIPT_MAX 512u

typedef enum ps_cmd_method {
    PS_CMD_GCODE_SCRIPT = 0,
    PS_CMD_PRINT_START = 1,
    PS_CMD_PRINT_PAUSE = 2,
    PS_CMD_PRINT_RESUME = 3,
    PS_CMD_PRINT_CANCEL = 4,
    PS_CMD_EMERGENCY_STOP = 5,
    PS_CMD_UPDATE_CLIENT = 6,
    PS_CMD_DEVICE_POWER = 7,
    PS_CMD_QUEUE_ADD = 8,
    PS_CMD_MACHINE_REBOOT = 9,
    PS_CMD_MACHINE_SHUTDOWN = 10,
    PS_CMD_FILES_DELETE = 11,
    PS_CMD_FILES_COPY = 12,
    PS_CMD_SPOOLMAN_PROXY = 13,
    PS_CMD_UPDATE_ALL = 14,
    PS_CMD_UPDATE_REFRESH = 15,
    PS_CMD_QUEUE_CLEAR = 16
} ps_cmd_method;

const char *ps_cmd_method_name(ps_cmd_method method);

/* Encodes one validated intent; params always holds a JSON object. */
ps_err_t ps_cmd_encode(const ps_command_intent *intent, const ps_capabilities *caps,
                       ps_cmd_method *method, char *params, size_t capacity, size_t *length);

#endif /* PS_CMD_H */
