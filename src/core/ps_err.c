#include "core/ps_err.h"

const char *ps_err_name(ps_err_t err) {
    switch (err) {
    case PS_OK:
        return "ok";
    case PS_ERR_INVALID:
        return "invalid";
    case PS_ERR_NOMEM:
        return "nomem";
    case PS_ERR_IO:
        return "io";
    case PS_ERR_TIMEOUT:
        return "timeout";
    case PS_ERR_PROTOCOL:
        return "protocol";
    case PS_ERR_TOO_LARGE:
        return "too-large";
    case PS_ERR_UNSUPPORTED:
        return "unsupported";
    case PS_ERR_AUTH:
        return "auth";
    case PS_ERR_HTTP:
        return "http";
    case PS_ERR_STALE:
        return "stale";
    case PS_ERR_INCOMPLETE:
        return "incomplete";
    case PS_ERR_READ_ONLY:
        return "read-only";
    case PS_ERR_CONFIRM_REQUIRED:
        return "confirm-required";
    case PS_ERR_UNCERTAIN:
        return "uncertain";
    case PS_ERR_BUSY:
        return "busy";
    default:
        return "unknown";
    }
}
