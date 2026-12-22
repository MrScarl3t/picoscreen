/* Purpose: Identify one complete JPEG in a growing raw or multipart HTTP body.
 * Ownership: Caller owns both the cursor and input bytes.
 * Threading: Single owner, no I/O.
 * Lifetime: Reset the cursor for each response and retain the prefix until decode.
 * Related: ps_camera_fetch.c, net/ps_http_async.h.
 */
#ifndef PS_CAMERA_JPEG_H
#define PS_CAMERA_JPEG_H

#include "net/ps_http.h"

typedef struct {
    size_t cursor;
    size_t start;
    size_t length;
    bool started;
    bool scan;
} ps_camera_jpeg;

ps_err_t ps_camera_jpeg_prefix(const ps_http_response *response, const char *buffer, size_t length,
                               void *ctx);

#endif
