/*
 * Purpose: Defines the single typed error enum shared by core and transport.
 * Ownership: Values are owned by the caller; strings are static and immutable.
 * Threading: Functions are reentrant and thread-safe.
 * Lifetime: No allocation; returned names live for the process lifetime.
 * Related: core/ps_types.h, net/ps_http.h.
 */
#ifndef PS_ERR_H
#define PS_ERR_H

typedef enum ps_err {
    PS_OK = 0,
    PS_ERR_INVALID = 1,
    PS_ERR_NOMEM = 2,
    PS_ERR_IO = 3,
    PS_ERR_TIMEOUT = 4,
    PS_ERR_PROTOCOL = 5,
    PS_ERR_TOO_LARGE = 6,
    PS_ERR_UNSUPPORTED = 7,
    PS_ERR_AUTH = 8,
    PS_ERR_HTTP = 9,
    PS_ERR_STALE = 10,
    PS_ERR_INCOMPLETE = 11,
    PS_ERR_READ_ONLY = 12,
    PS_ERR_CONFIRM_REQUIRED = 13,
    PS_ERR_UNCERTAIN = 14,
    PS_ERR_BUSY = 15
} ps_err_t;

const char *ps_err_name(ps_err_t err);

#endif
