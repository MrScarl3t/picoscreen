/*
 * Purpose: Maps session and command states to stable diagnostic strings.
 * Ownership: Returns static immutable strings; no session is mutated.
 * Threading: Pure and reentrant; safe from any thread.
 * Lifetime: Strings live for the process lifetime.
 * Related: net/ps_session.h, net/ps_session_cmd.c.
 */
#include "net/ps_session.h"

const char *ps_session_state_name(ps_session_state state) {
    switch (state) {
    case PS_SESSION_DISCONNECTED:
        return "disconnected";
    case PS_SESSION_CONNECTING:
        return "connecting";
    case PS_SESSION_DISCOVERING:
        return "discovering";
    case PS_SESSION_SUBSCRIBING:
        return "subscribing";
    case PS_SESSION_LIVE:
        return "live";
    case PS_SESSION_BACKOFF:
        return "backoff";
    default:
        return "unknown";
    }
}

const char *ps_cmd_state_name(ps_cmd_state state) {
    switch (state) {
    case PS_CMD_INFLIGHT:
        return "inflight";
    case PS_CMD_UNCERTAIN:
        return "uncertain";
    case PS_CMD_IDLE:
    default:
        return "idle";
    }
}
